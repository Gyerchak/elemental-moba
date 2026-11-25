// [sec-vision] [U-688][U-693] the looks and sounds of hiding, wards and sweepers (GameView):
//   a shimmer (a hidden enemy hit: 0.6 s): its body as a see-through, wobbling ripple of the air + a sound, only where it is;
//   a silhouette (obscured: a Cloak of Mist ally outside the mist, a hidden unit near my sweeper): a dark red figure, no bars, not clickable;
//   camouflage (my team): see-through with a slow ripple at the feet, the detection radius around my own champion, and the cues over the
//   head — an enemy champion near (yellow eye), inside the radius (orange eye), seen though hidden (a red "!");
//   wards: their glow colour (core/ward_rules.hpp), arming (pulsing), disabled (grey with static sparks), my team's time left as a ring;
//   a sweeper: the seeker wisp circling its owner (red), its circle for my team.
// The units my team does not see come apart from the others (NetClient: Snapshot::veiled): nothing can click them.
#include <cmath>
#include <format>

#include "client/game_view.hpp"
#include "client/locale.hpp"
#include "core/ward_rules.hpp"

namespace em {

using namespace gfx;
using namespace net;  // (kVis…)

namespace {
bool has(const net::NetUnit& u, StatusKind k) { return ((net::status_mask(u) >> int(k)) & 1) != 0; }
}  // namespace

// the unit's own sounds of hiding: its sweeper starts, my own champion hides
void GameView::stealth_sounds(const DrawUnit& du, double now_s) {
    const net::NetUnit& u = du.u;
    const auto [it, fresh] = stealth_seen_.try_emplace(u.id);
    auto& [sweep, hidden] = it->second;
    const DrawUnit* me = me_unit();
    const auto at = [&](const char* name, float gain) {
        if (me) audio_.play_at(res_.sound(name), (du.x - me->x) * (view_.flip ? -1.f : 1.f), du.y - me->y, 1'800.f);
        else audio_.play(res_.sound(name), SoundCat::Effects, gain);
    };
    if (fresh && u.ward && me && u.team == me->u.team && (u.vis & kVisArming || !ward_def_of(u.ward)->stealth)) at("world/ward_place", 0.8f);  // my team's new ward
    if (u.sweep_r > 0 && !sweep) at("world/sweep", 0.7f);
    const bool hid = (u.vis & kVisCamo) || has(u, StatusKind::Invisible);
    if (hid && !hidden && UnitKind(u.kind) == UnitKind::Champion && u.team == (me ? me->u.team : 255)) at("world/stealth_in", 0.6f);
    sweep = u.sweep_r > 0, hidden = hid;
}

// unit_tint's part: camouflaged allies see-through, wards in their colour (grey when disabled)
void GameView::stealth_tint(const net::NetUnit& u, Rgba& tint, double now_s) const {
    if (u.vis & kVisCamo) tint.a = std::min<std::uint8_t>(tint.a, std::uint8_t(140 + 25 * std::sin(now_s * 2.5)));
    if (const WardDef* wd = ward_def_of(u.ward)) {
        const Rgba c{std::uint8_t(wd->colour >> 16), std::uint8_t(wd->colour >> 8), std::uint8_t(wd->colour), 255};
        tint = mixc(tint, c, 45);
        if (u.vis & kVisDisabled) tint = mixc(tint, {110, 110, 120, 255}, 75);
        if (u.vis & kVisArming) tint.a = std::uint8_t(150 + 100 * std::abs(std::sin(now_s * 7)));
    }
}

// the cues of a unit my team sees (draw_units, after its model): camouflage, the hiding cues, a ward, a sweeper, my hidden things
void GameView::stealth_cues(NetClient& net, const DrawUnit& du, float lift, float H, double now_s) {
    const net::NetUnit& u = du.u;
    const float z = view_.zoom, sx0 = view_.sx(du.x);
    const float rb = float(body_reach(body_by_index(u.body), u.size_pct));
    const bool mine = u.team == net.my_team;
    stealth_sounds(du, now_s);
    if (u.vis & kVisCamo) {  // a slow ripple of the air at the feet; my own champion: the detection radius
        for (int k = 0; k < 2; ++k) {
            const float f = float(std::fmod(now_s * 0.6 + k * 0.5, 1.0));
            ground_ring(r_, view_, du.x, du.y, rb + 6 + 26 * f, {190, 225, 255, std::uint8_t(150 * (1 - f))}, 28);
        }
        if (u.id == net.my_unit && u.camo_r > 0) ground_ring(r_, view_, du.x, du.y, float(u.camo_r), {170, 210, 255, 90}, 64);
    }
    if (mine && (u.vis & (kVisNear | kVisSpotted | kVisExposed))) {  // the cues over the head (only my team gets them)
        const float cy = view_.sy_h(du.y, lift + H + 34);
        if (u.vis & kVisExposed) {
            text(r_, sx0 - 4 * z, cy - 8 * z, "!", {255, 70, 60, 255}, 2.f);
        } else {
            const Rgba c = (u.vis & kVisSpotted) ? Rgba{255, 150, 50, 240} : Rgba{255, 225, 80, 220};
            ellipse(r_, sx0, cy, 9 * z + 2, 5 * z + 1, c, 16);
            fill_circle(r_, sx0, cy, 2.5f * z + 1, c, 8);
        }
    }
    if (const WardDef* wd = ward_def_of(u.ward)) {
        const Rgba c{std::uint8_t(wd->colour >> 16), std::uint8_t(wd->colour >> 8), std::uint8_t(wd->colour), 255};
        const float ph = float(std::fmod(now_s, 1.6) / 1.6);
        if (!wd->stealth || mine)  // a seen beacon pulses for everybody; my team sees its own hidden wards glow
            soft_disc(r_, view_.sx(du.x), view_.sy(du.y), view_.rx(rb + 20), view_.ry(rb + 20), with_alpha(c, std::uint8_t(60 + 40 * std::sin(now_s * 3))), true);
        if (!wd->stealth) ground_ring(r_, view_, du.x, du.y, rb + 10 + 30 * ph, with_alpha(c, std::uint8_t(200 * (1 - ph))), 32);
        if (mine && u.ward_left_s != 0xffff && wd->life_ms > 0) {  // its time left: a ring that empties
            const float full = float(std::max(wd->life_ms, wd->life_lv18_ms)) / 1'000.f, q = std::clamp(float(u.ward_left_s) / full, 0.f, 1.f);
            const int seg = 36, on = int(std::lround(q * seg));
            for (int k = 0; k < on; ++k) {
                const float a0 = -1.5708f + 6.2832f * float(k) / seg, a1 = -1.5708f + 6.2832f * float(k + 1) / seg, rr = rb + 14;
                line(r_, view_.sx(du.x + std::cos(a0) * rr), view_.sy(du.y + std::sin(a0) * rr), view_.sx(du.x + std::cos(a1) * rr), view_.sy(du.y + std::sin(a1) * rr), with_alpha(c, 220));
            }
        }
        if (u.vis & kVisDisabled)  // static sparks
            for (int k = 0; k < 5; ++k) {
                const float a = float(std::fmod(now_s * 13.0 + k * 1.7, 6.2832)), r0 = rb * 0.4f, r1 = rb + 8 + 6 * std::sin(float(now_s) * 20 + float(k));
                line(r_, view_.sx(du.x + std::cos(a) * r0), view_.sy_h(du.y + std::sin(a) * r0, lift + H * 0.6f), view_.sx(du.x + std::cos(a + 0.4f) * r1),
                     view_.sy_h(du.y + std::sin(a + 0.4f) * r1, lift + H * 0.3f), {255, 80, 70, 230});
            }
    }
    if (UnitKind(u.kind) == UnitKind::Minion && !u.ward && u.team != net.my_team && has(u, StatusKind::Revealed))  // a hidden thing of theirs shown: red edge
        ground_ring(r_, view_, du.x, du.y, rb + 8, {255, 60, 50, 230}, 24);
    if (UnitKind(u.kind) == UnitKind::Minion && mine && has(u, StatusKind::Invisible) && !u.ward)  // my team's hidden snares: a faint ring
        ground_ring(r_, view_, du.x, du.y, rb + 8, {200, 255, 200, 120}, 24);
    if (u.sweep_r > 0) {  // the seeker wisp circles its owner; my team sees its circle
        if (mine) ground_ring(r_, view_, du.x, du.y, float(u.sweep_r), {255, 110, 90, 110}, 72);
        if (r3d_ && !set_.dev_mode) {
            r3d::Effects& fx = r3d_->effects();
            const float a = float(std::fmod(now_s * 2.2, 6.2832)), gy = r3d_->terrain().height(du.x, du.y);
            const r3d::Vec3 at{du.x + std::cos(a) * (rb + 40), gy + lift + H + 30 + 6 * std::sin(float(now_s) * 5), du.y + std::sin(a) * (rb + 40)};
            fx.group(at);
            fx.sprite({.at = at, .size = 26, .col = {255, 70, 50, 120}, .shape = r3d::FxShape::Glow, .blend = r3d::FxBlend::Add});
            fx.sprite({.at = at, .size = 7, .col = {255, 200, 170, 240}, .shape = r3d::FxShape::Disc, .blend = r3d::FxBlend::Add});
        }
    }
}

// the units my team does not see but gets: a shimmer (with its sound, once) or a silhouette
void GameView::draw_veiled(NetClient& net, double now_s) {
    const View keep = view_;
    {  // my team's wards: one gone with time left was broken (its sound where it stood)
        std::unordered_map<std::uint32_t, std::array<float, 3>> now;
        for (const DrawUnit& d : draw_)
            if (d.u.ward && d.u.team == net.my_team) now[d.u.id] = {d.x, d.y, float(d.u.ward_left_s)};
        for (const auto& [id, w] : my_wards_)
            if (!now.contains(id) && w[2] > 2.f)
                if (const DrawUnit* me = me_unit()) audio_.play_at(res_.sound("world/ward_break"), (w[0] - me->x) * (view_.flip ? -1.f : 1.f), w[1] - me->y, 2'500.f);
        my_wards_ = std::move(now);
    }
    for (const net::NetUnit& u : net.cur.veiled) {
        const DrawUnit du{u, float(u.x), float(u.y)};
        if (cam3d_.on) {
            if (camera_hides(net, du)) continue;
            const WorldPt fp = cam3d_.project(du.x, du.y, 0);
            if (!fp.ok) continue;
            view_.cx = du.x, view_.cy = du.y, view_.zoom = fp.s, view_.sw = fp.x * 2, view_.sh = fp.y * 2;
            view_.gy = fp.flat, view_.hz = std::max(0.35f, std::sqrt(std::max(0.f, 1.f - fp.flat * fp.flat)));
        }
        const bool shimmer = (u.vis & kVisShimmer) != 0;
        AnimMem& am = anim_mem_[u.id];
        if (u.walk != am.walk) am.walk = u.walk, am.moved = now_s;
        double& heard = shimmer_heard_[u.id];
        if (shimmer && now_s - heard > 0.7) {  // its sound where it is (every hit that renews it, at most every 0.7 s)
            if (const DrawUnit* me = me_unit()) audio_.play_at(res_.sound("world/shimmer"), (du.x - me->x) * (view_.flip ? -1.f : 1.f), du.y - me->y, 2'200.f);
            else audio_.play(res_.sound("world/shimmer"), SoundCat::Effects, 0.7f);
        }
        if (shimmer) heard = now_s;
        const float w = shimmer ? 0.5f + 0.5f * float(std::sin(now_s * 38)) : 0.f;
        const Rgba tint = shimmer ? Rgba{200, 235, 255, std::uint8_t(60 + 60 * w)} : Rgba{110, 20, 28, 165};
        const float size = float(u.model_pct) / 100.f * (shimmer ? 1.f + 0.03f * w : 1.f);
        unit3d(du, anim_key(u, anim_of(u), am, now_s), am, 0, shimmer ? 4.f * (w - 0.5f) : 0.f, tint, false, size, 0, std::string(), now_s);
        const float rb = float(body_reach(body_by_index(u.body), u.size_pct));
        if (shimmer) {  // the air ripples outward round it
            for (int k = 0; k < 3; ++k) {
                const float f = float(std::fmod(now_s * 2.4 + k / 3.0, 1.0));
                ground_ring(r_, view_, du.x, du.y, rb + 4 + 40 * f, {210, 240, 255, std::uint8_t(170 * (1 - f))}, 32);
            }
            if (r3d_ && !set_.dev_mode) {
                r3d::Effects& fx = r3d_->effects();
                const float gy = r3d_->terrain().height(du.x, du.y), hh = unit_height(u) * size;
                fx.group({du.x, gy + hh * 0.5f, du.y});
                fx.sprite({.at = {du.x, gy + hh * 0.5f, du.y}, .size = rb + hh * 0.45f, .col = {200, 235, 255, std::uint8_t(40 + 40 * w)}, .shape = r3d::FxShape::Ring,
                           .blend = r3d::FxBlend::Add, .param = 200});
            }
        } else {
            ground_ring(r_, view_, du.x, du.y, rb + 6, {200, 40, 50, 170}, 24);
        }
    }
    view_ = keep;
}

}  // namespace em
