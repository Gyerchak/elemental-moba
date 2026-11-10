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
        if (!d) continue;
        const float x = float(f.x), y = float(f.y), rad = float(f.radius);
        if (d->no_dash && FxKind(f.kind) == FxKind::Field) {  // a no-dash area: a ring of crossed-out arrows on its edge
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

}  // namespace em
