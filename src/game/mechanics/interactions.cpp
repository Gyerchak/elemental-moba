// Interactions between skills, elements and terrain — the base rules other content builds on.
#include <algorithm>

#include "game/world.hpp"

namespace em {

// [X-58] lightning on water: every cell of the connected shallow water
void flood_water(const Grid& g, int sx, int sy, std::vector<std::uint8_t>& mark, std::vector<std::pair<int, int>>& cells) {
    if (!Grid::in_bounds(sx, sy) || g.at(sx, sy).surface() != Surface::Water) return;
    std::vector<std::pair<int, int>> stack{{sx, sy}};
    mark[std::size_t(sy) * kGridSize + std::size_t(sx)] = 1;
    while (!stack.empty() && cells.size() < 6'000) {
        const auto [x, y] = stack.back();
        stack.pop_back();
        cells.push_back({x, y});
        for (auto [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const int nx = x + dx, ny = y + dy;
            if (!Grid::in_bounds(nx, ny)) continue;
            auto& m = mark[std::size_t(ny) * kGridSize + std::size_t(nx)];
            if (m || g.at(nx, ny).surface() != Surface::Water) continue;
            m = 1;
            stack.push_back({nx, ny});
        }
    }
}

std::vector<Unit*> World::in_linked_water(const Unit& o, Team not_of) {
    std::vector<Unit*> out;
    const int cx = o.ux() / kCellUnits, cy = o.uy() / kCellUnits;
    if (!Grid::in_bounds(cx, cy) || grid.at(cx, cy).surface() != Surface::Water) return out;
    std::vector<std::uint8_t> mark(std::size_t(kGridSize) * kGridSize, 0);
    std::vector<std::pair<int, int>> cells;
    flood_water(grid, cx, cy, mark, cells);
    for (Unit& w : units)
        if (w.alive && w.team != not_of && w.id != o.id && !w.flying() && mark[std::size_t(w.uy() / kCellUnits) * kGridSize + std::size_t(w.ux() / kCellUnits)])
            out.push_back(&w);
    return out;
}

namespace {
[[nodiscard]] bool moving_fx(const Effect& x) { return x.kind == FxKind::Bolt || x.kind == FxKind::Wave; }
[[nodiscard]] bool zone_fx(const Effect& x) { return x.kind == FxKind::Field || x.kind == FxKind::Tornado || x.kind == FxKind::Burst; }
// [U-352] a thrown rock: a lifted stone flying, an earth / metal bolt
[[nodiscard]] bool thrown_rock(const Effect& x) {
    return (x.kind == FxKind::Boulder && (x.vx != 0 || x.vy != 0)) || (x.kind == FxKind::Bolt && (x.sub == SubElement::Earth || x.sub == SubElement::Metal));
}
[[nodiscard]] bool is_avatar(const Unit& u) { return u.kind == UnitKind::Champion && champions()[std::size_t(u.champ)].avatar; }  // ([U-07] dark ones too)
}  // namespace

// Skill vs skill [U-640] (core/combos.hpp): enemies clash (kClashRules), own / ally skills combine (mix_meet), and
// [U-27] a 2nd earthbender pushes a raised boulder. Called for every moving effect, every tick.
void World::effect_interactions(Effect& e, std::size_t i) {
    // [U-508] a dash is the body moving, not a thrown skill: it neither clashes with nor is stopped by skills
    if (e.dash) return;
    const Shape me = shape_of(e);
    for (std::size_t j = 0; j < fx.size() && !e.dead; ++j) {
        if (j == i) continue;
        Effect& o = fx[j];
        if (o.dead || o.kind == FxKind::Steam || o.kind == FxKind::Auto || o.kind == FxKind::TowerShot || o.kind == FxKind::Dropped || o.kind == FxKind::Barrier || o.kind == FxKind::Orb) continue;  // ([U-599][U-614])
        if (o.dash) continue;
        if (!touches(me, shape_of(o))) continue;
        if (o.team != e.team) {  // [U-640] two moving enemy skills clash ([U-241] fire, [U-352] thrown rocks, [U-17][U-20] blocks)
            if ((moving_fx(e) || thrown_rock(e)) && (moving_fx(o) || thrown_rock(o))) mix_clash(e, o);
            continue;
        }
        if (o.kind == FxKind::Boulder && o.vx == 0 && o.vy == 0 && base_element(e.sub) == Element::Earth && e.kind == FxKind::Bolt) {
            // [U-27] a second earthbender pushes the raised stone
            o.dir = e.dir;
            const std::int32_t sp = 1'100 * kSub / std::int32_t(cfg.tick_hz);
            o.vx = e.dir.x * sp / kOne;
            o.vy = e.dir.y * sp / kOne;
            o.end_ms = now_ms + 5'000;
            e.dead = true;
            continue;
        }
        // [U-640] touch: a moving skill passes through an own / ally skill's area
        if (zone_fx(o) && (moving_fx(e) || e.kind == FxKind::Tornado)) mix_meet(e, o, o.ux(), o.uy());
    }
}

// [U-640] enemy skills meet: strength = damage × edge; the stronger goes on with what is left, the weaker is gone
void World::mix_clash(Effect& a, Effect& b) {
    bool swapped = false;
    const ClashRule* r = clash_rule(a.sub, b.sub, &swapped);
    if (!r) return;  // they pass each other
    const std::int64_t sa = std::int64_t(std::max(0, a.damage)) * (swapped ? r->edge_b : r->edge_a);
    const std::int64_t sb = std::int64_t(std::max(0, b.damage)) * (swapped ? r->edge_a : r->edge_b);
    Effect& strong = sa >= sb ? a : b;
    Effect& weak = sa >= sb ? b : a;
    const std::int32_t left = clash_left_pct(std::max(sa, sb), std::min(sa, sb));
    weak.dead = true;
    if (left <= 0) strong.dead = true;
    else {
        strong.radius = std::max(8, strong.radius * left / 100), strong.base_radius = std::max(8, strong.base_radius * left / 100);
        strong.width = std::max(16, strong.width * left / 100), strong.base_width = std::max(16, strong.base_width * left / 100);
        strong.damage = strong.damage * left / 100;
    }
    const std::int32_t x = (a.ux() + b.ux()) / 2, y = (a.uy() + b.uy()) / 2;
    static constexpr CloudKind kPuff[] = {CloudKind::Steam, CloudKind::Steam, CloudKind::Steam, CloudKind::Sand, CloudKind::Snow, CloudKind::Smoke};
    if (r->puff != MixGround::None && r->puff != MixGround::Lava) add_cloud(kPuff[std::size_t(r->puff)], x, y, kClashPuffRadius, kClashPuffMs);
    mix_events.push_back({x, y, now_ms, 2, -1, std::uint8_t(r - kClashRules), MixLevel::Minimal, std::uint8_t(std::max(0, left)), MixFx::None, Team::Neutral});
}

// [U-640] own / ally skills a and b meet at x, y. The rule: the champions' own (a's caster, then b's), then the table.
// b may be a copy of a skill that is gone (it hit the same target earlier): what changes on it is not kept.
bool World::mix_meet(Effect& a, Effect& b, std::int32_t x, std::int32_t y) {
    if ((a.mix && a.mix == b.mix) || a.ally || b.ally || a.team != b.team) return false;
    Unit* ua = find(a.owner);
    Unit* ub = find(b.owner);
    if (!ua || !ub) return false;
    const bool own = a.owner == b.owner;
    if (own && (a.def == b.def || !is_avatar(*ua))) return false;  // own skills combine only for Avatars and Dark Avatars
    const std::uint8_t who = own ? kMixOwn : kMixAlly;
    const auto fits = [&](const MixPart& p, const Effect& x, const Unit& rule_owner) {
        switch (p.by) {
            case MixBy::Element: case MixBy::Sub: return part_fits_sub(p, x.sub);
            case MixBy::Kind: return x.def && x.def->kind == SkillKind(p.value);
            case MixBy::Skill: return x.def && x.def->name == p.skill;
            case MixBy::Key: return x.def && x.owner == rule_owner.id && p.value < rule_owner.skill.size() && x.def == rule_owner.skill[p.value];
            case MixBy::None: return false;
        }
        return false;
    };
    // the skills a 3-part rule may use: a, b and the living members of both combinations
    std::vector<const Effect*> pool{&a, &b};
    for (const Effect& f : fx)
        if (!f.dead && f.mix && (f.mix == a.mix || f.mix == b.mix) && &f != &a && &f != &b) pool.push_back(&f);
    const auto rule_fits = [&](const MixRule& r, const Unit& rule_owner) {
        if (!(r.who & who)) return false;
        const int n = r.nparts();
        if (n == 2) return (fits(r.parts[0], a, rule_owner) && fits(r.parts[1], b, rule_owner)) || (fits(r.parts[0], b, rule_owner) && fits(r.parts[1], a, rule_owner));
        if (n != 3 || std::ranges::any_of(pool, [&](const Effect* f) { return f->mix_rule == &r; })) return false;  // (a 3-part rule: once per combination)
        for (std::size_t i0 = 0; i0 < pool.size(); ++i0)  // three different skills, a or b among them
            for (std::size_t i1 = 0; i1 < pool.size(); ++i1)
                for (std::size_t i2 = 0; i2 < pool.size(); ++i2)
                    if (i0 != i1 && i1 != i2 && i0 != i2 && (i0 < 2 || i1 < 2 || i2 < 2) && fits(r.parts[0], *pool[i0], rule_owner) &&
                        fits(r.parts[1], *pool[i1], rule_owner) && fits(r.parts[2], *pool[i2], rule_owner))
                        return true;
        return false;
    };
    const MixRule* rule = nullptr;
    const ChampionDef::Combo* own_rule = nullptr;
    Unit* rule_owner = nullptr;
    int champ = -1, index = 0;
    for (Unit* u : {ua, own ? nullptr : ub}) {
        if (rule || !u || u->kind != UnitKind::Champion) continue;
        const ChampionDef& cd = champions()[std::size_t(u->champ)];
        for (std::size_t c = 0; c < cd.combos.size() && !rule; ++c)
            if (cd.combos[c].meets() && rule_fits(cd.combos[c].meet, *u))
                rule = &cd.combos[c].meet, own_rule = &cd.combos[c], rule_owner = u, champ = u->champ, index = int(c);
    }
    if (!rule)
        if (const MixRule* t = table_rule(a.sub, b.sub); t && (t->who & who)) rule = t, index = int(t - kMixRules);
    if (!rule) return false;
    // the generic effect: the rule's own, else the element pair's
    MixFx fxk = rule->fx;
    if (fxk == MixFx::None)
        if (const MixRule* t = table_rule(a.sub, b.sub)) fxk = t->fx;
    // join: one id, abilities counted together, the highest level
    const std::uint32_t id = a.mix ? a.mix : b.mix ? b.mix : next_mix_++;
    const int n = std::min<int>(kMixMax, (a.mix ? a.mix_n : 1) + (b.mix ? b.mix_n : 1));
    const MixLevel lv = std::max({a.mix ? a.mix_lv : MixLevel::Minimal, b.mix ? b.mix_lv : MixLevel::Minimal, rule->level});
    const std::uint32_t old_a = a.mix, old_b = b.mix;
    for (Effect& f : fx)
        if (f.mix && (f.mix == old_a || f.mix == old_b)) f.mix = id, f.mix_n = std::uint8_t(n), f.mix_lv = lv;
    for (MixHit& h : mix_hits_)
        if (h.mix && (h.mix == old_a || h.mix == old_b)) h.mix = id, h.mix_n = std::uint8_t(n), h.mix_lv = lv;
    const MixFxDef& f = kMixFx[std::size_t(fxk)];
    for (Effect* s : {&a, &b}) {
        s->mix = id, s->mix_n = std::uint8_t(n), s->mix_lv = lv, s->mix_fx = fxk, s->mix_rule = rule;
        const Element was = base_element(s->sub);
        if (f.grow != Element::None && was == f.grow && f.grow_pct) {  // (fire fed by air: bigger)
            s->radius = s->radius * (100 + f.grow_pct) / 100, s->base_radius = s->base_radius * (100 + f.grow_pct) / 100;
            s->width = s->width * (100 + f.grow_pct) / 100, s->base_width = s->base_width * (100 + f.grow_pct) / 100;
        }
        if (f.turn_from != Element::None && was == f.turn_from && s->sub != f.turn_to) {  // (the air catches fire, the water freezes)
            if (f.turn_to == SubElement::Ice || f.turn_to == SubElement::Steam) s->damage = state_change_nerf(s->damage);  // [U-28]
            s->sub = f.turn_to, s->flow = flow_of(s->sub);
            if (fire_family(s->sub)) s->light = std::max(s->light, std::int32_t(kFireLightRadius));
        }
        if (f.feeds && s->group && zone_fx(*s) && s->feeds < kMixMax - 1) {  // [U-135] group bending: the zone grows
            ++s->feeds;
            s->radius = s->radius * (100 + 25 * s->feeds) / (100 + 25 * (s->feeds - 1));
            s->base_radius = s->base_radius * (100 + 25 * s->feeds) / (100 + 25 * (s->feeds - 1));
            s->end_ms += 1'000;
            if (s->travel_left > 0) s->travel_left += 200 * kSub;
        }
    }
    if (f.ground != MixGround::None) {  // left where they meet, the zone's size
        const std::int32_t r = std::clamp(std::max(zone_fx(b) ? b.radius : 0, zone_fx(a) ? a.radius : 0), 80, 400);
        if (f.ground == MixGround::Lava) lava_pool(x, y, r * 2 / 3, std::int32_t(f.ground_ms), a.owner);  // [X-56] ([U-658] it burns as a's maker's)
        else add_cloud(f.ground == MixGround::Steam ? CloudKind::Steam : f.ground == MixGround::Sand ? CloudKind::Sand : f.ground == MixGround::Snow ? CloudKind::Snow : CloudKind::Smoke,
                       x, y, r, f.ground_ms);  // [X-57]
    }
    const bool unique = own_rule && own_rule->skill.kind != SkillKind::None;
    if (unique) {  // the unique outcome: cast by the rule's champion where they meet (after the effect loop), maybe instead of them
        const Effect& mine = a.owner == rule_owner->id ? a : b;
        const std::size_t sl = slot_of(*rule_owner, mine.def);
        const Effect& mover = moving_fx(a) || !moving_fx(b) ? a : b;
        mix_outs_.push_back({rule_owner->id, &own_rule->skill, std::uint8_t(sl < rule_owner->skill.size() && sl > 0 ? sl : 1), x, y, mover.dir});
        if (rule->outcome == 1) a.dead = b.dead = true;
    }
    mix_events.push_back({x, y, now_ms, std::uint8_t(unique ? 1 : 0), std::int8_t(champ), std::uint8_t(index), lv, std::uint8_t(n), fxk, a.team});
    return true;
}

// [U-640] same target: e hits the enemy o; skills of e's team that hit o within kMixWindowMs meet e (a skill that is gone
// takes part as it was when it hit). Champions, monsters and bosses only (not minion waves, not buildings).
void World::mix_same_target(Effect& e, const Unit& o) {
    if (!e.def || e.ally || e.auto_shot || o.team == e.team || !(o.kind == UnitKind::Champion || o.kind == UnitKind::Monster || o.kind == UnitKind::Boss)) return;
    for (std::size_t k = 0; k < mix_hits_.size() && !e.dead; ++k) {
        MixHit& h = mix_hits_[k];
        if (h.unit != o.id || h.fx == e.id || h.team != e.team || now_ms - h.ms > kMixWindowMs || (h.mix && h.mix == e.mix)) continue;
        Effect* alive = nullptr;
        for (Effect& f : fx)
            if (f.id == h.fx && !f.dead) alive = &f;
        if (alive) {
            mix_meet(e, *alive, o.ux(), o.uy());
            continue;
        }
        Effect gone;
        gone.id = h.fx, gone.owner = h.owner, gone.team = h.team, gone.def = h.def, gone.sub = h.sub, gone.kind = FxKind::Bolt;
        gone.mix = h.mix, gone.mix_n = h.mix_n, gone.mix_lv = h.mix_lv, gone.mix_rule = h.mix_rule;
        if (mix_meet(e, gone, o.ux(), o.uy())) h.mix = e.mix, h.mix_n = e.mix_n, h.mix_lv = e.mix_lv, h.mix_rule = e.mix_rule;
    }
    if (e.dead) return;
    const auto it = std::ranges::find_if(mix_hits_, [&](const MixHit& h) { return h.unit == o.id && h.fx == e.id; });
    MixHit& h = it != mix_hits_.end() ? *it : mix_hits_.emplace_back();
    h = {o.id, e.id, e.owner, e.team, e.def, e.sub, now_ms, e.mix, e.mix_n, e.mix_lv, e.mix_rule};
}

}  // namespace em
