// [U-556/U-558] The drawn look of the elements (the top level of "Look of skills", when the resource pack or Options choose it):
// flat colour bands with a dark ink line, like hand-drawn animation. Water: a ribbon in three blues with white highlights.
// Fire: layered red, orange and yellow pointed flames. Earth: angular rocks with flat lit faces and dust clouds.
// Air: pale curved strokes with curls. Lightning: jagged white lines in blue, redrawn a few times a second.
// Only the picture changes: every hitbox stays the game's.
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <cstdlib>
#include <string>

#include "client/game_view.hpp"
#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
#include "core/sky_effects.hpp"
#include "core/world_clock.hpp"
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

constexpr int kMaxPts = 64;
struct Pts {
    std::array<SDL_FPoint, kMaxPts> p{};
    int n = 0;
    void add(float x, float y) {
        if (n < kMaxPts) p[std::size_t(n++)] = {x, y};
    }
};
// a shape that every point can see from its middle (a flame, a blob, a rock): filled as a fan, one colour
void fill_fan(SDL_Renderer* r, const Pts& s, Rgba c) {
    if (s.n < 3) return;
    float cx = 0, cy = 0;
    for (int i = 0; i < s.n; ++i) cx += s.p[std::size_t(i)].x, cy += s.p[std::size_t(i)].y;
    cx /= float(s.n), cy /= float(s.n);
    std::array<SDL_Vertex, kMaxPts + 1> v{};
    std::array<int, kMaxPts * 3> idx{};
    const SDL_FColor col = fc(c);
    v[0] = {{cx, cy}, col, {}};
    for (int i = 0; i < s.n; ++i) v[std::size_t(i + 1)] = {s.p[std::size_t(i)], col, {}};
    for (int i = 0; i < s.n; ++i) idx[std::size_t(i * 3)] = 0, idx[std::size_t(i * 3 + 1)] = i + 1, idx[std::size_t(i * 3 + 2)] = (i + 1) % s.n + 1;
    SDL_RenderGeometry(r, nullptr, v.data(), s.n + 1, idx.data(), s.n * 3);
}
// the ink line around a shape, about 2 px thick
void ink(SDL_Renderer* r, const Pts& s, Rgba c, bool closed = true) {
    for (int i = 0; i + (closed ? 0 : 1) < s.n; ++i) {
        const SDL_FPoint a = s.p[std::size_t(i)], b = s.p[std::size_t((i + 1) % s.n)];
        line(r, a.x, a.y, b.x, b.y, c);
        line(r, a.x + 1, a.y, b.x + 1, b.y, c);
        line(r, a.x, a.y + 1, b.x, b.y + 1, c);
    }
}
void quad(SDL_Renderer* r, SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_FPoint d, Rgba col) {
    const SDL_FColor k = fc(col);
    const SDL_Vertex v[4] = {{a, k, {}}, {b, k, {}}, {c, k, {}}, {d, k, {}}};
    static constexpr int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(r, nullptr, v, 4, idx, 6);
}
// a band along a line of screen points, its width per point (a ribbon of water, a stroke of wind)
void band(SDL_Renderer* r, const SDL_FPoint* p, const float* w, int n, Rgba c, float shift = 0) {
    for (int i = 0; i + 1 < n; ++i) {
        const SDL_FPoint a = p[i], b = p[i + 1];
        float dx = b.x - a.x, dy = b.y - a.y;
        const float l = std::max(0.001f, std::hypot(dx, dy));
        dx /= l, dy /= l;
        const float nx = -dy, ny = dx;
        const float wa = w[i], wb = w[i + 1];
        quad(r, {a.x + nx * (wa + shift * wa), a.y + ny * (wa + shift * wa)}, {b.x + nx * (wb + shift * wb), b.y + ny * (wb + shift * wb)},
             {b.x - nx * (wb - shift * wb), b.y - ny * (wb - shift * wb)}, {a.x - nx * (wa - shift * wa), a.y - ny * (wa - shift * wa)}, c);
    }
}
}  // namespace

// [U-561] the ground turns: spiral cracks and a rim of broken earth that go round with it
void GameView::draw_twist(const net::NetFx& f, double now_s) {
    auto [bi, fresh] = fx_born_.try_emplace(f.id, now_s);
    const float age = float(now_s - bi->second);
    const float x = float(f.x), y = float(f.y), R = float(std::max<int>(f.radius, 12));
    const float turn = float(std::int8_t(f.vpad)) * 3.f * 0.0174533f * age;
    const WorldPt c = world_pt(x, y, 0);
    if (!c.ok) return;
    fill_ellipse(r_, c.x, c.y, R * c.s, R * c.s * c.flat, {150, 116, 80, 150}, 40);
    ellipse(r_, c.x, c.y, R * c.s, R * c.s * c.flat, {60, 42, 28, 230}, 40);
    for (int arm = 0; arm < 5; ++arm) {
        WorldPt last = c;
        for (int i = 1; i <= 14; ++i) {
            const float q = float(i) / 14, a = turn + float(arm) / 5 * kTau + q * 2.4f;
            const WorldPt p = world_pt(x + std::cos(a) * R * q, y + std::sin(a) * R * q, 0);
            if (!p.ok) break;
            for (int w = -1; w <= 1; ++w) line(r_, last.x + float(w), last.y, p.x + float(w), p.y, {50, 36, 24, 240});
            line(r_, last.x, last.y + 2, p.x, p.y + 2, {214, 184, 140, 200});
            last = p;
        }
    }
    for (int i = 0; i < 18; ++i) {  // the rim: lumps of earth carried round
        const float a = turn + float(i) / 18 * kTau;
        const WorldPt p = world_pt(x + std::cos(a) * R * 0.97f, y + std::sin(a) * R * 0.97f, 0);
        if (p.ok) fill_ellipse(r_, p.x, p.y, 6 * p.s + 1, 4 * p.s * p.flat + 1, {96, 72, 50, 220}, 8);
    }
}

