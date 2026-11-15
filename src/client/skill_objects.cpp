// [U-614] The looks of the coreA mechanics (movement / terrain / objects): what the player sees of them on the map.
#include <algorithm>
#include <cmath>

#include "client/game_view.hpp"

namespace em {

using namespace gfx;

// the skill an effect belongs to (only champions' own skills: the effect carries its champion and slot), else nullptr
const SkillDef* GameView::fx_def(const net::NetFx& f) const {
    if (f.vchamp < 0 || std::size_t(f.vchamp) >= champions().size()) return nullptr;
    const ChampionDef& cd = champions()[std::size_t(f.vchamp)];
    const SkillDef* const list[] = {&cd.p, &cd.w, &cd.e, &cd.r, &cd.t, &cd.y, &cd.q_own, &cd.f_own, &cd.g_own};
    return list[std::min<int>(f.vslot, 8)];
}

// [U-639] the own picture of an effect (Options: own pictures on): vis.sheet, or its cast stage's own one (stageN.sheet), told apart
// by the shape the stage makes (geo, then the size nearest to the effect's)
std::string GameView::skill_sheet(const net::NetFx& f) const {
    const SkillDef* d = set_.fx_own_pictures ? fx_def(f) : nullptr;
    if (!d) return {};
    std::string_view sheet = d->vis.sheet;
    int best = 1 << 30;
    for (std::size_t i = 0; i < d->stages.size(); ++i) {
        const SkillDef::CastStage& st = d->stages[i];
        if (d->casts < 2 || st.kind == SkillKind::None || d->stage_sheet[i].empty()) continue;
        if ((st.geo != Geo::Auto ? st.geo : d->geo) != Geo(f.geo)) continue;
        const int off = std::abs((st.range ? st.range : d->range) - f.length) + std::abs((st.width ? st.width : d->width) - f.width) +
                        std::abs((st.radius ? st.radius : d->radius) - f.radius);
        if (off < best) best = off, sheet = d->stage_sheet[i];
    }
    if (sheet.empty()) return {};
    // the champion's own folder first (champions/<id>/skills/: a champion pack brings its pictures along), then the pack's skills/
    const std::string own = "champions/" + Resources::champion_id(f.vchamp) + "/skills/" + std::string(sheet);
    return res_.file(own).empty() ? "skills/" + std::string(sheet) : own;
}

SDL_Texture* GameView::skill_picture(const net::NetFx& f) {
    const std::string file = skill_sheet(f);
    if (file.empty()) return nullptr;
    const std::string key = res_.pack() + "|" + file;
    if (const auto it = skill_pics_.find(key); it != skill_pics_.end()) return it->second;  // (looked up once, not every frame)
    return skill_pics_[key] = res_.texture(file);
}

// [U-639] the skill a unit is casting now (a champion's own slots; its second form's Q … R while transformed)
const SkillDef* GameView::cast_skill(const net::NetUnit& u) const {
    if (!u.casting || u.champ < 0 || std::size_t(u.champ) >= champions().size()) return nullptr;
    const ChampionDef& cd = champions()[std::size_t(u.champ)];
    const int slot = u.casting - 1;
    if ((u.anim_flags & 1) && slot >= int(Slot::Q) && slot <= int(Slot::R) && cd.form[std::size_t(slot - int(Slot::Q))].kind != SkillKind::None)
        return &cd.form[std::size_t(slot - int(Slot::Q))];
    switch (Slot(slot)) {
        case Slot::W: return &cd.w;
        case Slot::E: return &cd.e;
        case Slot::R: return &cd.r;
        case Slot::T: return &cd.t;
        case Slot::Y: return &cd.y;
        default: return nullptr;
    }
}

// [U-639] a skill's wind-up: a cone / line swing that starts at the caster shows where it will land while it is cast (the caster faces
// its aim): the exact edge, the sweet spot and its own picture, brighter as the hit comes (League's Darkin Blade: dodge the edge)
void GameView::draw_windups(NetClient& net, double now_s) {
    windups(net, now_s, [&](const Windup& w) {
        if (SDL_Texture* pic = skill_picture(w.f))
            fill_shape_picture(r_, view_, w.s, pic, w.dx, w.dy, w.frames - 1, w.frames, with_alpha({255, 255, 255, 255}, std::uint8_t(40 + 110 * w.q)));  // (its whole look: the last frame)
        else
            fill_shape(r_, view_, w.s, with_alpha(w.col, std::uint8_t(25 + 55 * w.q)));
        outline_shape(r_, view_, w.s, with_alpha(w.col, std::uint8_t(120 + 120 * w.q)), 1.5f);
        if (!w.sweet.empty()) outline_shape(r_, view_, w.sweet, {255, 120, 230, std::uint8_t(140 + 100 * w.q)}, 1.5f);
    });
}

void GameView::windups(NetClient& net, double now_s, const std::function<void(const Windup&)>& out) {
    for (const DrawUnit& du : draw_) {
        const net::NetUnit& u = du.u;
        const SkillDef* d = u.alive ? cast_skill(u) : nullptr;
        if (!d || d->cast_ms < 150) continue;
        const SkillDef::CastStage* st = d->casts > 1 && u.cast_stage < d->stages.size() && d->stages[u.cast_stage].kind != SkillKind::None ? &d->stages[u.cast_stage] : nullptr;
        const SkillKind kind = st ? st->kind : d->kind;
        const Geo geo = st && st->geo != Geo::Auto ? st->geo : d->geo;
        if (kind != SkillKind::Cone || geo_is_poly(geo)) continue;
        const auto am = anim_mem_.find(u.id);
        const float q = am == anim_mem_.end() ? 0.f : std::clamp(float((now_s - am->second.cast_from) * 1000.0 / d->cast_ms), 0.f, 1.f);
        const float fl = std::max(1.f, std::hypot(float(u.fx), float(u.fy)));
        const Dir dir{std::int32_t(float(u.fx) / fl * float(kOne)), std::int32_t(float(u.fy) / fl * float(kOne))};
        const std::int32_t len = st && st->range ? st->range : d->range, wid = st && st->width ? st->width : d->width;
        const std::int32_t rad = st && st->radius ? st->radius : d->radius, inner = st && st->inner >= 0 ? st->inner : d->inner;
        const Shape s = fx_shape(FxKind::Cone, std::int32_t(du.x), std::int32_t(du.y), rad, wid, len, dir, Flow::Plain, 0, 0, std::uint8_t(geo), inner);
        Windup w{s, {}, d->vis.colour ? hex(d->vis.colour) : u.team == net.my_team ? Rgba{120, 190, 255, 255} : Rgba{255, 90, 70, 255}, q, {}, float(u.fx), float(u.fy),
                 std::max<int>(1, d->vis.frames)};
        net::NetFx& f = w.f;  // (the effect it will be: its picture)
        f.vchamp = std::int16_t(u.champ), f.geo = std::uint8_t(geo), f.length = std::int16_t(len), f.width = std::int16_t(wid), f.radius = std::int16_t(rad);
        f.vslot = std::uint8_t(u.casting - 1 == int(Slot::P) ? 0 : std::clamp(u.casting - 2, 1, 5));
        const std::int16_t spct = st && st->sweet_pct >= 0 ? st->sweet_pct : d->sweet_pct;
        if (spct > 0) {
            const SweetZone z = st && st->sweet_zone != SweetZone::Auto ? st->sweet_zone : d->sweet_zone;
            const int size = st && st->sweet_size > 0 ? st->sweet_size : d->sweet_size;
            w.sweet = sweet_shape(FxKind::Cone, geo, z, size, std::int32_t(du.x), std::int32_t(du.y), rad, wid, len, dir, d->sweet_from);
        }
        out(w);
    }
}

void GameView::draw_skill_objects(NetClient& net, double now_s) {
    const DrawUnit* me = me_unit();
    // ---- the walked path: my own positions, kept here (the server keeps its own); shown when one of my skills uses it
    if (me && me->u.alive) {
        if (walked_.empty() || now_s - walked_.back().t >= 0.1) walked_.push_back({now_s, me->x, me->y});
        while (!walked_.empty() && now_s - walked_.front().t > 10.5) walked_.erase(walked_.begin());
    } else {
        walked_.clear();
    }
    for (const net::NetFx& f : fx_draw_) {
        const SkillDef* d = fx_def(f);
        const float x = float(f.x), y = float(f.y), rad = float(f.radius);
        if (d && d->no_dash && FxKind(f.kind) == FxKind::Field) {  // a no-dash area: a ring of crossed-out arrows on its edge
            const Rgba c{255, 200, 120, 200};
            ground_ring(r_, view_, x, y, rad, c, 64);
            const int n = std::clamp(int(rad / 45), 6, 24);
            for (int i = 0; i < n; ++i) {
                const float a = float(i) * 6.2831853f / float(n) + float(now_s * 0.3), ca = std::cos(a), sa = std::sin(a);
                const float px = x + ca * (rad - 16), py = y + sa * (rad - 16), k = 9;
                line(r_, view_.sx(px - k), view_.sy(py - k), view_.sx(px + k), view_.sy(py + k), c);
                line(r_, view_.sx(px - k), view_.sy(py + k), view_.sx(px + k), view_.sy(py - k), c);
            }
        }
        if (w3d_) continue;  // ([U-667] the 3D world: barriers and falling things are effects3d's)
        if (FxKind(f.kind) == FxKind::Barrier) {  // a barrier: a shimmering band of its element with a bright edge
            const Rgba c = f.vcol ? hex(f.vcol) : hex(element_colour(base_element(SubElement(f.sub))));
            const Shape s = fx_shape_now(FxKind::Barrier, f.x, f.y, f.radius, f.width, f.length, {f.dx, f.dy}, Flow(f.flow), f.seed);
            fill_shape(r_, view_, s, with_alpha(c, std::uint8_t(90 + 40 * std::sin(now_s * 6.0))));
            const float dl = std::max(1.f, std::hypot(float(f.dx), float(f.dy))), side_x = -float(f.dy) / dl, side_y = float(f.dx) / dl, half = float(f.width) / 2;
            for (int h = 0; h < 3; ++h)  // standing: the top edge a little above the ground
                line(r_, view_.sx(x - side_x * half), view_.sy_h(y - side_y * half, float(10 + 20 * h)), view_.sx(x + side_x * half),
                     view_.sy_h(y + side_y * half, float(10 + 20 * h)), with_alpha(mixc(c, {255, 255, 255, 255}, 40), std::uint8_t(220 - 60 * h)));
        }
        if (FxKind(f.kind) == FxKind::Dropped && !f.armed) {  // a thing in the air: where it lands, a ring closing in as it comes
            const float q = float(f.life) / 255.f;
            const Rgba c = f.vcol ? hex(f.vcol, 220) : hex(element_colour(base_element(SubElement(f.sub))), 220);
            ground_ring(r_, view_, x, y, rad, c, 32);
            ground_ring(r_, view_, x, y, rad + (1.f - q) * 60.f, with_alpha(c, std::uint8_t(90 + 120 * q)), 32);
            ground_fill(r_, view_, x, y, rad * q, Rgba{0, 0, 0, 70}, 16);  // its shadow grows
        }
    }
    for (int slot = 0; slot < kSkillSlots && me; ++slot) {
        const SkillDef* d = skill_of(net, slot);
        if (!d || !d->path_use || d->path_ms <= 0 || walked_.size() < 2) continue;
        const double from = now_s - d->path_ms / 1000.0;
        const Rgba c = hex(element_colour(base_element(d->sub)), 110);
        if (d->path_use == 1) {  // the way a wall would rise: a dotted line
            for (std::size_t i = 1; i < walked_.size(); ++i)
                if (walked_[i - 1].t >= from && i % 2 == 0)
                    line(r_, view_.sx(walked_[i - 1].x), view_.sy(walked_[i - 1].y), view_.sx(walked_[i].x), view_.sy(walked_[i].y), c);
        } else {  // where going back takes me: a faint ring at the oldest point
            const auto it = std::ranges::find_if(walked_, [&](const WalkedPt& p) { return p.t >= from; });
            if (it != walked_.end()) {
                ground_ring(r_, view_, it->x, it->y, 34, c, 24);
                ground_fill(r_, view_, it->x, it->y, 14, with_alpha(c, 60), 12);
            }
        }
    }
}

namespace {
// a spinning thing (an axe, a disc): two crossing blades
void spinner(SDL_Renderer* r, float sx, float sy, float size, float turn, Rgba c) {
    for (int k = 0; k < 2; ++k) {
        const float a = turn + float(k) * 1.5707963f, ca = std::cos(a) * size, sa = std::sin(a) * size * 0.6f;
        line(r, sx - ca, sy - sa, sx + ca, sy + sa, c);
        line(r, sx - ca, sy - sa + 1, sx + ca, sy + sa + 1, c);
        fill_circle(r, sx + ca, sy + sa, 2.5f, c, 8);
    }
}
}  // namespace

void GameView::draw_skill_objects_over(NetClient& /*net*/, double now_s) {
    for (const net::NetFx& f : fx_draw_)  // [U-638] an eruption's burning rock in the air (its landing place is marked on the ground) ([U-667] 3D: effects3d's)
        if (!w3d_ && FxKind(f.kind) == FxKind::Burst && !f.armed && Team(f.team) == Team::Neutral && SubElement(f.sub) == SubElement::Lava) draw_lava_rock(f);
    for (const net::NetFx& f : fx_draw_)  // a falling thing: it comes down onto its landing ring
        if (!w3d_ && FxKind(f.kind) == FxKind::Dropped && !f.armed) {
            const float q = float(f.life) / 255.f;
            const Rgba c = f.vcol ? hex(f.vcol) : hex(element_colour(base_element(SubElement(f.sub))));
            spinner(r_, view_.sx(float(f.x)), view_.sy_h(float(f.y), 40.f + 260.f * (1.f - q)), view_.rx(float(std::max<int>(f.radius, 18))) * 0.8f,
                    float(now_s * 14.0), c);
        }
    for (const net::NetFx& f : fx_draw_)  // a controlled ball: a glowing sphere floating over its shadow, a ring turning round it
        if (!w3d_ && FxKind(f.kind) == FxKind::Orb) {
            const Rgba c = f.vcol ? hex(f.vcol) : hex(element_colour(base_element(SubElement(f.sub))));
            const float x = float(f.x), y = float(f.y), rad = float(std::max<int>(f.radius, 16)), bob = 46.f + 6.f * float(std::sin(now_s * 3.0));
            ground_fill(r_, view_, x, y, rad * 0.8f, Rgba{0, 0, 0, 80}, 16);
            const float sx = view_.sx(x), sy = view_.sy_h(y, bob), rr = view_.rx(rad);
            soft_disc(r_, sx, sy, rr * 1.8f, rr * 1.8f, with_alpha(c, 90), true);
            fill_circle(r_, sx, sy, rr * 0.75f, with_alpha(mixc(c, {255, 255, 255, 255}, 35), 235), 20);
            fill_circle(r_, sx - rr * 0.25f, sy - rr * 0.25f, rr * 0.25f, Rgba{255, 255, 255, 200}, 10);
            const float a = float(now_s * 2.5);
            ellipse(r_, sx, sy, rr * 1.2f, rr * 0.45f + rr * 0.2f * std::sin(a), with_alpha(c, 200), 24);
        }
    for (const DrawUnit& du : draw_)  // a held thing spins over the hand
        if (du.u.alive && (du.u.anim_flags & 32))
            spinner(r_, view_.sx(du.x + 18), view_.sy_h(du.y, 70.f), view_.rx(16.f), float(now_s * 16.0), Rgba{230, 230, 240, 255});
}

}  // namespace em
