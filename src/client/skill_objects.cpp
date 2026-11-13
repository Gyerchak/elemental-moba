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
        if (FxKind(f.kind) == FxKind::Barrier) {  // a barrier: a shimmering band of its element with a bright edge
            const Rgba c = f.vcol ? hex(f.vcol) : hex(element_colour(base_element(SubElement(f.sub))));
            const Shape s = fx_shape(FxKind::Barrier, f.x, f.y, f.radius, f.width, f.length, {f.dx, f.dy}, Flow(f.flow), f.seed, local_tick_);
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
    for (const net::NetFx& f : fx_draw_)  // [U-638] an eruption's burning rock in the air (its landing place is marked on the ground)
        if (FxKind(f.kind) == FxKind::Burst && !f.armed && Team(f.team) == Team::Neutral && SubElement(f.sub) == SubElement::Lava) draw_lava_rock(f);
    for (const net::NetFx& f : fx_draw_)  // a falling thing: it comes down onto its landing ring
        if (FxKind(f.kind) == FxKind::Dropped && !f.armed) {
            const float q = float(f.life) / 255.f;
            const Rgba c = f.vcol ? hex(f.vcol) : hex(element_colour(base_element(SubElement(f.sub))));
            spinner(r_, view_.sx(float(f.x)), view_.sy_h(float(f.y), 40.f + 260.f * (1.f - q)), view_.rx(float(std::max<int>(f.radius, 18))) * 0.8f,
                    float(now_s * 14.0), c);
        }
    for (const net::NetFx& f : fx_draw_)  // a controlled ball: a glowing sphere floating over its shadow, a ring turning round it
        if (FxKind(f.kind) == FxKind::Orb) {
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
