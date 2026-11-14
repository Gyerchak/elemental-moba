// [U-556/U-558] The drawn look of the elements (the top level of "Look of skills", when the resource pack or Options choose it):
// flat colour bands with a dark ink line, like hand-drawn animation. Water: a ribbon in three blues with white highlights.
// Fire: layered red, orange and yellow pointed flames. Earth: angular rocks with flat lit faces and dust clouds.
// Air: pale curved strokes with curls. Lightning: jagged white lines in blue that writhe ([U-665] everything moves every frame).
// Only the picture changes: every hitbox stays the game's.
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <cstdlib>
#include <string>

#include "client/fx_noise.hpp"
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
// the ink line around a shape, about 2 px thick; [U-558] px 1 = a thin edge (energy: fire, water, air, lightning)
void ink(SDL_Renderer* r, const Pts& s, Rgba c, int px = 2) {
    for (int i = 0; i < s.n; ++i) {
        const SDL_FPoint a = s.p[std::size_t(i)], b = s.p[std::size_t((i + 1) % s.n)];
        line(r, a.x, a.y, b.x, b.y, c);
        if (px < 2) continue;
        line(r, a.x + 1, a.y, b.x + 1, b.y, c);
        line(r, a.x, a.y + 1, b.x, b.y + 1, c);
    }
}
// [U-558] snap to full size: 112 % after `rise` seconds (2–3 frames at 24 fps), settles to 100 % 0.08 s later
[[nodiscard]] float pop(float a, float rise = 0.10f) {
    if (a <= 0) return 0;
    if (a < rise) {
        const float q = a / rise;
        return 1.12f * q * q * (3 - 2 * q);
    }
    return 1.f + 0.12f * std::clamp(1.f - (a - rise) / 0.08f, 0.f, 1.f);
}
// [U-558] the palettes measured on the reference videos (work notes fx-reference.md): darkest tone outside, a near-white core
constexpr Rgba kBoltCore{255, 255, 255, 255}, kBoltInner = hex(0xD9F2F3, 240), kBoltOuter = hex(0x56D1DF, 150);
constexpr Rgba kWaterEdge = hex(0x0B4FA0, 230), kWaterDeep = hex(0x0A7FEF, 240), kWaterMid = hex(0x36AEFB, 240), kWaterLight = hex(0x8FD3F7, 245),
               kWaterWhite = hex(0xFFFFFF, 240);
constexpr Rgba kIceLit = hex(0x7DCCFB, 245), kIceMid = hex(0x58A5F6, 245), kIceDark = hex(0x4D92D9, 245), kIceEdge = hex(0x2E6FB8, 230),
               kFrost = hex(0xC4E8FB, 230), kFrostShade = hex(0x8CB8D4, 230);
constexpr Rgba kSteam = hex(0xD7F2FB, 210), kSteamShade = hex(0x9CC6D8, 210);
struct FirePal { Rgba rim, orange, yellow, core, edge; };
constexpr FirePal kFire{hex(0xC2260A), hex(0xF7740E), hex(0xFCB72E), hex(0xFBF4A0), hex(0x7A0E02, 200)};
constexpr FirePal kBlueFire{hex(0x3081C1), hex(0x4EC3F6), hex(0x99ECFC), hex(0xEFFBFC), hex(0x1E507F, 200)};
constexpr Rgba kCometCore = hex(0xFFFBEA);
constexpr Rgba kDust = hex(0xBBAB72, 210), kDustLit = hex(0xD3C79A, 220), kDustShade = hex(0x8D6E3A, 200);
constexpr Rgba kLavaRed = hex(0xF20E00, 230), kLavaHot = hex(0xF1F763), kLavaCrack = hex(0xF34909), kLavaCrust = hex(0x44200E, 240), kLavaCrustLit = hex(0x843913),
               kLavaBubble = hex(0xE57F40);
constexpr Rgba kAirBody = hex(0xB4D0F5, 230), kAirRim = hex(0x7E91B8, 200), kAirStreak = hex(0xDDE8F7, 170);
void quad(SDL_Renderer* r, SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_FPoint d, Rgba col) {
    const SDL_FColor k = fc(col);
    const SDL_Vertex v[4] = {{a, k, {}}, {b, k, {}}, {c, k, {}}, {d, k, {}}};
    static constexpr int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(r, nullptr, v, 4, idx, 6);
}
// a band along a line of screen points, its width per point (a ribbon of water, a stroke of wind)
// [U-558] each point's own normal (the mean of its two segments), so the pieces join without gaps at the bends
void band(SDL_Renderer* r, const SDL_FPoint* p, const float* w, int n, Rgba c, float shift = 0) {
    const auto normal = [&](int i) {
        const SDL_FPoint a = p[std::max(0, i - 1)], b = p[std::min(n - 1, i + 1)];
        const float dx = b.x - a.x, dy = b.y - a.y, l = std::max(0.001f, std::hypot(dx, dy));
        return SDL_FPoint{-dy / l, dx / l};
    };
    for (int i = 0; i + 1 < n; ++i) {
        const SDL_FPoint a = p[i], b = p[i + 1], na = normal(i), nb = normal(i + 1);
        const float wa = w[i], wb = w[i + 1];
        quad(r, {a.x + na.x * (wa + shift * wa), a.y + na.y * (wa + shift * wa)}, {b.x + nb.x * (wb + shift * wb), b.y + nb.y * (wb + shift * wb)},
             {b.x - nb.x * (wb - shift * wb), b.y - nb.y * (wb - shift * wb)}, {a.x - na.x * (wa - shift * wa), a.y - na.y * (wa - shift * wa)}, c);
    }
}
// [U-558] one band of a lightning segment, across its own direction: the lines lo ≤ |offset| ≤ hi px (glow, then the core, in passes)
void bolt_seg(SDL_Renderer* r, SDL_FPoint a, SDL_FPoint b, int lo, int hi, Rgba c) {
    float nx = -(b.y - a.y), ny = b.x - a.x;
    const float l = std::max(0.001f, std::hypot(nx, ny));
    nx /= l, ny /= l;
    for (int k = -2 * hi; k <= 2 * hi; ++k) {  // half-pixel steps: no gaps on slanted segments
        const float w = float(k) / 2;
        if (std::abs(w) >= (lo ? float(lo) - 0.5f : 0.f)) line(r, a.x + nx * w, a.y + ny * w, b.x + nx * w, b.y + ny * w, c);
    }
}
}  // namespace

