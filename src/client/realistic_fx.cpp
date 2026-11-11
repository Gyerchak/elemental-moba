// [U-556] The Realistic look of the elements (Options, Effects: top level). Only what is drawn changes: the hits stay exactly the game's.
// Water: white foam on blue, droplets, ripples, spinning rings. Ice: faceted crystals that rise and shatter, frost on the ground.
// Fire: tongues of flame by its heat, sparks, smoke. Earth: rock shards, dust. Air: spirals of wind. Lightning: forks that change every frame.
#include <algorithm>
#include <array>
#include <cmath>

#include "client/game_view.hpp"
#include "core/elements.hpp"

namespace em {

using namespace gfx;

namespace {
constexpr float kTau = 6.2831853f;
[[nodiscard]] float rnd01(std::uint32_t a, std::uint32_t b) {
    std::uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u) * 2246822519u;
    h ^= h >> 15, h *= 3266489917u, h ^= h >> 13;
    return float(h & 0xFFFFFF) / 16777215.f;
}
[[nodiscard]] SDL_FColor fc(Rgba c) { return {float(c.r) / 255.f, float(c.g) / 255.f, float(c.b) / 255.f, float(c.a) / 255.f}; }
void quad(SDL_Renderer* r, SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_FPoint d, Rgba ca, Rgba cb, Rgba cc, Rgba cd) {
    const SDL_Vertex v[4] = {{a, fc(ca), {}}, {b, fc(cb), {}}, {c, fc(cc), {}}, {d, fc(cd), {}}};
    static constexpr int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(r, nullptr, v, 4, idx, 6);
}
void tri(SDL_Renderer* r, SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, Rgba ca, Rgba cb, Rgba cc) {
    const SDL_Vertex v[3] = {{a, fc(ca), {}}, {b, fc(cb), {}}, {c, fc(cc), {}}};
    SDL_RenderGeometry(r, nullptr, v, 3, nullptr, 0);
}
}  // namespace

GameView::WorldPt GameView::world_pt(float x, float y, float h) const {
    if (h > 0) h += fx_raise_;  // [U-632] (things on the ground stay there)
    if (cam3d_.on && !ground_pass_) return cam3d_.project(x, y, h);
    return {view_.sx(x), view_.sy_h(y, h), view_.zoom, view_.gy, true};
}

