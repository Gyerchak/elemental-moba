// [X-05] World: setup, commands, the fixed tick, shared queries.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <tuple>
#include <chrono>
#include "core/item_sets.hpp"  // [fin-sections] [U-320]
#include "game/match/pipeline.hpp"  // [U-698] match_loadout
#include "game/match/dota_rules.hpp"
#include "game/skills/q_options.hpp"
#include "game/skills/summoners.hpp"  // [fin-sections] [U-575]
#include "game/skills/scepter_skills.hpp"  // [fin-sections] [U-657]
#include "core/surface_rules.hpp"
#include "game/world.hpp"
#include "game/mechanics/growth.hpp"
#include "game/loadout/insight.hpp"
#include "game/loadout/domination.hpp"
#include "game/loadout/sorcery.hpp"
#include "game/loadout/resolve.hpp"
#include "game/loadout/classic_hooks.hpp"
#include "game/loadout/reforged.hpp"
#include "game/loadout/inspiration.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/mobs/monsters.hpp"
#include "game/mobs/hitbox_systems.hpp"  // [U-712]
#include "game/mechanics/element_rules.hpp"
#include "game/mechanics/body_cache.hpp"

#include <algorithm>
#include <format>

#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
#include "game/match/fountain_cell.hpp"
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]
#include "game/champions/talents.hpp"  // [U-732]

#include "game/mechanics/item_actives.hpp"

