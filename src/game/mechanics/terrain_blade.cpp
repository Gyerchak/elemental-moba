// A weapon that borrows a property of the map. Affinity is local to the
// wielder, separate from bending, weather and the elemental damage tables.
#include "game/world.hpp"
#include <algorithm>
#include <queue>
#include <unordered_set>

namespace em {
namespace {
using Edge = Unit::Edge;
constexpr auto W = std::size_t(Slot::W);
constexpr auto E = std::size_t(Slot::E);
constexpr auto Q = std::size_t(Slot::Q);
constexpr auto R = std::size_t(Slot::R);

Edge terrain(const Grid& g, int x, int y) {
    if (!Grid::in_bounds(x, y)) return Edge::None;
    const Cell c = g.at(x, y);
    if (c.wall() != Wall::None || c.walk() == Walk::Blocked || c.tree_stands()) return Edge::Wall;
    if (c.bush() == Bush::Alive) return Edge::Brush;
    if (c.surface() == Surface::Water || c.surface() == Surface::DeepWater) return Edge::River;
    return Edge::None;
}

int along(int x, int y, Dir d) { return int((std::int64_t(x) * d.x + std::int64_t(y) * d.y) / kOne); }
int across(int x, int y, Dir d) { return int(std::abs(std::int64_t(x) * d.y - std::int64_t(y) * d.x) / kOne); }
int offset(int pos, int unit, int distance) { return std::clamp(pos + int(std::int64_t(unit) * distance / kOne), 0, kMapUnits - 1); }
bool enemy(const Unit& u, const Unit& victim) {
    return victim.alive && victim.team != u.team && !victim.is_structure() && victim.kind != UnitKind::Inhibitor && !victim.ward;
}
// The damage front has its own hit list. Its brief visible trail cannot
// independently trigger a second hit, a passive or a terrain interaction.
void paint(World& w, const Unit& u, Slot slot, int x, int y, int radius, int duration, Dir dir = {}) {
    Effect visual;
    visual.owner = u.id;
    visual.team = u.team;
    visual.def = u.skill[std::size_t(slot)];
    visual.kind = FxKind::Burst;
    visual.geo = std::uint8_t(Geo::Circle);
    visual.x = x * kSub;
    visual.y = y * kSub;
    visual.radius = radius;
    visual.dir = dir;
    visual.visual_only = true;
    visual.arm_ms = w.now_ms;
    visual.end_ms = w.now_ms + duration;
    w.spawn_fx(visual);
}

// Walk the connected outside rim, not the interior of a solid island.
// Diagonal neighbours join adjacent segments on stepped slopes. The two
// fronts share a visited set, so a victim beside a seam is struck once.
void trace_wall(const Grid& g, World::BladeWave& wave, int sx, int sy, int delay) {
    const auto rim = [&](int x, int y) {
        if (terrain(g, x, y) != Edge::Wall) return false;
        for (auto [dx, dy] : {CellPt{0, 1}, {0, -1}, {1, 0}, {-1, 0}})
            if (Grid::in_bounds(x + dx, y + dy) && terrain(g, x + dx, y + dy) != Edge::Wall) return true;
        return false;
    };
    using Node = std::array<int, 3>;
    std::queue<Node> queue;
    std::unordered_set<int> visited;
    queue.push({sx, sy, 0});
    visited.insert(sy * kGridSize + sx);
    while (!queue.empty()) {
        auto [x, y, d] = queue.front();
        queue.pop();
        wave.rim.push_back({x * kCellUnits + kCellUnits / 2, y * kCellUnits + kCellUnits / 2, delay + d * 1000 / 2840});
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                const int a = x + i, b = y + j;
                const int next = d + (i && j ? 45 : kCellUnits);
                if (next > 11'000 || (!i && !j) || !Grid::in_bounds(a, b)) continue;
                if (visited.insert(b * kGridSize + a).second && rim(a, b)) queue.push({a, b, next});
            }
    }
}
} // namespace

Unit::Edge World::blade_terrain(int x, int y, int search) const {
    if (x < 0 || y < 0 || x >= kMapUnits || y >= kMapUnits) return Edge::None;
    const int cx = x / kCellUnits, cy = y / kCellUnits;
    if (const auto direct = terrain(grid, cx, cy); direct != Edge::None) return direct;
    const int cells = (search + kCellUnits - 1) / kCellUnits;
    auto best = std::int64_t(search) * search + 1;
    auto found = Edge::None;
    for (int j = cy - cells; j <= cy + cells; ++j)
        for (int i = cx - cells; i <= cx + cells; ++i) {
            const auto d = dist2(x, y, i * kCellUnits + kCellUnits / 2, j * kCellUnits + kCellUnits / 2);
            if (d >= best) continue;
            if (const auto type = terrain(grid, i, j); type != Edge::None) best = d, found = type;
        }
    return found;
}

void World::blade_hit(Unit& u, Unit& victim, Edge edge, bool empowered) {
    if (!enemy(u, victim) || !targetable(victim)) return;
    auto& marks = u.blade.marks;
    std::erase_if(marks, [&](const auto& m) { return m.until <= now_ms; });
    const auto it = std::ranges::find(marks, victim.id, &Unit::Blade::Mark::target);
    const auto prior = dmg_tag_;
    const auto type = dmg_type_;
    dmg_type_ = 0;
    if (it == marks.end()) {
        marks.push_back({victim.id, edge, now_ms + 25'000});
        dmg_tag_ = {DmgFrom::Passive};
        const int base = 15 + (std::clamp<int>(u.level, 1, 18) - 1) * 76 / 17;
        const auto bonus = std::int64_t(u.stats.attack.bonus) * 25 + std::int64_t(u.stats.ability_power) * 30;
        deal_damage(&u, victim, base + int(bonus / 10'000), SubElement::Physical, true, false);
    }
    if (empowered && victim.alive && u.ab[W].rank) {
        dmg_tag_ = {DmgFrom::Skill, std::uint8_t(Slot::W)};
        deal_damage(&u, victim, int(resolved(u, Slot::W).damage), SubElement::Physical, false, false);
    }
    dmg_tag_ = prior;
    dmg_type_ = type;
}

void World::blade_reveal(Unit& u) {
    if (!u.blade.concealed) return;
    u.blade.concealed = false;
    u.blade.trail_until = 0;
    if (u.st.source_of(StatusKind::Invisible) == u.id) u.st.remove(StatusKind::Invisible);
}

void World::blade_step(Unit& u) {
    auto& b = u.blade;
    if (b.dash_until && !u.pulled) {
        b.dash_until = 0;
        place_on_walkable(u);
        if (Unit* target = find(b.dash_target); target && enemy(u, *target) && targetable(*target) && edge_gap(u, *target) <= 250) {
            const auto prior = dmg_tag_;
            dmg_tag_ = {DmgFrom::Skill, std::uint8_t(Slot::E)};
            deal_damage(&u, *target, int(resolved(u, Slot::E).damage), SubElement::Physical, true, false);
            blade_hit(u, *target, b.edge, b.edge != Edge::None);
            if (target->alive && u.order.kind == OrderKind::None && !u.casting && visible_to(u.team, *target))
                u.order = {OrderKind::Attack, target->id};
            dmg_tag_ = prior;
        }
        b.dash_target = 0;
    }
    if (b.concealed) {
        const int dx = u.ux() - b.trail_x, dy = u.uy() - b.trail_y;
        const int t = along(dx, dy, b.trail_dir);
        if (now_ms >= b.trail_until || t < -125 || t > 865 || across(dx, dy, b.trail_dir) > 125 || u.last_auto_ms >= b.trail_until - 3'000 ||
            u.windup_end_ms)
            blade_reveal(u);
        else {
            u.st.add(StatusKind::Invisible, now_ms + 60, 0, u.id);
            u.st.add(StatusKind::Haste, now_ms + 60, 20, u.id);
        }
    }
    if (b.edge != Edge::None && (tick % 12 == u.id % 12)) {
        const bool near = now_ms - std::max(u.last_hurt_ms, u.last_victim_ms) > 5'000 && now_ms - u.last_move_ms < 200 &&
                          blade_terrain(u.ux(), u.uy(), 366) == b.edge;
        if (near != b.nearby) b.nearby = near, recompute_stats(u);
    }
}

void World::blade_cast(Unit& u, Slot slot, Effect e, int x, int y, std::uint32_t target) {
    auto& b = u.blade;
    if (slot != Slot::W) blade_reveal(u);
    Dir dir = e.dir;
    if (slot == Slot::W || slot == Slot::E) {
        int reach = 650;
        if (slot == Slot::W) {
            const auto taken = blade_terrain(x, y, 100);
            if (taken == Edge::None) return;
            std::erase_if(b.marks, [&](auto m) { return m.edge != taken; });
            b.edge = taken;
            b.nearby = false;
            u.ab[Q].cd_end_ms = now_ms;
            reach = std::min<int>(300, int(isqrt(dist2(u.ux(), u.uy(), x, y))));
            recompute_stats(u);
        } else {
            const Unit* t = find(target);
            if (!t || !enemy(u, *t) || !targetable(*t)) return;
            dir = dir_of(t->ux() - u.ux(), t->uy() - u.uy());
        }
        // A dash can cross a lip, but ends at the farthest valid landing
        // point on its line. It cannot emerge on top of a tower or rock.
        int end_x = u.ux(), end_y = u.uy();
        for (int d = reach; d > 0; d -= 8) {
            const int px = offset(u.ux(), dir.x, d), py = offset(u.uy(), dir.y, d);
            if (body_violations(u, px * kSub, py * kSub, kCollUnit, true)) continue;
            end_x = px, end_y = py;
            break;
        }
        const int speed = (slot == Slot::W ? 440 : 600) + u.stats.move_speed.total() / 100;
        start_pull(u, end_x * kSub, end_y * kSub, std::max(1, speed));
        u.pull_over = kCollUnit | kCollTerrain | kCollTree | kCollWall;
        b.dash_target = slot == Slot::E ? target : 0;
        b.dash_until = now_ms + 1'000;
        paint(*this, u, slot, end_x, end_y, 92, 240, dir);
        return;
    }
    BladeWave wave;
    wave.owner = u.id;
    wave.slot = slot;
    wave.edge = slot == Slot::Q ? b.edge : Edge::None;
    wave.start = now_ms;
    wave.x = u.ux(), wave.y = u.uy(), wave.dir = dir;
    wave.damage = e.damage;
    if (slot == Slot::Q) {
        wave.range = wave.edge == Edge::None ? 525 : 865;
        if (const auto* t = find(b.dash_target); t && t->alive && edge_gap(u, *t) <= u.attack_range)
            wave.dir = dir_of(t->ux() - u.ux(), t->uy() - u.uy());
        if (b.edge == Edge::Brush) {
            b.trail_x = wave.x, b.trail_y = wave.y, b.trail_dir = wave.dir;
            b.trail_until = now_ms + 3'000;
            b.concealed = true;
            for (int d = 0; d <= 840; d += 120)
                paint(*this, u, slot, offset(wave.x, wave.dir.x, d), offset(wave.y, wave.dir.y, d), 125, 3000, wave.dir);
        }
        b.edge = Edge::None;
        b.nearby = false;
        recompute_stats(u);
    } else {
        wave.range = 875;
        // The gust stops at terrain. Water and brush detonate along the
        // part crossed by the gust. Ordinary lane ground never detonates.
        for (int d = 0; d <= wave.range; d += 16) {
            const int px = offset(wave.x, dir.x, d), py = offset(wave.y, dir.y, d);
            const auto type = terrain(grid, px / kCellUnits, py / kCellUnits);
            if (type == Edge::Wall) {
                wave.range = d;
                trace_wall(grid, wave, px / kCellUnits, py / kCellUnits, 250 + d / 2);
                break;
            }
            if (type != Edge::None && d % 32 == 0) wave.rim.push_back({px, py, 250 + d / 2});
        }
        std::ranges::stable_sort(wave.rim, {}, &BladeWave::Point::arrival_ms);
    }
    blade_waves.push_back(std::move(wave));
}

void World::step_blade_waves() {
    for (auto& wave : blade_waves) {
        Unit* src = find(wave.owner);
        if (!src) {
            wave.front = wave.range;
            wave.next = wave.rim.size();
            continue;
        }
        const int dt = int(now_ms - wave.start);
        const bool slash = wave.slot == Slot::Q;
        const bool thrown = slash && wave.edge != Edge::None;
        const int speed = slash ? (wave.burst ? 2000 : 1600) : 2000;
        const int stop = std::min(wave.range, slash && !thrown ? wave.range : dt * speed / 1000);
        const auto prior = dmg_tag_;
        dmg_tag_ = {DmgFrom::Skill, std::uint8_t(wave.slot)};
        if (wave.front < stop) {
            std::vector<std::pair<int, std::uint32_t>> line;
            for (const Unit& t : units) {
                if (!enemy(*src, t) || !targetable(t) || std::ranges::find(wave.contacts, t.id) != wave.contacts.end()) continue;
                const int dx = t.ux() - wave.x, dy = t.uy() - wave.y;
                const int d = along(dx, dy, wave.dir), r = reach_of(t);
                if (d + r < wave.front || d - r > stop || across(dx, dy, wave.dir) > r + (slash ? (thrown ? 125 : 70) : 140)) continue;
                line.emplace_back(d, t.id);
            }
            std::ranges::sort(line);
            for (const auto& [d, id] : line) {
                Unit* victim = find(id);
                if (!victim || !victim->alive) continue;
                const bool first = wave.contacts.empty();
                wave.contacts.push_back(id);
                if (!slash) {
                    if (victim->kind != UnitKind::Boss && !victim->st.immune_to(kCcDisplace))
                        knock(*victim, victim->ux() - wave.dir.x / 64, victim->uy() - wave.dir.y / 64, 375, src->id);
                    continue;
                }
                wave.burst = true;
                int pct = first ? 100 : 75;
                if (wave.edge == Edge::Wall && 2LL * victim->hp < victim->stats.health.total()) pct += 60;
                if (victim->kind == UnitKind::Monster || victim->kind == UnitKind::Boss) pct = pct * 160 / 100;
                deal_damage(src, *victim, int(std::int64_t(wave.damage) * pct / 100), SubElement::Physical, true, false);
                if (victim->alive && wave.edge == Edge::River) {
                    apply_cc(src->stats, src->id, *victim, StatusKind::Root, 500, 0);
                    apply_cc(src->stats, src->id, *victim, StatusKind::Slow, 1500, 20);
                }
                blade_hit(*src, *victim, wave.edge, thrown);
            }
            for (int i = (wave.front + 79) / 80 * 80; i < stop; i += 80)
                paint(*this, *src, wave.slot, offset(wave.x, wave.dir.x, i), offset(wave.y, wave.dir.y, i), slash ? (thrown ? 113 : 70) : 140, 175,
                      wave.dir);
            wave.front = stop;
        }
        while (wave.next < wave.rim.size() && wave.rim[wave.next].arrival_ms <= dt) {
            const auto& p = wave.rim[wave.next++];
            if (wave.next % 3 == 1) {
                paint(*this, *src, wave.slot, p.x, p.y, 140, 365);
                add_glow(p.x, p.y, 160, 120, 350);
            }
            for (Unit& t : units) {
                if (!enemy(*src, t) || !targetable(t) || std::ranges::find(wave.exploded, t.id) != wave.exploded.end()) continue;
                const auto radius = std::int64_t(120) + reach_of(t);
                if (dist2(t.ux(), t.uy(), p.x, p.y) > radius * radius) continue;
                wave.exploded.push_back(t.id);
                const int bonus = t.stats.health.total() / 1000;
                const int cap = 250 + 150 * std::clamp<int>(src->ab[R].rank, 1, 3);
                const int extra = (t.kind == UnitKind::Monster || t.kind == UnitKind::Boss) ? std::min(cap, bonus) : bonus;
                deal_damage(src, t, wave.damage + extra, SubElement::Physical, true, false);
                if (t.alive) apply_cc(src->stats, src->id, t, StatusKind::Stun, std::clamp(1000 - p.arrival_ms / 4, 500, 1000), 0);
            }
        }
        dmg_tag_ = prior;
    }
    std::erase_if(blade_waves, [](const auto& w) { return w.front >= w.range && w.next == w.rim.size(); });
}
} // namespace em