// [U-562] stormy places: a dark patch of cloud shadow and slanting rain (every look level, so everyone sees where it is)
void GameView::draw_storms(double now_s) {
    const MapDef& m = cur_map();
    if (m.storms.empty()) return;
    const float R = float(m.storm_radius * kCellUnits);
    for (std::size_t i = 0; i < m.storms.size() * 2; ++i) {
        const CellPt c = i % 2 == 0 ? m.storms[i / 2] : mirror(m.storms[i / 2]);
        const float x = float(c.first * kCellUnits + kCellUnits / 2), y = float(c.second * kCellUnits + kCellUnits / 2);
        const WorldPt g = world_pt(x, y, 0);
        if (!g.ok) continue;
        if (g.x < -R * g.s * 2 || g.x > float(view_.sw) + R * g.s * 2 || g.y < -R * g.s * 2 || g.y > float(view_.sh) + R * g.s * 2) continue;
        soft_disc(r_, g.x, g.y, R * g.s * 1.15f, R * g.s * 1.15f * g.flat, {20, 26, 44, 120}, false);
        const std::uint32_t fr = std::uint32_t(now_s * 30);
        for (int k = 0; k < 70; ++k) {  // rain: short slanting lines falling through the air
            const float rx = (rnd01(std::uint32_t(i * 977 + k), 1) * 2 - 1) * R, ry = (rnd01(std::uint32_t(i * 977 + k), 2) * 2 - 1) * R;
            if (rx * rx + ry * ry > R * R) continue;
            const float ph = std::fmod(float(now_s) * 1.6f + rnd01(std::uint32_t(k), 3), 1.f), h = 260 * (1 - ph);
            const WorldPt a = world_pt(x + rx, y + ry, h), b = world_pt(x + rx - 10, y + ry, h - 40);
            if (a.ok && b.ok) line(r_, a.x, a.y - h * 0.4f * view_.zoom * (cam3d_.on ? 0 : 1), b.x, b.y - (h - 40) * 0.4f * view_.zoom * (cam3d_.on ? 0 : 1), {170, 190, 225, 110});
        }
        (void)fr;
    }
}

// [U-562] a natural strike: a jagged white line from high in the sky (from its side) to the ground, a flash, a scorch; thunder once
void GameView::draw_sky_bolt(const net::NetFx& f, double now_s) {
    auto [bi, fresh] = fx_born_.try_emplace(f.id, now_s);
    const float age = float(now_s - bi->second);
    if (!thunder_heard_[f.id]) {
        thunder_heard_[f.id] = true;
        if (thunder_heard_.size() > 500) thunder_heard_.clear(), thunder_heard_[f.id] = true;
        audio_.play(res_.sound("hit_Lightning"), SoundCat::Effects, 1.f);
    }
    const float x = float(f.x), y = float(f.y), R = float(std::max<int>(f.radius, 40));
    const float dl = std::max(1.f, std::hypot(float(f.dx), float(f.dy)));
    const float sx = x - float(f.dx) / dl * 500, sy = y - float(f.dy) / dl * 500;  // where in the sky it comes from
    const float lift = cam3d_.on && !ground_pass_ ? 0.f : std::max(0.f, 0.6f - view_.hz) * view_.zoom;
    const float fade = std::clamp(1.2f - age * 1.8f, 0.f, 1.f);
    const WorldPt g = world_pt(x, y, 0);
    if (g.ok) {
        soft_disc(r_, g.x, g.y, R * g.s * 1.6f, R * g.s * 1.6f * g.flat, {200, 220, 255, std::uint8_t(160 * fade)}, true);
        fill_ellipse(r_, g.x, g.y, R * 0.5f * g.s, R * 0.5f * g.s * g.flat, {30, 26, 24, std::uint8_t(150 * std::clamp(1.5f - age, 0.f, 1.f))}, 20);
    }
    if (fade <= 0) return;
    const std::uint32_t seed = f.seed + f.id * 31u, fr = std::uint32_t(now_s * 16);
    WorldPt last{};
    for (int s = 0; s <= 12; ++s) {
        const float q = float(s) / 12, jig = s == 0 || s == 12 ? 0.f : (rnd01(seed + fr, std::uint32_t(s)) - 0.5f) * 90;
        const float h = 1100 * (1 - q);
        WorldPt p = world_pt(sx + (x - sx) * q + jig, sy + (y - sy) * q - jig * 0.5f, h);
        p.y -= h * lift;
        if (s && last.ok && p.ok) {  // thick across its own direction: a glow, then the white core
            float nx = -(p.y - last.y), ny = p.x - last.x;
            const float l = std::max(0.001f, std::hypot(nx, ny));
            nx /= l, ny /= l;
            for (int w = -4; w <= 4; ++w)
                line(r_, last.x + nx * float(w), last.y + ny * float(w), p.x + nx * float(w), p.y + ny * float(w),
                     std::abs(w) >= 3 ? Rgba{120, 160, 255, std::uint8_t(110 * fade)} : std::abs(w) == 2 ? Rgba{190, 215, 255, std::uint8_t(220 * fade)} : Rgba{255, 255, 255, std::uint8_t(255 * fade)});
        }
        last = p;
    }
}