namespace em {


World::World(MatchConfig c, bool legacy_epics) : cfg(c), grid((set_map(c.map), set_match_ruleset(c.ruleset), set_mode_preset(c.preset, c.blocks), map_grid(cur_map()))), rng(c.seed ? c.seed : 1) {  // [U-420] the chosen map
    elev_ = cur_elevation();  // [U-696]
    prepare_match_grid(grid);
    sky = map_sky(cfg.start_ms);
    next_wave_ms = std::min(cfg.first_wave_ms, cur_map().minions.first_ms);  // [U-420] the map's first wave (a test may start earlier)
    if (const std::int64_t first = rule_value(RuleKey::SpawnFirstWaveS) / 100 * 1'000; first > 0)  // [U-742] the spawns part's (an earlier
        next_wave_ms = cfg.first_wave_ms != MatchConfig{}.first_wave_ms ? std::min(cfg.first_wave_ms, first) : first;  // test / server one wins)
    modes.teams = mode_team_count();          // [U-695] the teams of this match …
    vision.resize(std::size_t(modes.teams));  // … each with its own sight
    // Read the selected hitbox system before the first structure or wave.
    // Empty lobbies and simulations can create units before a champion joins.
    refresh_size_rules();
    setup_match(legacy_epics);
    make_fixed_bodies();  // [U-678]
    rebuild_collision_maps();
    step_vision();  // [final-sim] the structures' rays are kept from here (their first build in a tick made the match's first ticks 15-18 ms)
}

std::uint32_t World::random() {  // xorshift32, deterministic [X-04]
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

std::uint64_t World::state_hash() const {  // [U-592] FNV-1a over what the players see change (replays and determinism checks)
    std::uint64_t h = 1469598103934665603ull;
    auto mix = [&](std::uint64_t v) { h = (h ^ v) * 1099511628211ull; };
    mix(rng), mix(std::uint64_t(now_ms)), mix(next_id);
    for (const Unit& u : units) {
        mix(u.id), mix(std::uint64_t(std::uint32_t(u.x)) << 32 | std::uint32_t(u.y)), mix(std::uint32_t(u.hp)), mix(std::uint32_t(u.res));
        mix(std::uint32_t(u.gold)), mix(u.alive), mix(std::uint64_t(u.xp)), mix(std::uint32_t(u.stats.health.total())), mix(std::uint32_t(u.stats.attack.total()));
        mix(std::uint64_t(u.order.kind) << 32 | u.order.target), mix(std::uint32_t(u.st.size()));
        for (const AbilityRt& a : u.ab) {
            mix(std::uint64_t(a.cd_end_ms));
            if (a.cast_stacks.count && a.cast_stacks.until > now_ms) {
                mix(a.cast_stacks.count);
                mix(std::uint64_t(a.cast_stacks.until));
            }
        }
    }
    for (const Effect& e : fx) mix(e.id), mix(std::uint64_t(std::uint32_t(e.x)) << 32 | std::uint32_t(e.y)), mix(std::uint64_t(e.end_ms));
    mix(clouds.size()), mix(cell_timers.size());
    return h;
}

Unit& World::spawn_unit(Unit u) {
    if (u.kind != UnitKind::Champion && u.world_object == Innate::None) apply_unit_tweak(u);  // [U-546]
    apply_hitbox_system(u);                                 // [U-712]
    u.id = next_id++;
    if ((u.kind == UnitKind::Monster || u.kind == UnitKind::Boss) && mode_on(MB::Match) && mode_rules()[MK::CampRadius]) join_camp(u);
    index[u.id] = units.size();
    units.push_back(std::move(u));
    return units.back();
}

Effect& World::spawn_fx(Effect e) {
    e.id = next_id++;
    e.seed = e.id * 2'654'435'761u;
    e.born_ms = now_ms;
    e.travel_total = e.travel_left;
    e.base_radius = e.radius, e.base_width = e.width, e.base_length = e.length, e.base_dir = e.dir;  // [U-510]
    if (const Unit* o = find(e.owner)) e.base_height = ground_height(o->ux(), o->uy());  // [U-216]
    fx.push_back(e);
    return fx.back();
}

Unit* World::find(std::uint32_t id) {
    const auto it = index.find(id);
    return it == index.end() ? nullptr : &units[it->second];
}
const Unit* World::find(std::uint32_t id) const {
    const auto it = index.find(id);
    return it == index.end() ? nullptr : &units[it->second];
}

void World::set_cell(int cx, int cy, Cell c) {
    if (!Grid::in_bounds(cx, cy) || grid.at(cx, cy) == c) return;
    const Cell was = grid.at(cx, cy);
    grid.at(cx, cy) = c;
    // [U-592] only what the collision maps read makes them dirty (a burning or wet ground did too: the whole 512 × 512 map was
    // built again, ~7 ms, as often as every tick in a fight with ground skills, since every path search rebuilt a dirty map)
    auto walk_key = [](Cell k) {
        return std::tuple{k.walk(), k.surface() == Surface::DeepWater, k.tree_stands(), k.wall(), k.temp_walkable(), k.elevation(), k.effective_elevation()};
    };
    if (walk_key(was) != walk_key(c)) {
        clearance_dirty = true;
        clr_x0_ = std::min(clr_x0_, cx), clr_y0_ = std::min(clr_y0_, cy), clr_x1_ = std::max(clr_x1_, cx), clr_y1_ = std::max(clr_y1_, cy);  // [final-sim]
    }
    if (was.vision_fog() != c.vision_fog() || was.wall() != c.wall() || was.effective_elevation() != c.effective_elevation())
        for (VisionCache& vc : vision_cache_)  // [U-592] the ground a structure looks over changed: its rays again
            if (vc.valid && std::abs(cx * kCellUnits - vc.v.x) <= vc.v.sight + 2 * kCellUnits && std::abs(cy * kCellUnits - vc.v.y) <= vc.v.sight + 2 * kCellUnits)
                vc.valid = false;
    const int by = team_index(cell_team_);  // (−1: nobody's; 0 / 1: the Fire / Earth bits of pub; 2 …: the bits of `more`)
    cell_changes.push_back({std::int16_t(cx), std::int16_t(cy), c.raw(),
                            std::uint8_t((cell_public_ ? 1 : 0) | (by >= 0 && by <= 1 ? 2 << by : 0)), std::uint8_t(by >= 2 ? 1 << (by - 2) : 0)});
    if (c.wall() == Wall::None) walls.erase(std::uint32_t(cy) * kGridSize + std::uint32_t(cx));  // [U-288]
}

void World::dry(Unit& u) { u.st.remove(StatusKind::Wet); }  // [U-241]

// [U-752] Players and bots share the same mode restrictions for both forms of recall.
const char* World::recall_refusal() const {
    if (rule_value(RuleKey::FountainShop) > 0 && allows(Mech::SmiteModes)) return "no going home in this mode";  // [U-690]
    if (mode_recall_off()) return "no recall in this mode";  // [U-691] shop.recall 0
    return nullptr;
}

void World::refuse(Unit& u, std::string why) {
    u.fail = std::move(why);
    u.fail_ms = now_ms;
}

void World::add_feed(std::string text) {
    feed.push_back({now_ms, std::move(text)});
}

UnitCategory Unit::category() const {  // [U-311]
    switch (kind) {
        case UnitKind::Champion: return UnitCategory::Champion;
        case UnitKind::Minion: return mtype == MinionType::Siege ? UnitCategory::SiegeMinion : mtype == MinionType::Super ? UnitCategory::SuperMinion
                                                                                                                       : UnitCategory::Minion;
        case UnitKind::Monster: return UnitCategory::Monster;
        case UnitKind::Boss: return UnitCategory::EpicMonster;
        case UnitKind::Turret: return UnitCategory::Turret;
        case UnitKind::Inhibitor: return UnitCategory::Inhibitor;
        case UnitKind::Nexus: return UnitCategory::Shrine;
    }
    return UnitCategory::Monster;
}

std::uint8_t World::mob_name_id(const Unit& u) {
    for (std::uint8_t k = 1; k < std::size(kMobNameList); ++k)
        if (u.name == kMobNameList[k]) return k;
    return 0;
}

// [U-629] the base size of a kind of unit, in %: ONE number for its hitbox and its picture together (rule values, game_rules.hpp:
// champions ×3, minions ×2, buildings ×2, jungle monsters ×3 by default). A clone is the size of the champion it copies.
std::int32_t World::kind_size_pct(const Unit& u) const {
    if (u.kind == UnitKind::Champion || u.clone)
        return (u.champ >= 0 && std::size_t(u.champ) < champ_size_rule_.size() ? champ_size_rule_[std::size_t(u.champ)] : rule_value(RuleKey::SizeChampion, u.champ)) / 100;
    const std::size_t k = u.kind == UnitKind::Minion ? 0 : u.is_structure() ? 1 : 2;
    return (size_rule_[k] ? size_rule_[k] : rule_value(k == 0 ? RuleKey::SizeMinion : k == 1 ? RuleKey::SizeStructure : RuleKey::SizeMonster)) / 100;
}

void World::refresh_size_rules() {  // [U-592]
    hitbox_sys_ = active_hitbox_system(), turn_sys_ = active_turn_system();  // [U-712][U-715]
    collision_box_ = game_key(GK::HitboxCollision) != "off";                    // [U-761]
    size_rule_ = {rule_value(RuleKey::SizeMinion), rule_value(RuleKey::SizeStructure), rule_value(RuleKey::SizeMonster)};
    champ_size_rule_.resize(champions().size());
    for (std::size_t c = 0; c < champ_size_rule_.size(); ++c) champ_size_rule_[c] = rule_value(RuleKey::SizeChampion, int(c));
}

// [U-536] the hitbox and the picture are two numbers: items and growing change both, a champion's hitbox_size only the first, model_scale only the second
std::int32_t World::size_pct(const Unit& u) const {
    if (detail::size_current(u, tick)) return u.size_value;  // [final-sim] kept for the tick
    std::int32_t v = 0;
    if (const int sys = circle_system_of(u.body)) {  // [U-712] a circle of a hitbox system: its own size in game units (see hitbox_systems.hpp)
        v = 100 + u.practice_hitbox;
        // League: size changes count ([avl-b2] [U-719] E7 a giant form in every hitbox system)
        if ((sys == int(StatSystem::League) || (u.giant && u.tmp_size_until > now_ms)) && (u.kind == UnitKind::Champion || u.clone) && u.champ >= 0)
            v = v * std::max(50, 100 + (u.stats.model_size - champions()[std::size_t(u.champ)].model_size) / 100) / 100;
        v = std::max(10, v);
    } else {
        const std::int32_t own = u.kind == UnitKind::Champion ? champions()[std::size_t(u.champ)].hitbox_pct : 100;
        // [U-758] champions' and lane minions' bodies a little smaller than the drawn body defs (core/hitbox.hpp) — in the Elemental-Moba
        // system only (another system's champion has its drawn body only until spawn_unit gives it its circle: its spawn ring)
        const std::int32_t body = hitbox_sys_ != StatSystem::Core ? 100 : u.kind == UnitKind::Champion || u.clone ? kChampionBodyPct
                                  : u.kind == UnitKind::Minion && !u.master && !u.still && !u.ward ? kMinionBodyPct : 100;
        v = std::max(10, model_size_pct(u.stats) * (own + u.practice_hitbox) / 100 * kind_size_pct(u) / 100 * body / 100);  // [U-629]
    }
    u.size_tick = tick, u.size_model = u.stats.model_size, u.size_practice = u.practice_hitbox, u.size_body = u.body;
    u.size_value = v, u.size_reach = std::int32_t(body_reach(*u.body, v));
    // [U-761] the collision box (Elemental-Moba system, units only); a circle system's walking circle has its own size
    u.size_move = u.move_body || !collision_box_ || u.is_structure() || u.kind == UnitKind::Inhibitor ? v : std::max(1, v * u.collision_pct / 100);
    u.size_move_reach = std::int32_t(body_reach(u.move_body ? *u.move_body : *u.body, u.size_move));
    return v;
}
std::int32_t World::move_pct(const Unit& u) const {
    (void)size_pct(u);
    return u.size_move;
}
std::int32_t World::reach_of(const Unit& u) const {  // [final-sim]
    (void)size_pct(u);
    return u.size_reach;
}
std::int32_t World::model_pct(const Unit& u) const {
    const std::int32_t own = u.kind == UnitKind::Champion ? champions()[std::size_t(u.champ)].model_scale : 100;
    return std::max(10, model_size_pct(u.stats) * own / 100 * kind_size_pct(u) / 100);  // [U-629]
}

Shape World::hitbox(const Unit& u) const {
    return place_body(*u.body, u.ux(), u.uy(), u.face, u.walk_phase, size_pct(u));
}

// ---------------------------------------------------------------- [U-712] hitbox systems (mobs/hitbox_systems.hpp)
Shape World::move_shape(const Unit& u, std::int32_t x, std::int32_t y) const {
    return place_body(u.move_body ? *u.move_body : *u.body, x, y, u.face, u.walk_phase, move_pct(u));  // ([U-761])
}

int World::body_class(const Unit& u) const {
    if (u.world_object == Innate::SunDisc) return int(BodyClass::Turret);
    if (u.ward || u.still) return -1;  // (wards and map objects keep their own small bodies)
    if (u.kind == UnitKind::Champion || u.clone) return int(champion_body_class(u.champ >= 0 ? champions()[std::size_t(u.champ)].body : u.body));
    switch (u.kind) {
        case UnitKind::Minion: return int(BodyClass::MeleeMinion) + std::min(int(u.mtype), 3);
        case UnitKind::Boss: return int(BodyClass::Boss);
        case UnitKind::Monster: return int(BodyClass::SmallMonster) + (u.mob >= 0 ? int(kMonsters[std::size_t(u.mob)].size) : 1);
        case UnitKind::Turret: return int(BodyClass::Turret);
        case UnitKind::Inhibitor: return int(BodyClass::Inhibitor);
        case UnitKind::Nexus: return int(BodyClass::Nexus);
        case UnitKind::Champion: break;
    }
    return -1;
}

void World::apply_hitbox_system(Unit& u) const {
    const StatSystem s = active_hitbox_system();
    if (s == StatSystem::Core) return;  // ours: the custom bodies
    const int c = body_class(u);
    if (c < 0) return;
    u.body = circle_body(int(s), BodyClass(c), false);
    u.move_body = circle_body(int(s), BodyClass(c), true);
}

std::int64_t World::target_gap(const Unit& a, const Unit& b) const {
    if (hitbox_sys_ == StatSystem::League) return isqrt(dist2(a.ux(), a.uy(), b.ux(), b.uy()));  // "unit-targeted spells are centred"
    return edge_gap(a, b);
}

// [U-720] a rectangle of 2 × half_along along the aim and w across it, as a row of circles along its LONGER side: a wall wider than
// it is deep (Jeong Jeong's and Roku's walls of fire) was one fat circle of the width (it blocked and burned a disc)
static Shape rect_shape(std::int32_t x, std::int32_t y, Dir dir, std::int32_t half_along, std::int32_t w, Flow flow, std::uint32_t seed, std::uint32_t t) {
    if (w <= 2 * half_along)
        return fluid_line(x - dir.x * half_along / kOne, y - dir.y * half_along / kOne, dir, std::max(1, 2 * half_along), std::max(8, w), flow, seed, t);
    const Dir side{-dir.y, dir.x};
    const std::int32_t deep = std::max<std::int32_t>(8, 2 * half_along), reach = (w - deep) / 2;  // circles of the depth, centres along the width
    return fluid_line(x - side.x * reach / kOne, y - side.y * reach / kOne, side, std::max(1, 2 * reach), deep, flow, seed, t);
}

Shape fx_shape(FxKind kind, std::int32_t ux, std::int32_t uy, std::int32_t radius, std::int32_t width,
               std::int32_t length, Dir dir, Flow flow, std::uint32_t seed, std::uint32_t t, std::uint8_t geo, std::int32_t inner) {
    if (Geo(geo) >= Geo::Square) {  // [U-510] the rough size of a polygon (other skills meeting it, vision); hits use fx_poly
        if (Geo(geo) == Geo::Triangle && kind == FxKind::Cone) return fluid_cone(ux, uy, dir, length, width, Flow::Plain, 0, 0);
        return fluid_blob(ux, uy, std::max(8, radius), Flow::Plain, seed, 0);
    }
    switch (Geo(geo)) {  // [U-462] a chosen shape rule first
        case Geo::Circle: return fluid_blob(ux, uy, radius, Flow::Plain, seed, t);
        case Geo::Ring: return ring_shape(ux, uy, radius, inner);
        case Geo::Line: return fluid_line(ux, uy, dir, std::max(1, length), std::max(8, width), flow, seed, t);
        case Geo::Rect: return rect_shape(ux, uy, dir, radius, width > 0 ? width : radius, flow, seed, t);
        case Geo::Cone: case Geo::Arc: return fluid_cone(ux, uy, dir, length, width, flow, seed, t);
        default: break;
    }
    switch (kind) {
        case FxKind::Bolt:
        case FxKind::Auto:
        case FxKind::TowerShot:
        case FxKind::Boulder:
        case FxKind::Lantern:
        case FxKind::Burst:
        case FxKind::Field:
        case FxKind::Tornado:
        case FxKind::Heal:
        case FxKind::Steam:
        case FxKind::Dropped:  // [U-599]
        case FxKind::Orb:      // [U-614]
            return fluid_blob(ux, uy, radius, flow, seed, t);
        case FxKind::Wave:     // wide front, across the direction of travel
        case FxKind::Barrier: {  // [U-614] the same line, standing
            const Dir side{-dir.y, dir.x};
            const std::int32_t half = width / 2;
            return fluid_line(ux - side.x * half / kOne, uy - side.y * half / kOne, side, width, std::max(40, width / 4),
                              flow, seed, t);
        }
        case FxKind::Cone:
            return fluid_cone(ux, uy, dir, length, width, flow, seed, t);
    }
    return {};
}

Shape World::shape_of(const Effect& e) const {  // (= script_shape(script_of(e), tick), without its phase: the hot path)
    return fx_shape(e.kind, e.ux(), e.uy(), e.radius, e.width, e.length, e.dir, e.flow, e.seed, std::uint32_t(tick), e.geo, e.inner);
}

// [U-726] an effect's shape script now: the numbers the hits use and the server sends (net_fx), so the client draws the same
FxScript World::script_of(const Effect& e) const {
    FxScript s;
    s.kind = e.kind, s.geo = Geo(e.geo), s.flow = e.flow;
    s.x = e.ux(), s.y = e.uy();
    s.radius = e.radius, s.width = e.width, s.length = e.length, s.inner = e.inner;
    s.dir = e.dir, s.seed = e.seed;
    if (e.def) s.poly = e.def->poly.data(), s.npoly = e.def->npoly;
    s.zone = SweetZone(e.sweet_zone), s.sweet_size = e.sweet_size, s.sweet_from = e.def ? e.def->sweet_from : 0;
    s.sweet_pct = e.sweet >= 0 ? e.sweet : e.def ? e.def->sweet_pct : 0;
    s.left = e.travel_left, s.total = e.travel_total;
    s.q = e.def ? script_q(*e.def, now_ms, e.born_ms, e.end_ms, e.travel_total, e.travel_left) : 0;
    // how far its life is: its flight; a thing still falling ([U-614]) or a map hazard on its way ([U-638]) to its landing; else its time
    const bool coming = now_ms < e.arm_ms && (e.kind == FxKind::Dropped || (!e.def && e.kind == FxKind::Burst));
    const std::int64_t life = e.travel_total > 0 ? std::int64_t(e.travel_total - std::max(0, e.travel_left)) * 1'000 / e.travel_total
                            : coming ? (now_ms - e.born_ms) * 1'000 / std::max<std::int64_t>(1, e.arm_ms - e.born_ms)
                                     : (now_ms - e.born_ms) * 1'000 / std::max<std::int64_t>(1, e.end_ms - e.born_ms);
    s.life = std::int32_t(std::clamp<std::int64_t>(life, 0, 1'000));
    return s;
}

void World::cast_sized(const Unit& u, const SkillDef& d, std::size_t stage, ResolvedAbility& r) const {
    if (const SkillDef::CastStage* st = cast_stage_of(d, stage)) stage_sized(d, *st, r.range, r.width, r.radius);
    if (u.boost_size) r.range = r.range * (100 + u.boost_size) / 100, r.width = r.width * (100 + u.boost_size) / 100, r.radius = r.radius * (100 + u.boost_size) / 100;
    if (d.charge_up_ms > 0 && u.charge_from_ms > 0) r.range = r.range * (100'000 + (d.charge_range_pct - 100) * charged(u, d)) / 100'000;  // [U-614]
}
std::int64_t World::charged(const Unit& u, const SkillDef& d) const {
    return d.charge_up_ms > 0 && u.charge_from_ms > 0 ? std::clamp<std::int64_t>((now_ms - u.charge_from_ms) * 1'000 / d.charge_up_ms, 0, 1'000) : 1'000;
}
std::int64_t World::cast_time(const Unit& u, Slot s) const {
    const SkillDef* d = u.skill[std::size_t(s)];
    return d && d->charge_up_ms > 0 ? d->charge_up_ms : resolved(u, s).cast_time_ms;  // [U-614] a charge-up: held until let go (or full)
}

// ---------------------------------------------------------------- [U-461] sweet spots
bool from_caster(FxKind kind, Geo geo) {
    return geo == Geo::Line || geo == Geo::Cone || geo == Geo::Arc || ((geo == Geo::Auto || geo == Geo::Triangle) && kind == FxKind::Cone);
}
Poly fx_poly(FxKind kind, std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t width, std::int32_t length, Dir dir, Geo geo,
             const std::int8_t* pts, int npts, std::int32_t inner) {
    Poly p;
    const std::int32_t r = std::max(4, radius);
    auto at = [&](std::int64_t fwd, std::int64_t side) { p.add(x + rot_x(dir, std::int32_t(fwd), std::int32_t(side)), y + rot_y(dir, std::int32_t(fwd), std::int32_t(side))); };
    auto around = [&](int n, std::int64_t rad, int start) {
        for (int i = 0; i < n; ++i) {
            const Dir d = kDirs[std::size_t(start + i * 64 / n) & 63];
            at(rad * d.x / kOne, rad * d.y / kOne);
        }
    };
    switch (geo) {
        case Geo::Line:
        case Geo::Rect: {
            const bool line = geo == Geo::Line;
            const int start = line ? 0 : -r, stop = line ? std::max(1, length) : r;
            const int half = std::max(8, !line && width <= 0 ? r : width) / 2;
            at(start, -half), at(stop, -half), at(stop, half), at(start, half);
            break;
        }
        case Geo::Cone:
        case Geo::Arc: {
            // A rounded fan with the selected reach at its tip and full width at the shoulders.
            // Trace the inner edge in reverse so even a narrow crescent is a single polygon.
            const std::int64_t reach = std::max(8, length), half = std::max(8, width) / 2;
            const std::int64_t bend = std::min(reach / 2, half * half / (2 * reach));
            const int hole = geo == Geo::Arc ? std::clamp(inner, 0, int(reach) - 1) : 0;
            auto edge = [&](int i, std::int64_t size) {
                at((reach - bend * i * i / 25) * size / reach, half * i * size / (5 * reach));
            };
            for (int i = -5; i <= 5; ++i) edge(i, reach);
            if (hole) {
                for (int i = 5; i >= -5; --i) edge(i, hole);
            } else at(0, 0);
            break;
        }
        case Geo::Square: at(r, -r), at(r, r), at(-r, r), at(-r, -r); break;
        case Geo::Diamond: around(4, r, 0); break;
        case Geo::Hexagon: around(6, r, 0); break;
        case Geo::Star:
            for (int i = 0; i < 10; ++i) {
                const Dir d = kDirs[std::size_t(i * 64 / 10) & 63];
                const std::int64_t rad = i % 2 ? r * 45 / 100 : r;
                at(rad * d.x / kOne, rad * d.y / kOne);
            }
            break;
        case Geo::Ellipse: {
            const std::int64_t side = width > 0 ? width / 2 : r;
            for (int i = 0; i < 16; ++i) {
                const Dir d = kDirs[std::size_t(i * 4) & 63];
                at(std::int64_t(r) * d.x / kOne, side * d.y / kOne);
            }
            break;
        }
        case Geo::Triangle:
            if (kind == FxKind::Cone) {  // tip at the caster, the wide side away
                at(0, 0), at(std::max(8, length), std::max(8, width) / 2), at(std::max(8, length), -std::max(8, width) / 2);
            } else {
                at(r, 0), at(-r / 2, r * 87 / 100), at(-r / 2, -r * 87 / 100);
            }
            break;
        case Geo::Custom:
            for (int i = 0; pts && i + 1 < npts; i += 2) at(std::int64_t(r) * pts[i] / 100, std::int64_t(r) * pts[i + 1] / 100);
            break;
        default: break;
    }
    return p;
}
SweetZone sweet_zone_for(FxKind kind, Geo geo, SweetZone z) {
    if (z != SweetZone::Auto) return z;
    if (from_caster(kind, geo)) return SweetZone::Edge;
    return kind == FxKind::Bolt || kind == FxKind::Wave ? SweetZone::Tip : SweetZone::Centre;
}
int sweet_size_for(SweetZone z, int size) {
    if (size > 0) return std::min(size, 100);
    return z == SweetZone::Edge || z == SweetZone::Band ? 25 : z == SweetZone::Tip ? 20 : 40;
}
Shape sweet_shape(FxKind kind, Geo geo, SweetZone z, int size, std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t width,
                  std::int32_t length, Dir dir, int band_from) {
    z = sweet_zone_for(kind, geo, z);
    const std::int32_t s = sweet_size_for(z, size);
    Shape out;
    if (z == SweetZone::Tip) return out;
    if (kind == FxKind::Wave && (geo == Geo::Auto || geo == Geo::Rect) && z == SweetZone::Centre)
        return rect_shape(x, y, dir, geo == Geo::Rect ? radius : std::max(20, width/8),
                          std::max(1, width*s/100), Flow::Plain, 0, 0);
    if (from_caster(kind, geo)) {
        const bool cone = geo != Geo::Line;
        const std::int32_t from = z == SweetZone::Band ? length * band_from / 100 : z == SweetZone::Edge ? length * (100 - s) / 100 : length * (100 - s) / 200, len = length * s / 100;
        if (!cone) return fluid_line(x + dir.x * from / kOne, y + dir.y * from / kOne, dir, std::max(1, len), std::max(8, width), Flow::Plain, 0, 0);
        // a cone: one row of circles across the band (the cone's width there)
        const std::int32_t along = from + len / 2, w = width * (20 + 80 * along / std::max(1, length)) / 100;
        const std::int32_t r = std::max(8, len / 2);
        const int n = std::clamp(w / std::max(1, r) + 1, 1, kMaxCircles);
        for (int i = 0; i < n; ++i) {
            const std::int32_t side = n == 1 ? 0 : -w / 2 + w * i / (n - 1);
            out.add({x + rot_x(dir, along, side), y + rot_y(dir, along, side), r});
        }
        return out;
    }
    if (geo == Geo::Rect) {
        const std::int32_t w = width > 0 ? width : radius;
        if (z == SweetZone::Centre) return rect_shape(x, y, dir, radius * s / 100, w, Flow::Plain, 0, 0);
        for (int end : {-1, 1}) {  // both far ends
            const std::int32_t c = end * radius * (200 - s) / 200;
            out.add({x + dir.x * c / kOne, y + dir.y * c / kOne, std::max(8, std::max(w / 2, radius * s / 200))});
        }
        return out;
    }
    if (z == SweetZone::Band) return ring_shape(x, y, radius * std::min(100, band_from + s) / 100, radius * band_from / 100);  // [U-510]
    if (z == SweetZone::Centre) {
        out.add({x, y, std::max(6, radius * s / 100)});
        return out;
    }
    return ring_shape(x, y, radius, radius * (100 - s) / 100);  // Edge of a circle / ring
}

namespace {
constexpr const BodyDef* kBodies[] = {&kHumanoidBody, &kSlimBody, &kBroadBody, &kMinionBody,
                                      &kBeastBody,    &kTowerBody, &kNexusBody};
constexpr int kFirstCircle = int(std::size(kBodies));  // [U-712] then the hitbox systems' circles (7 … 90)
static_assert(kFirstCircle + int(kCircleBodyCount) <= 100);
}
// [U-510] 100 + champion: that champion's own hitbox (own champions; both sides know it from the same .champ text)
int unit_body_index(const Unit& u) {
    if (u.kind == UnitKind::Champion && u.champ >= 0 && body_index(u.body) < 0) return 100 + u.champ;
    return std::max(0, body_index(u.body));
}
int unit_move_body_index(const Unit& u) { return u.move_body ? std::max(0, body_index(u.move_body)) : unit_body_index(u); }  // [U-761]
const BodyDef& body_by_index(int i) {
    if (i >= 100 && i - 100 < int(champions().size())) return *champions()[std::size_t(i - 100)].body;  // [U-510]
    if (i >= kFirstCircle && i < kFirstCircle + int(kCircleBodyCount)) return kCircleBodies[std::size_t(i - kFirstCircle)];  // [U-712]
    return *kBodies[std::size_t(std::clamp(i, 0, int(std::size(kBodies)) - 1))];
}
int body_index(const BodyDef* b) {
    for (int i = 0; i < int(std::size(kBodies)); ++i)
        if (kBodies[i] == b) return i;
    if (circle_system_of(b)) return kFirstCircle + int(b - kCircleBodies.data());  // [U-712]
    return -1;
}

bool World::targetable(const Unit& u, bool turret) const { return u.alive && (turret || !u.take_at) && u.untargetable_until <= now_ms && !u.st.has(StatusKind::Stasis); }  // ([U-589] a statue)

bool World::vulnerable(const Unit& u) const {
    if (!u.is_structure()) return true;
    if (u.team != Team::Neutral && glyph_until[team_slot(u.team)] > now_ms) return false;  // [U-478] glyph
    auto dead_struct = [&](UnitKind k, int lane, int tier) {
        for (const Unit& o : units)
            if (o.team == u.team && o.kind == k && (lane < 0 || o.lane == lane) && (tier < 0 || o.tier == tier) &&
                o.alive)
                return false;
        return true;
    };
    if (u.kind == UnitKind::Turret) {
        if (u.tier == 1) return true;
        if (u.tier <= 3) return dead_struct(UnitKind::Turret, u.lane, u.tier - 1);
        // nexus turrets: any inhibitor down
        for (const Unit& o : units)
            if (o.team == u.team && o.kind == UnitKind::Inhibitor && !o.alive) return true;
        return false;
    }
    // ([U-690] (sec-smite) a lane with two towers (Smite-like presets, small maps): its second one too)
    if (u.kind == UnitKind::Inhibitor) return dead_struct(UnitKind::Turret, u.lane, 3) && dead_struct(UnitKind::Turret, u.lane, 2);
    if (u.kind == UnitKind::Nexus) {
        switch (rule_value(RuleKey::NexusGuard) / 100) {  // [U-742] the nexus part's (nexus.guard; 0: as below)
            case 1: return dead_struct(UnitKind::Turret, -1, 4);                              // both nexus turrets down (ours, Dota's ancient)
            case 2: return !smite_titan_guarded(u);                                          // an inhibitor down (Smite's titan: a phoenix)
            case 3: return dead_struct(UnitKind::Turret, -1, 4) && !smite_titan_guarded(u);  // both (League's nexus)
            case 4: return true;
            default: break;
        }
    }
    if (u.kind == UnitKind::Nexus && allows(Mech::SmiteStructures)) return !smite_titan_guarded(u);  // [U-690] (sec-smite) the titan: a phoenix down
    if (u.kind == UnitKind::Nexus) return dead_struct(UnitKind::Turret, -1, 4);
    return true;
}

std::int64_t World::edge_gap(const Unit& a, const Unit& b) const { return em::edge_gap(hitbox(a), hitbox(b)); }

bool World::visible_to(Team t, const Unit& u) const {
    if (u.team == t || u.is_structure() || (u.still >= 4 && u.still <= 6)) return true;  // ([sec-dota] the Dota-like map objects: always seen)
    if (u.still == kStillSpirit) return true;  // [U-710] a fountain spirit shines through the fog: nobody is hit by one they cannot see
    // [tune-3v3] a capture point through the fog (capture.fog_seen: the old 3v3 mode showed the altars' capture everywhere)
    if (u.still == kStillMode && u.alive && t != Team::Neutral && (u.name == "Spirit Altar" || u.name == "Spirit Seal") && mode_on(MB::Capture) &&
        mode_rules()[MK::CapFogSeen])
        return true;
    if ((!u.alive && u.kind != UnitKind::Champion) || t == Team::Neutral) return false;  // [U-495] a champion's body stays visible
    if (u.vanish_until > now_ms) return false;  // [U-614] vanished: not even true sight
    if (const WardDef* w = ward_def_of(u.ward_id); w && w->spot_only) return false;  // [sec-vision] a sight spot: its enemies never see it
    const bool revealed = u.st.has(StatusKind::Revealed);
    if (u.st.has(StatusKind::Invisible) && !revealed && !true_sighted(t, u)) return false;  // [U-478] ([U-614] revealed)
    // [sec-vision] [U-688] camouflage (invisibility wins): an enemy champion within its radius, or true sight that shows it
    if (!u.st.has(StatusKind::Invisible) && u.camo_until > now_ms && !revealed && !camo_spotted(t, u) && !true_sighted(t, u)) return false;
    return in_sight(t, u);  // [U-140] (stealth.cpp)
}

bool World::visible_to(Team t, const Effect& e) const {
    if (e.team == t) return true;
    if (e.def && e.def->area_hidden_ms && e.kind == FxKind::Burst && now_ms < e.born_ms + e.def->area_hidden_ms) return false;
    if (t == Team::Neutral) return false;
    if (e.trap && e.def && e.def->trap_hidden && now_ms >= e.born_ms + e.def->trap_arm_ms) {  // [U-614] a hidden trap: only true sight in reach shows it
        for (const Unit& u : units)                                                              // ([sec-vision] after it armed; true sight that shows traps)
            if (const std::int64_t ts = true_sight_of(u); u.alive && u.team == t && ts > 0 && (sees_of(u) & kSeeTraps) && dist2(u.ux(), u.uy(), e.ux(), e.uy()) <= ts * ts)
                return true;
        return false;
    }
    const Shape s = shape_of(e);
    for (int i = 0; i < s.n; ++i)
        if (vis(t).at_units(s.c[i].x, s.c[i].y)) return true;  // [U-141] normal vision
    return false;
}

// [U-738] a hit a team is told of: on a unit it sees, or the killing one of a minion / monster it saw die (a dead one is never
// "visible": its killing hit was dropped, so the client knew of no death and the body just vanished — unless I struck it myself)
bool World::hit_seen(Team t, const HitEvent& h) const {
    const Unit* d = find(h.dst);
    if (!d) return false;
    if (visible_to(t, *d)) return true;
    return !d->alive && d->kind != UnitKind::Champion && t != Team::Neutral && ((d->death_seen >> team_slot(t)) & 1);
}

ResolvedAbility World::resolved(const Unit& u, Slot s, bool copied, int* follow_damage) const {
    const SkillDef* d = u.skill[std::size_t(s)];
    if (!d) return {};
    SkyBoost b = sky_enabled() ? sky_boost(base_element(skill_sub(u, *d)), sky_for(u)) : SkyBoost{};  // [U-123][U-264] ([avl-b4] [U-719] E9 with my own comet)
    if (u.avatar_until > now_ms) {  // [U-279] Avatar State
        b.power_pct += 50;
        b.size_pct += 25, b.width_pct += 25, b.radius_pct += 25;
    }
    if (u.team != Team::Neutral) b.power_pct += lion_stacks[team_slot(u.team)] * kLionTurtlePctPerStack;  // [U-364]
    if (u.jbuff == std::uint8_t(JungleBuff::Wisdom) && u.jbuff_until > now_ms)  // [U-366] ([U-484] buff power makes it stronger)
        b.cd_pct = b.cd_pct * std::max(10, 100 - lol_buff(&u, 100 - kWisdomCdPct)) / 100;
    if (u.scepter && d->ultimate) {  // [U-478] scepter upgrade of the ultimate
        b.power_pct += d->scepter_dmg_pct ? d->scepter_dmg_pct : 30;
        b.cd_pct = b.cd_pct * (100 - (d->scepter_cd_pct ? d->scepter_cd_pct : 20)) / 100;
        b.size_pct += 15, b.radius_pct += 15;
    }
    const auto shard_marked = [&] {  // [sec-dota] (one of the champion's skills is marked for the shard)
        if (u.kind != UnitKind::Champion || u.champ < 0) return false;
        const ChampionDef& c = champions()[std::size_t(u.champ)];
        return c.p.shard || c.w.shard || c.e.shard || c.r.shard || c.t.shard || c.y.shard;
    };
    if (u.shard && allows(Mech::Shard) && (d->shard || (s == Slot::E && !shard_marked()))) {  // [sec-dota] [U-692] the Avatar Shard
        b.power_pct += d->shard_dmg_pct ? d->shard_dmg_pct : 20;  // (the skill marked `shard`, else E: +20 % damage, −15 % cooldown, +10 % size)
        b.cd_pct = b.cd_pct * (100 - (d->shard_cd_pct ? d->shard_cd_pct : 15)) / 100;
        b.size_pct += 10, b.radius_pct += 10;
    }
    if (const int up = u.upgrades[std::size_t(s)]) {  // [U-614] upgrades bought with the own currency
        b.power_pct += d->upgrade_pct * up;
        b.cd_pct = b.cd_pct * std::max(10, 100 - d->upgrade_cd_pct * up) / 100;
    }
    const int extra = has_passive(u, PassiveId::MistForm) ? 10 : 0;
    // [U-464] skill power for every skill + the power of its kind (arcane / martial); elemental = elemental power
    b.power_pct += (u.stats.skill_amp + (d->arcane ? u.stats.arcane_power : skill_sub(u, *d) == SubElement::Physical ? u.stats.martial_power : 0)) / 100;
    if (strength_covers(u, *d)) b.power_pct += (u.stats.elemental_strength - 100) / 2;  // [fin-bending] [U-314] +0.5 % per 0.01 above 1.00
    const std::uint32_t rank = std::max<std::uint32_t>(1, u.ab[std::size_t(s)].rank);
    // [fin-sections] [U-317] ultimate haste (ultimates) / basic ability haste (the other champion skills, not the specials on G / H)
    // and [U-575] summoner spells: no haste at all, no sky / buff cooldown change (League's summoner spells ignore ability haste)
    const std::int32_t kind_haste = d->ultimate ? u.stats.ultimate_haste : s < Slot::F ? u.stats.basic_haste : 0;
    Stats hasted;
    if (kind_haste) hasted = u.stats, hasted.elemental_haste += kind_haste, hasted.non_elemental_haste += kind_haste;
    if (d->summoner) hasted = u.stats, hasted.elemental_haste = hasted.non_elemental_haste = 0, b.cd_pct = 100;
    if (const std::int32_t grow = u.practice_size[std::size_t(s) % u.practice_size.size()]; grow) {  // [U-517] grows from the existing shape
        b.width_pct += grow, b.radius_pct += grow;
        if (d->kind == SkillKind::Cone || d->geo == Geo::Line || d->geo == Geo::Arc || d->geo == Geo::Cone) b.size_pct += grow;
    }
    const auto& runtime = u.ab[std::size_t(s)];
    auto ability = at_rank(*d, s, int(rank), next_cast_index(*d, runtime, now_ms));
    // In the preview R still owns the key. During delivery ComboOnKey has already installed the basic.
    const auto* source = s == Slot::R && !copied ? u.delivery(std::size_t(s)) : d;
    const bool copy = copied || source != d;
    if (copy && source->copy_hit.active()) ability.damage = source->copy_hit.scaling();
    if (follow_damage) {
        const auto& follow = copy && source->copy_follow_hit.active() ? source->copy_follow_hit : source->follow_hit;
        if (follow.active()) {
            const auto payload = scale(follow.scaling(), {.stats = u.stats, .rank = rank});
            *follow_damage = int(std::clamp<std::int64_t>(payload * std::max(0, b.power_pct * 10 + b.moon_pm) / 1000, 0, 1'000'000));
        }
    }
    runtime.cast_stacks.apply(ability, d->cast_stack, now_ms, int(rank),
                              u.stats.resource == ResourceKind::Mana ? u.res_max : 0);
    ResolvedAbility res = resolve(ability, ScaleCtx{.stats = kind_haste || d->summoner ? hasted : u.stats, .rank = rank, .level = std::uint32_t(u.level),
                                               .power_pct = b.power_pct, .size_pct = b.size_pct + extra,
                                               .width_pct = b.width_pct + extra, .radius_pct = b.radius_pct + extra,
                                               .speed_pct = b.speed_pct + extra, .dur_pct = b.dur_pct, .dot_pct = b.dot_pct,
                                               .power_pm = b.moon_pm, .cd_pct = b.cd_pct});
    if (d->cast_stack.limit)
        res.damage = runtime.cast_stacks.amplify(d->cast_stack, now_ms, res.damage, u.stats.attack.bonus);
    if (d->cooldown_attack_period) res.cooldown_ms = attack_period_ms(u);
    res.range += SkillDef::level_gain(d->range_growth, u.level);
    if (u.innate() == Innate::Stardust && growth::dust_skill(s, d->kind) && !u.st.has(StatusKind::Break)) {
        if (s == Slot::W) {
            res.range += growth::flight_bonus(u.stardust);
            res.speed += std::int64_t(move_speed_sub(u)) * cfg.tick_hz / kSub;
        }
        if (s == Slot::E || s == Slot::R) res.radius = res.radius * growth::radius(u.stardust) / 275;
    }
    if (later_cast_free(*d,runtime,now_ms)) res.cost=0;
    if (res.cost > 0 && u.stats.resource == ResourceKind::Mana && s >= Slot::Q && s <= Slot::R) {
        for (std::size_t k = 0; k < u.items.size(); ++k) {
            const auto& state = u.item_stack[k];
            if (state.next_ms <= now_ms || state.item != u.items[k] || !item_equipped(u,k)) continue;
            const auto& item = kItems[std::size_t(state.item)];
            if (item.active == ItemActive::Use && item.skill == "Mana Made Real") {
                res.cost *= 2;
                break;
            }
        }
    }
    // [U-339][U-752] A shared water Q on an Avatar without a primary bar already pays
    // from carried water or a source in finish_cast. Keep custom keys and mode costs intact.
    if (s == Slot::Q && u.water_max > 0 && u.stats.resource == ResourceKind::None && u.res_max == 0 &&
        water_skill(*d) && std::size_t(u.q_pick) < std::size(data::kQOptions) && d == &q_options()[std::size_t(u.q_pick)] &&
        d->cost == data::kQOptions[std::size_t(u.q_pick)].def.cost)
        res.cost = 0;
    if (u.terrain_blade() && s == Slot::Q && u.blade.edge != Unit::Edge::None) {
        res.range = 865;
        res.width = 250;
    }
    mode_ability(u, *d, res);  // [U-691] [sec-modes] the mode aura's costs and cooldowns, the Ice Seeker's numbers
    if (u.loadout.league.era >= 2)
        res.cooldown_ms = reforged::ability_ms(u, d->summoner, d->ultimate, res.cooldown_ms);
    if (d->summoner && u.loadout.league.era == 1)
        res.cooldown_ms -= res.cooldown_ms * u.classic_state.extras.summon_cdr / 10'000;
    if (const int era = u.duelist_era()) {
        if (era < 813 && s == Slot::W) res.cooldown_ms = 500, res.cast_time_ms = 0, res.cost = 0;
        if (era == 705 && s == Slot::Q && rank <= 5) {
            constexpr int delta[] = {0, -2, -4, 4, 2};
            res.damage += delta[rank - 1];
        }
        if (era >= 813 && s == Slot::Q && rank > 1) {
            const int per_rank = era == 813 ? 400 : era < 1317 ? 500 : 750;
            res.damage += std::int64_t(u.stats.attack.total()) * per_rank * (rank - 1) / 1'000'000;
        }
    }
    form_resolve(u, s, res);
    if (source != d) {
        const auto basic = resolved(u, Slot(u.last_basic));
        res.cast_time_ms = basic.cast_time_ms;
        res.range = basic.range;
        res.width = basic.width;
        res.radius = basic.radius;
        res.speed = basic.speed;
    }
    return res;
}

// ---------------------------------------------------------------- water + elevation [U-188..U-191]
bool World::on_deep_water(const Unit& u) const {
    const int cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits;
    return Grid::in_bounds(cx, cy) && grid.at(cx, cy).surface() == Surface::DeepWater && !grid.at(cx, cy).temp_walkable();
}
bool World::on_ground_water(const Unit& u) const {
    const int cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits;
    if (Grid::in_bounds(cx, cy)) {
        const Cell c = grid.at(cx, cy);
        if (c.surface() == Surface::Water && c.wall() == Wall::None) return true;  // a river / pond (ice walls on it: frozen)
    }
    for (const Cloud& p : clouds)
        if (p.kind == CloudKind::Puddle && dist2(u.ux(), u.uy(), p.x, p.y) <= std::int64_t(p.radius) * p.radius) return true;
    return false;
}
bool World::on_any_water(const Unit& u) const {
    const int cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits;
    if (!Grid::in_bounds(cx, cy)) return false;
    const Surface s = grid.at(cx, cy).surface();
    return s == Surface::DeepWater || s == Surface::Water;
}
bool World::elevated(const Unit& u) const { return u.flying() || u.st.has(StatusKind::WaterRide); }
// Melee and ground skills can't reach flying / water-raised units; projectiles, waves, blasts can [U-191].
bool World::can_hit_elevated(const Effect& e) const {
    if (e.kind == FxKind::Auto) return true;  // ranged autos fly
    if (!e.def) return true;
    if (e.def->melee || e.def->ground) return false;
    switch (e.def->kind) {
        case SkillKind::Dash: case SkillKind::Pillar: return false;  // melee rush / ground raise
        case SkillKind::Field: return base_element(e.sub) != Element::Earth;  // quakes, spikes, lava = ground
        default: return true;
    }
}

// ---------------------------------------------------------------- heights [U-216] (kLevelHeight …: core/elevation_rules.hpp)
// [U-696] only the Elemental elevation system lets the ground's height limit what melee / ground skills reach (the others: flat)
std::int32_t World::ground_height(std::int32_t ux, std::int32_t uy) const {
    const int cx = ux / kCellUnits, cy = uy / kCellUnits;
    return Grid::in_bounds(cx, cy) && elev_.system == ElevSystem::Elemental ? grid.at(cx, cy).effective_elevation() * kLevelHeight : 0;
}
std::int32_t World::unit_height(const Unit& u) const {
    std::int32_t h = ground_height(u.ux(), u.uy());
    if (u.flying()) h += u.fly_height;  // [U-224] Sky Ascension can fly higher
    else if (u.st.has(StatusKind::WaterRide)) h += kWaterRideHeight;
    else if (u.st.has(StatusKind::Airborne)) h += kAirborneHeight;
    return h;
}
std::int32_t World::effect_reach(const Effect& e) const {
    if (e.def && e.def->reach_height >= 0) return e.base_height + e.def->reach_height;
    if (e.def && e.def->kind == SkillKind::Pillar) return e.base_height + 200;  // it lifts the ground it hits
    return e.base_height + (can_hit_elevated(e) ? 160 : 40);
}
bool World::reaches(const Effect& e, const Unit& t) const { return unit_height(t) <= effect_reach(e); }

bool World::has_passive(const Unit& u, PassiveId p) const {
    // passive skills (P, passive specials) always; [U-291] an active skill's own passive once the skill is learned
    if (u.st.has(StatusKind::Break)) return false;  // [U-476] Dota break: passives off
    for (std::size_t s = 0; s < u.skill.size(); ++s) {
        const SkillDef* d = u.skill[s];
        if (!d || d->passive != p || p == PassiveId::None) continue;
        if (d->kind == SkillKind::Passive || u.ab[s].rank > 0) return true;
    }
    return false;
}

std::pair<std::int32_t, std::int32_t> World::fountain(Team t) const {
    if (const auto sp = mode_spawn(t); sp.first >= 0) return sp;  // [U-691] [sec-modes] a team's own spawn (Arena, more than 2 teams)
    const auto [cx, cy] = t == Team::FireNation ? cur_map().fountain : away_fountain(cur_map());
    return {cx * kCellUnits + kCellUnits / 2, cy * kCellUnits + kCellUnits / 2};
}

// [U-617] beside the fountain, a few cells towards the middle of the map (the point mirror gives the other team's)
float structure_scale() { return float(rule_value(RuleKey::SizeStructure)) / 10'000.f; }
float terrain_scale() { return float(rule_value(RuleKey::SizeChampion)) / 10'000.f; }  // [U-649]

// [U-678] its near end stays kShopClear units from the fountain's middle (the champions' spawn ring, as big as they are), whatever
// the building size: at the usual size 13 cells each way (was 7: the solid shop reached into the spawn ring)
std::pair<std::int32_t, std::int32_t> shop_point(Team t) {
    constexpr std::int32_t kShopClear = 360;
    const Shape b = shop_body(0, 0, false);
    const std::int32_t half = b.c[1].x * 1'414 / 1'000 + b.c[1].r;  // (the body lies along a diagonal: its side circle's distance)
    const int off = std::max(7, int((kShopClear + half) * 1'000 / 1'414 / kCellUnits + 1));
    const auto [cx, cy] = t == Team::FireNation ? cur_map().fountain : away_fountain(cur_map());
    const int mid = kGridSize / 2, side = cy < mid ? 1 : -1;
    return {(cx + (cx < mid ? off : -off)) * kCellUnits + kCellUnits / 2, (cy + side * off) * kCellUnits + kCellUnits / 2};
}

// [U-678] a shop as a solid building (World::fixed_bodies_): three circles along its width — the model's base (mm: the middle circle's
// radius, the side circles' distance and radius) × kUnitsPerMetre × the building size. Every camera draws a building turned the same
// way (its front along the (1, 1) diagonal, the classic view's 3/4), so its width lies along (1, −1)
Shape shop_body(std::int32_t x, std::int32_t y, bool secret) {
    const std::int64_t size = rule_value(RuleKey::SizeStructure);  // (hundredths of %: 20'000 = × 2)
    const auto units = [&](std::int64_t mm) { return std::int32_t(mm * 389 * size / 100'000'000); };  // (38.9 units a metre; size 10'000 = × 1)
    const std::int32_t r_mid = units(secret ? 2'100 : 1'800), off = units(secret ? 1'600 : 1'400), r_side = units(secret ? 1'700 : 1'600);
    const std::int32_t d = off * 1'000 / 1'414;  // (along the diagonal)
    Shape s;
    s.add({x, y, r_mid});
    s.add({x + d, y - d, r_side});
    s.add({x - d, y + d, r_side});
    return s;
}

bool World::in_shop(const Unit& u) const {
    if (u.team == Team::Neutral || smite_shop_closed(u)) return false;  // ([U-690] (sec-smite) fountain_shop: not after leaving the base)
    const auto [sx, sy] = shop_point(u.team);
    return dist2(u.ux(), u.uy(), sx, sy) <= std::int64_t(kShopRange) * kShopRange;
}

// [X-100] the shop stands at the fountain and has a range (buy only inside it)
bool World::in_base(const Unit& u) const {
    if (u.team == Team::Neutral) return false;
    const auto [fx_, fy_] = fountain(u.team);
    return dist2(u.ux(), u.uy(), fx_, fy_) <= std::int64_t(kShopRange) * kShopRange;
}

namespace {
// Preserve thousandths of an attack/s through the bonus calculation. Only
// round the final period, subject to the usual 0.2–5 attacks/s limits.
constexpr std::int32_t wave_period(std::uint16_t rate_milli, std::int64_t bonus_bp) {
    const auto rate = std::clamp<std::int64_t>(rate_milli * (10'000 + bonus_bp), 2'000'000, 50'000'000);
    return std::int32_t((10'000'000'000LL + rate / 2) / rate);
}

constexpr std::int32_t wave_contact(std::int32_t period, std::uint16_t fraction_bp) {
    return std::clamp(std::int32_t((std::int64_t(period) * fraction_bp + 5'000) / 10'000), 1, period);
}

static_assert(wave_contact(wave_period(1250, 0), 4913) == 393);
static_assert(wave_period(667, 0) == 1499 && wave_contact(1499, 3133) == 470);
static_assert(wave_contact(wave_period(1000, 0), 3000) == 300);
static_assert(wave_period(850, 0) == 1176 && wave_contact(1176, 3472) == 408);
static_assert(wave_period(1250, 10'000) == 400 && wave_contact(400, 4913) == 197);
static_assert(wave_period(5000, 1000) == 200 && wave_period(200, -10'000) == 5000);
}  // namespace

std::int32_t World::attack_period_ms(const Unit& u) const {
    std::int64_t bonus = u.stats.attack_speed.bonus;
    if (const auto* p = u.skill[std::size_t(Slot::P)]; p && p->missing_as_bp &&
        !u.st.has(StatusKind::Break) && allowed().stat(StatKey::AttackSpeed)) {
        const int max_hp = std::max(1, u.stats.health.total());
        const int full = p->missing_as_bp + SkillDef::level_gain(p->missing_as_growth_bp, u.level);
        bonus += std::int64_t(full) * (max_hp - std::clamp(u.hp, 0, max_hp)) / max_hp;
    }
    // Keep repeating fractions such as 5/6 and 25/12 attacks/s exact. as100 is the rounded display value.
    if (u.kind == UnitKind::Turret && mode_on(MB::Match))
        if (const int ms = mode_rules().at(ML::TurretPeriodMs, u.tier, 0))
            return std::int32_t(std::clamp<std::int64_t>(ms * 10'000 / std::max<std::int64_t>(1, 10'000 + bonus), 200, 5'000));
    if (u.kind == UnitKind::Champion && champions()[std::size_t(u.champ)].element != Element::None)
        bonus += u.stats.elemental_haste * kEAutoHastePct / 100;  // [U-55]
    const int hail = domination::speed(*this, u);
    bonus += hail;
    if (u.kind == UnitKind::Minion && u.wave_rate_milli)
        return wave_period(u.wave_rate_milli, bonus) * std::max<int>(10, auto_def(u).period_pct) / 100;
    const std::int64_t per_s100 = std::max<std::int64_t>(20, u.as100 * (10'000 + bonus) / 10'000);
    const bool tempo = u.loadout.league.era == 2 && u.rune_state.stacks_end > now_ms && u.rune_state.tempo_ready;
    return std::int32_t(std::max<std::int64_t>(hail || tempo ? 1 : 200, 100'000 / per_s100) * std::max<int>(10, auto_def(u).period_pct) / 100);  // [U-614] a merged hit: slower
}

// [U-765] champions (and their copies) by their AutoAttackDef's windup_pct, else the rule's melee / ranged default (20 / 15 % of the
// attack time); other units 30 % as before. The recovery is the rest of the attack time.
std::int32_t World::attack_windup_ms(const Unit& u) const {
    const std::int32_t period = attack_period_ms(u);
    if (u.kind == UnitKind::Minion && u.wave_contact_bp) return wave_contact(period, u.wave_contact_bp);
    if (u.champ < 0) return period * 30 / 100;
    const std::int32_t pct = auto_def(u).windup_pct
                                 ? auto_def(u).windup_pct
                                 : rule_value(u.stats.range == Range::Melee ? RuleKey::AttackWindupMelee : RuleKey::AttackWindupRanged, u.champ) / 100;
    return period * pct / 100;
}

// [U-765] League (core, League-like): the swing is interrupted when the target moves too far (our 16: the bodies' sway); Dota-like: its
// attack range buffer (250); Smite-like: the core's. 10 000 = it always completes.
std::int32_t World::swing_hold(const Unit& u) const {
    const RuleKey k = hitbox_sys_ == StatSystem::Dota ? RuleKey::DotaSwingHold : hitbox_sys_ == StatSystem::Smite ? RuleKey::SmiteSwingHold : RuleKey::AttackSwingHold;
    return rule_value(k, u.champ) / 100;
}

const Effect* World::active_recovery(const Unit& caster, const SkillDef& skill) const {
    if (!skill.recovery_field || skill.kind != SkillKind::Field) return nullptr;
    for (const auto& field : fx)
        if (!field.dead && field.owner == caster.id && field.def == &skill && field.kind == FxKind::Field)
            return &field;
    return nullptr;
}

const ReturnPad* World::return_pad(const Unit& u, Slot key) const {
    for (const auto& p : return_pads)
        if (p.owner == u.id && p.key == key && p.until_ms > now_ms && u.alive &&
            (p.copied ? u.copies_basic() : u.skill[std::size_t(key)] == p.def)) return &p;
    return nullptr;
}

void World::step_return_pads() {
    for (auto& p : return_pads) {
        Unit* caster = find(p.owner);
        if (!caster || return_pad(*caster, p.key) != &p) { p.until_ms = 0; continue; }
        if (!p.ready_ms) {
            // An interrupted dash has no landing and must not leave a usable pad.
            if (std::ranges::none_of(fx, [&](const Effect& e) { return e.id == p.dash && e.dash && !e.dead; }))
                p.until_ms = 0;
            continue;
        }
        if (!p.queued || now_ms < p.ready_ms) continue;
        p.queued = false;
        if (caster->casting || !can_cast_now(*caster, p.key)) continue;
        caster->x = p.x;
        caster->y = p.y;
        place_on_walkable(*caster);
        caster->order = {};
        caster->path.clear();
        // Recast motion belongs to the source basic even after another spell was used.
        // Leave the remembered basic and both cooldowns alone.
        if (const auto sl = slot_of(*caster, p.def); sl < caster->skill.size()) {
            caster->cast = {OrderKind::Cast, 0, caster->ux(), caster->uy(), std::uint8_t(sl)};
            caster->cast_stage = p.copied ? 2 : 1;
            caster->ab[sl].last_cast_ms = now_ms;
        }
        p.until_ms = 0;
    }
    std::erase_if(return_pads, [&](const ReturnPad& p) { return p.until_ms <= now_ms; });
}

bool World::can_cast_now(const Unit& u, Slot s, std::string* why, std::int32_t sx, std::int32_t sy) const {
    auto no = [&](const char* w) {
        if (why) *why = w;
        return false;
    };
    const SkillDef* d = u.skill[std::size_t(s)];
    if (!u.alive) return no("dead");
    if (u.take_at) return no("taking a spirit");
    if (u.innate() == Innate::Arsenal && s == Slot::Q && u.arsenal.main == Arsenal::Gravity &&
        std::ranges::none_of(units, [&](const Unit& t) {
            return t.gravity_owner == u.id && t.gravity_until > now_ms && t.team != u.team && targetable(t);
        })) return no("slow an enemy with gravity first");
    if (u.riding) return no("riding home");  // [U-407]
    if (!d || d->kind == SkillKind::Passive || d->kind == SkillKind::None) return no("no active");
    if (d->summoner == std::uint8_t(Summoner::IceSeeker) && u.ab[std::size_t(s)].mc.casts_used == 1 && now_ms <= u.ab[std::size_t(s)].mc.window_end_ms &&
        (u.snow_until < now_ms || !find(u.snow_target)))
        return no("no enemy marked by the Ice Seeker");  // [U-691] [sec-modes] the Ice Dash needs a hit
    const AbilityRt& a = u.ab[std::size_t(s)];
    if (a.rank == 0) return no("not learned");
    if (s == Slot::Q && growth::has_star_basics(u) && growth::channeling(*this, u.id))
        return no("already channeling");
    if (!u.st.can_cast() && !(d->summoner == std::uint8_t(Summoner::Cleanse) && !u.st.has(StatusKind::Hex) && !u.st.has(StatusKind::Polymorph)))
        return no("can't cast (CC)");  // ([fin-sections] [U-575] the cleansing summoner spell works while held, like League's)
    // A timed strike sequence accepts a move order for its exit side.
    // Other vanish skills still end early on a second cast.
    if (u.vanish_until > now_ms) return d == u.vanish_def && !(d->enter && d->bounce) ? true : no("vanished");
    if (u.project_until > now_ms) return d == u.project_def ? true : no("your spirit is out of your body");  // [avl-b2] E1 only the recast (wake up)
    if (u.ride_on && u.ride_cast == 0) return no("a passenger only rides");  // [avl-b6] [U-719] E5 (SkillDef passenger_cast)
    if (lol_recast_ready(u, *d)) return true;                                          // [U-614] League: spit out, pick a card (no cooldown)
    if (const char* why_not = lol_refuses(u, *d)) return no(why_not);                  // [U-614] League: style grade
    if (const char* why_not = d->summoner ? nullptr : skill_block_reason(u, *d)) return no(why_not);  // [U-474] silence / chi block / disarm / subdue ([fin-sections] not summoner spells)
    if (u.stolen_until > now_ms && u.stolen_slot == std::uint8_t(s)) return no(u.bending_lost ? "its bending was taken" : "stolen by the Face Stealer");  // ([avl-b2] E2)
    const Element el = base_element(d->sub);
    if (el != Element::None && sky_boost(el, sky).muted) return no("muted by the eclipse");  // [U-125]
    if (d->full_moon_only && !sky_is(int(SkyIs::FullMoon))) return no("only at full moon");    // [U-78]
    if (directed_decoy(u, *d)) return true;
    if (const auto* pad = return_pad(u, s)) {
        if (!pad->ready_ms || now_ms < pad->ready_ms) return no("return pad arming");
        if (pad->copied && !allows(Mech::BorrowedSkills)) return no("copy disabled");
        if (const char* reason = skill_block_reason(u, *pad->def)) return no(reason);
        if (!u.st.can_move() || u.st.has(StatusKind::Leash) || u.flying() || grounded(u, kMoveBlink))
            return no("cannot blink");
        if (std::ranges::any_of(fx, [&](const Effect& e) { return e.owner == u.id && e.dash && !e.dead; }))
            return no("already dashing");
        return true;
    }
    if (s == Slot::R && u.copies_basic()) {
        const auto* basic = u.delivery(std::size_t(s));
        if (!allows(Mech::BorrowedSkills) || basic == d) return no("cast a basic ability first");
        if (const char* reason = skill_block_reason(u, *basic)) return no(reason);
        d = basic;
    }
    if (d->targeted && u.st.has(StatusKind::Blind) && !allows(Mech::BlindMiss)) return no("blinded: no targeted skills");  // [U-160] ([U-694] League: blind stops autoattack hits only)
    if ((d->kind == SkillKind::Dash || d->kind == SkillKind::Blink) && u.st.has(StatusKind::Leash)) return no("leashed: no dashes or blinks");  // [sec-dota]
    if (u.flying()) {  // [U-249] lifted into the air: only skills allowed for this kind of lift
        const bool melee_like = d->melee || d->kind == SkillKind::Dash;
        const std::uint8_t allowed = d->air_use != 0xff ? d->air_use : melee_like ? 0 : (kAirSelf | kAirAlly | kAirEnemy);
        if (!(allowed & (u.lifted_by ? u.lifted_by : kAirSelf))) return no("can't use this in the air");
    }
    if (!u.flying()) {  // [U-269] earthbending needs earth under the feet (not wood, glacier, deep water…)
        const int cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits;
        if (Grid::in_bounds(cx, cy) && !can_bend_on(d->sub, grid.at(cx, cy).surface())) return no("no earth to bend here");
    }
    // [U-294][U-339] water as numbers: a skill bent from a source costs no carried water
    const bool water_free = water_skill(*d) && water_sourced(u, *d, sx, sy);
    if (water_skill(*d) && u.water_max > 0 && !water_free && u.water < elements::kAvatarWaterCost)
        return no("not enough water: bend it from a source (river, sea, pole ice, a puddle, an ice wall)");
    if (const std::string_view w = nothing_to_act_on(u, *d, sx, sy); !w.empty()) return no(w.data());  // [U-426]
    if (const std::string_view w = missing_need(u, *d); !w.empty()) return no(w.data());                 // [U-510]
    if (u.st.has(StatusKind::Swimming) && d->kind != SkillKind::WaterSpout && d->kind != SkillKind::IcePath)
        return no("swimming: no spells (only water mobility skills)");  // [U-188]
    if (const auto* v=active_volley(u,*d))
        return (d->volley_cancel_ms && now_ms-v->start>=d->volley_cancel_ms) || no("volley in progress");
    if (const auto* field = active_recovery(u,*d))
        return (!field->discharge && now_ms >= field->arm_ms + 500 && now_ms < field->end_ms)
               || no("field is charging");
    const bool recast = d->casts > 1 && a.mc.casts_used > 0 && a.mc.casts_used < d->casts && now_ms <= a.mc.window_end_ms;
    {  // [U-614] a field that forbids this kind of movement
        const std::size_t stage = recast ? std::min<std::size_t>(a.mc.casts_used, d->stages.size() - 1) : 0;
        const SkillKind k = d->casts > 1 && d->stages[stage].kind != SkillKind::None ? d->stages[stage].kind : d->kind;
        if (const std::uint8_t mk = movement_kind(*d, k); mk && grounded(u, mk)) return no("grounded: no movement skills here");
    }
    if (recast && d->fixed_recast_gap_ms > 0 && now_ms < a.last_cast_ms + d->fixed_recast_gap_ms && !u.no_cooldowns)
        return no("cooldown");
    if (!recast && a.cd_end_ms > now_ms && !u.no_cooldowns) return no("cooldown");
    // Payment and cooldown always belong to R, even if the basic itself is on cooldown.
    d = u.skill[std::size_t(s)];
    if (const std::string_view w = cond_refuses(u, *d, recast, s); !w.empty()) return no(w.data());  // [U-602]
    if (u.casts) return true;  // [U-546] a minion, monster or structure with skills: they cost it nothing
    if (!health_available(*d,u.hp,u.stats.health.total())) return no("not enough health");
    const std::int64_t cost = later_cast_free(*d, a, now_ms) ? 0  // [U-746] a later charge / recast of a cost_first skill
                              : water_free && u.stats.resource == ResourceKind::Water ? resolved(u, s).cost * (100 - water_source_pct(u, sx, sy))
                                                                                       : resolved(u, s).cost * 100;  // [U-513] from mud: half ([U-638] rain: most)
    if (u.stats.resource == ResourceKind::Water && cost > u.res_max)
        return no("costs more water than you carry: bend it from a source (river, sea, pole ice, a puddle, an ice wall)");
    const bool free_fuel = u.stats.resource == ResourceKind::Fuel && unlimited_fuel(sky_for(u));  // [U-138] ([avl-b4] E9 my own comet too)
    // [U-268] calm flame: what the fuel lacks is paid with life (HP ×2, never the last 1 HP); rage never blocks
    const std::int64_t life = u.stats.resource == ResourceKind::Fuel ? std::max<std::int64_t>(0, u.hp - 100) / kLifePerFuel : 0;
    if (cost > 0 && !free_fuel && u.stats.resource != ResourceKind::Rage && u.res + life < cost) return no("not enough resource");
    return true;
}

// [U-513] how good the source the water comes from is: the chosen source, or (none chosen) the one close by — mud is half a
// source ([U-527] 3: the mud of the map), [U-638] rain (4) a weak one
int World::water_source_pct(const Unit& u, std::int32_t sx, std::int32_t sy) const {
    if (sx >= 0) return source_pct(water_source_at(sx, sy));
    std::size_t i = 0;
    const int near = big_water_near(u, &i);
    return source_pct(near == 3 || (near == 2 && clouds[i].kind == CloudKind::Mud) ? WaterSource::Mud : near == 4 ? WaterSource::Rain : WaterSource::Lasting);
}

// [U-510] what the skill relies on and is not here (empty = fine)
std::string_view World::missing_need(const Unit& u, const SkillDef& d) const {
    if (!d.needs && !d.snow_bend) return {};  // ([fin-bending] [U-247] snow bending checks below)
    const std::int32_t range = std::max<std::int32_t>(d.needs_range, 32);
    const int r = range / kCellUnits + 1, cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits;
    auto near_cell = [&](auto&& pred) {
        for (int y = cy - r; y <= cy + r; ++y)
            for (int x = cx - r; x <= cx + r; ++x)
                if (Grid::in_bounds(x, y) && (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r && pred(grid.at(x, y))) return true;
        return false;
    };
    auto near_cloud = [&](CloudKind k) {
        return std::ranges::any_of(clouds, [&](const Cloud& p) { return p.kind == k && dist2(p.x, p.y, u.ux(), u.uy()) <= std::int64_t(range + p.radius) * (range + p.radius); });
    };
    if (d.needs & kNeedEarth) {
        const bool under = Grid::in_bounds(cx, cy) && earth_bendable(grid.at(cx, cy).surface());
        if (!under && !near_cloud(CloudKind::Mud)) return "needs earth under your feet";
    }
    if ((d.needs & kNeedWater) && big_water_near(u) == 0 && !near_cell([](Cell c) { return c.surface() == Surface::Water || c.surface() == Surface::DeepWater; }))
        return "needs water nearby";
    if ((d.needs & kNeedMud) && !near_cloud(CloudKind::Mud) && !near_cell([](Cell c) { return c.surface() == Surface::Water || c.surface() == Surface::Mud; }))
        return "needs mud or shallow water nearby";
    if ((d.needs & kNeedRock) && !near_cell([](Cell c) { return c.wall() == Wall::Stone; })) return "needs a rock or stone wall nearby";
    if ((d.needs & kNeedIce) && !near_cloud(CloudKind::IcePatch) && !near_cell([](Cell c) { return c.wall() == Wall::Ice || c.surface() == Surface::Glacier; }))
        return "needs ice nearby";
    if ((d.needs & kNeedLava) && !near_cell([](Cell c) { return c.surface() == Surface::Magma; })) return "needs lava nearby";
    if ((d.needs & kNeedTree) && !near_cell([](Cell c) { return c.tree() == Tree::Alive; })) return "needs a tree nearby";
    if (d.snow_bend && find_snow(u, range) < 0) return "needs snow nearby (glacier, ice or a snow cloud)";  // [fin-bending] [U-247]
    if ((d.needs & kNeedMetal) && !near_cell([](Cell c) { return c.wall() == Wall::Metal || c.surface() == Surface::Metal; })) return "needs metal nearby";
    if ((d.needs & kNeedNight) && !sky_is(int(SkyIs::Night))) return "only at night";  // ([U-602] the same sky test as the conditions)
    if ((d.needs & kNeedBush) && !(Grid::in_bounds(cx, cy) && grid.at(cx, cy).bush() == Bush::Alive)) return "only inside a bush";  // [U-614]
    if ((d.needs & kNeedDay) && !sky_is(int(SkyIs::Day))) return "only by day";
    if (d.needs & kNeedFire) {
        const bool fire = std::ranges::any_of(glows, [&](const TimedLight& g) { return dist2(g.l.x, g.l.y, u.ux(), u.uy()) <= std::int64_t(range) * range; }) ||
                          std::ranges::any_of(fx, [&](const Effect& e) { return !e.dead && e.light > 0 && fire_family(e.sub) && dist2(e.ux(), e.uy(), u.ux(), u.uy()) <= std::int64_t(range) * range; });
        if (!fire) return "needs fire nearby";
    }
    return {};
}

bool World::can_target(const Unit& caster, const SkillDef& d, const Unit& t) const {
    if ((d.ally_mobility_shield || d.ally_hit_charges || d.ball_defence) &&
        (!t.alive || t.kind != UnitKind::Champion || t.team != caster.team || (d.ally_mobility_shield && d.ally_mobility_shield != 3 && t.id == caster.id))) return false;
    if (t.take_at && caster.kind != UnitKind::Turret) return false;
    if (league_combat() && d.summoner == std::uint8_t(Summoner::Ignite) &&
        (t.kind != UnitKind::Champion || t.team == caster.team || !targetable(t))) return false;
    if (blocks_effect(t, Block::EnemyTarget, t.team != caster.team)) return false;  // [U-614] spell immunity: no enemy targeted skills ([U-695] D10)
    if (t.team != caster.team && zone_protects(&caster, t)) return false;  // [U-614]
    if (visible_to(caster.team, t)) return true;
    const bool senses = has_passive(caster, PassiveId::SeismicSense) || has_passive(caster, PassiveId::HeatSense) ||
                        has_passive(caster, PassiveId::WindSense) || has_passive(caster, PassiveId::KeenHearing);  // ([fin-bending] [U-77])
    const bool allowed = d.sensed_target == 1 || (d.sensed_target < 0 && senses);
    return allowed && sensed_by(caster.team, t);
}

std::string_view World::nothing_to_act_on(const Unit& u, const SkillDef& d, std::int32_t sx, std::int32_t sy) const {
    const std::int32_t reach = std::max<std::int32_t>(d.radius, 96);
    auto cells_near = [&](auto&& pred) {  // any matching cell within `reach` of the caster
        const int r = reach / kCellUnits + 1, cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits;
        for (int y = cy - r; y <= cy + r; ++y)
            for (int x = cx - r; x <= cx + r; ++x)
                if (Grid::in_bounds(x, y) && (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r && pred(grid.at(x, y))) return true;
        return false;
    };
    auto cloud_near = [&](std::initializer_list<CloudKind> kinds) {
        for (const Cloud& c : clouds)
            if (std::ranges::find(kinds, c.kind) != kinds.end() && dist2(c.x, c.y, u.ux(), u.uy()) <= std::int64_t(reach + c.radius) * (reach + c.radius))
                return true;
        return false;
    };
    switch (d.kind) {
        case SkillKind::IcePath:
            if (fire_family(d.sub)) {  // Heat Draw: lava, steam or ice to draw the heat / water from
                if (!cells_near([](Cell c) { return c.surface() == Surface::Magma; }) && !cloud_near({CloudKind::Steam, CloudKind::IcePatch}))
                    return "nothing to draw heat from here (no lava, steam or ice near you)";
            } else if (!cells_near([](Cell c) { return c.surface() == Surface::Water || c.surface() == Surface::DeepWater; })) {
                return "no water near you to freeze";
            }
            return {};
        case SkillKind::WaterSpout:
            if (!on_any_water(u)) return "needs water under you";
            return {};
        case SkillKind::StonePush:
            for (const Effect& f : fx)
                if (!f.dead && f.kind == FxKind::Boulder && f.vx == 0 && f.vy == 0 &&
                    dist2(f.ux(), f.uy(), u.ux(), u.uy()) <= std::int64_t(d.range) * d.range)
                    return {};
            return "no lifted stone in reach (lift one first — yours or an ally's)";
        case SkillKind::MoveWater:
            if (water_sourced(u, d, sx, sy) || u.stats.resource == ResourceKind::Water || u.water_max > 0) return {};
            return "no water to move (pick a river, the sea, a puddle or ice)";
        default: return {};
    }
}

// [U-624] THE ORDER OF EVERY STAT (ENGINE-EXTRAS [X-287]):
//   1 base + growth per level (the knives stance cuts the base attack here)
//   2 every FLAT bonus: items, the neutral item, passives, learned skills, talents, the loadout, Dota attributes,
//     LoL-modified power, timed stat changes [U-614]
//   3 every "+x %" (items, the neutral item, the loadout, learned skills, talents) summed per stat, applied ONCE on the
//     value after step 2 (apply_pcts)
//   4 timed things on top: Lotus cast speed, temporary size, a Transform form (+% of the BASE attack)
//   [U-591] after 3: a stat that is not allowed in this match goes back to its value after step 1
// Statuses (slows, hastes …), penetration, defence, crits, shields and healing come later, when they are used.
void World::recompute_stats(Unit& u) {
    if (u.kind != UnitKind::Champion) return;
    const ChampionDef& d = champions()[std::size_t(u.champ)];
    const StatProfile b = stat_profile(d);  // [U-698] the base numbers of the stat systems on (ours alone: the champion's own)
    const std::int64_t gl = growth_levels(std::uint32_t(u.level), cfg.soft_cap);  // [X-45]
    // The authored ramp reaches exactly 17 increments at level 18. Retain the
    // normal linear and soft-cap rules above that point and for unmarked kits.
    const std::int64_t ranks = std::clamp<int>(u.level, 1, 18) - 1;
    const auto growth = [&](std::int32_t per_level) -> std::int32_t {
        if (d.stat_curve == 1 && u.level <= 18)
            return std::int32_t(per_level * ranks * (7'025 + 175 * ranks) / 10'000);
        return std::int32_t(per_level * gl / 100);
    };
    const std::int32_t old_max = u.stats.health.total();
    Stats s;
    StatPcts pcts{};  // [U-624] step 3
    s.health.base = std::int32_t(b.hp + growth(b.hp_lvl));
    s.attack.base = std::int32_t(b.attack + growth(b.attack_lvl));
    if (d.stance && u.stance_b) s.attack.base = s.attack.base * 80 / 100;  // [U-72] knives stance: weaker hits ([U-624] before any % bonus)
    s.elemental_power.base = league_combat() ? 0 : std::int32_t(b.ep_lvl * gl / 100);
    s.defence.base = std::int32_t(b.def + growth(b.def_lvl));
    s.elemental_defence.base = std::int32_t(b.edef + growth(b.edef_lvl));
    s.attack_speed.base = b.as;
    s.attack_speed.bonus = std::int32_t(growth(b.as_lvl));
    s.move_speed.base = b.ms;
    s.turn_rate.base = kCoreTurnRate;  // [U-74][X-88] 4 turns / s: faster than Dota, not instant like LoL
    if (active_turn_system() == StatSystem::Dota) s.turn_rate.base = dota_turn_rate(system_profile(d, StatSystem::Dota).turn);  // [U-715] its Dota-like rate
    s.range = d.range;
    s.resource = d.resource;
    const std::int32_t base_regen = d.base_hp_regen >= 0 ? d.base_hp_regen + growth(d.hp_regen_lvl) : 600 + u.level * 60;
    s.hp_regen = base_regen;                              // [U-613] the base HP regen is part of the stat now
    // [U-590] the multipliers' bases come from the rule values (version / champion / map / game: game_rules.hpp)
    s.crit_damage = rule_value(RuleKey::CritDamage, u.champ), s.skill_crit_damage = rule_value(RuleKey::SkillCritDamage, u.champ);
    s.elemental_strength = league_combat() ? 0 : d.avatar ? 110 : 100;  // [fin-bending] [U-314] 1.00 the standard; the Avatar a little stronger
    s.very_damage = rule_value(RuleKey::VeryDamage, u.champ), s.cc_crit_damage = rule_value(RuleKey::CcCritDamage, u.champ);
    const Stats base = s;  // [U-591] what a disallowed stat goes back to
    u.collide = kCollDefault;
    // [U-367] every champion body-blocks; a mist form (stance) walks through units (Claude idea)
    for (std::size_t sl = 0; sl < u.items.size(); ++sl)
        if (const std::int16_t it = u.items[sl]; item_equipped(u, sl)) {  // ([sec-dota] [U-692] the backpack's items give nothing)
            if (const std::uint8_t fr = kItems[std::size_t(it)].for_range; fr && (fr == 2) != (d.range == Range::Ranged)) continue;  // [U-614] melee / ranged only
            if (const ItemDef& q = kItems[std::size_t(it)]; q.quiet_ms > 0 && !quiet_for(u, Quiet(q.quiet_event), q.quiet_ms, now_ms)) continue;  // [U-740]
            add_item(s, kItems[std::size_t(it)]);
            item_pct_bonuses(pcts, kItems[std::size_t(it)]);
            if (kItems[std::size_t(it)].ghost && !u.st.has(StatusKind::Break)) u.collide &= std::uint8_t(~kCollUnit);  // [U-367] ([U-614] Break)
        }
    if (feature(kFeatNeutralItems) && u.neutral >= 0) {  // [U-478] ([U-624] with the other items: its flat part used to miss every %)
        add_item(s, neutral_items()[std::size_t(u.neutral)].item);
        item_pct_bonuses(pcts, neutral_items()[std::size_t(u.neutral)].item);
    }
    if (u.loadout.league.era==3) insight::item_stats(u,base,pcts,s);
    dota_item_stats(u, s, pcts);  // [U-657] switched / used-up items, the Dota-like stacking rules (dota.cpp)
    // A passive can grant unit traversal alone. Mist Form also enlarges spells.
    const auto* innate = u.skill[0];
    if (has_passive(u, PassiveId::MistForm) ||
        (innate && innate->kind == SkillKind::Passive && innate->pass_units && !u.st.has(StatusKind::Break)))
        u.collide &= std::uint8_t(~kCollUnit);
    if (has_passive(u, PassiveId::Rooted)) s.tenacity += 2'000;
    if (has_passive(u, PassiveId::MetalSkin)) s.defence.bonus += 1'500;
    if (has_passive(u, PassiveId::LightFeet)) s.move_speed.bonus += 1'500;
    for (std::size_t sl = 0; sl < u.skill.size() && !u.st.has(StatusKind::Break); ++sl)  // [U-468] learned skills' own passives ([U-476] not under Break)
        if (const SkillDef* k = u.skill[sl]; k && (sl == 0 || u.ab[sl].rank > 0))
            for (const SkillDef::Learned& l : k->learned) {
                if (l.key == StatKey::Count) continue;
                const std::int32_t v = l.base + l.per_rank * (std::max<std::int32_t>(1, u.ab[sl].rank) - 1);
                if (l.pct) pcts[std::size_t(l.key)] += v;
                else add_stat(s, l.key, v);
            }
    if (const std::uint8_t tb = talent_picks(u))  // [U-478] ([U-624] the flat ones used to come after every %; [U-732] the tree of talents.hpp)
        for (int b = 0; b < 2 * kTalentTiers; ++b)
            if (const SkillDef::Learned& l = talent_tree(u.champ)[std::size_t(b / 2)][std::size_t(b % 2)].stat; (tb >> b) & 1 && l.key != StatKey::Count) {
                if (l.pct) pcts[std::size_t(l.key)] += l.base;
                else add_stat(s, l.key, l.base);
            }
    apply_loadout(s, pcts, u.loadout);                             // [U-177] runes + specialisation
    dota_attributes(s, u, d);                                      // [U-476] Strength / Agility / Intelligence
    lol_modified_power(s, d);                                      // [U-482] skill power (non-mages) / magic power (mages)
    if (u.form_on)  // [U-614] the second form's stats (flat here, % in step 3)
        for (const SkillDef::Learned& l : d.form_stats)
            if (l.key != StatKey::Count) {
                if (l.pct) pcts[std::size_t(l.key)] += l.base;
                else add_stat(s, l.key, l.base);
            }
    for (const Unit::TimedStat& t : u.tstats)  // [U-614] debuffs, shred, stolen stats: flat here, % in step 3
        if (t.pct) pcts[std::size_t(t.key)] += t.value * t.stacks;
        else add_stat(s, t.key, t.value * t.stacks);
    lol_stacks(s, u);                                              // [U-614] League: permanent stacks (flat)
    if (u.innate() == Innate::Scalemail) {
        s.defence.bonus += growth::resistance(u.scalemail);
        s.elemental_defence.bonus += growth::resistance(u.scalemail);
    }
    item_stack_stats(s, u);                                        // [U-656][U-657] item stacks (flat)
    champ_stack_pcts(pcts, u);                                     // [sec-roles] [U-614] champion stacks (% in step 3)
    s.hp_regen += std::int32_t(std::int64_t(base_regen) * s.hp_regen_base_pct / 10'000);  // [U-613] % of the base regen: a flat amount
    section_stats(u, s, pcts);                                     // [fin-sections] [U-320] item sets, [U-614] per-item passives (flat; % in step 3)
    obj_stats(u, s, pcts);                                         // [U-689] [sec-epic] objectives: Drake Slayer, souls, the Gloom's Hand, petals
    mode_stats(u, s, pcts);                                        // [U-691] [sec-modes] the mode aura, charms, forges, the Mantle
    apply_adaptive(s, &pcts, d.element != Element::None, d.mage);  // [fin-sections] [U-317] adaptive stats: the last flat bonus
    if (u.loadout.league.era>=2) inspiration::stats(u,s);
    if (u.loadout.league.era >= 2) reforged::refresh(*this, u, s);
    if (u.loadout.league.era >= 2) sorcery::refresh(*this, u, s);
    if (u.loadout.league.era >= 2) resolve_path::refresh(*this, u, s, pcts);
    if (u.loadout.league.era == 1) classic510::refresh(*this, u, s, pcts);
    apply_pcts(s, pcts);                                           // [U-624] step 3: every "+x %" once
    const Allowed& allow = allowed();                              // [U-591] a stat not allowed here gets nothing from steps 2 and 3
    for (int k = 0; k < int(StatKey::Count); ++k)
        if (!allow.stat(StatKey(k))) {
            // Haste is a single modifier stored in the two legacy fields.
            // Suppressing their names must not remove the allowed modifier.
            if (league_combat() && allow.stat(StatKey::Haste) &&
                (StatKey(k) == StatKey::ElementalHaste || StatKey(k) == StatKey::NonElementalHaste)) continue;
            reset_stat(s, base, StatKey(k));
        }
    if (league_combat()) s.elemental_haste = s.non_elemental_haste;
    u.scepter = false;
    for (std::int16_t it : u.items)
        if (it >= 0 && kItems[std::size_t(it)].scepter && feature(kFeatScepter)) u.scepter = true;
    for (std::int16_t it : u.used_up)  // [U-657] a scepter used up for good still counts
        if (kItems[std::size_t(it)].scepter && feature(kFeatScepter)) u.scepter = true;
    scepter_skills(u);  // [fin-sections] [U-657] … and it may replace / add a skill
    if (u.lotus_until > now_ms) s.cast_speed += kLotusCastSpeed * std::max(0, 10'000 + s.buff_power) / 10'000;  // [X-46][U-114] ([U-484] buff power)
    if (u.tmp_size_until > now_ms) s.model_size += u.tmp_size;     // [U-129]
    s.model_size += d.model_size + u.practice_model;               // [U-510][U-517]
    if (u.form_on) s.model_size += d.form_size;                    // [U-614]
    if (u.transform_until > now_ms) {  // [U-456] the form: + attack %, + healing received % [U-481] (every source)
        s.attack.bonus += s.attack.base * u.transform_attack_pct / 100;
        s.heal_amp += u.transform_heal_pct * 100;
    }
    {  // [U-614] the autoattack mode's range: + flat, + %
        const AutoAttackDef& am = auto_def(u);
        std::int32_t emp = u.emp_hits && u.emp_def ? u.emp_def->empower_range : 0;  // and the empowered autoattacks' reach
        if (const SkillDef* p = u.skill[std::size_t(Slot::P)]; u.proc_reach && p) emp += p->proc_ready_range;  // [U-763] a charged one's (proc ready)
        u.attack_range = std::max(0, b.attack_range + am.range_add + emp) * (100 + am.range_pct) / 100;  // ([U-698] the stat system's)
    }
    u.attack_range = u.attack_range * sky_boost(d.element, sky_for(u)).auto_range_pct / 100;  // [U-370] water autos at full moon
    if (d.stance && u.stance_b) {  // [U-72] knives stance: ranged (its weaker hits: step 1)
        s.range = Range::Ranged;
        u.attack_range = 630 * sky_boost(d.element, sky_for(u)).auto_range_pct / 100;  // ([U-766] ranged + 50 %: was 420)
    }
    if (u.innate() == Innate::Arsenal) {
        if (const auto* ult = u.skill[std::size_t(Slot::R)]; ult && !u.lent[std::size_t(Slot::R)].on)
            u.ab[std::size_t(Slot::R)].rank = std::uint8_t(skill_max_rank(*ult, u.level));
        if (u.arsenal.main == Arsenal::Rifle) u.attack_range += 100;
        if (allow.stat(StatKey::Attack)) s.attack.bonus += 400 * Arsenal::paid_ranks(Slot::Q, u.ab[std::size_t(Slot::Q)].rank);
        if (allow.stat(StatKey::AttackSpeed)) s.attack_speed.bonus += 900 * Arsenal::paid_ranks(Slot::W, u.ab[std::size_t(Slot::W)].rank);
        if (allow.stat(StatKey::PhysicalLethality)) s.physical_lethality += 450 * u.ab[std::size_t(Slot::E)].rank;
    }
    if (u.possession_until && u.look_champ >= 0 && std::size_t(u.look_champ) < champions().size()) {
        const auto& body = champions()[std::size_t(u.look_champ)];
        u.attack_range = stat_profile(body).attack_range;
        s.range = body.range;
    }
    u.as100 = b.as;  // [U-698]
    if (u.terrain_blade() && u.blade.edge != Unit::Edge::None && u.ab[std::size_t(Slot::W)].rank) {
        const int rank = u.ab[std::size_t(Slot::W)].rank;
        u.attack_range += 25;
        if (allow.stat(StatKey::AttackSpeed)) s.attack_speed.bonus += (10 + 5 * rank) * 100;
        if (u.blade.nearby && allow.stat(StatKey::MoveSpeedPct)) s.move_speed_pct += (1 + 2 * rank) * 100;
    }
    if (const auto* p = u.skill[std::size_t(Slot::P)]; p && !u.st.has(StatusKind::Break)) {
        u.attack_range += SkillDef::level_gain(p->attack_range_growth, u.level);
        // Snapshot both inputs so health and power cannot feed back into one another.
        const int hp = std::max(0, s.health.bonus);
        const int ap = std::max(0, s.ability_power);
        if (allow.stat(StatKey::Attack)) {
            if (p->speed_ad_pct) {
                const auto speed = std::int64_t(s.move_speed.total()) * (10'000 + s.move_speed_pct) / 10'000;
                const int pct = p->speed_ad_pct + SkillDef::level_gain(p->speed_ad_growth, u.level);
                s.attack.bonus += std::int32_t(std::max<std::int64_t>(0, speed - s.move_speed.base) * pct / 100);
            }
            if (p->bonus_hp_per_ad) s.attack.bonus += hp / p->bonus_hp_per_ad;
            if (p->defences_to_ad_pct) {
                const auto def = std::int64_t(s.defence.total()) + s.elemental_defence.total();
                s.attack.bonus += std::int32_t(std::max<std::int64_t>(0, def) * p->defences_to_ad_pct / 100);
            }
        }
        if (allow.stat(StatKey::AbilityPower) && p->bonus_hp_per_ap) s.ability_power += hp / p->bonus_hp_per_ap;
        if (allow.stat(StatKey::Health)) {
            if (p->bonus_hp_per_ad) s.health.bonus -= hp;
            s.health.bonus += std::int32_t(std::int64_t(ap) * p->ap_to_hp_pct / 100);
        }
        if (allow.stat(StatKey::CritChance) && p->crit_multiplier) {
            const auto chance = std::int64_t(s.crit_chance) * p->crit_multiplier;
            if (allow.stat(StatKey::Attack) && chance > 10'000)
                s.attack.bonus += std::int32_t((chance - 10'000) * p->excess_crit_ad_pct / 100);
            s.crit_chance = std::int32_t(std::clamp<std::int64_t>(chance, 0, 10'000));
        }
    }
    s.defence.bonus += u.orb_defence100;
    s.elemental_defence.bonus += u.orb_defence100;
    if (u.duelist_era()) duel_stats(u, s);
    u.stats = s;
    u.res_max = d.res_max + growth(d.res_max_lvl);
    if (const int era = u.duelist_era(); era && era < 705)
        u.res_max = ((era == 308 ? 75 : 105) + 45 * (std::clamp<int>(u.level, 1, 18) - 1)) * 100;
    u.res_regen = d.res_regen + growth(d.res_regen_lvl);
    if (s.resource == ResourceKind::Mana) {  // [U-476] Intelligence: +12 mana (dota.int_mana: 11 before 7.07) and +0.05 mana regen per point
        u.res_max += s.intelligence * dota_rule(RuleKey::DotaIntMana) + s.mana;  // ([U-656] + max mana from items)
        // Apply the percentage to the champion's regeneration before adding flat bonuses.
        u.res_regen += std::int32_t(std::int64_t(u.res_regen) * s.mana_regen_base_pct / 10'000);
        u.res_regen += s.intelligence / 20 + s.mana_regen;
    }
    if (u.loadout.league.era == 1) classic510::resources(u);
    u.water_max = d.avatar && d.resource != ResourceKind::Water ? elements::kAvatarWaterMax : 0;  // [U-339]
    if (const std::int64_t ar = s.adaptive_resource) {  // [fin-sections] [U-317] adaptive resource: every resource, its regeneration too
        u.res_max = std::int32_t(std::max<std::int64_t>(0, u.res_max * (10'000 + ar) / 10'000));
        u.res_regen = std::int32_t(std::max<std::int64_t>(0, u.res_regen * (10'000 + ar) / 10'000));
        u.water_max = std::int32_t(std::max<std::int64_t>(0, u.water_max * (10'000 + ar) / 10'000));
    }
    if (const auto* p = u.skill[std::size_t(Slot::P)]; p && p->mana_pct_per_100_ap && s.resource == ResourceKind::Mana) {
        if (!u.st.has(StatusKind::Break)) u.res_max = p->mana_with_power(u.res_max, s.ability_power);
        u.res = std::min(u.res, u.res_max);
    }
    u.water = std::min(u.water, u.water_max);
    const std::int32_t new_max = s.health.total();
    if (old_max > 0) u.hp = std::max(1, u.hp + (new_max - old_max));
    u.hp = std::min(u.hp, new_max);
}

std::uint32_t World::add_champion(Team team, int champ, int q_pick, int f_pick, int g_pick, bool bot, int player,
                                  std::string name, Loadout loadout) {
    const auto roster = champions();
    champ = std::clamp(champ, 0, int(roster.size()) - 1);
    const ChampionDef& d = roster[std::size_t(champ)];
    Unit u;
    u.kind = UnitKind::Champion;
    u.team = team;
    u.champ = ChampId(champ);  // ([roster16] was int8)
    u.name = name.empty() ? std::string(d.name) : std::move(name);
    u.body = d.body;
    u.collision_pct = std::uint8_t(std::clamp<int>(d.collision_pct, 10, 100));  // [U-761]
    u.q_pick = PickId(q_allowed(champ, q_pick) ? q_pick : default_q(champ));  // [U-178] first allowed if unset
    // [U-71] specials must fit the element, else take the first allowed ones
    auto pick = [&](int want, int other) {  // ([fin-bending] [U-76] Iron Armour: only as the second pick after metalbending)
        if (special_allowed(want, d) && want != other && special_after_ok(want, other, d)) return want;
        for (int i = 0; i < int(specials().size()); ++i)
            if (special_allowed(i, d) && i != other && special_after_ok(i, other, d)) return i;
        return -1;
    };
    // [fin-sections] [U-575] summoner spells; [final-sim] else two specials that fit the class (the first allowed ones were
    // passives or full-moon skills, and the specials at the end of the list were never picked)
    if (bot && f_pick < 0 && g_pick < 0) {
        std::tie(f_pick, g_pick) = allows(Mech::SummonerSpells) ? bot_summoner_picks(d) : bot_special_picks(d);
        // [U-689] [sec-epic] with the objectives on, a team's first bot takes the Smite-like strike to secure them ([merge] where positions
        // are on, sec-roles' lol_set_position gives it to the jungler instead)
        if (allows(Mech::SummonerSpells) && allows(Mech::Objectives) && !positions_on() &&
            std::ranges::none_of(units, [&](const Unit& o) { return o.kind == UnitKind::Champion && o.team == team && o.bot; }))
            g_pick = summoner_special(std::uint8_t(Summoner::Smite));
    }
    u.f_pick = PickId(pick(f_pick, -1));
    u.g_pick = PickId(pick(g_pick, u.f_pick));
    u.skill[std::size_t(Slot::P)] = &d.p;
    u.skill[std::size_t(Slot::Q)] = u.q_pick >= 0 ? &q_options()[std::size_t(u.q_pick)] : nullptr;
    u.skill[std::size_t(Slot::W)] = &d.w;
    u.skill[std::size_t(Slot::E)] = &d.e;
    u.skill[std::size_t(Slot::R)] = &d.r;
    u.skill[std::size_t(Slot::T)] = &d.t;
    u.skill[std::size_t(Slot::Y)] = &d.y;  // [U-289]
    if (u.f_pick >= 0) u.skill[std::size_t(Slot::F)] = &specials()[std::size_t(u.f_pick)];
    if (u.g_pick >= 0) u.skill[std::size_t(Slot::G)] = &specials()[std::size_t(u.g_pick)];
    // [U-71] special skills are ready from level 1
    for (Slot slot : {Slot::F, Slot::G})
        if (const auto* skill = u.skill[std::size_t(slot)]; skill && skill->kind != SkillKind::None) u.ab[std::size_t(slot)].rank = 1;
    if (d.innate > std::uint8_t(Slot::Q) && d.innate < std::uint8_t(Slot::F) && u.skill[d.innate]->kind != SkillKind::None &&
        allows(Mech::Innates) && dota_rule(RuleKey::DotaInnates))
        u.ab[d.innate].rank = 1;  // [sec-dota] [U-692] a Birthright skill on a key: learned from the start (a free point)
    u.bot = bot;
    u.player = player;
    u.loadout = mode_loadout(validated(loadout), champ, bot);  // [U-177] bad indices → nothing [X-24]; [U-698] [U-699] the parts this match does not use: none (the game key loadout.parts; a bot keeps old pages)
    // [U-680] [fin-aspects] the aspects that fit this champion (none when the mechanic is off) change its skills from the start
    u.loadout.aspects = validated_aspects(champ, u.loadout.aspects);
    for (const Slot s : {Slot::P, Slot::W, Slot::E, Slot::R, Slot::T, Slot::Y})
        if (const SkillDef* a = aspect_skill(champ, int(s), u.loadout.aspects)) u.skill[std::size_t(s)] = a;
    if (u.innate() == Innate::TimeBank) u.ab[std::size_t(Slot::P)].cd_end_ms = u.bank.ready_at;
    if (u.innate() == Innate::Arsenal) {
        u.ab[std::size_t(Slot::Q)].rank = u.ab[std::size_t(Slot::W)].rank = 1;
        u.auto_ammo = 50;
    }
    u.sight = rules::kSightChampion;
    u.gold = 500;
    const auto [fx_, fy_] = fountain(team);
    int nth = 0;
    for (const Unit& o : units) nth += o.kind == UnitKind::Champion && o.team == team;
    refresh_size_rules();  // [U-758] (the hitbox system, before the first step too)
    // spawn ring around the fountain; [U-629] wide enough that the bodies (×3) do not overlap: neighbours stand 1.2 × the ring apart
    const std::int32_t ring = std::max<std::int32_t>(70, 2 * body_reach(*u.body, size_pct(u)));
    u.x = u.home_x = (fx_ + kDirs[std::size_t(nth * 13) % 64].x * ring / kOne) * kSub;
    u.y = u.home_y = (fy_ + kDirs[std::size_t(nth * 13) % 64].y * ring / kOne) * kSub;
    u.face = dir_of(team == Team::FireNation ? 1 : -1, team == Team::FireNation ? -1 : 1);
    recompute_stats(u);
    u.hp = u.stats.health.total();
    u.res = u.stats.resource == ResourceKind::Rage || d.own.on() ? 0 : u.res_max;  // [U-268] rage starts empty ([U-614] an own bar too)
    mode_new_champion(u);  // [U-691] [sec-modes] start gold and level, treats, redraws, the Ice Seeker
    if (u.loadout.league.era == 1) classic510::spawn(*this, u, true);
    if (u.loadout.league.era>=2) inspiration::tick(*this,u);
    // count champions per team → bot lane: 0 top, 1 mid, 2 bot, 2 bot (duo), 0 top …
    int n = 0;
    for (const Unit& o : units) n += o.kind == UnitKind::Champion && o.team == team;
    static constexpr std::uint8_t kLaneOf[] = {1, 0, 2, 2, 0, 1, 0, 2};
    u.botm.lane = std::uint8_t(kLaneOf[std::size_t(n) % std::size(kLaneOf)] % lane_count());  // [U-420] the map's lanes
    // [sec-roles] [U-687] League: Spirit Strike's first charges; positions in fill order (the server then sets the picked ones)
    for (const Slot s : {Slot::F, Slot::G})
        if (u.skill[std::size_t(s)] && u.skill[std::size_t(s)]->summoner == std::uint8_t(Summoner::Smite)) lol_smite_charges(u, s);
    if (positions_on()) lol_set_position(u, std::uint8_t(lol::kFillOrder[std::size_t(n) % std::size(lol::kFillOrder)]));
    // Structures spawn before the roster. Count real opponents here, excluding summons and respawns.
    if (team != Team::Neutral && mode_on(MB::Match) && !mode_rules().list(ML::TurretHpPerEnemy).empty())
        for (Unit& tower : units)
            if (tower.kind == UnitKind::Turret && tower.team != team && tower.team != Team::Neutral && tower.alive) {
                const int gain = mode_rules().at(ML::TurretHpPerEnemy, tower.tier, 0) * 100;
                tower.stats.health.base += gain;
                tower.hp += gain;
            }
    return spawn_unit(std::move(u)).id;
}

void World::command(std::uint32_t id, const Cmd& c) {
    Unit* up = find(id);
    if (!up) return;
    Unit& u = *up;
    if (u.take_at && c.kind != CmdKind::Ping) return;
    if (u.kind != UnitKind::Champion) {
        if (!u.alive || !u.mobile_summon() || !allows(Mech::UnitControl)) return;
        const bool orders = c.kind == CmdKind::Move || c.kind == CmdKind::Attack || c.kind == CmdKind::AttackMove || c.kind == CmdKind::Stop;
        const bool spells = c.kind == CmdKind::Cast || c.kind == CmdKind::CancelCast || c.kind == CmdKind::DrawPoint || c.kind == CmdKind::Steer;
        if (!orders && !(u.clone && u.champ >= 0 && spells)) return;
        u.controlled_until = u.expire_ms;
    }
    // [U-695] guarded at its respawn (dota_economy.cpp): an order that acts ends the guard
    if (u.respawn_guard && c.kind != CmdKind::Ping && c.kind != CmdKind::Emote && c.kind != CmdKind::Buy && c.kind != CmdKind::Sell &&
        c.kind != CmdKind::BuyParts && c.kind != CmdKind::UndoShop && c.kind != CmdKind::SetAutoAttack && c.kind != CmdKind::SetCompanion)  // ([U-745] shopping)
        u.respawn_guard = false, u.st.remove(StatusKind::Invulnerable);
    if (u.carried_by && obj_steer(u, c)) return;  // [U-689] [sec-epic] riding the Spirit Charger: moves steer her
    // [U-407] on the companion's back: only talking / pinging / emotes / settings; nothing cancels the ride
    if (u.riding && c.kind != CmdKind::Ping && c.kind != CmdKind::Emote && c.kind != CmdKind::SetCompanion &&
        c.kind != CmdKind::SetAutoAttack)
        return;
    if ((u.loadout.league.era>=2 || (c.kind==CmdKind::Cast && c.item>=inspiration::swap_order)) && inspiration::command(*this,u,c)) return;
    // [X-24] the server validates everything; bad input is ignored
    switch (c.kind) {
        case CmdKind::Buy: shop_step(u, [&] { buy(u, c.item); }); return;
        case CmdKind::BuyParts: shop_step(u, [&] { buy_parts(u, c.item); }); return;  // [U-745]
        case CmdKind::UndoShop: undo_shop(u); return;  // [U-619]
        case CmdKind::UpgradeSkill: upgrade_skill(u, c.slot); return;  // [U-614]
        case CmdKind::Buyback: dota_buyback(u); return;  // [U-478]
        case CmdKind::Glyph: dota_glyph(u); return;
        case CmdKind::Talent: dota_talent(u, c.slot / 2, c.slot % 2); return;
        case CmdKind::Courier: dota_courier_cmd(u, c.slot); return;  // [U-657]
        case CmdKind::Scan: dota_scan(u, c.x, c.y); return;                  // [sec-dota] [U-692] (dota_world.cpp)
        case CmdKind::MoveItem: move_item(u, c.slot, c.x); return;           // (dota_economy.cpp)
        case CmdKind::NeutralPick: neutral_pick(u, c.slot); return;
        case CmdKind::ModeAct: mode_cmd(u, c); return;  // [U-691] [sec-modes] charms, forges, pups, brawlers, gates, cannons
        case CmdKind::Sell: shop_step(u, [&] { sell(u, c.slot); }); return;  // [U-619][U-745] (economy.cpp: what it pays by the item set)
        case CmdKind::LevelUp:
            if (c.slot == 254) return dota_attribute_bonus(u);  // [sec-dota] [U-693] slot 254: the old Attribute Bonus
            level_up(u, Slot(std::min<int>(c.slot, int(Slot::Count) - 1)));
            return;
        case CmdKind::CheatGold:
            if (cfg.practice) u.gold += 1'000;
            return;
        case CmdKind::CheatLevel:
            if (cfg.practice) give_xp(u, total_xp_to(std::uint32_t(u.level + 1)) - u.xp);
            return;
        case CmdKind::CheatNoCooldowns:
            if (cfg.practice) u.no_cooldowns = !u.no_cooldowns;
            return;
        case CmdKind::PracticeSize:  // [U-517]
            if (cfg.practice) {
                if (c.slot == 255) u.practice_hitbox = c.y ? 0 : std::clamp(u.practice_hitbox + c.x, -80, 400);  // [U-536] the hitbox alone
                else if (c.slot == 254) u.practice_model = c.y ? 0 : std::clamp(u.practice_model + c.x * 100, -5'000, 20'000);  // the special key: the model too
                else if (c.slot < u.practice_size.size()) {
                    std::int16_t& g = u.practice_size[c.slot];
                    g = c.y ? std::int16_t(0) : std::int16_t(std::clamp(g + c.x, -80, 400));
                }
                recompute_stats(u);
            }
            return;
        case CmdKind::SetAutoAttack:  // [U-158]
            u.auto_attack = c.slot != 0;
            return;
        case CmdKind::Ping: {  // [U-246] max 6 pings per 5 s per player (no spam)
            int recent = 0;
            for (const PingEvent& p : pings) recent += p.from == u.id;
            if (recent >= 6 || c.slot >= std::uint8_t(PingKind::Count)) return;
            pings.push_back({u.team, PingKind(c.slot), c.x, c.y, u.id, now_ms});
            return;
        }
        default: break;
    }
    if (!u.alive) return refuse(u, "you are dead");
    if (legends_command(u, c)) return;  // [avl-b2] [U-719] E1 a spirit does not fight, E3 my moves and attacks steer my puppets
    if (u.kind == UnitKind::Champion && (form_command(u, c) || world_innate_command(u, c))) return;
    if (u.channel_end_ms && (u.channel_interrupt & kIntMove)) {  // [U-337] a move order breaks recall / portal (by their rules)
        u.channel_end_ms = 0;
        std::erase_if(clouds, [&](const Cloud& k) { return k.kind == CloudKind::Arrival && k.owner == u.id; });  // [U-508] nobody comes
    }
    // [U-765] finish the swing (kMoveAfterSwing): a move during the windup waits for the hit (movement.cpp sends it then)
    const std::int16_t move_bits = c.kind == CmdKind::Move && c.item > 0 ? c.item : 0;
    if (u.innate() == Innate::MartialPoise) {
        if (growth::release_direction(u, c, now_ms)) return;
        if (c.kind == CmdKind::Move && (growth::poise_move(*this, u, c) || move_bits == kMoveRelease)) return;
    }
    // (until the tick after the hit is due, as movement.cpp waits: the move never goes before the hit, and a swing held up lets it go)
    if ((move_bits & kMoveAfterSwing) && u.windup_end_ms != 0 && now_ms <= u.windup_end_ms + std::int64_t(1'000 / cfg.tick_hz) &&
        u.order.kind == OrderKind::Attack && !u.casting) {
        u.queued = c, u.has_queued = true;
        return;
    }
    u.auto_acquired = false;
    u.st.remove(StatusKind::Channel);
    if (c.kind == CmdKind::Move || c.kind == CmdKind::Attack || c.kind == CmdKind::AttackWall || c.kind == CmdKind::AttackMove ||
        c.kind == CmdKind::Stop || c.kind == CmdKind::CancelCast || c.kind == CmdKind::Recall || c.kind == CmdKind::Portal)
        u.has_queued = false;  // [U-580] another action replaces the queued skill
    if (c.kind == CmdKind::Attack || c.kind == CmdKind::AttackWall || c.kind == CmdKind::AttackMove || c.kind == CmdKind::Stop ||
        c.kind == CmdKind::CancelCast || c.kind == CmdKind::Recall || c.kind == CmdKind::Portal || c.kind == CmdKind::PickUp || c.kind == CmdKind::Emote)
        u.waypoints.clear();  // [U-333] another order ends the planned way
    switch (c.kind) {
        case CmdKind::Move:
            // [U-333] Shift + right click: one more point at the end of the plan while a move is walked (else it starts one)
            u.windup_end_ms = 0;  // [U-765] League-like: a move cancels the swing (no cost: the attack timer only starts with the hit)
            if ((move_bits & kMoveAppend) && u.order.kind == OrderKind::Move) {
                if (u.waypoints.empty() || u.waypoints.front() != std::pair{u.order.x, u.order.y}) u.waypoints = {{u.order.x, u.order.y}};
                if (u.waypoints.size() < kMaxWaypoints) u.waypoints.push_back({c.x, c.y});
                else refuse(u, "the planned way is full (10 points)");
                break;
            }
            u.waypoints.clear();
            if (move_bits & kMoveAppend) u.waypoints.push_back({c.x, c.y});
            u.order = {OrderKind::Move, 0, c.x, c.y};
            if (move_bits & kMoveStraight) {  // [U-704] straight to the point (follow_path walks to the order's point, move_towards slides)
                u.path = {{std::int16_t(std::clamp(c.x / kCellUnits, 0, kGridSize - 1)), std::int16_t(std::clamp(c.y / kCellUnits, 0, kGridSize - 1))}};
                u.path_i = 0, u.path_pending = false, u.repath_ms = now_ms;
            } else {
                path_to(u, c.x, c.y);
            }
            break;
        case CmdKind::Attack: {
            const Unit* t = find(c.target);
            // [U-416] Dota-like: an own minion under 50 % HP may be attacked (a deny: no gold, less XP for the enemy); [U-657] an own
            // turret under 10 % HP (the enemies get half its gold), an own ward at any time
            // ([sec-dota] D7: gated once, by the mechanic; a turret under dota.tower_deny_hp_pct; an allied champion: hero_deny_by)
            const bool deny = t && t->team == u.team && t != &u && allows(Mech::Denies) &&  // [U-591]
                              ((t->kind == UnitKind::Minion && !t->still && (t->ward || t->hp * 2 < t->stats.health.total())) ||
                               (t->kind == UnitKind::Turret && std::int64_t(t->hp) * 100 < std::int64_t(t->stats.health.total()) * dota_rule(RuleKey::DotaTowerDenyHpPct)) ||
                               hero_deny_by(*t));
            if (t && (t->team != u.team || deny) && visible_to(u.team, *t)) {
                if (u.order.kind != OrderKind::Attack || u.order.target != c.target) u.path.clear(), u.path_i = 0, u.repath_ms = 0;  // [U-758] not the old move's way
                u.order = {OrderKind::Attack, c.target};
            } else {
                refuse(u, "can't attack that (not visible / ally)");
            }
            break;
        }
        case CmdKind::AttackWall: {  // [U-393]
            const int cx = c.x / kCellUnits, cy = c.y / kCellUnits;
            if (u.kind != UnitKind::Champion || !champions()[std::size_t(u.champ)].autos.hits_walls) refuse(u, "your autoattacks can't hit walls");
            else if (!Grid::in_bounds(cx, cy) || grid.at(cx, cy).wall() == Wall::None) refuse(u, "no wall there");
            else u.order = {OrderKind::AttackWall, 0, c.x, c.y};
            break;
        }
        case CmdKind::AttackMove:  // slot 1 = closest champion only [X-98]
            u.order = {OrderKind::AttackMove, 0, c.x, c.y, std::uint8_t(c.slot & 7)};  // [U-303] bit 2 = to the cursor ([U-765] 4: cursor first)
            path_to(u, c.x, c.y);
            break;
        case CmdKind::Cast: {
            u.cast_lag_ms = c.lag_ms;  // [X-03]
            const Slot s = Slot(std::min<int>(c.slot, int(Slot::Count) - 1));
            if (dota_steal_key(u, std::uint8_t(s))) break;  // [U-614] picking a skill to steal: the key picks it (dota.cpp)
            // [U-579] this press completes a combination: the combined skill on this key (a first skill still being cast stops)
            if (const std::uint8_t combo = combo_pressed(u, std::uint8_t(s)); combo && combo_def(u, combo)) {
                const ChampionDef::Combo& k = champions()[std::size_t(u.champ)].combos[combo - 1u];
                if (u.casting && std::ranges::find(k.keys, u.cast.slot) != k.keys.end()) u.casting = false, u.windup_end_ms = 0;
                u.has_queued = false;
                const SkillDef* keep = u.skill[std::size_t(s)];
                u.skill[std::size_t(s)] = combo_def(u, combo);
                std::string why;
                const bool ok = !u.casting && can_cast_now(u, s, &why, c.sx, c.sy);
                u.skill[std::size_t(s)] = keep;
                if (!ok) {
                    refuse(u, std::format("{}: {}", k.skill.name, u.casting ? std::string("already casting") : why));
                    break;
                }
                const Order o{OrderKind::Cast, c.target, c.x, c.y, std::uint8_t(s), c.sx, c.sy, combo};
                if (!walk_into_range(u, c.item, o)) start_cast(u, o);  // [U-654] aimed out of its range: walk there first (the switch)
                break;
            }
            // [U-580] pressed during a cast: it waits and goes right after it (a later press replaces it)
            if (const SkillDef* dq = u.skill[std::size_t(s)]; u.casting && !(c.item > 0 && (c.item & kCastNoQueue)) && !(dq && dq->free_cast)) {
                u.queued = c, u.has_queued = true;
                break;
            }
            std::string why;
            // Pressing copy during the outward dash must not start a second movement
            // from a transient location. Reuse the normal input queue until landing.
            if (s == Slot::R && u.copies_basic() && !return_pad(u, s) &&
                std::ranges::any_of(return_pads, [&](const ReturnPad& p) {
                    return p.owner == u.id && !p.ready_ms && p.def == u.delivery(std::size_t(s));
                })) {
                if (!(c.item > 0 && (c.item & kCastNoQueue))) u.queued = c, u.has_queued = true;
                break;
            }
            // Bind a buffered return to this pad, never to the next normal cast of this key.
            if (const auto* p = return_pad(u, s); p && p->ready_ms && now_ms < p->ready_ms &&
                p->ready_ms - now_ms <= p->def->snapback_queue_ms) {
                return_pads[std::size_t(p - return_pads.data())].queued = true;
                break;
            }
            if (!can_cast_now(u, s, &why, c.sx, c.sy)) {
                u.draw_pts.clear();  // [U-383] a refused drawn wall never comes back with the next cast
                const SkillDef* d0 = u.skill[std::size_t(s)];
                refuse(u, std::format("{}: {}", d0 ? std::string(d0->name) : std::string("skill"), why));
                break;
            }
            if (const auto* decoy = directed_decoy(u, *u.skill[std::size_t(s)])) {
                if (auto* image = find(decoy->id)) {
                    image->order = {OrderKind::Move, 0, std::clamp(c.x, 0, kMapUnits - 1), std::clamp(c.y, 0, kMapUnits - 1)};
                    path_to(*image, image->order.x, image->order.y);
                }
                break;
            }
            if (const auto* p = return_pad(u, s)) {
                return_pads[std::size_t(p - return_pads.data())].queued = true;
                step_return_pads();
                break;
            }
            const SkillDef* d = u.delivery(std::size_t(s));
            if (d->targeted) {  // walk into range first
                const Unit* t = find(c.target);
                if (!t && c.target == 0)  // [U-431] a click on a sense wave: the sensed enemy nearest that point
                    for (const Unit& o : units)
                        if (o.alive && o.team != u.team && o.team != Team::Neutral && sensed_by(u.team, o) &&
                            dist2(o.ux(), o.uy(), c.x, c.y) <= 110LL * 110 && (!t || dist2(o.ux(), o.uy(), c.x, c.y) < dist2(t->ux(), t->uy(), c.x, c.y)))
                            t = &o;
                // [sec-vision] [U-688] the side it may be cast on (SkillDef target_side): allies where it makes sense, "either side" in the
                // League section (Mech ally_targets), only me
                const int side = target_side_of(*d);
                const bool mine = t && t->team == u.team, either = side == 2 && allows(Mech::AllyTargets);
                if (!t || (mine ? !(side == 1 || (side == 3 && t == &u) || (either && (t != &u || d->ally_attack_bp || (d->direct_hit && d->ally_cc == StatusKind::Shield)))) : (side == 1 || side == 3)) || !can_target(u, *d, *t)) {
                    const char* why = side == 1 ? "{}: click on an ally" : side == 3 ? "{}: click on yourself" : either ? "{}: click on a visible enemy or an ally"
                                                                                                          : "{}: click on a visible (or sensed) enemy";
                    refuse(u, std::vformat(why, std::make_format_args(d->name)));
                    break;
                }
                if (d->hits && !(d->hits & cat_bit(t->category()))) {  // [fin-sections] a skill for some kinds of units only (Spirit Strike: monsters, minions)
                    refuse(u, std::format("{}: not on this kind of unit", d->name));
                    break;
                }
                u.order = {OrderKind::Cast, t->id, t->ux(), t->uy(), std::uint8_t(s)};  // (t->id: a sensed enemy came with target 0)
                u.path.clear(), u.path_i = 0, u.repath_ms = 0;  // [U-758] (chase: not the old move's way)
                break;
            }
            if (u.casting && !d->free_cast) {
                refuse(u, "already casting");
                break;
            }
            // [U-581][U-654] the player's switch "walk into range first": every skill aimed at a point out of its range (any
            // kind, its multicast stage, a free cast during another cast: it walks, then goes inside that cast)
            const Order o{OrderKind::Cast, c.target, c.x, c.y, std::uint8_t(s), c.sx, c.sy};
            if (!walk_into_range(u, c.item, o)) cast_order(u, o);
            break;
        }
        case CmdKind::Stop:  // [U-265] S stops moving / attacking; the cast or channel goes on
            u.order = {};
            u.path.clear();
            u.windup_end_ms = 0;  // [U-765] (the swing too: it landed at once on the next target before)
            break;
        case CmdKind::SourceForm: break;  // [U-674] the water / ice switch is gone (an old client's command does nothing)
        case CmdKind::CancelCast:  // [U-265] Z cancels the cast windup or a channel (recall, portal)
            if (growth::has_star_basics(u))
                for (auto& e : fx)
                    if (growth::active_beam(e, u.id, now_ms)) e.dead = true;
            u.casting = false;
            u.windup_end_ms = 0;
            u.channel_end_ms = 0;
            u.order = {};
            break;
        case CmdKind::Emote:  // [U-246] the animation / sound plays on every client that sees me
            if (c.slot < std::uint8_t(EmoteId::Count) + 4) {  // [U-414] 6…9 = the player's own emotes
                u.emote = c.slot;
                u.emote_until = now_ms + 3'000;
                u.order = {};
                u.path.clear();
            }
            break;
        case CmdKind::Stance:
            if (u.awakened != 255) {  // [U-448] an awakened non-bender: the WHOLE set switches water → earth → fire → air → own
                const ChampionDef& cd = champions()[std::size_t(u.champ)];
                u.stance_el = std::uint8_t((u.stance_el + 1) % 5);
                for (int s = 1; s <= 4; ++s) {
                    const SkillDef* d = u.stance_el < 4 ? awakened_skill(cd, Element(u.stance_el), s) : u.base_set[std::size_t(s)];
                    if (d) u.skill[std::size_t(s)] = d;  // ranks carry over
                }
                refuse(u, u.stance_el < 4 ? std::format("stance: {}bending", element_name(Element(u.stance_el))) : std::string("stance: your own weapons"));
            } else if (champions()[std::size_t(u.champ)].stance) {
                u.stance_b = !u.stance_b;
                recompute_stats(u);
            } else {
                refuse(u, "this champion has no stance");
            }
            break;
        case CmdKind::UseItem:  // [U-654] an active with a range (wards) aimed out of it: with the walk-in bit, walk there first
            if (const std::int64_t range = item_range(u, c.slot);
                c.item > 0 && (c.item & kCastWalkIn) && range > 0 && dist2(u.ux(), u.uy(), c.x, c.y) > range * range) {
                u.order = {OrderKind::UseItem, c.target, c.x, c.y, c.slot};
                path_to(u, c.x, c.y);
            } else {
                use_item(u, c.slot, c.x, c.y, c.target);
            }
            break;
        case CmdKind::DropItem: dota_drop_item(u, c.slot, c.x, c.y, c.target); break;  // [U-657]
        case CmdKind::PickUp: dota_pick_up(u, c.target); break;
        case CmdKind::Interact: dota_interact(u, c.target); break;  // [sec-dota] [U-692] (dota_world.cpp)
        case CmdKind::AimAttack: smite_aim_attack(u, c); break;  // [U-690] (sec-smite) the aimed autoattack
        case CmdKind::Portal: {  // [X-54][U-350] channel 8 s (= recall) at a pole portal → the other one
            if (smite_teleport(u, c.x, c.y)) break;  // [U-690] (sec-smite) a base teleporter to a lane
            if (cur_map().portal.first < 0) {  // [U-420]
                refuse(u, "this map has no spirit portals");
                break;
            }
            refuse(u, "portal: stand in the beam of light at a pole (glacier corner)");
            // [sec-dota] [U-692] Dota-like (Mech::TwinGates): the portals are the Spirit Gates — their channel, mana cost and wait (dota.gate_*)
            const bool gates = allows(Mech::TwinGates) && dota_rule(RuleKey::DotaTwinGates);
            if (gates && now_ms < u.gate_ready_ms) return refuse(u, std::format("the Spirit Gates open for you again in {} s", (u.gate_ready_ms - now_ms + 999) / 1000));
            if (gates && u.stats.resource == ResourceKind::Mana && u.res < dota_rule(RuleKey::DotaGateMana) * 100) return refuse(u, "not enough mana for the Spirit Gates");
            for (const auto& p : {cur_map().portal, mirror(cur_map().portal)}) {
                if (dist2(u.ux(), u.uy(), p.first * kCellUnits, p.second * kCellUnits) <= 260LL * 260) {
                    const auto& far = p == cur_map().portal ? mirror(cur_map().portal) : cur_map().portal;
                    // [U-695] D1: the one teleport (its channel ends at the far portal)
                    start_teleport(u, far.first * kCellUnits + 16, far.second * kCellUnits + 16,
                                   gates ? std::max(100, dota_rule(RuleKey::DotaGateChannelMs)) : kRecallMs, kIntPortal);
                    if (gates) {
                        if (u.stats.resource == ResourceKind::Mana) u.res -= dota_rule(RuleKey::DotaGateMana) * 100;
                        u.gate_ready_ms = now_ms + std::int64_t(dota_rule(RuleKey::DotaGateCdS)) * 1'000;
                    }
                    u.fail_ms = -1;
                    // the far portal shows that someone is coming (everybody sees it)
                    std::erase_if(clouds, [&](const Cloud& c) { return c.kind == CloudKind::Arrival && c.owner == u.id; });
                    clouds.push_back({far.first * kCellUnits, far.second * kCellUnits, 90, u.channel_end_ms, CloudKind::Arrival, u.id});
                }
            }
            break;
        }
        case CmdKind::Steer:  // [U-402]
            u.steer_slot = c.slot, u.steer_x = c.x, u.steer_y = c.y, u.steer_until = now_ms + 200;
            // [U-686] a drawn skill's key: the mouse's way is kept (a point every 16 units) for its head to follow
            if (const SkillDef* sd = c.slot < u.skill.size() ? u.skill[c.slot] : nullptr; (sd && sd->draw_speed) || (u.combo_cast && u.combo_slot == c.slot && u.combo_cast->draw_speed)) {
                const std::pair p{std::clamp(c.x, 0, kMapUnits - 1), std::clamp(c.y, 0, kMapUnits - 1)};
                if (u.steer_path.empty() || dist2(p.first, p.second, u.steer_path.back().first, u.steer_path.back().second) >= 16 * 16) {
                    if (u.steer_path.size() >= 64) u.steer_path.erase(u.steer_path.begin());
                    u.steer_path.push_back(p);
                }
            }
            break;
        case CmdKind::DrawPoint:  // [U-402]
            if (c.item == 1 || c.slot != u.draw_slot) u.draw_pts.clear();
            u.draw_slot = c.slot;
            if (u.draw_pts.size() < 40) u.draw_pts.push_back({std::clamp(c.x, 0, kMapUnits - 1), std::clamp(c.y, 0, kMapUnits - 1)});
            break;
        case CmdKind::SetCompanion:  // [U-407]
            u.companion = CompanionKind(std::min<int>(c.slot, int(CompanionKind::Count) - 1));
            break;
        case CmdKind::Recall:  // [X-87] 6 s channel home — [U-407] by default the companion comes instead
            if (const char* why = recall_refusal()) return refuse(u, why);
            if (!classic_recall()) {
                call_companion(u);
                lol_recalled(u);  // [sec-roles] [U-687]
                break;
            }
            if (!u.alive || u.kind != UnitKind::Champion || u.channel_end_ms) break;  // [U-574] a second press does nothing
            if (in_base(u)) return refuse(u, "you are already at home");
            // [U-574] League's 8 s, home ([sec-dota] D1: the one teleport; [U-689] [sec-epic] empowered: 4 s; [sec-modes] a mode's own)
            start_teleport(u, -1, -1, std::max<std::int64_t>(1, (mode_recall_ms() > 0 ? mode_recall_ms() : kClassicRecallMs) * obj_recall_pct(u) / 100
                - (u.loadout.league.era == 1 ? u.classic_state.extras.recall_ms : 0)), kIntRecall);
            obj_recall_used(u);
            lol_recalled(u);  // [sec-roles] [U-687] the Heart Bender's empowered recall (lol_roles.cpp)
            break;
        default: break;
    }
}

// [U-371] [U-755] The numbers of every champion at this moment, for the post-game graphs. (The first sampler was lost in a rewrite of the
// test hooks in step(), so every match since 2026-11-18 had empty graphs.) A moment is sampled once: the end of the match adds one
// only when the last 15 s mark was not that moment.
void World::sample_timeline() {
    constexpr std::size_t kMaxPoints = 12'000;  // (what the client reads)
    if (!timeline.empty() && timeline.back().ms == now_ms) return;
    const std::size_t champs = std::size_t(std::ranges::count_if(units, [](const Unit& u) { return u.kind == UnitKind::Champion; }));
    if (timeline.size() + champs > kMaxPoints) return;
    for (const Unit& u : units)
        if (u.kind == UnitKind::Champion)
            timeline.push_back({u.id, std::int32_t(now_ms), std::int32_t(u.stat_gold), std::int32_t(u.xp), std::int32_t(u.stat_dmg_champs), std::int32_t(u.stat_dmg_taken),
                                std::int32_t(u.stat_healing), std::int32_t(u.cs), std::int32_t(u.stat_dmg_minions), std::int32_t(u.stat_dmg_monsters)});
}

void World::step() {
    if (over) return;
    if (now_ms >= timeline_next_ms_) sample_timeline(), timeline_next_ms_ = now_ms / 15'000 * 15'000 + 15'000;  // [U-371] [U-755]
    elev_ = cur_elevation();  // [U-696] (asked once a tick: the hits ask for it per unit)
    // [U-310][U-396] test hooks (screenshots without a person): EM_KILL_TURRET=<ms> kills the first Fire turret at that time; EM_TEST_CUES=<n> ([cmp-lol] 17: wards and a shimmer)
    // keeps one body-only look on the first human champion (moved to the middle of the map at 4 s) from 4 s on: 0 water ride, 1 haste, 2 root, 3 blink (jumps back and forth every
    // 2 s), 4 magic stance
    static const std::int64_t kill_at = std::getenv("EM_KILL_TURRET") ? std::atoll(std::getenv("EM_KILL_TURRET")) : -1;
    static const int cue = std::getenv("EM_TEST_CUES") ? std::atoi(std::getenv("EM_TEST_CUES")) : -1;
    if (kill_at >= 0 && now_ms >= kill_at && !(test_hooks_done & 1))  // ([final-net2] per match: test_hooks_done)
        for (Unit& u : units)
            if (u.kind == UnitKind::Turret && u.team == Team::FireNation && u.alive) {
                std::fprintf(stderr, "EM_KILL_TURRET: turret %u at cell %d,%d\n", u.id, u.ux() / kCellUnits, u.uy() / kCellUnits);
                on_kill(nullptr, u);
                test_hooks_done |= 1;
                break;
            }
    if ((cue == 15 || cue == 16) && now_ms >= 5'000 && !(test_hooks_done & 2))
        for (Unit& u : units)
            if (u.kind == UnitKind::Champion && !u.bot && u.alive && !(test_hooks_done & 2))  // (one totem: the break leaves only the item loop)
                for (const ItemDef& d : kItems)
                    if (d.name == "Mending Totem") {
                        if (cue == 16) {
                            Unit foe = u;
                            foe.team = Team::EarthNation;
                            place_deployable(foe, d, u.ux() + 300, u.uy());
                        } else {
                            place_deployable(u, d, u.ux() + 180, u.uy());
                        }
                        test_hooks_done |= 2;
                        break;
                    }
    if (cue >= 0 && now_ms >= 4'000 && (cue == 0 || cue == 17 || now_ms % 1'000 < 1'000 / cfg.tick_hz))
        for (Unit& u : units)
            if (u.kind == UnitKind::Champion && !u.bot && u.alive) {
                if (now_ms < 5'000) {  // (the middle of the map: EM_CAM=256,256)
                    int cx = 256, cy = 256;
                    if (const char* at = std::getenv("EM_TEST_CUES_AT")) std::sscanf(at, "%d,%d", &cx, &cy);
                    u.x = cx * kCellUnits * kSub, u.y = cy * kCellUnits * kSub, u.order = {};
                }
                const std::int64_t until = now_ms + 1'500;
                switch (cue) {
                    case 0: u.st.add(StatusKind::WaterRide, until, 0, u.id); break;
                    case 1: u.st.add(StatusKind::Haste, until, 40, u.id); break;
                    case 2: u.st.add(StatusKind::Root, until, 0, u.id); break;
                    case 3: if (now_ms % 2'000 < 1'000) u.x += (now_ms / 2'000 % 2 ? -420 : 420) * kSub; break;
                    case 5: u.st.add(StatusKind::Cooling, until, 30, u.id); break;
                    case 6: u.st.add(StatusKind::Freezing, until, 30, u.id); break;
                    case 7: u.st.add(StatusKind::Frozen, until, 0, u.id); break;
                    case 8: u.st.add(StatusKind::PlantRoot, until, 0, u.id); break;
                    case 9: u.st.add(StatusKind::IceRoot, until, 0, u.id); break;
                    case 10: u.st.add(StatusKind::EarthRoot, until, 0, u.id); break;
                    case 11: u.st.add(StatusKind::MetalRoot, until, 0, u.id); break;
                    case 12: u.st.add(StatusKind::Bleed, until, 100, u.id); break;
                    case 13: u.st.add(StatusKind::FreezingDamage, until, 100, u.id); break;
                    case 14: case 16: break;
                    case 17: {  // [cmp-lol] (League, screenshots of the vision looks) my three wards around me, an enemy beacon, and the nearest
                                // enemy champion hidden beside me and hit every tick: it shimmers
                        const bool first = !(test_hooks_done & 4);
                        test_hooks_done |= 4;
                        if (first) {
                            place_ward(u, u.ux() - 260, u.uy() - 120, WardId::EmberTotem), place_ward(u, u.ux() - 260, u.uy() + 140, WardId::SpiritBeacon);
                            place_ward(u, u.ux() + 120, u.uy() + 260, WardId::SkyglassEye);
                        }
                        for (Unit& o : units)
                            if (o.kind == UnitKind::Champion && o.team != u.team && o.alive) {
                                if (first) {
                                    o.x = u.x + 300 * kSub, o.y = u.y, o.order = {}, o.bot = false;
                                    Unit foe = o;
                                    place_ward(foe, u.ux() + 60, u.uy() - 300, WardId::SpiritBeacon);
                                }
                                o.order = {};
                                o.st.add(StatusKind::Invisible, until + 1'000, 0, o.id);
                                if (now_ms % 500 < 1'000 / std::int64_t(cfg.tick_hz)) deal_damage(&u, o, 1, SubElement::Physical, true, false);  // (2 a second)
                                break;
                            }
                        break;
                    }
                    default: u.magic_until = until, u.magic_sub = std::uint8_t(SubElement::Fire); break;
                }
                break;
            }
    // [U-713] test hook: EM_TEST_DEATHS=<ms>[,<monster>,<monster>] — at 4 s the first human champion stands at EM_TEST_CUES_AT (else the middle
    // of the map) and before it, in a row, still: an enemy lane minion, a small and a big jungle monster and two epic monsters (by default
    // the Ember Drake and the Great Gloom); at <ms> it kills all five at once (the client's death looks, side by side in one picture sequence)
    static const char* deaths = std::getenv("EM_TEST_DEATHS");
    static std::vector<std::uint32_t> doomed;
    if (deaths && now_ms >= 4'000 && !(test_hooks_done & 8)) {
        test_hooks_done |= 8, doomed.clear();
        Unit* me = nullptr;
        for (Unit& u : units)
            if (u.kind == UnitKind::Champion && !u.bot && u.alive && !me) me = &u;
        if (me) {
            int cx = 256, cy = 256;
            if (const char* at = std::getenv("EM_TEST_CUES_AT")) std::sscanf(at, "%d,%d", &cx, &cy);
            me->x = (cx * kCellUnits - 420) * kSub, me->y = (cy * kCellUnits + 60) * kSub, me->order = {};  // (beside the row: they fall across the picture)
            const Team foe = me->team == Team::FireNation ? Team::EarthNation : Team::FireNation;
            std::vector<std::string> epic;
            for (std::string_view rest = std::strchr(deaths, ',') ? std::strchr(deaths, ',') + 1 : ""; !rest.empty() && epic.size() < 4;) {
                const std::size_t c = rest.find(',');
                epic.emplace_back(rest.substr(0, c));
                rest = c == std::string_view::npos ? std::string_view{} : rest.substr(c + 1);
            }
            if (epic.empty()) epic = {"Ember Drake", "Great Gloom"};
            const std::int32_t y = (cy * kCellUnits - 300) * kSub;
            std::vector<Unit> row;
            Unit m;  // a melee lane minion that does not walk
            m.kind = UnitKind::Minion, m.team = foe, m.mtype = MinionType::Melee, m.body = &kMinionBody, m.name = "Minion";
            m.stats.health.base = 47'700, m.stats.attack.base = 1'200, m.stats.turn_rate.base = 600, m.stats.range = Range::Melee;
            m.hp = m.stats.health.total(), m.attack_range = 40, m.as100 = 125, m.sight = rules::kSightMinion;
            row.push_back(m);
            for (const std::string_view n : {std::string_view("Spirit Wolf"), std::string_view("Platypus Bear")}) row.push_back(make_monster(n, 0, 0));
            for (const std::string& n : epic) row.push_back(make_monster(n, 0, 0));
            for (std::size_t k = 0; k < row.size(); ++k) {
                Unit& u = row[k];
                static constexpr std::int32_t kAt[] = {0, -560, -280, 300, 620, 920, -880};  // (the minion straight ahead)
                u.x = u.home_x = (cx * kCellUnits + kAt[std::min<std::size_t>(k, 6)]) * kSub, u.y = u.home_y = y;
                u.aggressive = false, u.stats.move_speed.base = 0, u.face = dir_of(0, 1);
                doomed.push_back(spawn_unit(std::move(u)).id);
            }
        }
    }
    // [fin-world] [U-679] test hook: EM_BURN_TREES=<x>,<y>,<ms> at that time the trees within 10 cells of cell x, y show every stage in one
    // picture (everybody's map). [U-741] By columns from the left: catching (x < x0 - 5), burning, burnt down (|x - x0| <= 1), put out
    // (leafless), young (x > x0 + 5)
    static const char* burn = std::getenv("EM_BURN_TREES");
    if (int bx = 0, by = 0, bms = 0; burn && !(test_hooks_done & 4) && std::sscanf(burn, "%d,%d,%d", &bx, &by, &bms) == 3 && now_ms >= bms) {
        test_hooks_done |= 4;
        cell_public_ = true;
        int n = 0;
        for (int y = by - 10; y <= by + 10; ++y)
            for (int x = bx - 10; x <= bx + 10; ++x) {
                if (!Grid::in_bounds(x, y) || grid.at(x, y).tree() != Tree::Alive) continue;
                ++n;
                const int dx = x - bx;
                if (dx < -5) burn_cell(x, y);
                else if (dx < -1 || (dx > 1 && dx <= 5)) ignite_tree(x, y);
                else if (dx <= 1) burn_cell(x, y, true);
                if (dx > 1 && dx <= 5) {
                    Effect water;
                    water.kind = FxKind::Burst, water.sub = SubElement::Water, water.x = (x * kCellUnits + 16) * kSub, water.y = (y * kCellUnits + 16) * kSub, water.radius = 8;
                    douse_trees(water);
                } else if (dx > 5) {
                    break_cell(x, y);
                    for (CellTimer& t : cell_timers)
                        if (t.x == x && t.y == y) t.at_ms = now_ms;  // (the young tree at once)
                }
            }
        cell_public_ = false;
        std::fprintf(stderr, "EM_BURN_TREES: %d trees round cell %d,%d\n", n, bx, by);
    }
    // [U-710] test hook: EM_TEST_SPIRITS=<ms> from then on one bot champion of each team stands in the other team's fountain, kept alive and still:
    // both fountain spirits wake and keep fighting (pictures of the spirits: EM_CAM at a fountain)
    static const std::int64_t spirits_at = std::getenv("EM_TEST_SPIRITS") ? std::atoll(std::getenv("EM_TEST_SPIRITS")) : -1;
    if (spirits_at >= 0 && now_ms >= spirits_at)
        for (const Team t : {Team::FireNation, Team::EarthNation})
            for (Unit& u : units)
                if (u.kind == UnitKind::Champion && u.bot && u.alive && u.team != t) {
                    const auto [fx_, fy_] = fountain(t);
                    const Dir mid = dir_of(kMapUnits / 2 - fx_, kMapUnits / 2 - fy_);
                    u.x = (fx_ + mid.x * 330 / kOne) * kSub, u.y = (fy_ + mid.y * 330 / kOne) * kSub, u.order = {}, u.path.clear();
                    u.hp = u.stats.health.total();
                    u.face = {-mid.x, -mid.y}, u.botm.next_think_ms = now_ms + 1'000;  // (it stands looking at the fountain: its team sees the spirit)
                    break;
                }
    // [U-287] optional timing of every part (profile = true)
    using clk = std::chrono::steady_clock;
    auto t = clk::now();
    auto lap = [&](int part) {
        if (!profile) return;
        const auto n = clk::now();
        prof_ms[std::size_t(part)] = std::chrono::duration<double, std::milli>(n - t).count();
        t = n;
    };
    ++tick;
    now_ms = std::int64_t(tick * 1'000 / cfg.tick_hz);
    // [U-287] ([final-sim] half of it in the two ticks of eight that build a team's vision: a whole budget's search (~3 ms) and a vision
    // step (~2.5 ms) in one tick made the worst ticks, 7.4-8.2 ms CPU)
    {
        const std::uint64_t e16 = std::max<std::uint32_t>(1, cfg.tick_hz / 16), ph = tick % e16;
        path_budget_ = ph == e16 / 4 || ph == e16 * 3 / 4 ? kPathCellsPerTick / 2 : kPathCellsPerTick;
    }
    refresh_size_rules();               // [U-592]
    // [U-713] (EM_TEST_DEATHS: the kill, in this tick's time: its hits go out with this snapshot)
    if (deaths && (test_hooks_done & 8) && !(test_hooks_done & 16) && now_ms >= std::atoll(deaths)) {
        test_hooks_done |= 16;
        Unit* me = nullptr;
        for (Unit& u : units)
            if (u.kind == UnitKind::Champion && !u.bot && !me) me = &u;
        int n = 0;
        for (const std::uint32_t id : doomed)
            if (Unit* d = find(id); d && d->alive) apply_hit(me, *d, d->hp + 100, SubElement::Fire, false, false), ++n;
        std::fprintf(stderr, "EM_TEST_DEATHS: %d of %zu units killed at %lld ms\n", n, doomed.size(), static_cast<long long>(now_ms));
    }
    const bool was_full = sky.full_moon;
    sky = map_sky(cfg.start_ms + now_ms);
    if (sky.full_moon != was_full)  // [U-370] the full moon starts / ends: autoattack ranges change
        for (Unit& u : units)
            if (u.kind == UnitKind::Champion) recompute_stats(u);
    earth_events.clear();
    earth_event_team.clear();

    step_match();
    lap(0);
    for (Unit& u : units)
        if (u.bot && u.kind == UnitKind::Champion) step_bot(u);
        else if (u.botm.autos_off) u.auto_attack = true, u.botm.autos_off = false;  // [U-573] a player took the champion back
    lap(1);
    if (clearance_dirty && tick % 8 == 0) rebuild_collision_maps();  // [X-94]
    lap(2);
    const int budget_before = path_budget_;
    step_units();
    prof_path_cells = budget_before - path_budget_;  // [final-sim]
    if (stuck_watch) measure_stuck();                // [U-758] (the sim tool)
    lap(3);
    step_companions();  // [U-407]
    step_tethers();     // [U-456]
    if (!infections.empty()) step_infections();
    step_backfires();   // [U-672]
    step_kit();         // [U-614]
    step_dota();        // [U-614] Dota-like / Smite-like sections (dota.cpp)
    step_couriers();    // [U-657]
    step_sections();    // [fin-sections] shrines, deployables
    step_fountains();   // [U-710] the fountain spirits, or a section's own fountain (fountains.cpp)
    step_runes();
    lol_step();         // [U-589 … U-614] League section (lol.cpp)
    step_stealth();     // [sec-vision] [U-688] wards, camouflage, a skill's stealth, the vision score (stealth.cpp)
    obj_step();         // [U-689] [sec-epic] League-like objectives (lol_objectives.cpp)
    step_modes();       // [U-691][U-693] [sec-modes] League modes as systems (lol_modes.cpp, lol_arena.cpp; the economy: step_match)
    step_kicks();       // [U-614]
    lap(11);  // [final-sim]
    separate_minions();  // [U-299]
    lap(12);
    step_storms();
    step_eruptions();  // [U-638]
    if (!blade_waves.empty()) step_blade_waves();
    step_effects();
    if (!return_pads.empty()) step_return_pads();
    step_ground_marks();  // [U-603]
    lap(4);
    step_terrain();
    lap(5);
    const std::uint32_t every16 = std::max<std::uint32_t>(1, cfg.tick_hz / 16);
    if (tick % every16 == 0) step_lights();
    lap(6);
    // [U-287] vision: team 0 a quarter step after the lights, team 1 three quarters → never two big jobs in one tick ([U-695] more
    // teams: spread the same way over the step)
    for (int t = 0; t < modes.teams; ++t)
        if (tick % every16 == every16 * std::uint32_t(2 * t + 1) / std::uint32_t(2 * modes.teams)) step_vision(t);
    lap(7);
    step_senses();
    lap(8);
    step_falcons();  // [U-235]
    lap(9);

    // drop dead effects and dead non-champions (after a short corpse time)
    // [U-256][U-514] every fire skill leaves embers where it ended, however it ended. (The old afterglow was an effect that
    // made a new afterglow when it ended: the light never went out, and the effects piled up.)
    for (const Effect& e : fx) {
        if (e.dead && e.light > 0 && e.kind != FxKind::Lantern)
            add_glow(e.ux(), e.uy(), e.def && e.def->light_ms > 0 ? e.light : e.light * 3 / 4, 80,
                     e.def && e.def->light_ms > 0 ? e.def->light_ms : elements::kFireEmberMs);
        // [U-599] a skill with drop_ms leaves its thing where it ended, however it ended (not when it was picked up: `picked`)
        if (e.dead && e.def && e.def->drop_ms > 0 && e.kind != FxKind::Dropped && e.kind != FxKind::Auto && !e.picked && allows(Mech::GroundDrops)) {  // ([U-591])
            drop_thing(*e.def, e.team, e.owner, e.x, e.y, e.dir, e.sub, e.src);
            fx_pending_.back().heat = e.heat;
        }
        if (e.dead) effect_ended(e);  // [fin-kits] a projectile that splits or bounces on (kit.cpp)
    }
    std::erase_if(fx, [](const Effect& e) { return e.dead; });
    for (const Effect& p : fx_pending_) spawn_fx(p);  // [U-383] with real ids / seeds
    fx_pending_.clear();
    const std::size_t before = units.size();
    std::erase_if(units, [&](const Unit& u) {
        return !u.alive && (u.kind == UnitKind::Minion) && now_ms > u.respawn_ms;
    });
    if (units.size() != before) {
        index.clear();
        for (std::size_t i = 0; i < units.size(); ++i) index[units[i].id] = i;
    }
    for (Unit& p : units_pending_) spawn_unit(std::move(p));  // [U-614] summons
    units_pending_.clear();
    std::erase_if(waves, [&](const WaveOut& w) { return now_ms - w.ms > 2'000; });
    std::erase_if(hits, [&](const HitEvent& h) { return now_ms - h.ms > 1'000; });
    std::erase_if(wall_breaks, [&](const WallBreak& b) { return now_ms - b.ms > 1'000; });
    std::erase_if(pings, [&](const PingEvent& p) { return now_ms - p.ms > 5'000; });
    for (Unit& u : units) {
        if (u.emote != 255 && (now_ms > u.emote_until || u.moving || u.casting)) u.emote = 255;  // [U-246]
        if (u.kind == UnitKind::Champion && u.innate() == Innate::Effigy) step_effigy_pose(u);
    }
    std::erase_if(rewards, [&](const RewardEvent& r) { return now_ms - r.ms > 1'000; });
    std::erase_if(mix_events, [&](const MixEvent& m) { return now_ms - m.ms > 1'000; });  // [U-640]
    std::erase_if(mix_hits_, [&](const MixHit& h) { return now_ms - h.ms > kMixWindowMs; });
    lap(10);
}

}  // namespace em

// ================================================================ [fin-sections] sections worker
namespace em {

// [U-575] League-like summoner spells (game/skills/summoners.hpp; only where Mech::SummonerSpells is: special_allowed). Numbers grow
// with the champion's level (row base + per_level); the cost, the cooldown and the charges are paid by finish_cast as for any skill.
// a 4 s channel to the own building, lane minion or ward nearest the cursor (the Spirit Gate summoner spell; [cmp-lol] also the Ridge
// Guard's Unbound Spirit Gate item). false: nothing near the point (refused, nothing used)
bool World::spirit_gate(Unit& u, const SkillDef& d, std::int32_t tx, std::int32_t ty) {
    const Unit* best = nullptr;
    for (const Unit& o : units)
        if (o.alive && o.team == u.team && (o.is_structure() || o.kind == UnitKind::Inhibitor || (o.kind == UnitKind::Minion && !o.still && (!o.master || o.ward))) &&  // ([final-sim] not a shrine, courier or deployable)
            (!best || dist2(o.ux(), o.uy(), tx, ty) < dist2(best->ux(), best->uy(), tx, ty)))
            best = &o;
    if (!best || dist2(best->ux(), best->uy(), tx, ty) > 1'500LL * 1'500) {
        refuse(u, std::format("{}: no own building, minion or ward near the cursor", d.name));
        return false;
    }
    // (like League's: damage does not break it, crowd control and my own orders do; [sec-dota] D1: the one teleport)
    start_teleport(u, best->ux(), best->uy(), 4'000, kIntHardCC | kIntMove);
    add_feed(std::format("{} opens a spirit gate", u.name));
    return true;
}

bool World::cast_summoner(Unit& u, const SkillDef& d, Slot slot, std::int32_t tx, std::int32_t ty, std::uint32_t target) {
    const data::SummonerRow* row = data::summoner_row(d.summoner);
    if (!row || !allows(Mech::SummonerSpells)) return true;  // (not in this match: nothing happens)
    const std::int32_t lvl = std::max(1, u.level) - 1, value = row->base + row->per_level * lvl;
    Unit* t = target ? find(target) : nullptr;
    switch (Summoner(d.summoner)) {
        case Summoner::Flash: return false;  // the Blink (teleport) of cast_skill
        case Summoner::IceSeeker:  // [U-691] [sec-modes] the first cast is the bolt of cast_skill (its hit: snowball_hit), the second the Ice Dash
            if (!allows(Mech::Snowball)) return true;
            if (u.ab[std::size_t(slot)].mc.casts_used == 1) return false;
            snowball_cast(u, d, tx, ty);
            return true;
        case Summoner::Ignite:  // a burn of `value` over 5 s (a burn is dealt after defences) + 40 % less healing
            if (!t || !t->alive || t->team == u.team) return true;
            if (league_combat()) {
                if (t->kind != UnitKind::Champion) return true;
                // Five independent true-damage ticks. Refresh rather than
                // stacking two casts. Normal vision still respects stealth.
                t->ignite = {u.id, now_ms + 500, value * 100 / 5, 5};
            } else apply_cc(u.stats, u.id, *t, StatusKind::Burn, 5'000, value * 100 / 5, SubElement::Fire);
            apply_cc(u.stats, u.id, *t, StatusKind::Grievous, 5'000, 40);
            return true;
        case Summoner::Heal: {  // me and the ally nearest the cursor within its radius
            Unit* ally = nullptr;
            for (Unit& o : units)
                if (o.alive && &o != &u && o.team == u.team && o.kind == UnitKind::Champion && !o.master &&
                    dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= std::int64_t(d.radius) * d.radius &&
                    (!ally || dist2(o.ux(), o.uy(), tx, ty) < dist2(ally->ux(), ally->uy(), tx, ty)))
                    ally = &o;
            for (Unit* o : {&u, ally})
                if (o) heal(*o, value * 100, &u), o->st.add(StatusKind::Haste, now_ms + 2'000, lol_buff(&u, 30), u.id);
            return true;
        }
        case Summoner::Exhaust:  // 30 % slower, 40 % less damage dealt for 3 s
            if (!t || !t->alive || t->team == u.team) return true;
            apply_cc(u.stats, u.id, *t, StatusKind::Slow, 3'000, 30);
            add_timed_stat(*t, StatKey::DamageDealt, -4'000, false, 3'000, 1, u.id);
            return true;
        case Summoner::Barrier: {
            const std::int32_t sh = lol_given_shield(&u, value * 100);
            u.st.add(StatusKind::Shield, now_ms + 2'500, sh, u.id);
            u.shield_sub = std::uint8_t(SubElement::Earth);
            u.stat_shielding += sh / 100;
            return true;
        }
        case Summoner::Cleanse:  // every crowd control and slow off (not knock-ups or bloodbending), enemy stat debuffs too, then tenacity
            for (StatusKind k : {StatusKind::Stun, StatusKind::Root, StatusKind::Slow, StatusKind::Silence, StatusKind::Mute, StatusKind::Disarm,
                                 StatusKind::Blind, StatusKind::Charm, StatusKind::Fear, StatusKind::Terrify, StatusKind::Taunt, StatusKind::Sleep,
                                 StatusKind::Drowsy, StatusKind::Frozen, StatusKind::Burn, StatusKind::Grievous, StatusKind::Nearsight, StatusKind::Subdue})
                u.st.remove(k);
            u.ignite = {};
            u.sleep_at = 0, u.flee = {0, 0}, u.frenzy_on = 0;
            if (std::erase_if(u.tstats, [&](const Unit::TimedStat& s) { const Unit* by = find(s.source); return s.value < 0 && (!by || by->team != u.team); }))
                recompute_stats(u);
            add_timed_stat(u, StatKey::Tenacity, 6'500, false, 3'000, 1, u.id);
            return true;
        case Summoner::Ghost: {  // through units, 24 % faster at level 1 … 48 % at level 18
            const std::int32_t pct = value + std::min(24, 24 * lvl / 17);
            u.st.add(StatusKind::Haste, now_ms + d.dur_ms, lol_buff(&u, pct), u.id);
            u.ghost_until = std::max(u.ghost_until, now_ms + d.dur_ms);
            return true;
        }
        case Summoner::Teleport:
            if (!spirit_gate(u, d, tx, ty)) u.ab[std::size_t(slot)].cd_end_ms = now_ms;  // (nothing there: the spell is not used)
            else if (lol_gate_key(u, std::size_t(slot))) u.ab[std::size_t(slot)].cd_end_ms = now_ms + lol::kRidgeGateCdMs;  // [sec-roles] the Unbound Spirit Gate: 7 min
            return true;
        case Summoner::Smite: return lol_smite(u, d, slot, target, tx, ty);  // [sec-roles] [U-687] League's Smite lives in the League section (lol_jungle.cpp)
        case Summoner::Clairvoyance:  // [sec-vision] [U-693] a sight spot at the point (stealth.cpp: it sees into the bushes)
            place_ward(u, std::clamp(tx, 0, kMapUnits - 1), std::clamp(ty, 0, kMapUnits - 1), WardId::FarGlimpse);
            return true;
        case Summoner::Garrison: case Summoner::Promote: return mode_summoner(u, d, *row, tx, ty);  // [U-695] (lol_modes.cpp)
        case Summoner::Clarity:  // [U-699] base % of my max mana, per_level % of the allies' near (the row's two numbers)
            for (Unit& o : units)
                if (o.alive && o.team == u.team && o.kind == UnitKind::Champion && !o.master && o.stats.resource == ResourceKind::Mana &&
                    (&o == &u || dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= std::int64_t(d.radius) * d.radius))
                    o.res = std::min(o.res_max, o.res + std::int32_t(std::int64_t(o.res_max) * (&o == &u ? row->base : row->per_level) / 100));
            return true;
        case Summoner::None: case Summoner::Count: break;
    }
    return true;
}

// [U-575] the summoner spells a bot takes: the blink always, then one for its role (Claude idea)
std::pair<int, int> World::bot_summoner_picks(const ChampionDef& c) const {
    static constexpr Summoner kByRole[] = {Summoner::Ignite, Summoner::Heal, Summoner::Teleport, Summoner::Teleport, Summoner::Ignite, Summoner::Exhaust};
    return {summoner_special(std::uint8_t(Summoner::Flash)), summoner_special(std::uint8_t(kByRole[std::min<std::size_t>(std::size_t(c.role), 5)]))};
}

// [U-575] what the generic bot logic does not do with summoner spells (bots.cpp: the blink is an escape, the burn / chi drain are
// offensive, heal / shield / speed are used when low): the cleanse when held, the strike on a monster or minion it kills, a heal for
// a dying ally, the gate from the fountain back to the lane
bool World::bot_summoners(Unit& u) {
    if (!u.alive || u.casting || u.channel_end_ms || !allows(Mech::SummonerSpells)) return false;
    for (Slot s : {Slot::F, Slot::G}) {
        const SkillDef* d = u.skill[std::size_t(s)];
        if (!d || !d->summoner || !can_cast_now(u, s)) continue;
        const auto cast = [&](std::uint32_t target, std::int32_t x, std::int32_t y) { command(u.id, {.kind = CmdKind::Cast, .slot = std::uint8_t(s), .target = target, .x = x, .y = y}); return true; };
        switch (Summoner(d->summoner)) {
            case Summoner::Cleanse:
                if (u.st.hard_cc() || u.st.has(StatusKind::Root) || u.st.has(StatusKind::Silence)) return cast(0, u.ux(), u.uy());
                break;
            case Summoner::Smite:  // [sec-roles] [U-687] its damage now (stage, era); a great or epic monster first, a siege minion only off the jungle
                for (int pass = 0; pass < 2; ++pass)
                    for (const Unit& o : units)
                        if (o.alive && o.team != u.team && (d->hits & cat_bit(o.category())) && !o.master && !o.still &&
                            (grove_protects(&u, o) ? o.grove_owner == u.id && o.grove_ready_ms > now_ms : o.hp <= strike_damage(u, o) * 100) &&
                            edge_gap(u, o) <= d->range && visible_to(u.team, o) && (pass == 0 ? o.kind == UnitKind::Boss || o.kind == UnitKind::Monster : o.kind == UnitKind::Minion && o.mtype >= MinionType::Siege && !jungler(u)))
                            return cast(o.id, o.ux(), o.uy());
                break;
            case Summoner::Heal:
                for (const Unit& o : units)
                    if (o.alive && &o != &u && o.team == u.team && o.kind == UnitKind::Champion && o.hp * 4 < o.stats.health.total() &&
                        dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= std::int64_t(d->radius) * d->radius)
                        return cast(0, o.ux(), o.uy());
                break;
            case Summoner::Teleport: {  // home, healed, nothing more to buy: to my lane's farthest own turret
                if (!in_base(u) || u.hp * 10 < u.stats.health.total() * 9 || u.gold >= 1'000) break;
                const Unit* best = nullptr;
                const auto [hx, hy] = fountain(u.team);
                for (const Unit& o : units)
                    if (o.alive && o.team == u.team && o.kind == UnitKind::Turret && o.lane == u.botm.lane &&
                        (!best || dist2(o.ux(), o.uy(), hx, hy) > dist2(best->ux(), best->uy(), hx, hy)))
                        best = &o;
                if (best && dist2(best->ux(), best->uy(), u.ux(), u.uy()) > 4'000LL * 4'000) return cast(0, best->ux(), best->uy());
                break;
            }
            case Summoner::Clarity:  // [U-699] low on mana
                if (u.stats.resource == ResourceKind::Mana && u.res * 10 < u.res_max * 3) return cast(0, u.ux(), u.uy());
                break;
            case Summoner::Garrison:  // [U-695] an own point being taken near, or an enemy one I am taking
                for (const ModeObj& o : modes.objs)
                    if (const Unit* p = find(o.unit); p && (o.kind == ModeObjKind::Point || o.kind == ModeObjKind::Altar) && o.progress > 0 &&
                                                      dist2(o.x, o.y, u.ux(), u.uy()) < std::int64_t(d->range) * d->range &&
                                                      ((p->team == u.team && o.toward != u.team) || (p->team != u.team && o.toward == u.team)))
                        return cast(0, o.x, o.y);
                break;
            case Summoner::Promote:  // [U-695] an own minion near
                for (const Unit& o : units)
                    if (o.alive && o.kind == UnitKind::Minion && o.team == u.team && !o.still && !o.master && o.mtype != MinionType::Super &&
                        dist2(o.ux(), o.uy(), u.ux(), u.uy()) < 600LL * 600)
                        return cast(o.id, o.ux(), o.uy());
                break;
            default: break;
        }
    }
    return false;
}

}  // namespace em

namespace em {

namespace {
// [fin-sections] a skill by name: any champion's, a Q option, a special (the first one found)
const SkillDef* skill_named(std::string_view name) {
    for (const ChampionDef& c : champions())
        for (const SkillDef* s : {&c.p, &c.w, &c.e, &c.r, &c.t, &c.y, &c.q_own, &c.f_own, &c.g_own})
            if (s->kind != SkillKind::None && s->name == name) return s;
    for (const SkillDef& s : q_options())
        if (s.name == name) return &s;
    for (const SkillDef& s : specials())
        if (s.name == name) return &s;
    return nullptr;
}
}  // namespace

// [U-657] Dota-like scepter skills (game/skills/scepter_skills.hpp; the champion's own SkillDef scepter_skill first): while it carries a
// scepter, the ultimate is replaced by another skill on its key, or another skill is added on a free key (Y, else T) with the
// ultimate's rank; without the scepter the key gets back what it held. A key that holds something else now (a form, a stolen or
// borrowed skill) is left alone until it holds the ultimate again.
void World::scepter_skills(Unit& u) {
    if (u.kind != UnitKind::Champion || u.champ < 0) return;
    const ChampionDef& c = champions()[std::size_t(u.champ)];
    std::string_view name;
    bool add = false;
    std::size_t from = u.skill.size();
    for (const auto& [d, s] : {std::pair{&c.r, Slot::R}, std::pair{&c.t, Slot::T}, std::pair{&c.y, Slot::Y}})
        if (d->ultimate && name.empty())
            if (const auto [k, a] = data::scepter_of(*d); !k.empty() || from == u.skill.size()) name = k, add = a, from = std::size_t(s);
    if (from >= u.skill.size()) return;
    const SkillDef* own = own_skill(u, from);  // [final-sim] with its aspects / evolved (an ultimate aspect kept the scepter away for good)
    const SkillDef* k = name.empty() ? nullptr : skill_named(name);
    const bool want = u.scepter && allows(Mech::Scepter) && k;
    if (want && u.scepter_slot == 255) {
        std::size_t slot = from;
        if (add) {
            slot = u.skill.size();
            for (Slot s : {Slot::Y, Slot::T})
                if (slot == u.skill.size() && (!u.skill[std::size_t(s)] || u.skill[std::size_t(s)]->kind == SkillKind::None)) slot = std::size_t(s);
            if (slot == u.skill.size()) return;  // no free key: nothing to add it on
        } else if (u.skill[from] != own) {
            return;  // the key holds something else now
        }
        u.scepter_keep = u.skill[slot], u.skill[slot] = k, u.scepter_slot = std::uint8_t(slot);
    } else if (!want && u.scepter_slot != 255) {
        const std::size_t slot = u.scepter_slot;
        if (u.skill[slot] == k || !k) u.skill[slot] = u.scepter_keep;
        if (slot != from) u.ab[slot].rank = 0;  // (an added key: gone)
        u.scepter_slot = 255, u.scepter_keep = nullptr;
    }
    if (u.scepter_slot != 255 && u.scepter_slot != from) u.ab[u.scepter_slot].rank = std::uint8_t(std::max<int>(1, u.ab[from].rank));  // an added skill: the ultimate's rank
}

// [U-320] item set bonuses (core/item_sets.hpp); [U-614] Smite-like god passives: a stat for every item carried (SkillDef item_stat)
void World::section_stats(const Unit& u, Stats& s, StatPcts& pcts) const {
    if (!league_combat()) item_set_bonuses(s, pcts, u.items);
    smite_stats(u, s, pcts);  // [U-690] (sec-smite) imps, moon shards, the moon queen
    if (!allows(Mech::ItemCountStats) || u.st.has(StatusKind::Break)) return;
    const std::int32_t n = std::int32_t(std::ranges::count_if(u.items, [](std::int16_t i) { return i >= 0; }));
    for (std::size_t sl = 0; sl < u.skill.size(); ++sl)
        if (const SkillDef* k = u.skill[sl]; k && k->item_stat != StatKey::Count && (sl == 0 || k->kind == SkillKind::Passive || u.ab[sl].rank > 0))
            add_stat(s, k->item_stat, k->item_stat_value * n);
}

// every tick: the still objects of the sections (Dota-like shrines, Smite-like deployables)
void World::step_sections() {
    step_dota_world();  // [sec-dota] [U-692] the Dota-like map objects, camps, the Colossus (dota_world.cpp)
    step_shrines();
    step_deployables();
    step_smite();  // [U-690] (sec-smite) the Smite section (smite_objectives.cpp)
}

// a still object (Unit::still): no orders, no walking; pushed or pulled it is back where it was put (a courier's body: its courier moves it;
// [U-710] a fountain spirit's body: its spirit moves it and gives its orders)
void World::step_still(Unit& u) {
    if (u.still == kStillSpirit) return;
    u.order = {}, u.path.clear();
    if (u.still != 2) u.x = u.home_x, u.y = u.home_y;
}

}  // namespace em