// [U-561] the ground turns: spiral cracks and a rim of broken earth that go round with it
// [U-558] seen from above like the reference: three filled spiral bands of churned earth, rocks carried round and inward, pale rings
void GameView::draw_twist(const net::NetFx& f, double now_s) {
    auto [bi, fresh] = fx_born_.try_emplace(f.id, now_s);
    const float age = float(now_s - bi->second);
    const float x = float(f.x), y = float(f.y), R = float(std::max<int>(f.radius, 12));
    const float turn = float(std::int8_t(f.vpad)) * 3.f * 0.0174533f * age;
    const WorldPt c = world_pt(x, y, 0);
    if (!c.ok) return;
    const Rgba edge = hex(0x351F0B, 230);
    fill_ellipse(r_, c.x, c.y, R * c.s, R * c.s * c.flat, hex(0x866E4B, 150), 40);
    ellipse(r_, c.x, c.y, R * c.s, R * c.s * c.flat, edge, 40);
    for (int k = 0; k < 2; ++k) {  // pale shock rings running outward
        const float p = std::fmod(age / 0.9f + float(k) * 0.5f, 1.f), rr = R * (0.2f + 0.85f * p) * c.s;
        const Rgba rc = hex(0xD6C8A8, std::uint8_t(170 * (1 - p)));
        ellipse(r_, c.x, c.y, rr, rr * c.flat, rc, 40), ellipse(r_, c.x, c.y, rr + 1, rr * c.flat + 1, rc, 40);
    }
    const auto arm_angle = [&](int k, float q) { return turn + float(k) * kTau / 3 + q * 2.2f; };
    std::array<std::array<SDL_FPoint, 16>, 3> pts{};
    std::array<std::array<float, 16>, 3> wid{}, wid_edge{};
    std::array<int, 3> m{};
    for (int k = 0; k < 3; ++k)
        for (int i = 0; i < 16; ++i) {
            const float q = 0.12f + 0.88f * float(i) / 15, a = arm_angle(k, q);
            const WorldPt p = world_pt(x + std::cos(a) * R * q, y + std::sin(a) * R * q, 0);
            if (!p.ok) continue;
            const int j = m[std::size_t(k)]++;
            pts[std::size_t(k)][std::size_t(j)] = {p.x, p.y};
            wid[std::size_t(k)][std::size_t(j)] = R * (0.17f - 0.11f * q) * p.s, wid_edge[std::size_t(k)][std::size_t(j)] = R * (0.17f - 0.11f * q) * p.s + 1;
        }
    for (int k = 0; k < 3; ++k) band(r_, pts[std::size_t(k)].data(), wid_edge[std::size_t(k)].data(), m[std::size_t(k)], edge);
    for (int k = 0; k < 3; ++k) band(r_, pts[std::size_t(k)].data(), wid[std::size_t(k)].data(), m[std::size_t(k)], k == 1 ? hex(0xA68970, 220) : hex(0x755C38, 220));
    for (int i = 0; i < 8; ++i) {  // rocks riding the bands, creeping inward
        const float q = std::fmod(0.95f - age * 0.15f + float(i) / 8, 1.f) * 0.85f + 0.12f, a = arm_angle(i % 3, q);
        const WorldPt p = world_pt(x + std::cos(a) * R * q, y + std::sin(a) * R * q, 0);
        if (!p.ok) continue;
        const float rr = std::max(4.f, R * 0.06f * p.s);
        Pts s, l;
        for (int v = 0; v < 5; ++v) {
            const float b = float(v) / 5 * kTau + turn + float(i), qq = 0.8f + 0.2f * rnd01(f.seed + std::uint32_t(i), std::uint32_t(v));
            s.add(p.x + std::cos(b) * rr * qq, p.y + std::sin(b) * rr * qq * 0.8f);
            l.add(p.x - rr * 0.2f + std::cos(b) * rr * qq * 0.55f, p.y - rr * 0.25f + std::sin(b) * rr * qq * 0.45f);
        }
        fill_fan(r_, s, hex(0x977541));
        fill_fan(r_, l, hex(0xB09E6E));
        ink(r_, s, hex(0x2E0D00));
    }
    for (int i = 0; i < 18; ++i) {  // the rim: lumps of earth carried round
        const float a = turn + float(i) / 18 * kTau;
        const WorldPt p = world_pt(x + std::cos(a) * R * 0.97f, y + std::sin(a) * R * 0.97f, 0);
        if (p.ok) fill_ellipse(r_, p.x, p.y, 6 * p.s + 1, 4 * p.s * p.flat + 1, hex(0x583D1F, 220), 8);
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
        soft_disc(r_, g.x, g.y, R * g.s * 1.15f, R * g.s * 1.15f * g.flat, hex(0x111D17, 130), false);  // [U-558] storm light is dark green-grey
        for (int k = 0; k < 70; ++k) {  // rain: short slanting lines falling through the air
            const float rx = (rnd01(std::uint32_t(i * 977 + k), 1) * 2 - 1) * R, ry = (rnd01(std::uint32_t(i * 977 + k), 2) * 2 - 1) * R;
            if (rx * rx + ry * ry > R * R) continue;
            const float ph = std::fmod(float(now_s) * 1.6f + rnd01(std::uint32_t(k), 3), 1.f), h = 260 * (1 - ph);
            const WorldPt a = world_pt(x + rx, y + ry, h), b = world_pt(x + rx - 10, y + ry, h - 40);
            if (a.ok && b.ok) line(r_, a.x, a.y - h * 0.4f * view_.zoom * (cam3d_.on ? 0 : 1), b.x, b.y - (h - 40) * 0.4f * view_.zoom * (cam3d_.on ? 0 : 1), {175, 190, 180, 90});
        }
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
    const WorldPt g = world_pt(x, y, 0);
    if (g.ok) {  // [U-558] one white frame, a short warm glow, then the scorch (never a full-screen flash)
        if (age < 0.042f) soft_disc(r_, g.x, g.y, R * g.s * 1.8f, R * g.s * 1.8f * g.flat, hex(0xFBFDF5, 200), true);
        else if (age < 0.17f) soft_disc(r_, g.x, g.y, R * g.s * 2.2f, R * g.s * 2.2f * g.flat, hex(0xCFC182, 90), true);
        fill_ellipse(r_, g.x, g.y, R * 0.5f * g.s, R * 0.5f * g.s * g.flat, {30, 26, 24, std::uint8_t(150 * std::clamp(1.5f - age, 0.f, 1.f))}, 20);
    }
    // [U-558] it flickers: two flashes and a last look, then gone (at most 2 bright flashes per strike)
    if (!(age < 0.08f || (age >= 0.125f && age < 0.25f) || (age >= 0.29f && age < 0.5f))) return;
    const std::uint32_t seed = f.seed + f.id * 31u;
    const float t = float(now_s);  // [U-665] its jags move every frame (they were re-picked 16 times a second)
    const auto at = [&](float wx, float wy, float h) {
        WorldPt p = world_pt(wx, wy, h);
        p.y -= h * lift;
        return p;
    };
    std::array<WorldPt, 13> main{};
    std::array<std::array<float, 3>, 13> wp{};
    for (int s = 0; s <= 12; ++s) {
        const float q = float(s) / 12, jig = s == 0 || s == 12 ? 0.f : (wig(seed, std::uint32_t(s), t, 16) - 0.5f) * 90;
        wp[std::size_t(s)] = {sx + (x - sx) * q + jig, sy + (y - sy) * q - jig * 0.5f, 1100 * (1 - q)};
        main[std::size_t(s)] = at(wp[std::size_t(s)][0], wp[std::size_t(s)][1], wp[std::size_t(s)][2]);
    }
    // natural lightning is warm white (a skill's is cyan): players can tell a map hazard from a skill
    const Rgba outer = hex(0xCFC182, 110), glow = hex(0xF8F0C5, 220), core{255, 255, 255, 255};
    std::array<std::array<WorldPt, 6>, 3> fork{};
    static constexpr int kFrom[3] = {2, 4, 7};
    const float stx = (x - sx) / 12 * 0.35f, sty = (y - sy) / 12 * 0.35f, sth = -1100.f / 12 * 0.35f;
    for (int k = 0; k < 3; ++k) {  // small forks near the top
        const auto& b = wp[std::size_t(kFrom[k])];
        const float side = wig(seed, std::uint32_t(40 + k), t, 16) * 2 - 1;  // (bends smoothly from one side to the other)
        for (int s = 0; s <= 5; ++s) {
            const float jx = s ? (wig(seed, std::uint32_t(50 + k * 8 + s), t, 16) - 0.5f) * 90 : 0, jy = s ? (wig(seed, std::uint32_t(90 + k * 8 + s), t, 16) - 0.5f) * 90 : 0;
            fork[std::size_t(k)][std::size_t(s)] = at(b[0] + stx * float(s) - sty * side * float(s) * 1.2f + jx, b[1] + sty * float(s) + stx * side * float(s) * 1.2f + jy, b[2] + sth * float(s));
        }
    }
    const auto path = [&](const WorldPt* p, int n, int lo, int hi, Rgba c) {
        for (int s = 1; s < n; ++s)
            if (p[s - 1].ok && p[s].ok) bolt_seg(r_, {p[s - 1].x, p[s - 1].y}, {p[s].x, p[s].y}, lo, hi, c);
    };
    path(main.data(), 13, 3, 4, outer);
    for (const auto& fk : fork) path(fk.data(), 6, 2, 2, glow);
    path(main.data(), 13, 2, 2, glow);
    for (const auto& fk : fork) path(fk.data(), 6, 0, 1, core);
    path(main.data(), 13, 0, 1, core);
}

// [U-638] a volcano: a cone of dark basalt facets lit from the west and above, lava streams glowing down it where
// the map's streams run, the crater's lava lake, smoke rising. The same mountain in the classic view and under the turning
// camera (world_pt); only the facets turned to the eye are drawn, so the cone needs no sorting.
void GameView::draw_volcano(const MapPlace& p, Rgba light) {
    const float now = float(SDL_GetTicks() % 3'600'000) / 1000.f;
    const CellPt c = p.mirror ? mirror(p.at) : p.at;
    const float cx = float(c.first * kCellUnits + kCellUnits / 2), cy = float(c.second * kCellUnits + kCellUnits / 2);
    const float R = float(p.radius * kCellUnits), rb = float(kMountainDepth) * R * 1.05f, rc = float(kCraterDepth) * R * 1.25f, H = rb * 1.15f;
    constexpr float kShoulderR = 0.62f, kShoulderH = 0.42f;  // the slopes curve in: wide and low at the foot, steep under the rim
    const bool persp = cam3d_.on && !ground_pass_;
    auto toward_eye = [&](float x, float y, float h, float nx, float ny, float nh) {
        if (persp) return nx * (cam3d_.ex - x) + ny * (cam3d_.ey - y) + nh * (cam3d_.eh - h) > 0;
        return (view_.flip ? -ny : ny) * view_.hz + nh * view_.gy > 0;  // the classic view looks from the south (turned: the north), from above
    };
    struct V3 { float x, y, h; };
    constexpr int kN = 28;
    std::array<std::array<V3, kN>, 3> ring{};  // the foot, the shoulder, the rim (a little uneven, the same every frame)
    const std::uint32_t seed = std::uint32_t(c.first * 977 + c.second);
    for (int i = 0; i < kN; ++i) {
        const float a = float(i) / kN * kTau, ca = std::cos(a), sa = std::sin(a), ui = float(i);
        const float r0 = rb * (0.95f + 0.1f * rnd01(seed, std::uint32_t(ui))), r1 = rb * kShoulderR * (0.92f + 0.16f * rnd01(seed, std::uint32_t(ui + 40)));
        const float r2 = rc * (0.88f + 0.24f * rnd01(seed, std::uint32_t(ui + 80)));
        ring[0][std::size_t(i)] = {cx + ca * r0, cy + sa * r0, 0};
        ring[1][std::size_t(i)] = {cx + ca * r1, cy + sa * r1, H * (kShoulderH + 0.08f * rnd01(seed, std::uint32_t(ui + 120)))};
        ring[2][std::size_t(i)] = {cx + ca * r2, cy + sa * r2, H * (0.96f + 0.06f * rnd01(seed, std::uint32_t(ui + 160)))};
    }
    std::vector<SDL_Vertex> v;
    std::vector<int> idx;
    std::vector<std::pair<V3, V3>> edges;
    auto quad = [&](V3 a, V3 b, V3 cc, V3 d, Rgba col) {
        const WorldPt pa = world_pt(a.x, a.y, a.h), pb = world_pt(b.x, b.y, b.h), pc = world_pt(cc.x, cc.y, cc.h), pd = world_pt(d.x, d.y, d.h);
        if (!pa.ok || !pb.ok || !pc.ok || !pd.ok) return;
        const int k = int(v.size());
        const SDL_FColor f = fc(col);
        for (const WorldPt& q : {pa, pb, pc, pd}) v.push_back({{q.x, q.y}, f, {}});
        idx.insert(idx.end(), {k, k + 1, k + 2, k, k + 2, k + 3});
    };
    for (int band = 0; band < 2; ++band)
        for (int i = 0; i < kN; ++i) {
            const V3 a = ring[std::size_t(band)][std::size_t(i)], b = ring[std::size_t(band)][std::size_t((i + 1) % kN)];
            const V3 d = ring[std::size_t(band + 1)][std::size_t(i)], e = ring[std::size_t(band + 1)][std::size_t((i + 1) % kN)];
            const float ux = b.x - a.x, uy = b.y - a.y, uh = b.h - a.h, wx = d.x - a.x, wy = d.y - a.y, wh = d.h - a.h;
            float nx = uy * wh - uh * wy, ny = uh * wx - ux * wh, nh = ux * wy - uy * wx;  // outward
            const float nl = std::max(1e-3f, std::sqrt(nx * nx + ny * ny + nh * nh));
            nx /= nl, ny /= nl, nh /= nl;
            if (!toward_eye((a.x + e.x) / 2, (a.y + e.y) / 2, (a.h + e.h) / 2, nx, ny, nh)) continue;
            // (the light comes from the west, high and a little from the south: the faces turned to the classic view are lit too)
            const float lit = std::clamp(-0.6f * nx + 0.15f * ny + 0.78f * nh, 0.f, 1.f) * (0.88f + 0.24f * rnd01(seed, std::uint32_t(300 + band * kN + i)));
            const Rgba dark = band == 0 ? Rgba{52, 46, 43, 255} : Rgba{42, 37, 36, 255}, bright = band == 0 ? Rgba{150, 136, 120, 255} : Rgba{128, 114, 104, 255};
            quad(a, b, e, d, mulc(mixc(dark, bright, std::clamp(int(lit * 100), 0, 100)), light));
            edges.push_back({a, d});  // the ridge between two faces: a thin dark line
        }
    if (!idx.empty()) SDL_RenderGeometry(r_, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
    for (const auto& [a, b] : edges)
        if (const WorldPt pa = world_pt(a.x, a.y, a.h), pb = world_pt(b.x, b.y, b.h); pa.ok && pb.ok) line(r_, pa.x, pa.y, pb.x, pb.y, {24, 20, 20, 110});
    // the lava streams, on the side turned to me
    auto surface_h = [&](float r) {  // the cone's height at a distance from the middle (rim → shoulder → foot)
        const float sh = rb * kShoulderR, hh = H * (kShoulderH + 0.04f);
        return r <= sh ? H + (hh - H) * (r - rc) / std::max(1.f, sh - rc) : hh * (rb - r) / std::max(1.f, rb - sh);
    };
    for (int k = 0; k < kLavaStreams; ++k) {
        const float th0 = float(lava_stream_angle(p, k));
        if (!toward_eye(cx + std::cos(th0) * rb * 0.6f, cy + std::sin(th0) * rb * 0.6f, H * 0.4f, std::cos(th0) * 0.8f, std::sin(th0) * 0.8f, 0.6f)) continue;
        SDL_FPoint prev{};
        bool have = false;
        for (int s = 0; s <= 8; ++s) {
            const float r = rc + (rb - rc) * float(s) / 8, th = th0 + std::sin(r / kCellUnits * 0.35f + float(k)) * 0.12f;
            const WorldPt q = world_pt(cx + std::cos(th) * r, cy + std::sin(th) * r, surface_h(r) + 6);
            if (!q.ok) { have = false; continue; }
            if (have) {
                const float glow = 0.7f + 0.3f * std::sin(now * 2.2f + float(k) + float(s) * 0.8f);
                const float w = std::max(1.5f, 16.f * q.s);
                const float dx = q.x - prev.x, dy = q.y - prev.y, l = std::max(0.01f, std::hypot(dx, dy)), px = -dy / l, py = dx / l;
                const SDL_FColor o = fc({230, std::uint8_t(70 + 40 * glow), 20, 235});
                const Rgba hot{255, std::uint8_t(170 + 60 * glow), 80, 255};
                const SDL_Vertex sv[4] = {{{prev.x + px * w, prev.y + py * w}, o, {}}, {{q.x + px * w, q.y + py * w}, o, {}}, {{q.x - px * w, q.y - py * w}, o, {}}, {{prev.x - px * w, prev.y - py * w}, o, {}}};
                static constexpr int qi[6] = {0, 1, 2, 0, 2, 3};
                SDL_RenderGeometry(r_, nullptr, sv, 4, qi, 6);
                line(r_, prev.x, prev.y, q.x, q.y, hot);
            }
            prev = {q.x, q.y}, have = true;
        }
    }
    // the crater: its lava lake (seen when the eye is above the rim), and its glow
    const WorldPt mid = world_pt(cx, cy, H * 0.95f);
    if (toward_eye(cx, cy, H, 0, 0, 1)) {
        Pts rim, lake;
        for (int i = 0; i < kN; ++i) {
            const V3& q = ring[2][std::size_t(i)];
            const WorldPt a = world_pt(q.x, q.y, q.h), b = world_pt(cx + (q.x - cx) * 0.72f, cy + (q.y - cy) * 0.72f, H * 0.93f);
            if (a.ok) rim.add(a.x, a.y);
            if (b.ok) lake.add(b.x, b.y);
        }
        const float pulse = 0.5f + 0.5f * std::sin(now * 1.7f);
        fill_fan(r_, rim, {74, 24, 12, 255});
        fill_fan(r_, lake, {255, std::uint8_t(110 + 50 * pulse), 30, 255});
        ink(r_, rim, {26, 18, 16, 200}, 1);
    }
    if (mid.ok) soft_disc(r_, mid.x, mid.y, rc * 2.2f * mid.s, rc * 1.6f * mid.s, {255, 120, 40, 110}, true);
    // smoke: grey puffs rising from the crater and drifting with the wind, lit orange from below
    for (int j = 0; j < 9; ++j) {
        const float q = std::fmod(now * 0.07f + float(j) / 9.f + rnd01(seed, std::uint32_t(200 + j)) * 0.05f, 1.f);
        const WorldPt s = world_pt(cx + q * 260.f + (rnd01(seed, std::uint32_t(220 + j)) - 0.5f) * 60.f, cy - q * 70.f, H + 30.f + q * 720.f);
        if (!s.ok) continue;
        const float rad = (80.f + q * 220.f) * s.s, a = std::min(1.f, q * 8.f) * (1.f - q);
        soft_disc(r_, s.x, s.y, rad, rad, with_alpha(mixc({128, 122, 118, 255}, {200, 100, 50, 255}, int((1 - q) * 35)), std::uint8_t(235 * a)), false);
    }
}

// [U-638] a burning rock of an eruption on its way (life = how far): thrown up out of the nearest crater, down onto its marked ring
void GameView::draw_lava_rock(const net::NetFx& f) {
    const float q = float(f.life) / 255.f;
    float sx = float(f.x), sy = float(f.y), top = 400.f, best = 1e30f;
    for (const MapPlace& p : map_places(PlaceKind::Volcano)) {
        const CellPt c = p.mirror ? mirror(p.at) : p.at;
        const float x = float(c.first * kCellUnits + kCellUnits / 2), y = float(c.second * kCellUnits + kCellUnits / 2);
        if (const float d = (x - float(f.x)) * (x - float(f.x)) + (y - float(f.y)) * (y - float(f.y)); d < best)
            best = d, sx = x, sy = y, top = float(kMountainDepth) * float(p.radius * kCellUnits) * 1.05f * 1.15f;  // (the crater: as draw_volcano)
    }
    auto at = [&](float t) {  // up out of the crater, then down
        return world_pt(sx + (float(f.x) - sx) * t, sy + (float(f.y) - sy) * t, top * (1 - t) + 2'000.f * t * (1 - t));
    };
    const WorldPt pt = at(q);
    if (!pt.ok) return;
    for (int t = 4; t >= 1; --t)  // a trail of sparks and smoke behind it
        if (const WorldPt e = at(std::max(0.f, q - float(t) * 0.03f)); e.ok)
            soft_disc(r_, e.x, e.y, (10.f + 6.f * float(t)) * e.s, (10.f + 6.f * float(t)) * e.s, t > 2 ? Rgba{80, 70, 66, 110} : Rgba{255, 140, 50, 140}, t <= 2);
    const float rr = std::max(3.f, 44.f * pt.s);  // (as big as a ×3 champion's head and shoulders)
    soft_disc(r_, pt.x, pt.y, rr * 3.f, rr * 3.f, {255, 120, 40, 150}, true);
    Pts rock;
    for (int i = 0; i < 7; ++i) {
        const float a = float(i) / 7 * kTau + q * 9.f, k = 0.75f + 0.35f * rnd01(f.id, std::uint32_t(i));
        rock.add(pt.x + std::cos(a) * rr * k, pt.y + std::sin(a) * rr * k);
    }
    fill_fan(r_, rock, {58, 34, 26, 255});
    ink(r_, rock, {255, 120, 40, 230}, 1);
    fill_circle(r_, pt.x - rr * 0.2f, pt.y + rr * 0.1f, rr * 0.35f, {255, 170, 70, 230}, 8);  // the glowing heart
}

// [U-565] the comet: it comes for three minutes before it lands (29:00), burns over the world while its power lasts, then fades.
// A white-hot head, a long tail of red, orange and yellow flame, ink edges; the sky glows red under it.
void GameView::draw_comet(std::int64_t real_ms, float horizon, double now_s) {
    constexpr std::int64_t kApproach = 3 * 60'000, kFade = 60'000;
    comet_q_ = 0;
    if (!(cur_rules().sky_events & kSkyComet)) return;  // [U-578] this map has no comet
    if (const char* t = SDL_getenv("EM_SKY_MS")) real_ms = std::atoll(t);  // (a test: look at the comet without playing 29 minutes)
    const std::int64_t land = WorldClock::kCometMs, gone = WorldClock::kCometMs + kCometBuffMs;
    if (real_ms < land - kApproach || real_ms > gone + kFade) return;
    const float q = real_ms < land ? 0.25f + 0.75f * float(real_ms - (land - kApproach)) / float(kApproach)
                                   : real_ms < gone ? 1.f : 1.f - float(real_ms - gone) / float(kFade);
    comet_q_ = real_ms < land ? std::min(q, 0.99f) : q;  // [U-558] 1 = its power is on (the flames burn bigger), < 1 = only the red wash
    const float W = float(view_.sw), Hh = float(view_.sh);
    // the sky glows red under the comet (wherever it is)
    const float gy = horizon >= 0 ? std::max(0.f, horizon) : Hh * 0.35f;
    if (gy > 1) {
        const SDL_FColor a = fc(hex(0x902505, std::uint8_t(89 * q))), b = fc(hex(0xC14F19, 0));  // [U-558] 0.35 × q at the top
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
        if (with_ink) ink(r_, s, hex(0x531803, std::uint8_t(230 * q)));
    };
    soft_disc(r_, hx, hy, R * 5, R * 5, {255, 120, 60, std::uint8_t(90 * q)}, true);
    layer(R * 1.7f, L, 0, hex(0xD5601B, std::uint8_t(235 * q)), true);  // [U-558] the comet's colours from the reference
    layer(R * 1.3f, L * 0.72f, 1.3f, hex(0xFACB4B, std::uint8_t(240 * q)), false);
    layer(R * 0.95f, L * 0.45f, 2.1f, hex(0xFCEC95, std::uint8_t(250 * q)), false);
    fill_circle(r_, hx, hy, R * 0.7f, with_alpha(kCometCore, std::uint8_t(255 * q)), 20);
    for (int i = 0; i < 10; ++i) {  // sparks falling off the tail
        const float ph = std::fmod(float(now_s) * 0.7f + float(i) * 0.1f, 1.f), along = L * (0.2f + 0.8f * float(i) / 10);
        const float sx = hx + tx * along + (rnd01(std::uint32_t(i), 5) - 0.5f) * R * 3, sy = hy + ty * along + ph * R * 4;
        fill_circle(r_, sx, sy, 1.5f + R * 0.06f, {255, 200, 90, std::uint8_t(220 * q * (1 - ph))}, 6);
    }
}
// [U-558] while the comet is near, everything is washed red: one rect over the screen after the world, before the panels
void GameView::draw_comet_tint() {
    if (comet_q_ > 0) fill_rect(r_, 0, 0, float(view_.sw), float(view_.sh), hex(0x6C1901, std::uint8_t(25.5f * comet_q_)));
}

// What the top level looks like: Options can say drawn or soft; otherwise the resource pack's fx/style.txt ("drawn" / "soft"), drawn without one.
// [U-633] a unit is hit: a burst in the drawn style at the hit height — it snaps open (pointed rays round a near-white core,
// the element's colours, no dark line), then breaks into flecks that fly out and fade; [U-665] it moves every frame. 0.32 s.
void GameView::draw_hit_impact(float sx, float sy, float size, Rgba col, float age, std::uint32_t seed) {
    constexpr float kLife = 0.32f;
    if (age < 0 || age > kLife) return;
    const float a = age, q = a / kLife, s = size * pop(a, 0.06f);
    const Rgba light = mixc(col, {255, 255, 255, 255}, 55), core = mixc(col, {255, 255, 255, 255}, 85);
    const int rays = 5 + int(seed % 3);
    if (q < 0.45f) {  // the snap: a star of pointed rays, a lighter star inside, the core
        for (int layer = 0; layer < 2; ++layer) {
            Pts star;
            const float k = layer == 0 ? 1.f : 0.55f;
            for (int i = 0; i < rays * 2; ++i) {
                const float ang = kTau * (float(i) + wig(seed, std::uint32_t(i), a) * 0.5f) / float(rays * 2);
                const float rr = (i % 2 ? 0.32f : 0.75f + 0.25f * rnd01(seed + 7u, std::uint32_t(i))) * s * k;
                star.add(sx + std::cos(ang) * rr, sy + std::sin(ang) * rr * 0.8f);
            }
            fill_fan(r_, star, with_alpha(layer == 0 ? col : light, 235));
        }
        fill_circle(r_, sx, sy, s * 0.2f, with_alpha(core, 245), 10);
        return;
    }
    const float out = (q - 0.45f) / 0.55f;  // the break: flecks fly out, shrink and fade
    for (int i = 0; i < rays + 3; ++i) {
        const float ang = kTau * (float(i) + rnd01(seed, std::uint32_t(i) + 99u)) / float(rays + 3);
        const float d = s * (0.45f + 0.7f * out), fs = s * 0.13f * (1 - out) + 1;
        const float px = sx + std::cos(ang) * d, py = sy + std::sin(ang) * d * 0.8f + s * 0.3f * out * out;  // (a little drop)
        Pts fleck;
        for (int k = 0; k < 4; ++k) fleck.add(px + std::cos(ang + float(k) * kTau / 4) * fs * (k % 2 ? 0.5f : 1.2f), py + std::sin(ang + float(k) * kTau / 4) * fs * (k % 2 ? 0.5f : 1.2f));
        fill_fan(r_, fleck, with_alpha(i % 2 ? light : col, std::uint8_t(230 * (1 - out))));
    }
}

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
    const float dirx = float(f.dx) / dl, diry = float(f.dy) / dl, nx = -diry, ny = dirx;
    const float R = float(std::max<int>({f.radius, f.width / 2, 12}));
    const std::uint32_t seed = f.seed + f.id * 31u;
    const bool moving = k == FxKind::Bolt || k == FxKind::Wave || k == FxKind::Boulder;
    const bool ring = Geo(f.geo) == Geo::Ring, burst = k == FxKind::Burst;
    // ground marks (pools, rings) fade; [U-558] shapes do not: at full colour they shrink and tear into flecks (brk 0 → 1)
    const float fade = burst ? std::clamp(1.3f - age * 1.4f, 0.f, 1.f) : 1.f;
    const float brk = burst ? std::clamp((age - 0.55f) / 0.38f, 0.f, 1.f) : 0.f, keep = 1 - brk;
    const auto A = [&](Rgba c, float a = 1.f) { return with_alpha(c, std::uint8_t(std::clamp(float(c.a) * a * fade, 0.f, 255.f))); };
    const float t = float(now_s);  // [U-665] every wobble, sway and jitter follows the real time (wig: the 12 Hz re-picks, eased)
    // a point with height: on a camera looking straight down height still lifts things a little, so flames and rocks stand
    const float lift = (cam3d_.on && !ground_pass_) ? 0.f : std::max(0.f, 0.6f - view_.hz) * view_.zoom;
    const auto P = [&](float px, float py, float ph) {
        WorldPt q = world_pt(px, py, ph);
        q.y -= ph * lift;
        return q;
    };

    // a flame: a teardrop whose round end sits at c and whose point reaches toward tp (seen from anywhere);
    // [U-558] grow (px) makes it bigger all round: drawn first in a dark tone of the same hue, it is the thin edge (no ink)
    const auto flame = [&](float cx, float cy, float ch, float tx, float ty, float th, float rw, Rgba fill, float grow = 0) {
        const WorldPt C = P(cx, cy, ch), T = P(tx, ty, th);
        if (!C.ok || !T.ok) return;
        float ux = T.x - C.x, uy = T.y - C.y;
        const float l = std::max(0.001f, std::hypot(ux, uy));
        ux /= l, uy /= l;
        const float qx = -uy, qy = ux, rs = rw * C.s + grow;
        Pts s;
        s.add(T.x + ux * grow, T.y + uy * grow);
        for (int i = 0; i <= 12; ++i) {
            const float a = kTau / 4 + float(i) / 12 * kTau / 2;
            s.add(C.x + rs * (std::cos(a) * ux + std::sin(a) * qx), C.y + rs * (std::cos(a) * uy + std::sin(a) * qy));
        }
        fill_fan(r_, s, fill);
    };
    // a round cel blob (a drop, the head of a wave): flat, a light crescent on top, [U-558] a 1 px edge of its own hue
    const auto blob = [&](float bx, float by, float bh, float rad, Rgba fill, Rgba lit, Rgba edge) {
        const WorldPt p = P(bx, by, bh);
        if (!p.ok) return;
        const float rr = rad * p.s;
        if (rr < 0.8f) return;
        fill_ellipse(r_, p.x, p.y, rr, rr, fill, 18);
        fill_ellipse(r_, p.x - rr * 0.22f, p.y - rr * 0.28f, rr * 0.55f, rr * 0.45f, lit, 14);
        ellipse(r_, p.x, p.y, rr, rr, edge, 20);
    };
    // [U-558] a cel puff (steam, dust, frost): no edge; a shadow crescent at the lower right, a lit one at the upper left when given
    const auto puff = [&](float bx, float by, float bh, float rad, Rgba fill, Rgba shade, Rgba lit = {0, 0, 0, 0}) {
        const WorldPt p = P(bx, by, bh);
        if (!p.ok) return;
        const float rr = rad * p.s;
        if (rr < 0.8f) return;
        fill_ellipse(r_, p.x, p.y, rr, rr, fill, 18);
        fill_ellipse(r_, p.x + rr * 0.18f, p.y + rr * 0.22f, rr * 0.75f, rr * 0.5f, shade, 14);
        if (lit.a) fill_ellipse(r_, p.x - rr * 0.22f, p.y - rr * 0.28f, rr * 0.55f, rr * 0.45f, lit, 14);
    };
    // a rock: a prism with flat faces (lit top, two sides) and a 2 px ink edge (solid things keep their ink);
    // [U-558] mark 1 = a glowing lava crack on the side face, 2 = a black metal stripe
    const auto rock = [&](float rx, float ry, float h, float w, float lean_x, float lean_y, float top, Rgba lit, Rgba mid, Rgba dark, Rgba edge, int mark) {
        const WorldPt b0 = P(rx - w, ry, 0), b1 = P(rx, ry + w * 0.45f, 0), b2 = P(rx + w, ry, 0);
        const float tw = w * top;
        const WorldPt t0 = P(rx - tw + lean_x, ry + lean_y, h), t1 = P(rx + lean_x, ry + tw * 0.45f + lean_y, h), t2 = P(rx + tw + lean_x, ry + lean_y, h),
                      t3 = P(rx + lean_x, ry - tw * 0.45f + lean_y, h);
        if (!b0.ok || !b1.ok || !b2.ok || !t0.ok || !t1.ok || !t2.ok || !t3.ok) return;
        const SDL_FPoint B0{b0.x, b0.y}, B1{b1.x, b1.y}, B2{b2.x, b2.y}, T0{t0.x, t0.y}, T1{t1.x, t1.y}, T2{t2.x, t2.y}, T3{t3.x, t3.y};
        const auto at = [](SDL_FPoint a, SDL_FPoint b, float q) { return SDL_FPoint{a.x + (b.x - a.x) * q, a.y + (b.y - a.y) * q}; };
        quad(r_, B0, B1, T1, T0, dark);
        quad(r_, B1, B2, T2, T1, mid);
        if (mark == 1) {  // a crack from the foot to the top, bent through the middle of the face
            const SDL_FPoint a = at(B1, B2, 0.3f), c = at(T1, T2, 0.55f), m = at(at(B1, T1, 0.5f), at(B2, T2, 0.5f), 0.6f);
            bolt_seg(r_, a, m, 1, 1, kLavaCrack), bolt_seg(r_, m, c, 1, 1, kLavaCrack);
            bolt_seg(r_, a, m, 0, 0, kLavaHot), bolt_seg(r_, m, c, 0, 0, kLavaHot);
        } else if (mark == 2) {
            quad(r_, at(B1, T1, 0.40f), at(B2, T2, 0.40f), at(B2, T2, 0.55f), at(B1, T1, 0.55f), hex(0x2A2D33));
        }
        if (top > 0.02f) quad(r_, T0, T1, T2, T3, lit);
        Pts s;
        s.add(B0.x, B0.y), s.add(B1.x, B1.y), s.add(B2.x, B2.y), s.add(T2.x, T2.y), s.add(T3.x, T3.y), s.add(T0.x, T0.y);
        ink(r_, s, edge);
        line(r_, B1.x, B1.y, T1.x, T1.y, edge);
    };
    // a ribbon through world points (x, y, h) with a width per point: a 1 px rim of its own hue, three tones, white streaks inside
    const auto ribbon = [&](const std::array<float, 3>* wp, const float* ww, int n, Rgba edge, Rgba deep, Rgba midc, Rgba light, Rgba hi) {
        std::array<SDL_FPoint, 32> p{};
        std::array<float, 32> w{}, w1{}, w2{}, w3{};
        int m = 0;
        for (int i = 0; i < n && m < 32; ++i) {
            const WorldPt q = P(wp[i][0], wp[i][1], wp[i][2]);
            if (!q.ok) continue;
            p[std::size_t(m)] = {q.x, q.y};
            w[std::size_t(m)] = ww[i] * q.s + 1, w1[std::size_t(m)] = ww[i] * q.s, w2[std::size_t(m)] = ww[i] * q.s * 0.62f, w3[std::size_t(m)] = ww[i] * q.s * 0.28f;
            ++m;
        }
        if (m < 2) return;
        band(r_, p.data(), w.data(), m, edge);
        band(r_, p.data(), w1.data(), m, deep);
        band(r_, p.data(), w2.data(), m, midc, 0.25f);
        band(r_, p.data(), w3.data(), m, light, 0.9f);
        // [U-558] two white streaks inside the band, dashes (3 segments on, 2 off) that run along the flow; [U-665] they slide every
        // frame (a dash starts or ends inside a segment), they jumped a whole segment 18 times a second
        const float run = std::fmod(t * 18, 5.f);
        for (const float kk : {-0.30f, 0.35f})
            for (int i = 0; i + 1 < m; ++i) {
                const SDL_FPoint a = p[std::size_t(i)], b = p[std::size_t(i + 1)];
                float qx = -(b.y - a.y), qy = b.x - a.x;
                const float l = std::max(0.001f, std::hypot(qx, qy));
                qx /= l, qy /= l;
                const float oa = kk * w1[std::size_t(i)], ob = kk * w1[std::size_t(i + 1)];
                const float ph = std::fmod(float(i) + run, 5.f);  // where this segment starts in the 5-long pattern
                for (const float on : {0.f, 5.f}) {  // the dash that covers the pattern from `on` to on + 3
                    const float u0 = std::max(0.f, on - ph), u1 = std::min(1.f, on + 3 - ph);
                    if (u1 <= u0) continue;
                    const auto at = [&](float u, float d) { return SDL_FPoint{a.x + (b.x - a.x) * u + qx * (oa + (ob - oa) * u + d), a.y + (b.y - a.y) * u + qy * (oa + (ob - oa) * u + d)}; };
                    for (const float d : {0.f, 1.f}) {
                        const SDL_FPoint s0 = at(u0, d), s1 = at(u1, d);
                        line(r_, s0.x, s0.y, s1.x, s1.y, hi);
                    }
                }
            }
    };

    if (sub == SubElement::Lightning) {  // ------- [U-558] jagged white lines in cyan that writhe ([U-665] every frame), forks; no dark edge
        if (burst && age < 0.042f)  // a strike: one white frame first
            if (const WorldPt g = P(x, y, 0); g.ok) soft_disc(r_, g.x, g.y, R * 1.8f * g.s, R * 1.8f * g.s * g.flat, {255, 255, 255, 200}, true);
        const bool shown = !burst || age < 0.17f || (age >= 0.21f && age < 0.42f) || age >= 0.46f;  // then on, off, on
        if (!shown) return;
        struct Seg { SDL_FPoint a, b; };
        std::array<Seg, 64> main{}, forks{};
        int nm = 0, nf = 0;
        const auto add = [](std::array<Seg, 64>& to, int& n, const WorldPt& a, const WorldPt& b) {
            if (a.ok && b.ok && n < 64) to[std::size_t(n++)] = {{a.x, a.y}, {b.x, b.y}};
        };
        const bool charging = !moving && ring;
        if (charging) {  // gathering: three broken arcs orbit the body
            const float rr = R * 0.95f, spin = t * 1.5f * kTau;
            for (int b = 0; b < 3; ++b) {
                const int gap = int(rnd01(seed, std::uint32_t(b + 60)) * 6);  // ([U-665] each arc keeps its gap: it spins)
                WorldPt last{};
                for (int s = 0; s <= 6; ++s) {
                    const float a = spin + float(b) * kTau / 3 + float(s) / 6 * 1.2217f, d = rr + (wig(seed, std::uint32_t(b * 16 + s), t) - 0.5f) * 0.16f * R;
                    const WorldPt p = P(x + std::cos(a) * d, y + std::sin(a) * d, 30);
                    if (s && s - 1 != gap) add(main, nm, last, p);
                    last = p;
                }
            }
        } else {
            const float len = moving ? std::max(R * 3, 120.f) : R;
            for (int b = 0; b < (moving ? 2 : 5); ++b) {
                float ang = moving ? std::atan2(diry, dirx) + kTau / 2 + (wig(seed, std::uint32_t(b), t) - 0.5f) * 0.7f : wig(seed, std::uint32_t(b), t) * kTau;
                float px = x, py = y, ph = moving ? 40.f : 4.f + rnd01(seed, std::uint32_t(b)) * 20;
                WorldPt a = P(px, py, ph);
                for (int s = 0; s < 7 && a.ok; ++s) {
                    ang += (wig(seed, std::uint32_t(b * 16 + s), t) - 0.5f) * 1.9f;
                    const float st = len / 7;
                    px += std::cos(ang) * st, py += std::sin(ang) * st, ph += moving ? 0 : st * 0.35f;
                    const WorldPt c = P(px, py, ph);
                    if (!c.ok) break;
                    add(main, nm, a, c);
                    if (s == 2 || s == 4) {  // a fork: four short steps off to one side
                        const float side = wig(seed, std::uint32_t(b * 16 + s + 200), t) * 2 - 1;  // [U-665] (bends smoothly from one side to the other)
                        float fa = ang + side * (0.5f + 0.4f * wig(seed, std::uint32_t(b * 16 + s + 300), t)), fx = px, fy = py, fh = ph;
                        WorldPt fp = c;
                        for (int j = 0; j < 4; ++j) {
                            fa += (wig(seed, std::uint32_t(b * 64 + s * 8 + j + 400), t) - 0.5f) * 0.8f;
                            fx += std::cos(fa) * 0.4f * st, fy += std::sin(fa) * 0.4f * st, fh += moving ? 0 : 0.4f * st * 0.35f;
                            const WorldPt q = P(fx, fy, fh);
                            add(forks, nf, fp, q);
                            fp = q;
                        }
                    }
                    a = c;
                }
            }
        }
        for (int i = 0; i < nm; ++i) bolt_seg(r_, main[std::size_t(i)].a, main[std::size_t(i)].b, 2, 2, kBoltOuter);
        for (int i = 0; i < nm; ++i) bolt_seg(r_, main[std::size_t(i)].a, main[std::size_t(i)].b, 1, 1, kBoltInner);
        for (int i = 0; i < nm; ++i) bolt_seg(r_, main[std::size_t(i)].a, main[std::size_t(i)].b, 0, 0, kBoltCore);
        for (int i = 0; i < nf; ++i) bolt_seg(r_, forks[std::size_t(i)].a, forks[std::size_t(i)].b, 1, 1, kBoltOuter);
        for (int i = 0; i < nf; ++i) bolt_seg(r_, forks[std::size_t(i)].a, forks[std::size_t(i)].b, 0, 0, kBoltCore);
        if (charging)
            for (int i = 0; i < 6; ++i) {  // sparks on the circle
                const float a = wig(seed, std::uint32_t(i + 90), t) * kTau;
                if (const WorldPt p = P(x + std::cos(a) * R * 0.95f, y + std::sin(a) * R * 0.95f, 30); p.ok) fill_circle(r_, p.x, p.y, 1.5f, kBoltCore, 6);
            }
        const WorldPt h = P(x, y, moving ? 40.f : 20.f);
        if (h.ok) {  // a white star with a thin cyan edge where it is
            Pts s;
            const float rr = (moving ? R * 0.6f : R * 0.35f) * h.s;
            for (int i = 0; i < 10; ++i) {
                const float a = float(i) / 10 * kTau + t * 8.4f;  // [U-665] (it turned 0.7 rad 12 times a second)
                const float q = (i % 2 ? 0.42f : 1.f) * rr;
                s.add(h.x + std::cos(a) * q, h.y + std::sin(a) * q);
            }
            fill_fan(r_, s, kBoltCore);
            ink(r_, s, with_alpha(kBoltOuter, 255), 1);
        }
        return;
    }
    if (el == Element::Water) {  // ------- water and ice
        if (sub == SubElement::Ice) {
            if (moving) {  // [U-558] a shard: a two-tone diamond with a 1 px edge, small ones and frost puffs behind it
                const auto diamond = [&](float cx, float cy, float sc) {
                    const WorldPt tip = P(cx + dirx * R * 1.4f * sc, cy + diry * R * 1.4f * sc, 40), tail = P(cx - dirx * R * 1.2f * sc, cy - diry * R * 1.2f * sc, 40),
                                  s0 = P(cx + nx * R * 0.35f * sc, cy + ny * R * 0.35f * sc, 40), s1 = P(cx - nx * R * 0.35f * sc, cy - ny * R * 0.35f * sc, 40);
                    if (!tip.ok || !tail.ok || !s0.ok || !s1.ok) return;
                    const bool up0 = s0.y < s1.y;  // the upper half catches the light
                    fill_tri(r_, {tip.x, tip.y}, {s0.x, s0.y}, {tail.x, tail.y}, up0 ? kIceLit : kIceDark);
                    fill_tri(r_, {tip.x, tip.y}, {s1.x, s1.y}, {tail.x, tail.y}, up0 ? kIceDark : kIceLit);
                    Pts e;
                    e.add(tip.x, tip.y), e.add(s0.x, s0.y), e.add(tail.x, tail.y), e.add(s1.x, s1.y);
                    ink(r_, e, kIceEdge, 1);
                };
                for (int i = 3; i >= 1; --i) {
                    const float d = R * (1.6f * float(i) + 0.8f);
                    puff(x - dirx * d, y - diry * d, 30, R * (0.42f - 0.08f * float(i)), kFrost, kFrostShade);
                }
                static constexpr float kSc[3] = {0.45f, 0.32f, 0.22f};
                for (int i = 3; i >= 1; --i) diamond(x - dirx * R * 1.6f * float(i), y - diry * R * 1.6f * float(i), kSc[i - 1]);
                diamond(x, y, 1);
            } else if (k != FxKind::Steam) {  // [U-558] tall thin spikes rise one after another outward, frost puffs at their feet
                const float shatter = std::clamp((life - 0.82f) * 5.5f, 0.f, 1.f);
                const WorldPt g = P(x, y, 0);
                if (g.ok) {
                    fill_ellipse(r_, g.x, g.y, R * 1.15f * g.s, R * 1.15f * g.s * g.flat, A(with_alpha(kFrost, 150)), 32);
                    ellipse(r_, g.x, g.y, R * 1.15f * g.s, R * 1.15f * g.s * g.flat, A(kIceMid), 32);
                }
                const int n = std::clamp(int(R / 16), 5, 14);
                struct S { float x, y, h, w, lx, ly, depth, dly; };
                std::array<S, 14> sh{};
                for (int i = 0; i < n; ++i) {
                    const float a = rnd01(seed, std::uint32_t(i + 80)) * kTau, d = R * 0.75f * std::sqrt(rnd01(seed, std::uint32_t(i + 120))), dly = d / R * 0.15f;
                    const float h = (55 + (1 - d / R) * R * 1.4f + rnd01(seed, std::uint32_t(i + 160)) * 30) * pop(age - dly, 0.08f) * (1 - shatter);
                    sh[std::size_t(i)] = {x + std::cos(a) * d, y + std::sin(a) * d, h, (0.08f + 0.05f * rnd01(seed, std::uint32_t(i + 200))) * R + 6, std::cos(a) * h * 0.2f, std::sin(a) * h * 0.2f,
                                          P(x + std::cos(a) * d, y + std::sin(a) * d, 0).y, dly};
                }
                std::sort(sh.begin(), sh.begin() + n, [](const S& a, const S& b) { return a.depth < b.depth; });
                for (int i = 0; i < n; ++i) {  // a spike: split down the middle, light left, dark right; its foot lies across the screen (seen from anywhere)
                    const S& s = sh[std::size_t(i)];
                    if (s.h <= 4) continue;
                    const WorldPt b = P(s.x, s.y, 0), tp = P(s.x + s.lx, s.y + s.ly, s.h);
                    if (!b.ok || !tp.ok) continue;
                    const SDL_FPoint B0{b.x - s.w * b.s, b.y}, B1{b.x, b.y}, B2{b.x + s.w * b.s, b.y}, T{tp.x, tp.y};
                    fill_tri(r_, B0, B1, T, kIceLit);
                    fill_tri(r_, B1, B2, T, kIceDark);
                    Pts e;
                    e.add(B0.x, B0.y), e.add(T.x, T.y), e.add(B2.x, B2.y);
                    ink(r_, e, kIceEdge, 1);
                    line(r_, B1.x, B1.y, T.x, T.y, kFrost);
                }
                for (int i = 0; i < n; ++i) {  // frost puffs 0.04 s after their spike
                    const S& s = sh[std::size_t(i)];
                    const float g2 = pop(age - s.dly - 0.04f, 0.08f) * (1 - shatter);
                    if (g2 <= 0) continue;
                    for (int side = -1; side <= 1; side += 2)
                        puff(s.x + float(side) * s.w * 0.8f, s.y, 4, s.w * (0.9f + 0.3f * rnd01(seed, std::uint32_t(i * 2 + side + 240))) * g2, kFrost, kFrostShade);
                }
                if (shatter > 0 && !shard_burst_[f.id]) shard_burst_[f.id] = true, particles_.burst(Element::Water, SubElement::Ice, x, y, R, {220, 240, 255, 255}, 3.f);
            }
            return;
        }
        if (sub == SubElement::Steam) {  // [U-558] pale cel clouds rising, a blue-grey curl hook on each, no edge
            for (int i = 0; i < 10; ++i) {
                const float a = rnd01(seed, std::uint32_t(i)) * kTau + age * 0.3f, d = R * 0.8f * rnd01(seed, std::uint32_t(i + 30));
                const float q = std::fmod(age * 0.4f + float(i) * 0.1f, 1.f), px = x + std::cos(a) * d, py = y + std::sin(a) * d, ph = 20 + q * 90, rad = R * (0.22f + q * 0.18f);
                const std::uint8_t al = std::uint8_t(210 * (1 - q));
                puff(px, py, ph, rad, with_alpha(kSteam, al), with_alpha(kSteamShade, al));
                const WorldPt p = P(px, py, ph);
                if (!p.ok) continue;
                const float rr = rad * p.s * 0.55f, a0 = rnd01(seed, std::uint32_t(i)) * kTau;
                for (int s = 0; s < 6; ++s) {  // a 100° hook
                    const float b0 = a0 + float(s) / 6 * 1.745f, b1 = a0 + float(s + 1) / 6 * 1.745f;
                    const float x0 = p.x + std::cos(b0) * rr, y0 = p.y + std::sin(b0) * rr, x1 = p.x + std::cos(b1) * rr, y1 = p.y + std::sin(b1) * rr;
                    line(r_, x0, y0, x1, y1, with_alpha(kSteamShade, al)), line(r_, x0, y0 + 1, x1, y1 + 1, with_alpha(kSteamShade, al));
                }
            }
            return;
        }
        // water, blood, mud: three tones and white ([U-558] water: the brighter blues of the reference)
        const bool blood = sub == SubElement::Blood, mud = sub == SubElement::Mud;
        const Rgba edge = blood ? Rgba{70, 5, 15, 255} : mud ? Rgba{55, 38, 22, 255} : kWaterEdge;
        const Rgba deep = blood ? Rgba{150, 18, 32, 240} : mud ? Rgba{110, 80, 50, 240} : kWaterDeep;
        const Rgba midc = blood ? Rgba{200, 40, 55, 240} : mud ? Rgba{150, 115, 75, 240} : kWaterMid;
        const Rgba light = blood ? Rgba{240, 110, 120, 240} : mud ? Rgba{190, 160, 115, 240} : kWaterLight;
        const Rgba hi = blood || mud ? Rgba{255, 255, 255, 255} : kWaterWhite;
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
            for (int i = 0; i < 8; ++i) {  // [U-558] spray: white teardrops thrown ahead, pointing back ([U-665] drifting every frame)
                const float a = std::atan2(diry, dirx) + (wig(seed, std::uint32_t(i), t) - 0.5f) * 2.443f;
                const float d = R * (1.f + 0.6f * wig(seed, std::uint32_t(i + 9), t)), px = x + std::cos(a) * d, py = y + std::sin(a) * d, ph = 34 + wig(seed, std::uint32_t(i + 18), t) * 16;
                flame(px, py, ph, px - dirx * R * 0.22f, py - diry * R * 0.22f, ph, R * 0.08f, hex(0xFFFFFF, 235));
            }
        } else if (ring) {  // a ring of water spinning at the feet: a closed ribbon that waves up and down
            std::array<std::array<float, 3>, 25> wp{};
            std::array<float, 25> ww{};
            const float spin = t * 7.8f;
            for (int i = 0; i < 25; ++i) {
                const float a = float(i) / 24 * kTau + spin;
                wp[std::size_t(i)] = {x + std::cos(a) * R * 0.85f, y + std::sin(a) * R * 0.85f, 20 + std::sin(a * 3 + t * 5) * 9};
                ww[std::size_t(i)] = R * 0.13f;
            }
            ribbon(wp.data(), ww.data(), 25, edge, deep, midc, light, hi);
        } else if (burst) {  // a splash: a crown of drops thrown up, rings on the ground
            if (!f.armed) return;
            const WorldPt g = P(x, y, 0);
            for (int w = 0; w < 3 && g.ok; ++w) {
                const float q = std::fmod(age * 1.3f + float(w) * 0.33f, 1.f), rr = R * (0.3f + q) * g.s;
                ellipse(r_, g.x, g.y, rr, rr * g.flat, A(edge, 1 - q), 40);
                ellipse(r_, g.x, g.y - 2, rr, rr * g.flat, A(hi, 1 - q), 40);
            }
            const float tt = std::min(age * 1.3f, 1.6f);
            const Rgba tone[3] = {deep, midc, light};
            for (int i = 0; i < 14; ++i) {  // drops as small flames pointing the way they fly, in three blues
                const float a = float(i) / 14 * kTau + rnd01(seed, std::uint32_t(i)) * 0.4f, sp = R * (0.55f + rnd01(seed, std::uint32_t(i + 20)) * 0.6f);
                const float up = 120 + rnd01(seed, std::uint32_t(i + 40)) * R * 1.4f, h0 = up * tt - 160 * tt * tt;
                if (h0 <= 2) continue;
                const float px = x + std::cos(a) * sp * tt, py = y + std::sin(a) * sp * tt;
                flame(px, py, h0, px - std::cos(a) * R * 0.25f, py - std::sin(a) * R * 0.25f, h0 - (up - 320 * tt) * 0.08f, R * 0.09f * keep, tone[i % 3]);
            }
            for (int i = 0; i < 10; ++i) {  // white dots above the crown
                const float a = (float(i) + 0.5f) / 10 * kTau + rnd01(seed, std::uint32_t(i + 60)) * 0.4f, sp = R * (0.5f + rnd01(seed, std::uint32_t(i + 70)) * 0.5f);
                const float up = 120 + rnd01(seed, std::uint32_t(i + 80)) * R * 1.4f, h0 = 1.3f * (up * tt - 160 * tt * tt);
                if (h0 <= 2) continue;
                if (const WorldPt p = P(x + std::cos(a) * sp * tt, y + std::sin(a) * sp * tt, h0); p.ok) fill_circle(r_, p.x, p.y, std::max(1.f, R * 0.03f * p.s * keep), hi, 8);
            }
            for (int i = 0; i < 10 && brk > 0; ++i) {  // the crown breaks into drops that fly on and fall
                const float a = rnd01(seed, std::uint32_t(i + 100)) * kTau, d = R * (0.6f + 0.3f * rnd01(seed, std::uint32_t(i + 110))) + R * 0.9f * brk;
                if (const WorldPt p = P(x + std::cos(a) * d, y + std::sin(a) * d, 70 * (1 - brk * brk)); p.ok) fill_circle(r_, p.x, p.y, std::max(1.f, R * 0.06f * p.s * keep), i % 2 ? light : hi, 8);
            }
            blob(x, y, 18, R * 0.55f * std::clamp(1.2f - age * 1.6f, 0.f, 1.f), midc, light, midc);
            if (!shard_burst_[f.id]) shard_burst_[f.id] = true, particles_.burst(Element::Water, SubElement::Water, x, y, R, {225, 245, 255, 255}, 5.f);
        } else {  // a pool: flat blue with a rim and white curls that drift round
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
    if (el == Element::Fire) {  // ------- [U-558] layered pointed flames: darkest outside, a near-white core; a 1 px edge of the rim's hue, no ink
        FirePal pal = sub == SubElement::BlueFire ? kBlueFire : kFire;
        if (sub == SubElement::Combustion) pal = {mixc(col, {215, 40, 20, 255}, 55), mixc(col, {255, 140, 25, 255}, 55), {255, 232, 110, 255}, {255, 248, 220, 255}, {95, 18, 8, 200}};  // its own look
        const bool blue = sub == SubElement::BlueFire, comet = comet_q_ >= 1.f;  // the comet's power: bigger flames, a whiter core
        if (comet) pal.core = kCometCore;
        const float big = comet ? 1.25f : 1.f;
        if (moving) {  // a fireball: a head of three lobes, a long tail swinging, flecks tearing off behind
            const float Rb = R * big, sw = (wig(seed, 7, t) - 0.5f) * Rb * 0.7f;
            for (int pass = 0; pass < 2; ++pass) {  // the rim lobes: their edge first, then the fill (one outline round all three)
                const Rgba c = pass ? pal.rim : pal.edge;
                const float g = pass ? 0.f : 1.f;
                for (int side = -1; side <= 1; side += 2) {
                    const float cx = x + nx * float(side) * Rb * 0.38f - dirx * Rb * 0.2f, cy = y + ny * float(side) * Rb * 0.38f - diry * Rb * 0.2f;
                    flame(cx, cy, 32, cx - dirx * Rb * 2.6f + nx * sw * 0.6f, cy - diry * Rb * 2.6f + ny * sw * 0.6f, 42, Rb * 0.62f, c, g);
                }
                flame(x, y, 32, x - dirx * Rb * 4.5f + nx * sw, y - diry * Rb * 4.5f + ny * sw, 44, Rb * 0.95f, c, g);
            }
            flame(x, y, 33, x - dirx * Rb * 3.f + nx * sw * 0.7f, y - diry * Rb * 3.f + ny * sw * 0.7f, 40, Rb * 0.72f, pal.orange);
            flame(x, y, 34, x - dirx * Rb * 1.8f + nx * sw * 0.4f, y - diry * Rb * 1.8f + ny * sw * 0.4f, 36, Rb * 0.45f, pal.yellow);
            flame(x + dirx * Rb * 0.15f, y + diry * Rb * 0.15f, 35, x - dirx * Rb * 0.9f, y - diry * Rb * 0.9f, 34, Rb * 0.28f, pal.core);
            for (int i = 0; i < 6; ++i) {  // flecks: born far behind, drifting back and shrinking
                const float q = std::fmod(t / 0.35f + float(i) / 6, 1.f), d = Rb * (3.f + 1.5f * rnd01(seed, std::uint32_t(i)) + 2 * q);
                const float side = (rnd01(seed, std::uint32_t(i + 20)) - 0.5f) * Rb * 1.4f, px = x - dirx * d + nx * side, py = y - diry * d + ny * side, sz = Rb * 0.22f * (1 - q);
                flame(px, py, 40, px - dirx * sz * 3, py - diry * sz * 3, 44, sz, i % 2 ? pal.yellow : pal.orange);
            }
        } else {
            const int n = std::clamp(int(R / 14), 5, 22);
            const WorldPt g = P(x, y, 0);
            if (g.ok) fill_ellipse(r_, g.x, g.y, R * 1.05f * g.s, R * 1.05f * g.s * g.flat, A(with_alpha(pal.orange, 70)), 32);
            struct F { float x, y, h, depth; int i; };
            std::array<F, 22> fl{};
            for (int i = 0; i < n; ++i) {  // each one snaps up a moment after the one before
                const float a = rnd01(seed, std::uint32_t(i)) * kTau, d = R * 0.85f * std::sqrt(rnd01(seed, std::uint32_t(i + 40)));
                const float h = (50 + rnd01(seed, std::uint32_t(i + 80)) * R) * (0.85f + 0.3f * wig(seed, std::uint32_t(i + 300), t)) * pop(age - float(i) * 0.012f) * big * keep * (blue ? 1.15f : 1.f);
                fl[std::size_t(i)] = {x + std::cos(a) * d, y + std::sin(a) * d, h, P(x + std::cos(a) * d, y + std::sin(a) * d, 0).y, i};
            }
            std::sort(fl.begin(), fl.begin() + n, [](const F& a, const F& b) { return a.depth < b.depth; });
            static constexpr float kH[4] = {1.f, 0.72f, 0.46f, 0.24f}, kW[4] = {1.f, 0.7f, 0.45f, 0.25f}, kB[4] = {0.8f, 0.6f, 0.4f, 0.25f};
            const Rgba tone[4] = {pal.rim, pal.orange, pal.yellow, pal.core};
            for (int j = 0; j < n; ++j) {
                const F& q = fl[std::size_t(j)];
                if (q.h < 6) continue;
                const float w = (13 + R * 0.08f) * big * keep * (blue ? 0.8f : 1.f), sw = (wig(seed, std::uint32_t(q.i), t) - 0.5f) * w * 1.6f;
                flame(q.x, q.y, w * kB[0], q.x + sw, q.y, q.h, w, pal.edge, 1);
                for (int l = 0; l < 4; ++l) flame(q.x, q.y, w * kB[l], q.x + sw * (1 - 0.15f * float(l)), q.y, q.h * kH[l], w * kW[l], tone[l]);
            }
            for (int i = 0; i < 10 && brk > 0; ++i) {  // the fire tears into flecks flying out and up
                const float a = float(i) / 10 * kTau + rnd01(seed, std::uint32_t(i + 500)) * 0.5f, d = R * (0.4f + 0.4f * rnd01(seed, std::uint32_t(i + 510))) + R * 0.9f * brk;
                const float px = x + std::cos(a) * d, py = y + std::sin(a) * d, ph = 20 + 40 * brk, sz = R * 0.07f * keep * big;
                flame(px, py, ph, px + std::cos(a) * sz * 3, py + std::sin(a) * sz * 3, ph + sz, sz, i % 2 ? pal.yellow : pal.orange);
            }
        }
        return;
    }
    if (el == Element::Earth) {  // ------- angular rocks with flat faces (2 px ink: solid things), cel dust clouds
        const bool lava = sub == SubElement::Lava, metal = sub == SubElement::Metal;
        const Rgba lit = lava ? kLavaBubble : metal ? Rgba{210, 216, 226, 255} : Rgba{214, 184, 140, 255};
        const Rgba mid = lava ? hex(0xA64A1A) : metal ? Rgba{140, 146, 158, 255} : Rgba{166, 132, 96, 255};
        const Rgba dark = lava ? hex(0x44200E) : metal ? Rgba{80, 85, 96, 255} : Rgba{112, 86, 62, 255};
        const Rgba edge = lava ? hex(0x1A0A04) : Rgba{40, 28, 20, 255};
        const auto dusta = [&](Rgba c, float a) { return with_alpha(c, std::uint8_t(float(c.a) * a)); };
        if (moving) {  // a boulder that rolls, with dust behind it
            for (int i = 0; i < 5; ++i) {
                const float q = float(i + 1) / 6;
                puff(x - dirx * R * 4 * q, y - diry * R * 4 * q, 10 + q * 10, R * (0.35f + q * 0.4f), dusta(kDust, 1 - q), dusta(kDustShade, 1 - q), dusta(kDustLit, 1 - q));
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
        } else if (lava && k == FxKind::Field) {  // [U-558] a lava pool: cracks glow first, then the ground melts; dark crust plates float on red
            const WorldPt g = P(x, y, 0);
            if (!g.ok) return;
            const float pool = std::clamp((age - 0.25f) / 0.2f, 0.f, 1.f);
            if (pool < 1)
                for (int c = 0; c < 6; ++c) {
                    const float a = (float(c) + rnd01(seed, std::uint32_t(c + 580)) * 0.6f) / 6 * kTau, L = R * std::min(1.f, age / 0.25f);
                    if (const WorldPt e = P(x + std::cos(a) * L, y + std::sin(a) * L, 0); e.ok)
                        bolt_seg(r_, {g.x, g.y}, {e.x, e.y}, 1, 1, with_alpha(kLavaRed, 255)), bolt_seg(r_, {g.x, g.y}, {e.x, e.y}, 0, 0, kLavaHot);
                }
            if (pool <= 0) return;
            const auto pa = [&](Rgba c) { return with_alpha(c, std::uint8_t(float(c.a) * pool)); };
            fill_ellipse(r_, g.x, g.y, R * g.s, R * g.s * g.flat, pa(kLavaRed), 40);
            for (int i = 0; i < 7; ++i) {
                const float ca = rnd01(seed, std::uint32_t(i + 600)) * kTau, cd = R * 0.75f * std::sqrt(rnd01(seed, std::uint32_t(i + 620)));
                const float cx = x + std::cos(ca) * cd, cy = y + std::sin(ca) * cd, pr = R * (0.16f + 0.10f * rnd01(seed, std::uint32_t(i + 640)));
                const WorldPt pc = P(cx, cy, 0);
                if (!pc.ok) continue;
                Pts s;
                const int nv = rnd01(seed, std::uint32_t(i + 660)) < 0.5f ? 5 : 6;
                for (int v = 0; v < nv; ++v) {
                    const float b = (float(v) + rnd01(seed, std::uint32_t(i * 8 + v + 680)) * 0.5f) / float(nv) * kTau, rad = pr * (0.75f + 0.25f * rnd01(seed, std::uint32_t(i * 8 + v + 760)));
                    if (const WorldPt p = P(cx + std::cos(b) * rad, cy + std::sin(b) * rad, 0); p.ok) s.add(p.x, p.y);
                }
                fill_fan(r_, s, pa(kLavaCrust));
                for (int v = 0; v < s.n; ++v) {  // a hot yellow line just outside, the top-left edges lit
                    const SDL_FPoint a = s.p[std::size_t(v)], b = s.p[std::size_t((v + 1) % s.n)];
                    float ox = (a.x + b.x) / 2 - pc.x, oy = (a.y + b.y) / 2 - pc.y;
                    const float l = std::max(0.001f, std::hypot(ox, oy));
                    ox /= l, oy /= l;
                    line(r_, a.x + ox * 1.5f, a.y + oy * 1.5f, b.x + ox * 1.5f, b.y + oy * 1.5f, pa(with_alpha(kLavaHot, 160)));
                    if (ox + oy < 0) line(r_, a.x, a.y, b.x, b.y, pa(kLavaCrustLit));
                }
            }
            for (int i = 0; i < 5; ++i) {  // bubbles swell and pop, each on its own 0.6 s loop
                const float ph = std::fmod(t / 0.6f + rnd01(seed, std::uint32_t(i + 700)), 1.f), a = rnd01(seed, std::uint32_t(i + 710)) * kTau, d = R * 0.7f * std::sqrt(rnd01(seed, std::uint32_t(i + 720)));
                if (const WorldPt p = P(x + std::cos(a) * d, y + std::sin(a) * d, 0); p.ok) fill_circle(r_, p.x, p.y, std::max(1.f, R * 0.04f * ph * p.s), pa(kLavaBubble), 10);
            }
        } else {  // rocks break up out of the ground and stand; dust rolls out from their feet
            if (const WorldPt g = P(x, y, 0); g.ok && (burst || k == FxKind::Field))
                for (int kk = 0; kk < 2; ++kk) {  // [U-558] pale shock rings on the ground, under everything
                    const float p = age / 0.35f + float(kk) * 0.5f, rr = R * (0.3f + p) * g.s;
                    if (p >= 1) continue;
                    const Rgba rc = hex(0xE6DCC4, std::uint8_t(200 * (1 - p)));
                    ellipse(r_, g.x, g.y, rr, rr * g.flat, rc, 40), ellipse(r_, g.x, g.y, rr + 1, rr * g.flat + 1, rc, 40);
                }
            const int n = std::clamp(int(R / 14), 5, 12);
            for (int i = 0; i < 10; ++i) {
                const float a = rnd01(seed, std::uint32_t(i + 120)) * kTau, q = std::min(1.f, age * 1.3f);
                puff(x + std::cos(a) * R * q, y + std::sin(a) * R * q, 8 + q * 14, R * (0.16f + q * 0.12f), dusta(kDust, (1 - q) * fade), dusta(kDustShade, (1 - q) * fade), dusta(kDustLit, (1 - q) * fade));
            }
            struct S { float x, y, h, w, depth; float lx, ly; };
            std::array<S, 12> sh{};
            const float turn = float(std::int8_t(f.vpad)) * 3.f * 0.0174533f * age;  // [U-561] the ground turns: the rocks go round with it
            for (int i = 0; i < n; ++i) {  // [U-558] each snaps up in two frames, one after another (metal: no overshoot)
                const float a = rnd01(seed, std::uint32_t(i)) * kTau + turn, d = R * 0.78f * std::sqrt(rnd01(seed, std::uint32_t(i + 40)));
                const float rise = metal ? std::min(1.f, pop(age - float(i) * 0.02f, 0.08f)) : pop(age - float(i) * 0.02f, 0.08f);
                const float h = (40 + rnd01(seed, std::uint32_t(i + 80)) * R * 0.8f) * rise * keep;
                sh[std::size_t(i)] = {x + std::cos(a) * d, y + std::sin(a) * d, h, 15 + R * 0.12f, P(x + std::cos(a) * d, y + std::sin(a) * d, 0).y, std::cos(a) * h * 0.22f, std::sin(a) * h * 0.22f};
            }
            for (int i = 0; i < 6 && age < 0.45f; ++i) {  // [U-558] pebbles thrown out from the rocks
                const S& from = sh[std::size_t(int(rnd01(seed, std::uint32_t(i + 800)) * float(n)) % n)];
                const float a = std::atan2(from.y - y, from.x - x) + (rnd01(seed, std::uint32_t(i + 810)) - 0.5f) * 1.2f, d = R * 1.2f * age, ph = 260 * age - 600 * age * age;
                if (ph < 0) continue;
                const WorldPt p = P(from.x + std::cos(a) * d, from.y + std::sin(a) * d, ph);
                if (!p.ok) continue;
                const float s = std::max(2.f, R * 0.05f * p.s), rot = age * 10 + float(i);
                Pts q;
                for (int v = 0; v < 4; ++v) q.add(p.x + std::cos(rot + float(v) * kTau / 4) * s, p.y + std::sin(rot + float(v) * kTau / 4) * s);
                fill_fan(r_, q, mid);
                ink(r_, q, edge, 1);
            }
            std::sort(sh.begin(), sh.begin() + n, [](const S& a, const S& b) { return a.depth < b.depth; });
            for (int i = 0; i < n; ++i) {
                const S& s = sh[std::size_t(i)];
                if (s.h > 3) rock(s.x, s.y, s.h, s.w, s.lx, s.ly, 0.45f, lit, mid, dark, edge, lava ? 1 : metal ? 2 : 0);
            }
        }
        return;
    }
    if (el == Element::Air) {  // ------- [U-558] cool pale-blue curved strokes (never white) that appear and vanish, a hook at the end
        if (k == FxKind::Wave && f.width >= 400) {  // [U-566] a wall of wind: curved strokes across its whole width, dust rolling at its foot
            const float half = float(f.width) / 2, px = -diry, py = dirx;
            for (int i = 0; i < 16; ++i) {  // the dust at its foot: small clouds, scattered, rolling
                const float u = (rnd01(seed, std::uint32_t(i)) * 2 - 1) * 0.95f, back = 10 + rnd01(seed, std::uint32_t(i + 30)) * 70;
                const float ph = std::fmod(t * 1.5f + rnd01(seed, std::uint32_t(i + 60)), 1.f);
                const auto fadec = [&](Rgba c) { return with_alpha(c, std::uint8_t(float(c.a) * 0.75f * (1 - ph))); };
                puff(x + px * u * half - dirx * back, y + py * u * half - diry * back, 6 + ph * 30, 9 + ph * 12 + rnd01(seed, std::uint32_t(i + 90)) * 6, fadec(kDust), fadec(kDustShade), fadec(kDustLit));
            }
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
                band(r_, p.data(), w.data(), m, kAirRim);
                band(r_, p.data(), w2.data(), m, kAirBody);
            }
            return;
        }
        const float spin = t * 6;
        const int arms = moving ? 3 : 4;
        for (int b = 0; b < arms; ++b) {
            // each stroke lives about 0.3 s: it swells and thins away, then a new one starts somewhere else
            const float cyc = t * 3.3f + float(b) / float(arms), ph = cyc - std::floor(cyc), alive = std::sin(ph * 3.14159f);
            const float start = rnd01(seed + std::uint32_t(cyc), std::uint32_t(b)) * kTau;
            std::array<SDL_FPoint, 24> p{};
            std::array<float, 24> w{}, w2{};
            int m = 0;
            for (int i = 0; i < 24; ++i) {
                const float q = float(i) / 23;
                const float a = spin + start + q * (k == FxKind::Tornado ? 9.f : 3.6f) + (q > 0.85f ? (q - 0.85f) / 0.15f * 1.2f : 0.f);  // a hook at the end
                const float rr = R * (k == FxKind::Tornado ? 0.25f + q * 0.75f : 0.35f + q * 0.65f) * (q > 0.85f ? 1 - (q - 0.85f) * 2.5f : 1.f);  // the curl at the end
                const WorldPt pt = P(x + std::cos(a) * rr, y + std::sin(a) * rr, k == FxKind::Tornado ? q * R * 2.6f : 18 + q * 22);
                if (!pt.ok) continue;
                p[std::size_t(m)] = {pt.x, pt.y};
                const float thick = std::sin(q * 3.14159f) * (3 + R * 0.04f) * pt.s * (moving ? 0.8f : 1.f) * alive;
                w[std::size_t(m)] = thick + 1.5f * alive, w2[std::size_t(m)] = thick;
                ++m;
            }
            band(r_, p.data(), w.data(), m, A(kAirRim));
            band(r_, p.data(), w2.data(), m, A(kAirBody));
        }
        if (moving)
            for (int s = -1; s <= 1; ++s) {  // thin streaks trailing behind, dashed, running back
                const float ox = x + nx * R * 0.5f * float(s), oy = y + ny * R * 0.5f * float(s);
                for (int j = 0; j < 9; ++j) {
                    if ((j + int(t * 18)) % 3 >= 2) continue;
                    const float d0 = R * 3 * float(j) / 9, d1 = R * 3 * float(j + 1) / 9;
                    const WorldPt a = P(ox - dirx * d0, oy - diry * d0, 30), c = P(ox - dirx * d1, oy - diry * d1, 30);
                    if (a.ok && c.ok) line(r_, a.x, a.y, c.x, c.y, kAirStreak);
                }
            }
        return;
    }
    // physical and the rest: a cel star of the impact ([U-558] it shrinks away instead of fading)
    const WorldPt h = P(x, y, 26);
    if (!h.ok) return;
    Pts s;
    const float rr = R * h.s * keep;
    for (int i = 0; i < 12; ++i) {
        const float a = float(i) / 12 * kTau;
        s.add(h.x + std::cos(a) * rr * (i % 2 ? 0.45f : 1.f), h.y + std::sin(a) * rr * (i % 2 ? 0.45f : 1.f));
    }
    fill_fan(r_, s, with_alpha(mixc(col, {255, 255, 255, 255}, 50), 230));
    ink(r_, s, {40, 30, 30, 230});
}

}  // namespace em