// [U-565] the comet: it comes for three minutes before it lands (29:00), burns over the world while its power lasts, then fades.
// A white-hot head, a long tail of red, orange and yellow flame, ink edges; the sky glows red under it.
void GameView::draw_comet(std::int64_t real_ms, float horizon, double now_s) {
    constexpr std::int64_t kApproach = 3 * 60'000, kFade = 60'000;
    if (!(cur_rules().sky_events & kSkyComet)) return;  // [U-578] this map has no comet
    if (const char* t = SDL_getenv("EM_SKY_MS")) real_ms = std::atoll(t);  // (a test: look at the comet without playing 29 minutes)
    const std::int64_t land = WorldClock::kCometMs, gone = WorldClock::kCometMs + kCometBuffMs;
    if (real_ms < land - kApproach || real_ms > gone + kFade) return;
    const float q = real_ms < land ? 0.25f + 0.75f * float(real_ms - (land - kApproach)) / float(kApproach)
                                   : real_ms < gone ? 1.f : 1.f - float(real_ms - gone) / float(kFade);
    const float W = float(view_.sw), Hh = float(view_.sh);
    // the sky glows red under the comet (wherever it is)
    const float gy = horizon >= 0 ? std::max(0.f, horizon) : Hh * 0.35f;
    if (gy > 1) {
        const SDL_FColor a{0.75f, 0.12f, 0.05f, 0.30f * q}, b{0.9f, 0.35f, 0.08f, 0.f};
        const SDL_Vertex v[4] = {{{0, 0}, a, {}}, {{W, 0}, a, {}}, {{W, gy}, b, {}}, {{0, gy}, b, {}}};
        static constexpr int idx[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(r_, nullptr, v, 4, idx, 6);
    }
    float hx = W * 0.72f, hy = Hh * 0.13f;  // the classic view: always up there, as if the sky were behind the screen
    if (horizon >= 0) {  // the turning camera: it hangs high over the middle of the map (the camera's own projection places it)
        const float dist = std::hypot(float(kMapUnits / 2) - cam3d_.ex, float(kMapUnits / 2) - cam3d_.ey);
        const WorldPt p = cam3d_.project(float(kMapUnits / 2), float(kMapUnits / 2), std::max(800.f, dist * 0.12f));
        if (!p.ok || p.x < -W * 0.2f || p.x > W * 1.2f) return;
        hx = p.x, hy = std::max(Hh * 0.08f, std::min(p.y, horizon - 40));
    }
    const float R = (12 + 22 * q) * std::min(W, Hh) / 1080.f, L = (160 + 420 * q) * std::min(W, Hh) / 1080.f;
    const float tx = 0.86f, ty = -0.5f;  // the tail points up and to the right (where it came from)
    const auto layer = [&](float rr, float ll, float wob, Rgba c, bool with_ink) {  // a teardrop: round at the head, a long point back along the tail
        Pts s;
        const float ex = hx + tx * ll + std::sin(float(now_s) * 3 + wob) * rr * 0.4f, ey = hy + ty * ll;
        s.add(ex, ey);
        for (int i = 0; i <= 14; ++i) {
            const float a = 1.5708f + float(i) / 14 * 3.14159f;
            const float ux = tx, uy = ty, nx = -ty, ny = tx;
            s.add(hx + rr * (std::cos(a) * ux + std::sin(a) * nx), hy + rr * (std::cos(a) * uy + std::sin(a) * ny));
        }
        fill_fan(r_, s, c);
        if (with_ink) ink(r_, s, {90, 16, 8, std::uint8_t(230 * q)});
    };
    soft_disc(r_, hx, hy, R * 5, R * 5, {255, 120, 60, std::uint8_t(90 * q)}, true);
    layer(R * 1.7f, L, 0, {200, 40, 20, std::uint8_t(235 * q)}, true);
    layer(R * 1.3f, L * 0.72f, 1.3f, {255, 130, 30, std::uint8_t(240 * q)}, false);
    layer(R * 0.95f, L * 0.45f, 2.1f, {255, 225, 110, std::uint8_t(250 * q)}, false);
    fill_circle(r_, hx, hy, R * 0.7f, {255, 252, 235, std::uint8_t(255 * q)}, 20);
    for (int i = 0; i < 10; ++i) {  // sparks falling off the tail
        const float ph = std::fmod(float(now_s) * 0.7f + float(i) * 0.1f, 1.f), along = L * (0.2f + 0.8f * float(i) / 10);
        const float sx = hx + tx * along + (rnd01(std::uint32_t(i), 5) - 0.5f) * R * 3, sy = hy + ty * along + ph * R * 4;
        fill_circle(r_, sx, sy, 1.5f + R * 0.06f, {255, 200, 90, std::uint8_t(220 * q * (1 - ph))}, 6);
    }
}

// What the top level looks like: Options can say drawn or soft; otherwise the resource pack's fx/style.txt ("drawn" / "soft"), drawn without one.
bool GameView::drawn_fx() {
    if (set_.fx_style == 1) return true;
    if (set_.fx_style == 2) return false;
    const std::string key = res_.pack();
    if (key != fx_style_pack_) {
        fx_style_pack_ = key;
        fx_style_drawn_ = true;
        if (const std::string path = res_.file("fx/style.txt"); !path.empty()) {
            std::ifstream in(path);
            std::string w;
            while (in >> w) {
                if (w.starts_with('#')) {
                    std::getline(in, w);
                    continue;
                }
                fx_style_drawn_ = w != "soft";
                break;
            }
        }
    }
    return fx_style_drawn_;
}

void GameView::draw_drawn(const net::NetFx& f, Rgba col, double now_s) {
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
    const auto A = [&](Rgba c, float a = 1.f) { return with_alpha(c, std::uint8_t(std::clamp(float(c.a) * a * fade, 0.f, 255.f))); };
    const float t = float(now_s);
    // a point with height: on a camera looking straight down height still lifts things a little, so flames and rocks stand
    const float lift = (cam3d_.on && !ground_pass_) ? 0.f : std::max(0.f, 0.6f - view_.hz) * view_.zoom;
    const auto P = [&](float px, float py, float ph) {
        WorldPt q = world_pt(px, py, ph);
        q.y -= ph * lift;
        return q;
    };

    // a flame: a teardrop whose round end sits at c and whose point reaches toward tp (seen from anywhere)
    const auto flame = [&](float cx, float cy, float ch, float tx, float ty, float th, float rw, Rgba fill, Rgba edge, bool with_ink) {
        const WorldPt C = P(cx, cy, ch), T = P(tx, ty, th);
        if (!C.ok || !T.ok) return;
        float ux = T.x - C.x, uy = T.y - C.y;
        const float l = std::max(0.001f, std::hypot(ux, uy));
        ux /= l, uy /= l;
        const float nx = -uy, ny = ux, rs = rw * C.s;
        Pts s;
        s.add(T.x, T.y);
        for (int i = 0; i <= 12; ++i) {
            const float a = kTau / 4 + float(i) / 12 * kTau / 2;
            s.add(C.x + rs * (std::cos(a) * ux + std::sin(a) * nx), C.y + rs * (std::cos(a) * uy + std::sin(a) * ny));
        }
        fill_fan(r_, s, fill);
        if (with_ink) ink(r_, s, edge);
    };
    // a round cel blob (a cloud of dust or steam, a drop): flat, an ink line, a light crescent on top
    const auto blob = [&](float bx, float by, float bh, float rad, Rgba fill, Rgba lit, Rgba edge) {
        const WorldPt p = P(bx, by, bh);
        if (!p.ok) return;
        const float rr = rad * p.s;
        if (rr < 0.8f) return;
        fill_ellipse(r_, p.x, p.y, rr, rr, fill, 18);
        fill_ellipse(r_, p.x - rr * 0.22f, p.y - rr * 0.28f, rr * 0.55f, rr * 0.45f, lit, 14);
        ellipse(r_, p.x, p.y, rr, rr, edge, 20);
        ellipse(r_, p.x, p.y, rr + 1, rr + 1, edge, 20);
    };
    // a rock or a crystal: a prism with flat faces (lit top, two sides) and an ink edge
    const auto rock = [&](float rx, float ry, float h, float w, float lean_x, float lean_y, float top, Rgba lit, Rgba mid, Rgba dark, Rgba edge) {
        const WorldPt b0 = P(rx - w, ry, 0), b1 = P(rx, ry + w * 0.45f, 0), b2 = P(rx + w, ry, 0);
        const float tw = w * top;
        const WorldPt t0 = P(rx - tw + lean_x, ry + lean_y, h), t1 = P(rx + lean_x, ry + tw * 0.45f + lean_y, h), t2 = P(rx + tw + lean_x, ry + lean_y, h),
                      t3 = P(rx + lean_x, ry - tw * 0.45f + lean_y, h);
        if (!b0.ok || !b1.ok || !b2.ok || !t0.ok || !t1.ok || !t2.ok || !t3.ok) return;
        const SDL_FPoint B0{b0.x, b0.y}, B1{b1.x, b1.y}, B2{b2.x, b2.y}, T0{t0.x, t0.y}, T1{t1.x, t1.y}, T2{t2.x, t2.y}, T3{t3.x, t3.y};
        quad(r_, B0, B1, T1, T0, dark);
        quad(r_, B1, B2, T2, T1, mid);
        if (top > 0.02f) quad(r_, T0, T1, T2, T3, lit);
        Pts s;
        s.add(B0.x, B0.y), s.add(B1.x, B1.y), s.add(B2.x, B2.y), s.add(T2.x, T2.y), s.add(T3.x, T3.y), s.add(T0.x, T0.y);
        ink(r_, s, edge);
        line(r_, B1.x, B1.y, T1.x, T1.y, edge);
    };
    // a ribbon through world points (x, y, h) with a width per point: ink, then three tones, then a white highlight on the upper edge
    const auto ribbon = [&](const std::array<float, 3>* wp, const float* ww, int n, Rgba edge, Rgba deep, Rgba midc, Rgba light, Rgba hi) {
        std::array<SDL_FPoint, 32> p{};
        std::array<float, 32> w{}, w1{}, w2{}, w3{};
        int m = 0;
        for (int i = 0; i < n && m < 32; ++i) {
            const WorldPt q = P(wp[i][0], wp[i][1], wp[i][2]);
            if (!q.ok) continue;
            p[std::size_t(m)] = {q.x, q.y};
            w[std::size_t(m)] = ww[i] * q.s + 2, w1[std::size_t(m)] = ww[i] * q.s, w2[std::size_t(m)] = ww[i] * q.s * 0.62f, w3[std::size_t(m)] = ww[i] * q.s * 0.28f;
            ++m;
        }
        if (m < 2) return;
        band(r_, p.data(), w.data(), m, edge);
        band(r_, p.data(), w1.data(), m, deep);
        band(r_, p.data(), w2.data(), m, midc, 0.25f);
        band(r_, p.data(), w3.data(), m, light, 0.9f);
        for (int i = 0; i + 1 < m; i += 2) {  // the white highlight: dashes on the top edge
            const SDL_FPoint a = p[std::size_t(i)], b = p[std::size_t(i + 1)];
            line(r_, a.x, a.y - w2[std::size_t(i)] * 0.7f, b.x, b.y - w2[std::size_t(i + 1)] * 0.7f, hi);
            line(r_, a.x, a.y - w2[std::size_t(i)] * 0.7f + 1, b.x, b.y - w2[std::size_t(i + 1)] * 0.7f + 1, hi);
        }
    };

    if (sub == SubElement::Lightning) {  // ------- jagged white lines in blue, a new shape about 12 times a second
        const std::uint32_t fr = std::uint32_t(now_s * 12);
        const float len = moving ? std::max(R * 3, 120.f) : R;
        const Rgba glow{110, 160, 255, 230}, core{255, 255, 255, 255};
        for (int b = 0; b < (moving ? 2 : 5); ++b) {
            float ang = moving ? std::atan2(diry, dirx) + kTau / 2 + (rnd01(seed + fr, std::uint32_t(b)) - 0.5f) * 0.7f : rnd01(seed + fr, std::uint32_t(b)) * kTau;
            float px = x, py = y, ph = moving ? 40.f : 4.f + rnd01(seed, std::uint32_t(b)) * 20;
            WorldPt a = P(px, py, ph);
            for (int s = 0; s < 7 && a.ok; ++s) {
                ang += (rnd01(seed + fr, std::uint32_t(b * 16 + s)) - 0.5f) * 1.9f;
                const float st = len / 7;
                px += std::cos(ang) * st, py += std::sin(ang) * st, ph += moving ? 0 : st * 0.35f;
                const WorldPt c = P(px, py, ph);
                if (!c.ok) break;
                for (int w = -2; w <= 2; ++w) line(r_, a.x + float(w), a.y, c.x + float(w), c.y, std::abs(w) == 2 ? with_alpha(glow, 120) : w ? glow : core);
                a = c;
            }
        }
        const WorldPt h = P(x, y, moving ? 40.f : 20.f);
        if (h.ok) {  // a white star with a blue edge where it is
            Pts s;
            const float rr = (moving ? R * 0.9f : R * 0.35f) * h.s;
            for (int i = 0; i < 10; ++i) {
                const float a = float(i) / 10 * kTau + float(fr) * 0.7f;
                const float q = (i % 2 ? 0.42f : 1.f) * rr;
                s.add(h.x + std::cos(a) * q, h.y + std::sin(a) * q);
            }
            fill_fan(r_, s, core);
            ink(r_, s, glow);
        }
        return;
    }
    if (el == Element::Water) {  // ------- water and ice
        if (sub == SubElement::Ice) {
            const Rgba lit{215, 245, 255, 245}, mid{140, 205, 245, 245}, dark{70, 140, 210, 245}, edge{25, 70, 130, 255};
            if (moving) {
                rock(x - dirx * R, y - diry * R, 40, R * 0.55f, dirx * R * 2.4f, diry * R * 2.4f, 0, lit, mid, dark, edge);
                for (int i = 1; i < 5; ++i) blob(x - dirx * R * 1.2f * float(i), y - diry * R * 1.2f * float(i), 30, R * (0.5f - 0.08f * float(i)), {235, 248, 255, 200}, {255, 255, 255, 230}, {150, 200, 235, 200});
            } else if (k != FxKind::Steam) {
                const float rise = std::clamp(age * 5.f, 0.f, 1.f), shatter = std::clamp((life - 0.82f) * 5.5f, 0.f, 1.f);
                const WorldPt g = P(x, y, 0);
                if (g.ok) {
                    fill_ellipse(r_, g.x, g.y, R * 1.15f * g.s, R * 1.15f * g.s * g.flat, A({205, 235, 250, 150}), 32);
                    ellipse(r_, g.x, g.y, R * 1.15f * g.s, R * 1.15f * g.s * g.flat, A({120, 180, 230, 220}), 32);
                }
                const int n = std::clamp(int(R / 16), 5, 14);
                struct S { float x, y, h, w, lx, ly, depth; };
                std::array<S, 14> sh{};
                for (int i = 0; i < n; ++i) {
                    const float a = rnd01(seed, std::uint32_t(i + 80)) * kTau, d = R * 0.75f * std::sqrt(rnd01(seed, std::uint32_t(i + 120)));
                    const float h = (55 + (1 - d / R) * R * 1.4f + rnd01(seed, std::uint32_t(i + 160)) * 30) * rise * (1 - shatter);
                    sh[std::size_t(i)] = {x + std::cos(a) * d, y + std::sin(a) * d, h, 10 + rnd01(seed, std::uint32_t(i + 200)) * 14 * (R / 120 + 0.5f), std::cos(a) * h * 0.2f, std::sin(a) * h * 0.2f,
                                          P(x + std::cos(a) * d, y + std::sin(a) * d, 0).y};
                }
                std::sort(sh.begin(), sh.begin() + n, [](const S& a, const S& b) { return a.depth < b.depth; });
                for (int i = 0; i < n; ++i)
                    if (sh[std::size_t(i)].h > 4) rock(sh[std::size_t(i)].x, sh[std::size_t(i)].y, sh[std::size_t(i)].h, sh[std::size_t(i)].w, sh[std::size_t(i)].lx, sh[std::size_t(i)].ly, 0, lit, mid, dark, edge);
                if (shatter > 0 && !shard_burst_[f.id]) shard_burst_[f.id] = true, particles_.burst(Element::Water, SubElement::Ice, x, y, R, {220, 240, 255, 255}, 3.f);
            }
            return;
        }
        if (sub == SubElement::Steam) {  // pale cel clouds rising
            for (int i = 0; i < 10; ++i) {
                const float a = rnd01(seed, std::uint32_t(i)) * kTau + age * 0.3f, d = R * 0.8f * rnd01(seed, std::uint32_t(i + 30));
                const float q = std::fmod(age * 0.4f + float(i) * 0.1f, 1.f);
                blob(x + std::cos(a) * d, y + std::sin(a) * d, 20 + q * 90, R * (0.22f + q * 0.18f), {225, 230, 238, std::uint8_t(200 * (1 - q))}, {250, 252, 255, std::uint8_t(220 * (1 - q))},
                     {160, 170, 185, std::uint8_t(200 * (1 - q))});
            }
            return;
        }
        // water, blood, mud: three tones and white
        const bool blood = sub == SubElement::Blood, mud = sub == SubElement::Mud;
        const Rgba edge = blood ? Rgba{70, 5, 15, 255} : mud ? Rgba{55, 38, 22, 255} : Rgba{18, 50, 125, 255};
        const Rgba deep = blood ? Rgba{150, 18, 32, 240} : mud ? Rgba{110, 80, 50, 240} : Rgba{30, 105, 215, 240};
        const Rgba midc = blood ? Rgba{200, 40, 55, 240} : mud ? Rgba{150, 115, 75, 240} : Rgba{70, 165, 240, 240};
        const Rgba light = blood ? Rgba{240, 110, 120, 240} : mud ? Rgba{190, 160, 115, 240} : Rgba{150, 215, 255, 245};
        const Rgba hi{255, 255, 255, 255};
        if (moving) {  // a ribbon of water that snakes behind its head, with a curling crest
            std::array<std::array<float, 3>, 18> wp{};
            std::array<float, 18> ww{};
            for (int i = 0; i < 18; ++i) {
                const float q = float(i) / 17, back = R * 4.8f * q;
                const float wob = std::sin(t * 9 + float(i) * 0.7f) * R * 0.45f * q;
                wp[std::size_t(i)] = {x - dirx * back - diry * wob, y - diry * back + dirx * wob, 30 + std::sin(t * 6 + float(i)) * 8 * q};
                ww[std::size_t(i)] = R * (0.95f - q * 0.75f);
            }
            ribbon(wp.data(), ww.data(), 18, edge, deep, midc, light, hi);
            blob(x, y, 32, R * 0.95f, midc, light, edge);
            for (int i = 0; i < 5; ++i) {  // drops flying off the crest
                const float a = std::atan2(diry, dirx) + (rnd01(seed + std::uint32_t(t * 6), std::uint32_t(i)) - 0.5f) * 2.4f;
                const float d = R * (1.1f + rnd01(seed, std::uint32_t(i + 9)) * 0.8f);
                blob(x + std::cos(a) * d, y + std::sin(a) * d, 40 + float(i) * 6, R * 0.14f, light, hi, edge);
            }
        } else if (ring) {  // a ring of water spinning at the feet: a closed ribbon that waves up and down
            std::array<std::array<float, 3>, 25> wp{};
            std::array<float, 25> ww{};
            const float spin = t * 3.4f;
            for (int i = 0; i < 25; ++i) {
                const float a = float(i) / 24 * kTau + spin;
                wp[std::size_t(i)] = {x + std::cos(a) * R * 0.85f, y + std::sin(a) * R * 0.85f, 20 + std::sin(a * 3 + t * 5) * 9};
                ww[std::size_t(i)] = R * 0.11f;
            }
            ribbon(wp.data(), ww.data(), 25, edge, deep, midc, light, hi);
        } else if (k == FxKind::Burst) {  // a splash: a crown of drops thrown up, rings on the ground
            if (!f.armed) return;
            const WorldPt g = P(x, y, 0);
            for (int w = 0; w < 3 && g.ok; ++w) {
                const float q = std::fmod(age * 1.3f + float(w) * 0.33f, 1.f), rr = R * (0.3f + q) * g.s;
                ellipse(r_, g.x, g.y, rr, rr * g.flat, A(edge, 1 - q), 40);
                ellipse(r_, g.x, g.y - 2, rr, rr * g.flat, A(hi, 1 - q), 40);
            }
            const float tt = std::min(age * 1.3f, 1.6f);
            for (int i = 0; i < 14; ++i) {  // drops as small flames pointing the way they fly
                const float a = float(i) / 14 * kTau + rnd01(seed, std::uint32_t(i)) * 0.4f, sp = R * (0.55f + rnd01(seed, std::uint32_t(i + 20)) * 0.6f);
                const float up = 120 + rnd01(seed, std::uint32_t(i + 40)) * R * 1.4f, h0 = up * tt - 160 * tt * tt;
                if (h0 <= 2) continue;
                const float px = x + std::cos(a) * sp * tt, py = y + std::sin(a) * sp * tt;
                flame(px, py, h0, px - std::cos(a) * R * 0.25f, py - std::sin(a) * R * 0.25f, h0 - (up - 320 * tt) * 0.08f, R * 0.09f, A(midc), A(edge), true);
            }
            blob(x, y, 18, R * 0.55f * std::clamp(1.2f - age * 1.6f, 0.f, 1.f), midc, light, edge);
            if (!shard_burst_[f.id]) shard_burst_[f.id] = true, particles_.burst(Element::Water, SubElement::Water, x, y, R, {225, 245, 255, 255}, 5.f);
        } else {  // a pool: flat blue with a dark rim and white curls that drift round
            const WorldPt g = P(x, y, 0);
            if (!g.ok) return;
            fill_ellipse(r_, g.x, g.y, R * g.s, R * g.s * g.flat, with_alpha(deep, 170), 40);
            fill_ellipse(r_, g.x, g.y, R * 0.7f * g.s, R * 0.7f * g.s * g.flat, with_alpha(midc, 170), 36);
            ellipse(r_, g.x, g.y, R * g.s, R * g.s * g.flat, edge, 40);
            for (int i = 0; i < 6; ++i) {
                const float a0 = float(i) / 6 * kTau + t * 0.5f, rr = R * (0.35f + 0.1f * float(i % 3));
                WorldPt last{};
                for (int s = 0; s < 6; ++s) {
                    const float a = a0 + float(s) * 0.12f;
                    const WorldPt p = P(x + std::cos(a) * rr, y + std::sin(a) * rr, 1);
                    if (s && last.ok && p.ok) line(r_, last.x, last.y, p.x, p.y, hi), line(r_, last.x, last.y + 1, p.x, p.y + 1, hi);
                    last = p;
                }
            }
        }
        return;
    }
    if (el == Element::Fire) {  // ------- layered pointed flames: red outside, orange, yellow at the heart
        const Rgba red = mixc(col, {215, 40, 20, 255}, 55), orange = mixc(col, {255, 140, 25, 255}, 55), yellow{255, 232, 110, 255}, inkc{95, 18, 8, 255};
        if (moving) {  // a fireball: one big flame lying along the way, its point streaming back
            const float bx = x - dirx * R * 3.2f, by = y - diry * R * 3.2f;
            const float sw = std::sin(t * 14) * R * 0.35f;
            flame(x, y, 32, bx - diry * sw, by + dirx * sw, 44, R * 1.05f, red, inkc, true);
            flame(x, y, 33, x - dirx * R * 2.2f - diry * sw * 0.6f, y - diry * R * 2.2f + dirx * sw * 0.6f, 40, R * 0.72f, orange, inkc, false);
            flame(x, y, 34, x - dirx * R * 1.2f, y - diry * R * 1.2f, 36, R * 0.4f, yellow, inkc, false);
            for (int i = 0; i < 4; ++i) {  // small licks breaking off behind
                const float q = std::fmod(t * 2.2f + float(i) * 0.25f, 1.f), px = x - dirx * R * (3.5f + q * 3), py = y - diry * R * (3.5f + q * 3);
                const float side = (rnd01(seed, std::uint32_t(i)) - 0.5f) * R * 1.4f;
                flame(px - diry * side, py + dirx * side, 40, px - diry * side - dirx * R * 0.8f, py + dirx * side - diry * R * 0.8f, 46, R * 0.28f * (1 - q), red, inkc, true);
            }
        } else {
            const int n = std::clamp(int(R / 14), 5, 22);
            const WorldPt g = P(x, y, 0);
            if (g.ok) fill_ellipse(r_, g.x, g.y, R * 1.05f * g.s, R * 1.05f * g.s * g.flat, A({255, 120, 30, 70}), 32);
            struct F { float x, y, h, depth; int i; };
            std::array<F, 22> fl{};
            for (int i = 0; i < n; ++i) {
                const float a = rnd01(seed, std::uint32_t(i)) * kTau, d = R * 0.85f * std::sqrt(rnd01(seed, std::uint32_t(i + 40)));
                const float h = (50 + rnd01(seed, std::uint32_t(i + 80)) * R * 1.0f) * (0.8f + 0.2f * std::sin(t * 9 + float(i))) * fade;
                fl[std::size_t(i)] = {x + std::cos(a) * d, y + std::sin(a) * d, h, P(x + std::cos(a) * d, y + std::sin(a) * d, 0).y, i};
            }
            std::sort(fl.begin(), fl.begin() + n, [](const F& a, const F& b) { return a.depth < b.depth; });
            for (int j = 0; j < n; ++j) {
                const F& q = fl[std::size_t(j)];
                if (q.h < 6) continue;
                const float w = 13 + R * 0.08f, sw = std::sin(t * 8 + float(q.i) * 1.3f) * w * 0.9f;
                flame(q.x, q.y, w * 0.8f, q.x + sw, q.y, q.h, w, red, inkc, true);
                flame(q.x, q.y, w * 0.6f, q.x + sw * 0.8f, q.y, q.h * 0.7f, w * 0.68f, orange, inkc, false);
                flame(q.x, q.y, w * 0.4f, q.x + sw * 0.6f, q.y, q.h * 0.42f, w * 0.38f, yellow, inkc, false);
            }
        }
        return;
    }
    if (el == Element::Earth) {  // ------- angular rocks with flat faces, cel dust clouds
        const bool lava = sub == SubElement::Lava, metal = sub == SubElement::Metal;
        const Rgba lit = lava ? Rgba{255, 170, 70, 255} : metal ? Rgba{210, 216, 226, 255} : Rgba{214, 184, 140, 255};
        const Rgba mid = lava ? Rgba{150, 55, 25, 255} : metal ? Rgba{140, 146, 158, 255} : Rgba{166, 132, 96, 255};
        const Rgba dark = lava ? Rgba{70, 25, 15, 255} : metal ? Rgba{80, 85, 96, 255} : Rgba{112, 86, 62, 255};
        const Rgba edge = lava ? Rgba{40, 10, 5, 255} : Rgba{40, 28, 20, 255};
        const Rgba dust{205, 185, 150, 210}, dust_lit{232, 218, 190, 220}, dust_edge{140, 115, 85, 210};
        if (moving) {  // a boulder that rolls, with dust behind it
            for (int i = 0; i < 5; ++i) {
                const float q = float(i + 1) / 6;
                blob(x - dirx * R * 4 * q, y - diry * R * 4 * q, 10 + q * 10, R * (0.35f + q * 0.4f), with_alpha(dust, std::uint8_t(200 * (1 - q))), with_alpha(dust_lit, std::uint8_t(200 * (1 - q))),
                     with_alpha(dust_edge, std::uint8_t(200 * (1 - q))));
            }
            const WorldPt c = P(x, y, R * 0.9f);
            if (c.ok) {
                Pts s, l;
                const float rr = R * 1.0f * c.s, spin = t * 5;
                for (int i = 0; i < 7; ++i) {
                    const float a = float(i) / 7 * kTau + spin, q = 0.78f + 0.22f * rnd01(seed, std::uint32_t(i));
                    s.add(c.x + std::cos(a) * rr * q, c.y + std::sin(a) * rr * q);
                    l.add(c.x - rr * 0.18f + std::cos(a) * rr * q * 0.62f, c.y - rr * 0.22f + std::sin(a) * rr * q * 0.62f);
                }
                fill_fan(r_, s, mid);
                fill_fan(r_, l, lit);
                ink(r_, s, edge);
            }
        } else {  // rocks break up out of the ground and stand; dust rolls out from their feet
            const int n = std::clamp(int(R / 14), 5, 12);
            const float rise = std::clamp(age * 6.f, 0.f, 1.f);
            for (int i = 0; i < 10; ++i) {
                const float a = rnd01(seed, std::uint32_t(i + 120)) * kTau, q = std::min(1.f, age * 1.3f);
                blob(x + std::cos(a) * R * q, y + std::sin(a) * R * q, 8 + q * 14, R * (0.16f + q * 0.12f), with_alpha(dust, std::uint8_t(200 * (1 - q) * fade)),
                     with_alpha(dust_lit, std::uint8_t(210 * (1 - q) * fade)), with_alpha(dust_edge, std::uint8_t(200 * (1 - q) * fade)));
            }
            struct S { float x, y, h, w, depth; float lx, ly; };
            std::array<S, 12> sh{};
            const float turn = float(std::int8_t(f.vpad)) * 3.f * 0.0174533f * age;  // [U-561] the ground turns: the rocks go round with it
            for (int i = 0; i < n; ++i) {
                const float a = rnd01(seed, std::uint32_t(i)) * kTau + turn, d = R * 0.78f * std::sqrt(rnd01(seed, std::uint32_t(i + 40)));
                const float h = (40 + rnd01(seed, std::uint32_t(i + 80)) * R * 0.8f) * rise * fade;
                sh[std::size_t(i)] = {x + std::cos(a) * d, y + std::sin(a) * d, h, 15 + R * 0.12f, P(x + std::cos(a) * d, y + std::sin(a) * d, 0).y, std::cos(a) * h * 0.22f, std::sin(a) * h * 0.22f};
            }
            std::sort(sh.begin(), sh.begin() + n, [](const S& a, const S& b) { return a.depth < b.depth; });
            for (int i = 0; i < n; ++i) {
                const S& s = sh[std::size_t(i)];
                if (s.h > 3) rock(s.x, s.y, s.h, s.w, s.lx, s.ly, 0.45f, lit, mid, dark, edge);
            }
        }
        return;
    }
    if (el == Element::Air) {  // ------- pale curved strokes that thin out, a curl at the end
        if (k == FxKind::Wave && f.width >= 400) {  // [U-566] a wall of wind: curved strokes across its whole width, dust rolling at its foot
            const float half = float(f.width) / 2, px = -diry, py = dirx;
            const Rgba body{238, 246, 250, 230}, rim{150, 190, 215, 210}, dust{205, 185, 150, 190}, dust_lit{232, 218, 190, 200}, dust_edge{140, 115, 85, 190};
            for (int row = 0; row < 3; ++row) {
                std::array<SDL_FPoint, 24> p{};
                std::array<float, 24> w{}, w2{};
                int m = 0;
                const float back = float(row) * 45, rise = 20 + float(row) * 26;
                for (int i = 0; i < 24; ++i) {
                    const float u = float(i) / 23 * 2 - 1;  // across the wall
                    const float bow = (1 - u * u) * 50 + std::sin(t * 7 + u * 5 + float(row)) * 10;  // the middle runs ahead
                    const WorldPt q = P(x + px * u * half + dirx * (bow - back), y + py * u * half + diry * (bow - back), rise);
                    if (!q.ok) continue;
                    p[std::size_t(m)] = {q.x, q.y};
                    const float th = (1 - std::abs(u) * 0.7f) * (5 + float(2 - row) * 2) * q.s;
                    w[std::size_t(m)] = th + 1.5f, w2[std::size_t(m)] = th;
                    ++m;
                }
                band(r_, p.data(), w.data(), m, rim);
                band(r_, p.data(), w2.data(), m, body);
            }
            for (int i = 0; i < 16; ++i) {  // the dust at its foot: small clouds, scattered, rolling
                const float u = (rnd01(seed, std::uint32_t(i)) * 2 - 1) * 0.95f, back = 10 + rnd01(seed, std::uint32_t(i + 30)) * 70;
                const float ph = std::fmod(t * 1.5f + rnd01(seed, std::uint32_t(i + 60)), 1.f);
                const auto fadec = [&](Rgba c) { return with_alpha(c, std::uint8_t(float(c.a) * 0.75f * (1 - ph))); };
                blob(x + px * u * half - dirx * back, y + py * u * half - diry * back, 6 + ph * 30, 9 + ph * 12 + rnd01(seed, std::uint32_t(i + 90)) * 6, fadec(dust), fadec(dust_lit), fadec(dust_edge));
            }
            return;
        }
        const float spin = t * 6;
        const int arms = moving ? 3 : 4;
        const Rgba body{238, 246, 250, 235}, rim{150, 190, 215, 220};
        for (int b = 0; b < arms; ++b) {
            std::array<SDL_FPoint, 24> p{};
            std::array<float, 24> w{}, w2{};
            int m = 0;
            for (int i = 0; i < 24; ++i) {
                const float q = float(i) / 23;
                const float a = spin + float(b) / float(arms) * kTau + q * (k == FxKind::Tornado ? 9.f : 3.6f);
                const float rr = R * (k == FxKind::Tornado ? 0.25f + q * 0.75f : 0.35f + q * 0.65f) * (q > 0.85f ? 1 - (q - 0.85f) * 2.5f : 1.f);  // the curl at the end
                const WorldPt pt = P(x + std::cos(a) * rr, y + std::sin(a) * rr, k == FxKind::Tornado ? q * R * 2.6f : 18 + q * 22);
                if (!pt.ok) continue;
                p[std::size_t(m)] = {pt.x, pt.y};
                const float thick = std::sin(q * 3.14159f) * (3 + R * 0.04f) * pt.s * (moving ? 0.8f : 1.f);
                w[std::size_t(m)] = thick + 1.5f, w2[std::size_t(m)] = thick;
                ++m;
            }
            band(r_, p.data(), w.data(), m, A(rim));
            band(r_, p.data(), w2.data(), m, A(body));
        }
        return;
    }
    // physical and the rest: a cel star of the impact
    const WorldPt h = P(x, y, 26);
    if (!h.ok) return;
    Pts s;
    const float rr = R * h.s;
    for (int i = 0; i < 12; ++i) {
        const float a = float(i) / 12 * kTau;
        s.add(h.x + std::cos(a) * rr * (i % 2 ? 0.45f : 1.f), h.y + std::sin(a) * rr * (i % 2 ? 0.45f : 1.f));
    }
    fill_fan(r_, s, A(mixc(col, {255, 255, 255, 255}, 50), 0.9f));
    ink(r_, s, A({40, 30, 30, 230}));
}

}  // namespace em