// [U-632] A projectile leaves the hand, not the feet: the server's point stays (hits do not change), the picture starts at the
// caster's hand height and a little in front of it, and glides to its usual flight height over its first 250 units.
// The caster is the nearest unit of its team where it was first seen (the NetFx does not say who threw it).
net::NetFx GameView::from_hand(const net::NetFx& f, float flight_h) {
    fx_raise_ = 0;
    const FxKind k = FxKind(f.kind);
    if (k != FxKind::Bolt && k != FxKind::Auto && k != FxKind::TowerShot) return f;
    auto it = fx_start_.find(f.id);
    if (it == fx_start_.end()) {
        if (fx_start_.size() > 2'000) fx_start_.clear();
        const DrawUnit* by = nullptr;
        float best = 400.f * 400.f;
        for (const DrawUnit& d : draw_)
            if (d.u.alive && d.u.team == f.team)
                if (const float dd = (d.x - float(f.x)) * (d.x - float(f.x)) + (d.y - float(f.y)) * (d.y - float(f.y)); dd < best) best = dd, by = &d;
        FxStart st{float(f.x), float(f.y), flight_h, 0, 0, 0};
        if (by) {
            const Hand h = hand_.contains(by->u.id) ? hand_[by->u.id] : Hand{};
            st = {by->x, by->y, h.up, h.fwd, float(by->u.fx) / kOne, float(by->u.fy) / kOne};
        }
        it = fx_start_.emplace(f.id, st).first;
    }
    const FxStart& st = it->second;
    const float d = std::hypot(float(f.x) - st.x, float(f.y) - st.y);
    float q = std::clamp(1.f - d / 250.f, 0.f, 1.f);
    q = q * q * (3 - 2 * q);
    fx_raise_ = (st.up - flight_h) * q;
    net::NetFx o = f;
    o.x = std::int32_t(float(f.x) + st.fx * st.fwd * q), o.y = std::int32_t(float(f.y) + st.fy * st.fwd * q);
    return o;
}

// a ball of light, or of mist, seen from anywhere
void GameView::real_puff(float x, float y, float h, float rad, Rgba c, bool add) {
    const WorldPt p = world_pt(x, y, h);
    if (p.ok) soft_disc(r_, p.x, p.y, rad * p.s, rad * p.s, c, add);
}
// a flat ring or disc lying on the ground
void GameView::real_ground(float x, float y, float rad, Rgba c, bool add) {
    const WorldPt p = world_pt(x, y, 0);
    if (p.ok) soft_disc(r_, p.x, p.y, rad * p.s, rad * p.s * p.flat, c, add);
}
void GameView::real_ripple(float x, float y, float rad, Rgba c) {
    const WorldPt p = world_pt(x, y, 0);
    if (p.ok) ellipse(r_, p.x, p.y, rad * p.s, rad * p.s * p.flat, c, 48);
}

// One crystal or rock: a pointed prism with a lit side and a dark side, rising from the ground, leaning.
void GameView::real_shard(float x, float y, float height, float width, float lean_x, float lean_y, Rgba lit, Rgba dark, Rgba edge) {
    const WorldPt b0 = world_pt(x - width, y, 0), b1 = world_pt(x, y + width * 0.4f, 0), b2 = world_pt(x + width, y, 0);
    const WorldPt m0 = world_pt(x - width * 0.72f + lean_x * 0.6f, y + lean_y * 0.6f, height * 0.62f), m1 = world_pt(x + lean_x * 0.6f, y + width * 0.3f + lean_y * 0.6f, height * 0.62f),
                  m2 = world_pt(x + width * 0.72f + lean_x * 0.6f, y + lean_y * 0.6f, height * 0.62f);
    const WorldPt top = world_pt(x + lean_x, y + lean_y, height);
    if (!b0.ok || !b1.ok || !b2.ok || !top.ok || !m0.ok || !m1.ok || !m2.ok) return;
    const SDL_FPoint B0{b0.x, b0.y}, B1{b1.x, b1.y}, B2{b2.x, b2.y}, M0{m0.x, m0.y}, M1{m1.x, m1.y}, M2{m2.x, m2.y}, T{top.x, top.y};
    const Rgba white = with_alpha(mixc(lit, {255, 255, 255, 255}, 55), lit.a);
    quad(r_, B0, B1, M1, M0, dark, dark, lit, lit);
    quad(r_, B1, B2, M2, M1, lit, mixc(lit, dark, 40), white, white);
    tri(r_, M0, M1, T, lit, white, white);
    tri(r_, M1, M2, T, white, lit, white);
    line(r_, M1.x, M1.y, T.x, T.y, edge);
    line(r_, B1.x, B1.y, M1.x, M1.y, edge);
}

void GameView::draw_real(const net::NetFx& f, Rgba col, double now_s) {
    if (drawn_fx()) {  // [U-558] the drawn look instead of the soft one
        draw_drawn(f, col, now_s);
        return;
    }
    const FxKind k = FxKind(f.kind);
    const SubElement sub = SubElement(f.sub);
    const Element el = base_element(sub);
    const float x = float(f.x), y = float(f.y);
    auto [bi, fresh] = fx_born_.try_emplace(f.id, now_s);
    const float age = float(now_s - bi->second);
    const float life = float(f.life) / 255.f;
    const float dl = std::max(1.f, std::hypot(float(f.dx), float(f.dy)));
    const float dirx = float(f.dx) / dl, diry = float(f.dy) / dl;
    const float R = float(std::max<int>({f.radius, f.width / 2, 12}));
    const std::uint32_t seed = f.seed + f.id * 31u;
    const bool moving = k == FxKind::Bolt || k == FxKind::Wave || k == FxKind::Boulder;
    const bool ring = Geo(f.geo) == Geo::Ring;
    const float fade = k == FxKind::Burst ? std::clamp(1.3f - age * 1.4f, 0.f, 1.f) : 1.f;
    const Rgba foam{235, 248, 255, 255};
    const float dt = float(std::min(frame_ms_, 50.0)) / 1000.f;

    if (sub == SubElement::Lightning) {  // ------- forks that change every frame
        if (!f.vcol) col = hex(0x56D1DF);  // [U-558] a skill's lightning glows cyan (a natural strike is warm white)
        const std::uint32_t fr = std::uint32_t(now_s * 28);
        const float len = moving ? std::max(R * 3, 120.f) : R;
        for (int b = 0; b < (moving ? 3 : 7); ++b) {
            float ang = moving ? std::atan2(diry, dirx) + kTau / 2 + (rnd01(seed + fr, std::uint32_t(b)) - 0.5f) * 0.9f : rnd01(seed + fr, std::uint32_t(b)) * kTau;
            float px = x, py = y, ph = moving ? 40.f : 4.f + rnd01(seed, std::uint32_t(b)) * 20;
            WorldPt a = world_pt(px, py, ph);
            for (int s = 0; s < 8 && a.ok; ++s) {
                ang += (rnd01(seed + fr, std::uint32_t(b * 16 + s)) - 0.5f) * 1.5f;
                const float st = len / 8;
                px += std::cos(ang) * st, py += std::sin(ang) * st, ph += moving ? 0 : st * 0.35f;
                const WorldPt c = world_pt(px, py, ph);
                if (!c.ok) break;
                for (int w = -1; w <= 1; ++w) line(r_, a.x + float(w), a.y, c.x + float(w), c.y, w ? with_alpha(col, 200) : Rgba{255, 255, 255, 255});
                a = c;
            }
        }
        real_puff(x, y, moving ? 40 : 20, moving ? R * 2.2f : R * 1.1f, with_alpha(col, moving ? 130 : 70), true);
        real_puff(x, y, moving ? 40 : 20, moving ? R * 0.7f : R * 0.25f, {255, 255, 255, 220}, true);
        return;
    }
    if (el == Element::Water) {  // ------- water and ice
        if (sub == SubElement::Ice) {
            const Rgba lit{170, 225, 255, 225}, dark{60, 130, 205, 225}, edge{245, 252, 255, 235};
            if (moving) {  // a spear of ice with frost behind it
                for (int i = 0; i < 7; ++i) {
                    const float q = float(i) / 7;
                    real_puff(x - dirx * R * 3 * q, y - diry * R * 3 * q, 34, R * (0.8f - q * 0.5f), with_alpha(foam, std::uint8_t(120 * (1 - q))), true);
                }
                real_shard(x - dirx * R * 1.1f, y - diry * R * 1.1f, 42, R * 0.6f, dirx * R * 2.4f, diry * R * 2.4f, lit, dark, edge);
                real_shard(x - dirx * R * 1.6f + diry * R * 0.5f, y - diry * R * 1.6f - dirx * R * 0.5f, 34, R * 0.4f, dirx * R * 1.6f, diry * R * 1.6f, lit, dark, edge);
            } else if (k != FxKind::Steam) {  // crystals rise, stay and shatter
                real_ground(x, y, R * 1.25f, with_alpha(foam, std::uint8_t(120 * std::min(1.f, age * 4))), false);
                for (int c = 0; c < 18; ++c) {  // cracks of frost
                    const float a = rnd01(seed, std::uint32_t(c)) * kTau, l = R * (0.6f + rnd01(seed, std::uint32_t(c + 40)) * 0.8f);
                    const WorldPt p0 = world_pt(x, y, 0), p1 = world_pt(x + std::cos(a) * l, y + std::sin(a) * l, 0);
                    if (p0.ok && p1.ok) line(r_, p0.x, p0.y, p1.x, p1.y, {255, 255, 255, 110});
                }
                const float rise = std::clamp(age * 5.f, 0.f, 1.f);
                const float shatter = std::clamp((life - 0.82f) * 5.5f, 0.f, 1.f);
                const int n = std::clamp(int(R / 14), 6, 18);
                struct S { float x, y, h, w, lx, ly, depth; };
                std::array<S, 18> shards{};
                for (int i = 0; i < n; ++i) {
                    const float a = rnd01(seed, std::uint32_t(i + 80)) * kTau, d = R * 0.75f * std::sqrt(rnd01(seed, std::uint32_t(i + 120)));
                    const float h = (60 + (1 - d / R) * R * 1.6f + rnd01(seed, std::uint32_t(i + 160)) * 34) * rise * (1 - shatter);
                    shards[std::size_t(i)] = {x + std::cos(a) * d, y + std::sin(a) * d, h, 9 + rnd01(seed, std::uint32_t(i + 200)) * 15 * (R / 120 + 0.5f),
                                              std::cos(a) * h * 0.22f, std::sin(a) * h * 0.22f, world_pt(x + std::cos(a) * d, y + std::sin(a) * d, 0).y};
                }
                std::sort(shards.begin(), shards.begin() + n, [](const S& a, const S& b) { return a.depth < b.depth; });
                for (int i = 0; i < n; ++i) {
                    const S& s = shards[std::size_t(i)];
                    if (s.h > 4) real_shard(s.x, s.y, s.h, s.w, s.lx, s.ly, lit, dark, edge);
                }
                real_puff(x, y, 40, R * 1.1f, with_alpha(foam, std::uint8_t(70 * rise)), true);
                if (shatter > 0 && !shard_burst_[f.id]) shard_burst_[f.id] = true, particles_.burst(Element::Water, SubElement::Ice, x, y, R, {220, 240, 255, 255}, 3.f);
            }
            return;
        }
        if (sub == SubElement::Steam) {
            for (int i = 0; i < 14; ++i) {
                const float a = rnd01(seed, std::uint32_t(i)) * kTau + age * 0.3f, d = R * rnd01(seed, std::uint32_t(i + 30));
                real_puff(x + std::cos(a) * d, y + std::sin(a) * d, 20 + std::fmod(age * 30 + float(i) * 13, 90.f), R * 0.45f, {235, 240, 248, 60}, false);
            }
            return;
        }
        const Rgba deep = el == Element::Water && sub == SubElement::Blood ? Rgba{150, 20, 30, 210} : sub == SubElement::Mud ? Rgba{105, 78, 50, 220} : Rgba{50, 130, 225, 200};
        const Rgba white = sub == SubElement::Water ? foam : mixc(deep, {255, 255, 255, 255}, 40);
        if (moving) {  // a rope of water: foam at the head, thin behind, droplets flying off
            for (int i = 0; i < 16; ++i) {
                const float q = float(i) / 16, back = R * 4.5f * q;
                const float wob = std::sin(float(now_s) * 12 + float(i) * 0.9f) * R * 0.35f * q;
                const float px = x - dirx * back - diry * wob, py = y - diry * back + dirx * wob;
                real_puff(px, py, 30, R * (1.15f - q * 0.75f), with_alpha(deep, std::uint8_t(170 * (1 - q * 0.7f))), false);
                real_puff(px, py, 34, R * (0.7f - q * 0.5f), with_alpha(white, std::uint8_t(240 * (1 - q))), false);
            }
            real_puff(x, y, 32, R * 1.6f, with_alpha(white, 170), true);
        } else if (ring) {  // a spinning ring of water at the feet
            const float rr = R * 0.82f, spin = float(now_s) * 3.4f;
            real_ground(x, y, R * 1.25f, with_alpha(deep, 60), false);
            for (int i = 0; i < 40; ++i) {
                const float a = float(i) / 40 * kTau + spin, wob = std::sin(float(i) * 1.7f + float(now_s) * 6) * R * 0.05f;
                const float px = x + std::cos(a) * (rr + wob), py = y + std::sin(a) * (rr + wob);
                real_puff(px, py, 16 + std::sin(a * 3 + float(now_s) * 5) * 7, R * 0.16f, with_alpha(deep, 170), false);
                real_puff(px, py, 22 + std::sin(a * 3 + float(now_s) * 5) * 8, R * 0.11f, with_alpha(white, 245), false);
            }
            for (int w = 0; w < 3; ++w) {
                const float a = spin * 1.5f + float(w) * kTau / 3;
                real_puff(x + std::cos(a) * rr, y + std::sin(a) * rr, 40, R * 0.24f, with_alpha(white, 190), true);
            }
            real_ripple(x, y, R * 0.98f, with_alpha(white, 200));
            real_ripple(x, y, rr * 0.8f, with_alpha(white, 110));
        } else if (k == FxKind::Burst) {  // a burst of foam, ripples on the ground, spray going up and falling
            if (!f.armed) {
                real_ground(x, y, R * 0.7f, with_alpha(deep, 80), false);
                return;
            }
            const float t = std::max(0.f, age - float(0));
            real_ground(x, y, R * 1.3f, with_alpha(deep, std::uint8_t(120 * fade)), false);
            for (int w = 0; w < 4; ++w) {
                const float q = std::fmod(t * 1.3f + float(w) * 0.25f, 1.f);
                real_ripple(x, y, R * (0.3f + q), with_alpha(white, std::uint8_t(210 * (1 - q) * fade)));
            }
            const int n = 36;
            for (int i = 0; i < n; ++i) {  // the foam, rolling outward
                const float a = rnd01(seed, std::uint32_t(i)) * kTau, sp = 0.35f + rnd01(seed, std::uint32_t(i + 50));
                const float d = R * sp * std::min(1.f, t * 2.2f), h = (10 + rnd01(seed, std::uint32_t(i + 90)) * R * 1.1f) * std::sin(std::min(1.f, t * 1.4f) * 3.14159f);
                real_puff(x + std::cos(a) * d, y + std::sin(a) * d, h, R * (0.36f - 0.1f * sp), with_alpha(white, std::uint8_t(245 * fade)), false);
                real_puff(x + std::cos(a) * d, y + std::sin(a) * d, h + 4, R * 0.14f, with_alpha(white, std::uint8_t(200 * fade)), true);
            }
            for (int i = 0; i < 28; ++i) {  // spray: thrown up, falling back
                const float a = rnd01(seed, std::uint32_t(i + 300)) * kTau, sp = 60 + rnd01(seed, std::uint32_t(i + 340)) * R * 1.6f, up = 180 + rnd01(seed, std::uint32_t(i + 380)) * R * 3.4f;
                const float tt = std::min(t * 1.2f, 2.2f), h0 = up * tt - 260 * tt * tt, h1 = up * (tt - 0.035f) - 260 * (tt - 0.035f) * (tt - 0.035f);
                if (h0 <= 0 || tt < 0.04f) continue;
                const WorldPt p0 = world_pt(x + std::cos(a) * sp * tt, y + std::sin(a) * sp * tt, h0), p1 = world_pt(x + std::cos(a) * sp * (tt - 0.035f), y + std::sin(a) * sp * (tt - 0.035f), h1);
                if (p0.ok && p1.ok) {
                    line(r_, p0.x, p0.y, p1.x, p1.y, with_alpha(white, 235));
                    line(r_, p0.x + 1, p0.y, p1.x + 1, p1.y, with_alpha(white, 180));
                }
            }
            real_puff(x, y, 40, R * 1.2f, with_alpha(white, std::uint8_t(230 * std::clamp(1 - t * 3, 0.f, 1.f))), true);
            if (!shard_burst_[f.id]) shard_burst_[f.id] = true, particles_.burst(Element::Water, SubElement::Water, x, y, R, {225, 245, 255, 255}, 5.f);
        } else {  // a pool: slow rings, foam on the edge
            real_ground(x, y, R, with_alpha(deep, 110), false);
            for (int w = 0; w < 3; ++w) {
                const float q = std::fmod(float(now_s) * 0.5f + float(w) / 3, 1.f);
                real_ripple(x, y, R * q, with_alpha(white, std::uint8_t(170 * (1 - q))));
            }
            for (int i = 0; i < 24; ++i) {
                const float a = float(i) / 24 * kTau + float(now_s) * 0.6f;
                real_puff(x + std::cos(a) * R * 0.95f, y + std::sin(a) * R * 0.95f, 6, R * 0.1f, with_alpha(white, 170), true);
            }
        }
        return;
    }
    if (el == Element::Fire) {  // ------- tongues of flame, in the colour of their heat
        const bool comet = comet_q_ >= 1.f;  // [U-558] the comet's power: bigger flames, a whiter heart
        const float big = comet ? 1.25f : 1.f;
        const Rgba outer = col, inner = mixc(col, comet ? Rgba{255, 251, 234, 255} : Rgba{255, 250, 225, 255}, comet ? 85 : 70);
        const auto tongue = [&](float px, float py, float h, float w, float phase) {  // stacked soft light, narrowing and swaying as it rises
            for (int q = 0; q < 7; ++q) {
                const float u2 = float(q) / 6;
                const float sway = std::sin(float(now_s) * 9 + phase + u2 * 3.5f) * w * 1.1f * u2;
                const float rad = w * 1.5f * (1.f - u2 * 0.82f);
                real_puff(px + sway, py, h * u2, rad, with_alpha(mixc(inner, outer, int(u2 * 100)), std::uint8_t(235 - u2 * 90)), true);
            }
        };
        if (moving) {
            for (int i = 0; i < 12; ++i) {
                const float q = float(i) / 12, back = R * 5 * q;
                real_puff(x - dirx * back + (rnd01(seed, std::uint32_t(i)) - 0.5f) * R, y - diry * back, 30 + q * 26, R * (1.1f - q * 0.8f), with_alpha(outer, std::uint8_t(205 * (1 - q))), true);
            }
            real_puff(x, y, 32, R * 2.2f, with_alpha(outer, 150), true);
            real_puff(x, y, 32, R * 0.85f, with_alpha(inner, 255), true);
            for (int i = 0; i < 5; ++i) {
                const float q = float(i) / 5;
                real_puff(x - dirx * R * 7 * q, y - diry * R * 7 * q, 44 + q * 40, R * (0.7f + q), {40, 34, 32, std::uint8_t(60 * (1 - q))}, false);
            }
        } else {
            const int n = std::clamp(int(R / 8), 8, 34);
            real_ground(x, y, R * 1.2f, with_alpha(outer, std::uint8_t(90 * fade)), true);
            for (int i = 0; i < n; ++i) {
                const float a = rnd01(seed, std::uint32_t(i)) * kTau, d = R * std::sqrt(rnd01(seed, std::uint32_t(i + 40)));
                const float h = (28 + rnd01(seed, std::uint32_t(i + 80)) * R * 0.9f) * (0.75f + 0.25f * std::sin(float(now_s) * 11 + float(i))) * fade * big;
                if (h > 4) tongue(x + std::cos(a) * d, y + std::sin(a) * d, h, (8 + R * 0.05f) * big, float(i));
            }
            for (int i = 0; i < 6; ++i) {
                const float ph = std::fmod(float(now_s) * 0.45f + float(i) / 6, 1.f), a = float(i) * 1.7f;
                real_puff(x + std::cos(a) * R * 0.5f, y + std::sin(a) * R * 0.5f, 60 + ph * R * 1.4f, R * (0.3f + ph * 0.5f), {38, 34, 34, std::uint8_t(70 * (1 - ph) * fade)}, false);
            }
        }
        return;
    }
    if (el == Element::Earth) {  // ------- rock and dust
        const bool lava = sub == SubElement::Lava, metal = sub == SubElement::Metal;
        const Rgba lit = lava ? Rgba{255, 150, 60, 255} : metal ? Rgba{195, 200, 210, 255} : Rgba{158, 130, 100, 255};
        const Rgba dark = lava ? Rgba{70, 28, 16, 255} : metal ? Rgba{86, 90, 100, 255} : Rgba{72, 58, 46, 255};
        const Rgba edge = lava ? Rgba{255, 230, 120, 255} : with_alpha(mixc(lit, {255, 255, 255, 255}, 30), 200);
        if (moving) {
            const float sp = float(now_s) * 5;
            for (int i = 0; i < 4; ++i) {
                const float a = sp + float(i) * 1.57f;
                real_shard(x + std::cos(a) * R * 0.5f, y + std::sin(a) * R * 0.5f, 20 + R * 1.1f, R * 0.5f, std::cos(a) * R * 0.3f, std::sin(a) * R * 0.3f, lit, dark, edge);
            }
            for (int i = 0; i < 7; ++i) {
                const float q = float(i) / 7;
                real_puff(x - dirx * R * 5 * q, y - diry * R * 5 * q, 12, R * (0.6f + q), with_alpha(mixc(lit, {180, 170, 150, 255}, 50), std::uint8_t(70 * (1 - q))), false);
            }
        } else {
            const int n = std::clamp(int(R / 16), 5, 14);
            const float rise = std::clamp(age * 6.f, 0.f, 1.f);
            const float turn = float(std::int8_t(f.vpad)) * 3.f * 0.0174533f * age;  // [U-561] the rocks go round with the ground
            for (int i = 0; i < n; ++i) {
                const float a = rnd01(seed, std::uint32_t(i)) * kTau + turn, d = R * 0.8f * std::sqrt(rnd01(seed, std::uint32_t(i + 40)));
                const float h = (24 + rnd01(seed, std::uint32_t(i + 80)) * R * 0.7f) * rise * fade;
                if (h > 3) real_shard(x + std::cos(a) * d, y + std::sin(a) * d, h, 10 + R * 0.08f, std::cos(a) * h * 0.25f, std::sin(a) * h * 0.25f, lit, dark, edge);
            }
            for (int i = 0; i < 14; ++i) {
                const float a = rnd01(seed, std::uint32_t(i + 120)) * kTau, q = std::min(1.f, age * 1.3f);
                real_puff(x + std::cos(a) * R * q, y + std::sin(a) * R * q, 8 + q * 16, R * 0.3f, with_alpha(mixc(lit, {190, 180, 160, 255}, 60), std::uint8_t(90 * (1 - q) * fade)), false);
            }
        }
        return;
    }
    if (el == Element::Air) {  // ------- spirals of wind you can almost not see
        const float spin = float(now_s) * 7;
        const int arms = moving ? 3 : 5;
        for (int b = 0; b < arms; ++b) {
            WorldPt last{};
            for (int i = 0; i < 26; ++i) {
                const float q = float(i) / 26;
                const float a = spin + float(b) / float(arms) * kTau + q * 7;
                const float rr = R * (k == FxKind::Tornado ? 0.25f + q * 0.8f : q) * (moving ? 0.9f : 1.f);
                const WorldPt p = world_pt(x + std::cos(a) * rr, y + std::sin(a) * rr, k == FxKind::Tornado ? q * R * 2.6f : 14 + q * 28);
                if (i && last.ok && p.ok) line(r_, last.x, last.y, p.x, p.y, {245, 250, 255, std::uint8_t(205 * (1 - q * 0.6f))});
                last = p;
            }
        }
        real_puff(x, y, 24, R * 0.8f, {230, 240, 248, 45}, false);
        return;
    }
    (void)dt;
    // physical and the rest: a soft strike
    real_puff(x, y, 26, R, with_alpha(col, 150), true);
}

}  // namespace em
