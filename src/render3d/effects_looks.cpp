// [U-667] The description table of the 3D effects: every effect the server sends (net::NetFx: its kind × element / sub-element,
// shape, size, direction, life, sweet spot …) turned into the primitives of effects.hpp — as the old 2D looks drew it (client/drawn_fx.cpp,
// realistic_fx.cpp …: [U-667] D8 removed them, they are in git history), now as geometry in the one 3D world.
//   level 0 … 3 and the developer view: the exact hitbox on the ground (fill, edge, a hotter core, a glow), projectiles as balls
//   level 4: the drawn look ([U-558] cel: water ribbons in three blues with white streaks, layered red-orange-yellow flames, angular inked
//            rocks with dust, pale curved air strokes, cyan-white lightning) or the soft one ([U-556]: light, foam, smoke, crystals)
// Everything moves on the real time (U-665); the hitboxes stay the game's (U-639: an own picture lies on the exact hitbox).
#include <algorithm>
#include <array>
#include <cmath>
#include <format>

#include "render3d/fx_noise.hpp"
#include "core/combos.hpp"
#include "core/sky_effects.hpp"
#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
#include "game/content.hpp"
#include "game/sweet_region.hpp"
#include "game/mechanics/element_rules.hpp"
#include "game/world.hpp"
#include "map/places.hpp"
#include "net/protocol.hpp"
#include "render3d/effects.hpp"
#include "render3d/terrain.hpp"

namespace em::r3d {

namespace {
constexpr float kTau = 6.2831853f;
// [U-558] the palettes measured on the reference videos (work notes fx-reference.md): darkest tone outside, a near-white core
constexpr FxColor kWhite{255, 255, 255, 255};
constexpr FxColor kBoltInner = fx_hex(0xD9F2F3, 240), kBoltOuter = fx_hex(0x56D1DF, 150);
constexpr FxColor kWaterEdge = fx_hex(0x0B4FA0, 230), kWaterDeep = fx_hex(0x0A7FEF, 240), kWaterMid = fx_hex(0x36AEFB, 240), kWaterLight = fx_hex(0x8FD3F7, 245);
constexpr FxColor kIceLit = fx_hex(0x7DCCFB, 245), kIceMid = fx_hex(0x58A5F6, 245), kIceDark = fx_hex(0x4D92D9, 245), kFrost = fx_hex(0xC4E8FB, 230),
                  kFrostShade = fx_hex(0x8CB8D4, 230);
constexpr FxColor kSteam = fx_hex(0xD7F2FB, 210), kSteamShade = fx_hex(0x9CC6D8, 210);
struct FirePal {
    FxColor rim, orange, yellow, core, edge;
};
constexpr FirePal kFire{fx_hex(0xC2260A), fx_hex(0xF7740E), fx_hex(0xFCB72E), fx_hex(0xFBF4A0), fx_hex(0x7A0E02, 200)};
constexpr FirePal kBlueFire{fx_hex(0x3081C1), fx_hex(0x4EC3F6), fx_hex(0x99ECFC), fx_hex(0xEFFBFC), fx_hex(0x1E507F, 200)};
constexpr FxColor kCometCore = fx_hex(0xFFFBEA);
constexpr FxColor kDust = fx_hex(0xBBAB72, 210), kDustShade = fx_hex(0x8D6E3A, 200);
constexpr FxColor kLavaRed = fx_hex(0xF20E00, 230), kLavaHot = fx_hex(0xF1F763), kLavaBubble = fx_hex(0xE57F40);
constexpr FxColor kAirBody = fx_hex(0xB4D0F5, 150), kAirRim = fx_hex(0x7E91B8, 130), kAirStreak = fx_hex(0xDDE8F7, 130);  // [final-look] [U-682] see-through (were 230 / 200 / 170)

// [U-558] snap to full size: 112 % after `rise` seconds (2–3 frames at 24 fps), settles to 100 % 0.08 s later
float pop(float a, float rise = 0.10f) {
    if (a <= 0) return 0;
    if (a < rise) {
        const float q = a / rise;
        return 1.12f * q * q * (3 - 2 * q);
    }
    return 1.f + 0.12f * std::clamp(1.f - (a - rise) / 0.08f, 0.f, 1.f);
}
// the colour of an effect as the 2D view chose it (world_draw.cpp draw_world): the element, a sub-element's own, the heat of fire,
// a combination's, the skill's own
FxColor fx_colour(const net::NetFx& f) {
    const SubElement sub = SubElement(f.sub);
    std::uint32_t c = element_colour(base_element(sub));
    if (sub == SubElement::Lightning) c = 0xfff070;
    if (sub == SubElement::Lava) c = 0xff4a10;
    if (sub == SubElement::Ice) c = 0xb8f0ff;
    if (sub == SubElement::Steam) c = 0xe0e8f0;
    if (sub == SubElement::BlueFire) c = 0x40a0ff;
    if (sub == SubElement::Metal) c = 0xb8c0c8;
    if (sub == SubElement::Wood) c = 0x5aa040;  // [U-709] plants are green (they were the water's blue)
    if (f.combo == std::uint8_t(MixFx::Firestorm)) c = kMixFx[std::size_t(MixFx::Firestorm)].colour;  // [U-640]
    if (const HeatLevel* heat = heat_of(f.pad4)) c = heat->colour;  // [U-523] the fire's temperature decides its colour
    else if (fire_family(sub) && sub != SubElement::Lightning && sub != SubElement::BlueFire) c = kHeat[2].colour;
    if (f.vcol) c = f.vcol;  // [U-459] the skill's own colour
    return fx_hex(c);
}
// [U-720] where the hue of a skill's look is turned to: its own colour (vis.colour), else its champion's. The angle is in the IQ plane
// (Effects::tinted), from the hue its palette is made on to the accent's, at most ±50°; a palette with no hue (metal, steam) is coloured
// towards the accent instead; a physical skill's colour is already exact (none); a pale or dark accent has no hue to give (none)
FxTint fx_hue(const net::NetFx& f) {
    const auto iq = [](std::uint32_t rgb, float& chroma) {
        const float r = float((rgb >> 16) & 255), g = float((rgb >> 8) & 255), b = float(rgb & 255);
        const float i = 0.596f * r - 0.274f * g - 0.322f * b, q = 0.211f * r - 0.523f * g + 0.312f * b;
        chroma = std::hypot(i, q);
        return std::atan2(q, i);
    };
    FxTint none;
    const SubElement sub = SubElement(f.sub);
    const Element el = base_element(sub);
    if (el == Element::None) return none;
    std::uint32_t accent = f.vcol;
    if (!accent && f.vchamp >= 0 && std::size_t(f.vchamp) < champions().size()) accent = champions()[std::size_t(f.vchamp)].colour;
    float ca = 0, cb = 0;
    if (!accent) return none;
    const float a = iq(accent, ca);
    if (ca < 40.f) return none;
    const float strength = f.vcol ? 1.f : 0.6f;
    if (sub == SubElement::Metal || sub == SubElement::MetalArmor || sub == SubElement::Steam) {
        FxTint t;
        t.on = true, t.grey = true, t.accent = fx_hex(accent);
        t.accent.a = std::uint8_t(255.f * strength);
        return t;
    }
    std::uint32_t base = element_colour(el);  // the hue the look's palette is made on
    switch (sub) {
        case SubElement::Water: base = 0x36AEFB; break;
        case SubElement::Ice: base = 0x7DCCFB; break;
        case SubElement::Wood: base = 0x5AA040; break;
        case SubElement::Blood: base = 0xC83040; break;
        case SubElement::Mud: base = 0x966E3A; break;
        case SubElement::Air: base = 0xB4D0F5; break;
        case SubElement::Earth: case SubElement::EarthArmor: base = 0xA68460; break;
        case SubElement::Lava: base = 0xF1631A; break;
        case SubElement::Fire: case SubElement::Combustion: base = 0xF7740E; break;
        case SubElement::BlueFire: base = 0x4EC3F6; break;
        case SubElement::Lightning: base = 0x56D1DF; break;
        default: break;
    }
    const float b = iq(base, cb);
    float turn = a - b;
    while (turn > 3.14159265f) turn -= kTau;
    while (turn < -3.14159265f) turn += kTau;
    turn = std::clamp(turn, -0.87f, 0.87f) * strength;
    if (std::abs(turn) < 0.07f) return none;
    FxTint t;
    t.on = true, t.cs = std::cos(turn), t.sn = std::sin(turn);
    return t;
}
const HeatLevel* fx_heat(const net::NetFx& f) {
    const SubElement sub = SubElement(f.sub);
    if (const HeatLevel* h = heat_of(f.pad4)) return h;
    if (sub == SubElement::BlueFire) return &kHeat[5];
    if (fire_family(sub) && sub != SubElement::Lightning) return &kHeat[2];
    return nullptr;
}
}  // namespace

// ---------------------------------------------------------------- the exact hitbox as a decal
namespace {
FxDecal bounds_done(FxDecal d, float x0, float z0) {  // the shape's numbers from its middle
    d.x = x0, d.z = z0;
    if (d.shape == FxDecalShape::Circles)
        for (int i = 0; i < d.n; ++i) d.pts[std::size_t(i)][0] -= x0, d.pts[std::size_t(i)][1] -= z0;
    else if (d.shape == FxDecalShape::Polygon)
        for (int i = 0; i < (d.n + 1) / 2; ++i) d.pts[std::size_t(i)][0] -= x0, d.pts[std::size_t(i)][1] -= z0, d.pts[std::size_t(i)][2] -= x0, d.pts[std::size_t(i)][3] -= z0;
    return d;
}
}  // namespace

FxDecal fx_decal(const Shape& s) {
    FxDecal d;
    d.shape = FxDecalShape::Circles, d.n = std::min<int>(s.n, 12);
    float lx = 1e30f, hx = -1e30f, lz = 1e30f, hz = -1e30f;
    for (int i = 0; i < d.n; ++i) {
        const Circle& c = s.c[std::size_t(i)];
        d.pts[std::size_t(i)] = {float(c.x), float(c.y), float(c.r), 0};
        lx = std::min(lx, float(c.x - c.r)), hx = std::max(hx, float(c.x + c.r)), lz = std::min(lz, float(c.y - c.r)), hz = std::max(hz, float(c.y + c.r));
    }
    return d.n ? bounds_done(d, (lx + hx) / 2, (lz + hz) / 2) : d;
}
FxDecal fx_decal(const Poly& p) {
    FxDecal d;
    d.shape = FxDecalShape::Polygon, d.n = std::min<int>(p.n, 24);
    float lx = 1e30f, hx = -1e30f, lz = 1e30f, hz = -1e30f;
    for (int i = 0; i < d.n; ++i) {
        const float x = float(p.x[std::size_t(i)]), z = float(p.y[std::size_t(i)]);
        d.pts[std::size_t(i / 2)][std::size_t(i % 2 * 2)] = x, d.pts[std::size_t(i / 2)][std::size_t(i % 2 * 2 + 1)] = z;
        lx = std::min(lx, x), hx = std::max(hx, x), lz = std::min(lz, z), hz = std::max(hz, z);
    }
    return d.n >= 3 ? bounds_done(d, (lx + hx) / 2, (lz + hz) / 2) : FxDecal{};
}
namespace {
// The tip marker and sheet share the same local axes, even on a rotated, asymmetric cone.
void fit_axes(FxDecal& d, float dx, float dz) {
    const float l = std::hypot(dx, dz);
    if (l < 1e-3f) dx = 1.f, dz = 0.f;
    else
        dx /= l, dz /= l;
    float f0 = 1e9f, f1 = -1e9f, s0 = 1e9f, s1 = -1e9f;
    const auto add = [&](float x, float z, float r) {
        const float fw = x * dx + z * dz, sd = -x * dz + z * dx;
        f0 = std::min(f0, fw - r), f1 = std::max(f1, fw + r), s0 = std::min(s0, sd - r), s1 = std::max(s1, sd + r);
    };
    if (d.shape == FxDecalShape::Polygon)
        for (int i = 0; i < d.n; ++i) add(d.pts[std::size_t(i / 2)][std::size_t(i % 2 * 2)], d.pts[std::size_t(i / 2)][std::size_t(i % 2 * 2 + 1)], 0);
    else if (d.shape == FxDecalShape::Ring) add(d.pts[0][0], d.pts[0][1], d.pts[0][2]);
    else
        for (int i = 0; i < d.n; ++i) add(d.pts[std::size_t(i)][0], d.pts[std::size_t(i)][1], d.pts[std::size_t(i)][2]);
    d.pic_half_len = (f1 - f0) / 2, d.pic_half_wide = (s1 - s0) / 2, d.pic_off = (f0 + f1) / 2, d.pic_side_off = (s0 + s1) / 2;
    d.q = {dx, dz, 0, 0};
}
FxDecal script_decal(const FxScript& script, double tick) {
    return geo_is_poly(script.geo) ? fx_decal(script_poly(script)) : fx_decal(script_shape_at(script, tick));
}

// A projectile seen mid-flight, returning or emerging from fog has no
// reliable hand position. A team alone does not identify its source.
constexpr bool hand_launch(FxKind kind, int champion, int slot, int life) {
    return champion >= 0 && ((kind == FxKind::Auto && slot == 9) ||
                             (kind == FxKind::Bolt && life <= 24));
}
static_assert(hand_launch(FxKind::Bolt, 0, 6, 0) && !hand_launch(FxKind::Bolt, -1, 0, 0));
static_assert(!hand_launch(FxKind::Bolt, 1, 6, 120) && !hand_launch(FxKind::Auto, 0, 0, 0));

constexpr int effect_frame(int life, float age, const FxOwn& own) {
    const int frames = std::max(1, own.frames);
    if (own.mode == 1) return std::min(int(life * frames / 255), frames - 1);
    return int(age * float(own.fps));
}
static_assert(effect_frame(0, 0.f, {-1, 8, 24, 0}) == 0);
static_assert(effect_frame(255, 0.f, {-1, 8, 24, 1}) == 7);

FxDecal picture_decal(const FxScript& sc, double tick, int life, float age, const FxOwn& own) {
    const auto ps = picture_script(sc, own.mode);
    auto d = script_decal(ps, tick);
    // Keep the nominal hole clear in the artwork. The hitbox may have a
    // scalloped outer edge from its circles, drawn separately from the strip.
    if (ps.geo == Geo::Ring && ps.inner > 0 && ps.radius > ps.inner)
        d = fx_ring_decal(float(ps.x), float(ps.y), float(ps.radius), float(ps.inner));
    fx_fit_picture(d, own.picture, float(ps.dir.x), float(ps.dir.y), effect_frame(life, age, own), own.frames);
    d.fill = kWhite;
    return d;
}

void mark_hitbox(FxDecal& d, float dx, float dz) {
    if (d.shape != FxDecalShape::Polygon || !d.n) return;
    fit_axes(d, dx, dz);
    d.look = FxDecalLook::Hitbox;
    d.q[2] = std::hypot(dx, dz) > 1e-3f ? 1.f : 0.f;
}
FxDecal sweet_decal(const FxScript& sc, std::uint32_t tick) {
    return uses_sweet_polygon(sc) ? fx_decal(script_sweet_poly(sc)) : fx_decal(script_sweet(sc, tick));
}
}  // namespace

void fx_fit_picture(FxDecal& d, int picture, float dx, float dz, int frame, int frames) {
    fit_axes(d, dx, dz);
    d.look = FxDecalLook::Picture, d.picture = picture;
    frames = std::max(1, frames);
    d.q[2] = float(((frame % frames) + frames) % frames), d.q[3] = float(frames);
}

void Effects::set_hands(std::span<const FxHand> hands) { hands_.assign(hands.begin(), hands.end()); }

// ---------------------------------------------------------------- one effect
void Effects::add(const net::NetFx& f, const FxView& v, const FxOwn& own, const net::NetFxPoly* poly, const net::NetFx* hitbox) {
    const net::NetFx& hit = hitbox ? *hitbox : f;
    const FxKind k = FxKind(f.kind);
    if (k == FxKind::Steam) return;  // (a cloud of steam is drawn as a cloud, not as a skill)
    struct Fading {  // [U-682] this skill's primitives fade over the units' bodies
        bool& on;
        explicit Fading(bool& o) : on(o) { on = true; }
        ~Fading() { on = false; }
    } fading{fading_};
    auto [it, fresh] = tracks_.try_emplace(f.id);
    Track& tr = it->second;
    const bool reflected = !fresh && tr.team != int(f.team);
    if (fresh || reflected || tr.burst_done || tr.seen < now_ - 1.0 || tr.seen > now_) {
        tr = Track{};
        tr.born = now_;
        tr.team = f.team;
        tr.allow_hand = fresh;  // reflections and returns from fog have no new release
    }
    tr.seen = now_;
    if (f.armed && tr.armed < 0) tr.armed = now_;
    // Delayed effects begin their active animation when their telegraph arms.
    const float age = float(now_ - (tr.armed >= 0 ? tr.armed : tr.born));
    const SubElement sub = SubElement(f.sub);
    const FxColor col = fx_colour(f);
    const float x = float(f.x), z = float(f.y);
    comet_q_ = v.comet;
    struct Tinting {  // [U-720] this skill's own hue for everything its look draws (zones and the edge are drawn with it off)
        Effects& e;
        ~Tinting() { e.tint_ = {}; }
    } tinting{*this};
    if (v.level >= 4 && !v.dev) tint_ = fx_hue(f);
    group(Vec3{x, ground(x, z) + 30, z});
    const FxScript actual = net::fx_script(hit, poly);
    const FxScript sc = net::fx_script(f, poly);
    if (!v.dev && v.level > 0 && own.layers[0].picture >= 0) {
        const bool flying = net::fx_flies(k);
        const bool warning = !f.armed && (k == FxKind::Burst || k == FxKind::Field);
        FxDecal region = script_decal(sc, v.tick);
        if (sc.geo == Geo::Ring && sc.inner > 0 && sc.radius > sc.inner)
            region = fx_ring_decal(x, z, float(sc.radius), float(sc.inner));
        const float width = std::max(float(f.radius), float(f.width) * .5f);
        const auto motion=own.layers[0].motion;
        const bool blast=motion==LayerMotion::Blast;
        const bool sprite_bolt=motion==LayerMotion::Star || motion==LayerMotion::Bullet;
        const float size = motion==LayerMotion::Star || blast ? std::max(10.f,float(f.radius)) :
                           motion==LayerMotion::Bullet ? std::clamp(float(f.radius),74.f,110.f) :
                           motion==LayerMotion::Circuit ? std::max(10.f,float(f.radius)) :
                           k == FxKind::Wave && f.ally && Geo(f.geo) == Geo::Rect ? width :
                           flying ? std::clamp(width * 1.65f, 35.f, 230.f)
                                  : std::clamp(std::max(width, float(f.length) * .5f), 35.f, 730.f);
        Vec3 at{x, ground(x,z) + (flying ? 52.f : 6.f), z};
        const bool grounded_pose = flying && motion==LayerMotion::Poses;
        if (grounded_pose) at.y = ground(x,z);
        if (flying && !grounded_pose && tr.from_hand) {
            const float q = std::clamp(1.f - std::hypot(x-tr.start.x, z-tr.start.z)/250.f, 0.f, 1.f);
            at = at + (tr.hand-tr.start) * (q*q*(3.f-2.f*q));
        }
        if (flying) {
            const float floor = ground(at.x, at.z) + 3.f;
            for (const auto& layer : own.layers)
                if (layer.motion == LayerMotion::Fixed && layer.below > 0)
                    at.y = std::max(at.y, floor + size * layer.below);
        }
        const bool trail = own.layers[0].motion == LayerMotion::BladeTrail;
        if (trail) at.y += 39.f;
        if (motion==LayerMotion::Lob) {
            const float t=std::clamp(float(f.life)/255.f,0.f,1.f);
            at.y+=4.f*t*(1.f-t)*150.f;
        }
        const bool bolt = k == FxKind::Bolt;
        const float flight_radius = bolt ? std::max(8.f, float(hit.radius)) : 0.f;
        material(own.layers, region, at, float(f.dx), float(f.dy), size, age, !(trail||blast), warning,
                 warning ? .65f : 1.f, flight_radius);
        if (k == FxKind::Wave && Geo(f.geo) == Geo::Rect && own.formation[0].picture >= 0) {
            // One model per 100-unit wall segment. Use flight progress so the
            // last pose holds on landing and late viewers see the same frame.
            const int count = std::clamp((int(hit.width)+50)/100,1,16);
            const float norm = std::max(1.f,std::hypot(float(hit.dx),float(hit.dy)));
            const float dx = float(hit.dx)/norm, dz = float(hit.dy)/norm;
            const float clock = own.formation[0].duration * float(hit.life)/255.f;
            for (int j=0; j<count; ++j) {
                const float along = (float(j)+.5f)*float(hit.width)/float(count) - float(hit.width)*.5f;
                const float px = float(hit.x)-dz*along, pz = float(hit.y)+dx*along;
                material(own.formation,region,{px,ground(px,pz)+2.f,pz},dx,dz,100.f,clock,true);
            }
        }
        if (k == FxKind::Wave && Geo(f.geo) == Geo::Rect && !v.hitbox_line) {
            // The two supplied surfaces are the front and its highlights.
            // Keep the central damage cue without drawing a second trail.
            zones(actual, v, true);
            return;
        }
        if ((grounded_pose || trail || blast || sprite_bolt || motion==LayerMotion::Lob || bolt) && !v.hitbox_line) return;
    }
    // [U-614] the coreA objects have their own looks; [U-562][U-638] map hazards from the sky and the volcanoes
    if (k == FxKind::Barrier || k == FxKind::Orb || (k == FxKind::Dropped && !f.armed)) {
        if (!v.dev) {
            skill_object(f, col, age);
            if (k != FxKind::Dropped && own.picture >= 0)
                decal(picture_decal(sc, v.tick, f.life, age, own));
        }
        if (k == FxKind::Barrier && (v.level >= 4 || v.dev || v.hitbox_line))
            edge(hit, actual, script_shape_at(actual, v.tick), v, col);
        return;
    }
    if (!v.dev && k == FxKind::Burst && f.armed && Team(f.team) == Team::Neutral && sub == SubElement::Lightning) return sky_bolt(f, age);
    if (!v.dev && k == FxKind::Burst && !f.armed && Team(f.team) == Team::Neutral && sub == SubElement::Lava) return skill_object(f, col, age);
    const Shape footprint = script_shape_at(actual, v.tick);
    if (!f.armed && (k == FxKind::Burst || k == FxKind::Field)) {
        // A delayed cast previews frame zero at the actual landing site.
        // Leave the active playback clock untouched until it arms.
        if (!v.dev && v.level > 0 && own.picture >= 0) {
            auto preview = picture_decal(actual, v.tick, 0, 0.f, own);
            preview.fill = fx_fade(kWhite, .32f);
            decal(preview);
        }
        FxDecal d = geo_is_poly(actual.geo) ? fx_decal(script_poly(actual)) : fx_decal(footprint);
        d.edge = fx_fade(v.dev || v.hitbox_line ? fx_mix(col, kWhite, .55f) : col, .9f), d.edge_px = 2;
        if (!v.dev && v.level > 0) {
            mark_hitbox(d, float(hit.dx), float(hit.dy));
            const float pulse = .5f + .5f * std::sin(age * 9.f);
            d.fill = fx_fade(col, .10f + .08f * pulse);
        }
        decal(d);
        zones(actual, v, true);
        return;
    }
    const Shape s = script_shape_at(sc, v.tick);
    if (!v.dev) fx_look(f, sc, v, tr, s, actual, footprint, col);  // [U-459] glow / trail / sparks / flashes: under the body ([U-685] none in the developer view)
    if (f.vpad && k == FxKind::Field && !v.dev) twist(f);  // [U-561]
    const bool best = !surfaces_ && own.layers[0].picture < 0 && v.level >= 4 && !v.dev && own.picture < 0 && k != FxKind::Auto && k != FxKind::TowerShot && k != FxKind::Lantern && k != FxKind::Heal;
    if (best) {
        // [U-632] a projectile leaves the hand: its first point was the caster's hand; it glides to its own path over 250 units
        Vec3 lift{};
        if ((k == FxKind::Bolt || k == FxKind::Auto || k == FxKind::TowerShot) && tr.from_hand) {
            const float d = std::hypot(x - tr.start.x, z - tr.start.z);
            float q = std::clamp(1.f - d / 250.f, 0.f, 1.f);
            q = q * q * (3 - 2 * q);
            lift = (tr.hand - tr.start) * q;
        }
        // [U-726] a look drawn round a point covers exactly a disc hitbox; any other shape (a cone, a line, a ring, an arc …) gets it
        // on each of its circles, and a polygon on one disc round it, every sprite kept on the shape (a projectile is its body;
        // a lightning beam and a wide wave are drawn along their own length / width)
        // [U-720] a wave is a front of heads along its real line (a piece of the shape each), except the two looks made for a wide wave: the wall of
        // wind (drawn air) and the plants' row of shoots; a projectile / boulder / tornado round hitbox is its own disc
        const Element wave_el = base_element(SubElement(f.sub));
        const bool wide_wave = k == FxKind::Wave && ((v.drawn && wave_el == Element::Air && f.width >= 400) || (SubElement(f.sub) == SubElement::Wood && f.width >= 300));
        const bool own_shape = k == FxKind::Bolt || wide_wave || k == FxKind::Boulder || k == FxKind::Tornado ||
                               (SubElement(f.sub) == SubElement::Lightning && Geo(f.geo) == Geo::Line && v.drawn);
        const auto look = [&](const net::NetFx& p) { v.drawn ? look_drawn(p, tr, col, age, lift) : look_soft(p, tr, col, age, lift); };
        if (own_shape || script_is_disc(sc)) {
            disc_cap_ = k == FxKind::Wave ? 0.f : std::max(1.f, float(f.radius));  // [U-720]
            look(f);
            disc_cap_ = 0;
        } else {
            const Shape pieces = script_pieces(sc);
            const Poly outline = script_poly(sc);
            clip_pieces_ = &pieces, clip_poly_ = &outline, clip_margin_ = 12;
            clip_swap_ = pieces.n == 1 && outline.n >= 3;  // [U-720] a polygon's ground decals (rings, pools, rocks' dust) are the polygon, not a disc round it
            for (int i = 0; i < pieces.n; ++i) {
                const Circle& c = pieces.c[std::size_t(i)];
                net::NetFx p = f;
                p.x = c.x, p.y = c.y, p.radius = std::int16_t(c.r), p.width = 0, p.length = 0, p.inner = 0, p.geo = std::uint8_t(Geo::Auto);
                p.seed = f.seed + std::uint32_t(i) * 7'919u;
                disc_cap_ = float(c.r);  // [U-720]
                look(p);
            }
            disc_cap_ = 0;
            clip_pieces_ = nullptr, clip_poly_ = nullptr, clip_swap_ = false;
        }
        edge(hit, actual, footprint, v, col);
        return;
    }
    look_levels(f, sc, s, actual, footprint, v, own, tr, col, age);
}

void Effects::look_levels(const net::NetFx& f, const FxScript& sc, const Shape& s, const FxScript& actual,
                          const Shape& footprint, const FxView& v, const FxOwn& own, Track& tr, FxColor col, float age) {
    const FxKind k = FxKind(f.kind);
    const float x = float(f.x), z = float(f.y);
    const bool polygon = geo_is_poly(Geo(f.geo));

    // [final-look] [U-682] the fill under a skill: lighter than before, and a pale colour (air, steam, ice, light) lighter still, so a unit or another skill
    // under it stays readable (the edge and the hotter core keep the skill itself clear)
    const float pale = std::clamp((float(col.r) * 0.3f + float(col.g) * 0.59f + float(col.b) * 0.11f - 150.f) / 90.f, 0.f, 1.f);
    const std::uint8_t a = std::uint8_t(float(f.vfill ? std::min<int>(f.vfill, 110) : k == FxKind::Field ? 55 : k == FxKind::Tornado ? 50 : k == FxKind::Heal ? 60 : 100) * (1.f - 0.45f * pale));
    const bool pictured = (own.picture >= 0 || own.layers[0].picture >= 0) && !v.dev;
    const float dl = std::max(1.f, std::hypot(float(f.dx), float(f.dy))), dx = float(f.dx) / dl, dz = float(f.dy) / dl;
    if (pictured && own.picture >= 0) {
        decal(picture_decal(sc, v.tick, f.life, age, own));
        tr.picture = own.picture;
    }
    FxDecal body = geo_is_poly(actual.geo) ? fx_decal(script_poly(actual)) : fx_decal(footprint);
    const bool posed_look = sc.x != actual.x || sc.y != actual.y || sc.radius != actual.radius || sc.inner != actual.inner ||
                           sc.width != actual.width || sc.length != actual.length || sc.dir.x != actual.dir.x || sc.dir.y != actual.dir.y;
    if (!pictured && !v.dev && posed_look) {
        FxDecal visual = polygon ? fx_decal(script_poly(sc)) : fx_decal(s);
        visual.fill = fx_fade(col, float(a) / 255.f);
        decal(visual);
    }
    if (!pictured && !posed_look) body.fill = fx_fade(col, float(a) / 255.f);
    body.edge = fx_mix(col, kWhite, 0.4f), body.edge_px = 1.5f;
    // A transparent frame (including a growing picture) still has a live footprint.
    if (pictured && (k == FxKind::Bolt || k == FxKind::Wave || k == FxKind::Cone ||
                     k == FxKind::Burst || k == FxKind::Field)) {
        body.fill = fx_fade(col, .095f);
        body.edge = fx_mix(col, kWhite, .47f);
        body.edge_px = 1.75f;
    }
    if (v.hitbox_line) body.edge = fx_mix(col, kWhite, .72f), body.edge_px = 2;
    if (!v.dev && v.level > 0) mark_hitbox(body, float(actual.dir.x), float(actual.dir.y));
    if (v.dev) body.fill = fx_fade(col, float(std::max<int>(a, 120)) / 255.f), body.edge = fx_fade(kWhite, 0.85f);  // (the developer view: every hitbox's outline)
    const bool own_missile = pictured && own.layers[0].motion == LayerMotion::Spin && !own.layers[0].mesh.empty();
    const bool own_perimeter = pictured && own.layers[0].motion == LayerMotion::Circuit && !own.layers[0].mesh.empty();
    if ((k != FxKind::Auto && !own_missile && !own_perimeter) || v.level < 1 || v.dev || v.hitbox_line) decal(body);
    // [U-523] the look of a skill by the setting: a hotter, brighter core inside the same hitbox, a living edge; 0 = flat
    if (v.level >= 1 && !v.dev && !pictured && k != FxKind::Auto && k != FxKind::TowerShot) {
        const HeatLevel* heat = fx_heat(f);
        const FxColor core = heat ? fx_hex(heat->core) : fx_mix(col, kWhite, 0.45f);
        const float pulse = 0.5f + 0.5f * std::sin(float(now_) * 7.f + float(f.seed % 100));
        if (!polygon && Geo(f.geo) != Geo::Ring && Geo(f.geo) != Geo::Arc) {
            FxDecal in = fx_decal(s);
            for (int i = 0; i < in.n; ++i) in.pts[std::size_t(i)][2] *= (55.f + pulse * 8.f) / 100.f;
            in.fill = fx_fade(core, float(v.level >= 3 ? a * 3 / 4 : a / 2) / 255.f);
            decal(in);
        }
        if (v.level >= 2) {
            glow_on(sc, fx_fade(core, heat ? 110.f / 255.f : 60.f / 255.f), FxBlend::Add);  // [U-720] on the hitbox (was a disc round its bounds)
        }
    }
    zones(actual, v, pictured);
    if (v.dev) return;
    if (f.feeds) label({x, ground(x, z) + 20, z}, std::format("x{}", f.feeds + 1), kWhite);
    if (k == FxKind::Lantern) sprite({.at = {x, ground(x, z) + 140, z}, .size = 12, .col = {255, 220, 120, 255}, .shape = FxShape::Disc});
    if (k == FxKind::Wave && v.level > 0 && surfaces_ && !pictured && actual.geo == Geo::Auto && footprint.n > 1) {
        // Follow the same cross-section as collision, including its wobble.
        // Keep a narrow raised crest visible above the terrain without
        // lighting the entire swept path or depending on particle quality.
        std::array<FxPoint, kMaxCircles> crest{};
        const int n = std::min(int(crest.size()), int(footprint.n));
        for (int i = 0; i < n; ++i) {
            const auto& c = footprint.c[std::size_t(i)];
            const float px = float(c.x), pz = float(c.y);
            const float height = std::clamp(.65f * float(c.r), 4.f, 24.f);
            const float t = std::sin(3.14159265f * float(i) / float(n - 1));
            crest[std::size_t(i)] = {{px, ground(px, pz) + height * (.6f + .4f * t), pz},
                                     height * (.15f + .22f * t), fx_mix(col, kWhite, .3f + .44f * t)};
        }
        ribbon(std::span<const FxPoint>(crest.data(), std::size_t(n)), FxBlend::Alpha, FxPattern::Smooth);
    }
    // The fallback shard would occlude both a supplied model and a flat
    // flight texture. Explicit collision outlines are already drawn above.
    if (pictured && k != FxKind::Boulder) return;
    if (k == FxKind::Boulder) {  // [U-399][U-406] the boulder is pulled out of the ground (0.4 s), with broken earth round it
        const float up = std::min(1.f, age / 0.4f), h = -20.f + 60.f * up;
        if (up < 1.f) {
            FxDecal d = fx_disc_decal(x, z, float(f.radius) * (1.3f - 0.3f * up));
            d.fill = {110, 90, 70, std::uint8_t(160 * (1 - up))};
            decal(d);
        }
        const SubElement sub = SubElement(f.sub);
        const FxColor stone = sub == SubElement::Lava ? FxColor{120, 60, 40, 255} : sub == SubElement::Metal ? FxColor{150, 155, 165, 255} : FxColor{118, 100, 82, 255};
        boulder({x, ground(x, z) + h + float(f.radius) * 0.6f, z}, float(f.radius), 0, f.seed, stone, 1.5f);
    } else if (k == FxKind::Auto && v.level >= 1 && !v.dev) {  // [U-684] every champion's own projectile, out of its hand
        const float h = 40.f;
        Vec3 at{x, ground(x, z) + h, z};
        if (tr.from_hand) {
            const float d = std::hypot(x - tr.start.x, z - tr.start.z);
            float q = std::clamp(1.f - d / 250.f, 0.f, 1.f);
            at = at + (tr.hand - tr.start) * (q * q * (3 - 2 * q));
        }
        if (f.dx || f.dy)
            auto_projectile(f, tr, at, {dx, 0, dz}, own.auto_look ? own.auto_look : std::uint8_t(auto_look_for(SubElement(f.sub), true)));
        else // The first sample has no measured heading. Never normalize a zero axis.
            sprite({.at = at, .size = std::max(5.f, float(f.radius) * .8f), .col = fx_mix(col, kWhite, .55f), .shape = FxShape::Disc});
    } else if (k == FxKind::Bolt || k == FxKind::Auto || k == FxKind::TowerShot) {  // a ball at its flight height, out of the hand [U-632]
        const float h = k == FxKind::TowerShot ? 240.f : 40.f;
        Vec3 at{x, ground(x, z) + h, z};
        if (tr.from_hand) {
            const float d = std::hypot(x - tr.start.x, z - tr.start.z);
            float q = std::clamp(1.f - d / 250.f, 0.f, 1.f);
            at = at + (tr.hand - tr.start) * (q * q * (3 - 2 * q));
        }
        if (k == FxKind::Bolt && v.level >= 2 && quality_ > 0 && surfaces_ && (actual.dir.x || actual.dir.y)) {
            const float size = std::clamp(float(actual.radius), 6.f, 96.f);
            const auto axis = normalize(Vec3{float(actual.dir.x), 0, float(actual.dir.y)});
            shard(at, axis, size * 1.45f, size * .42f, fx_mix(col, kWhite, .62f),
                  fx_mix(col, fx_hex(0x171c34), .55f), 1.f, false);
        } else if (surfaces_ && k == FxKind::TowerShot && (f.dx || f.dy) && !v.dev) {
            const auto glass = f.team == 0 ? fx_hex(0x67d9ff) : fx_hex(0xd686fc);
            const float length = std::clamp(float(f.radius) * 3.2f, 60.f, 115.f);
            const auto direction = normalize(Vec3{dx, -.15f, dz});
            shard(at, direction, length, length * .22f, fx_mix(glass, kWhite, .43f), fx_mix(glass, fx_hex(0x322c49), .46f), 1.f);
        } else {
            sprite({.at = at, .size = std::max(4.f, float(f.radius) * 0.7f), .col = fx_fade(fx_mix(col, kWhite, 0.25f), 230.f / 255.f), .shape = FxShape::Disc});
        }
    }
}

// [U-720] the real edge and the zones, always: a thin line along the exact hitbox (a polygon: its outline) with a faint tint inside, the
// hole and the sweet spot; the look alone left margins, gaps and no zone at all (the test line EM_HITBOX_LINE is a bright one)
void Effects::edge(const net::NetFx& f, const FxScript& sc, const Shape& s, const FxView& v, FxColor col) {
    FxDecal d = geo_is_poly(Geo(f.geo)) ? fx_decal(script_poly(sc)) : fx_decal(s);
    const FxColor ecol = tinted(col);  // (its own hue; the line itself is drawn as it is)
    tint_ = {};
    d.fill = fx_fade(ecol, v.dev ? .40f : 26.f / 255.f);
    d.edge = v.dev ? fx_fade(kWhite, .85f) : v.hitbox_line ? fx_mix(ecol, kWhite, .7f) : fx_fade(fx_mix(ecol, kWhite, .45f), .6f);
    d.edge_px = v.dev || v.hitbox_line ? 1.5f : 1.2f;
    if (!v.dev) mark_hitbox(d, float(f.dx), float(f.dy));
    decal(d);
    zones(sc, v, false);
}

// [U-720] the zones of a skill drawn on its real hitbox, on every level (the best look had none): the hole of a ring [U-462] and the sweet
// spot [U-461] ([U-726] a Tip one: the whole shape while the flight is in its last part), magenta like the sweet hit's number
void Effects::zones(const FxScript& sc, const FxView& v, bool pictured) {
    const FxTint hue = tint_;  // (the sweet spot's magenta is the same on every skill)
    tint_ = {};
    if (sc.geo == Geo::Ring && sc.inner > 0) {  // the hole
        FxDecal h = fx_ring_decal(float(sc.x), float(sc.y), float(sc.inner) + 1.5f, std::max(0.f, float(sc.inner) - 1.5f));
        h.fill = {0, 0, 0, 120};
        decal(h);
    }
    if (FxDecal d = sweet_decal(sc, std::uint32_t(v.tick)); d.n) {
        const float pulse = 0.5f + 0.5f * std::sin(float(now_) * 6.f);
        if (!v.dev && v.level > 0) d.look = FxDecalLook::Sweet;
        d.fill = pictured ? FxColor{0, 0, 0, 0} : FxColor{255, 145, 75, std::uint8_t(60 + 30 * pulse)};
        d.edge = {255, 196, 114, std::uint8_t(200 + 40 * pulse)}, d.edge_px = 1.5f;
        decal(d);
    }
    tint_ = hue;
}

// [U-720] a soft light ON the hitbox, never past its edge: a glow on each circle the shape is tiled by (a polygon: a plain tint of it)
void Effects::glow_on(const FxScript& sc, FxColor fill, FxBlend blend) {
    if (geo_is_poly(sc.geo)) {
        FxDecal g = fx_decal(script_poly(sc));
        g.blend = blend, g.fill = fx_fade(fill, 0.5f);
        decal(g);
        return;
    }
    const Shape pieces = script_pieces(sc);
    for (int i = 0; i < pieces.n; ++i) {
        const Circle& c = pieces.c[std::size_t(i)];
        FxDecal g = fx_disc_decal(float(c.x), float(c.y), float(std::max<std::int32_t>(c.r, 4)));
        g.look = FxDecalLook::Glow, g.blend = blend, g.fill = fill;
        decal(g);
    }
}

// [U-459] the programmable skill look on every level: its particles, the glow under it, a trail behind it, flashes where it starts and
// ends, a mark it leaves; the effect's last place is kept for those
void Effects::fx_look(const net::NetFx& f, const FxScript& sc, const FxView& v, Track& tr, const Shape& s,
                      const FxScript& actual, const Shape& footprint, FxColor col) {
    const FxKind k = FxKind(f.kind);
    const SubElement sub = SubElement(f.sub);
    const float x = float(f.x), z = float(f.y);
    const Circle bounds = script_bounds(sc);  // [U-726] its glow, flash, sparks and mark lie round its whole shape (a cone's on the cone)
    const float bx = float(bounds.x), bz = float(bounds.y), rad = float(std::max(8, bounds.r));
    const bool fresh = tr.nh == 0;
    if (fresh) tr.start = {x, ground(x, z) + 40.f, z};
    if (fresh && tr.allow_hand && hand_launch(k, f.vchamp, f.vslot, f.life)) {
        const float reach = k == FxKind::Bolt ? 125.f : 400.f;
        const float reach2 = reach * reach;
        for (const FxHand& h : hands_) {
            if (h.team != f.team || h.champ != f.vchamp) continue;
            const float dx = h.at.x - x, dz = h.at.z - z;
            if (dx * dx + dz * dz >= reach2) continue;
            if (tr.from_hand) { // indistinguishable nearby clones or duplicate picks
                tr.from_hand = false;
                break;
            }
            tr.hand = h.at;
            tr.from_hand = true;
        }
    }
    if (k == FxKind::Bolt && tr.from_hand && (f.life > 48 || std::hypot(x - tr.start.x, z - tr.start.z) >= 250.f))
        tr.from_hand = false;  // never glide back into the hand on the return trip
    if (surfaces_) {
        // Surface pictures replace particle emitters. Give a flying cast a
        // short wake built only from its observed collision centres. The
        // width tapers to zero, leaving the live outline distinct from it.
        const bool travelling = (k == FxKind::Bolt || k == FxKind::Wave) && f.vchamp >= 0;
        const Vec3 head{float(actual.x), 0, float(actual.y)};
        if (travelling && v.level > 0) {
            const float span = std::clamp(float(actual.radius), 8.f, 64.f);
            const float step = fresh ? 0.f : length(head - tr.hist[0]);
            if (step > 240.f) tr.nh = 0;
            if (!tr.nh || step > 6.f) {
                std::move_backward(tr.hist.begin(), tr.hist.end() - 1, tr.hist.end());
                tr.hist[0] = head;
                tr.nh = std::min(int(tr.hist.size()), tr.nh + 1);
            }
            const int count = std::min(tr.nh, std::min(f.vtrail ? int(f.vtrail) + 1 : 6,
                                                       2 + std::min(v.level, quality_ + 1)));
            if (count > 1) {
                std::array<FxPoint, 8> stroke{};
                for (int i = 0; i < count; ++i) {
                    const auto& p = i ? tr.hist[std::size_t(i)] : head;
                    const float t = 1.f - float(i) / float(count - 1);
                    const float lift = k == FxKind::Bolt ? 10.f + 30.f * t : 8.f;
                    stroke[std::size_t(i)] = {{p.x, ground(p.x, p.z) + lift, p.z}, span * .38f * t,
                                              fx_fade(fx_mix(col, kWhite, t * .45f), t * .68f)};
                }
                ribbon(std::span<const FxPoint>(stroke.data(), std::size_t(count)), FxBlend::Alpha, FxPattern::Smooth);
            }
        } else {
            tr.nh = 1;
            tr.hist[0] = head;
        }
        tr.sub = f.sub;
        tr.x = bx, tr.z = bz, tr.r = rad, tr.col = col;
        tr.flash = tr.mark_ms = 0;
        return;
    }
    if (particles_ && v.particles && k != FxKind::Auto && k != FxKind::TowerShot) {  // [U-503] particles of its bending, on the real hitbox ([U-726] on each of its circles)
        const Shape pieces = script_pieces(sc);
        const float share = 1.f / std::sqrt(float(std::max<int>(1, pieces.n)));
        for (int i = 0; i < pieces.n; ++i) {
            const Circle& c = pieces.c[std::size_t(i)];
            trail(base_element(sub), sub, {float(c.x), ground(float(c.x), float(c.y)), float(c.y)}, k == FxKind::Bolt || k == FxKind::Boulder ? float(c.r) * 0.5f : float(c.r), col,
                  (1.f + float(f.vpart) / 10.f) * share);
        }
    }
    if (v.glow && !(k == FxKind::Auto && v.level >= 1 && !v.dev)) {  // [U-501] every skill lights its surroundings ([U-684] an autoattack's look has its own glow)
        // [U-720] the light lies on the hitbox, never past its edge (it was 3× a projectile's radius, 1.2–1.7× the rest: it read as the hitbox)
        const bool small = k == FxKind::Bolt || k == FxKind::Auto || k == FxKind::TowerShot;
        glow_on(sc, fx_fade(col, float(std::min(255, (small ? 190 : k == FxKind::Field ? 45 : 110) + f.vglow / 3)) / 255.f * 0.6f), FxBlend::Add);
    }
    const std::uint8_t trail_n = f.vtrail ? f.vtrail : k == FxKind::Bolt || k == FxKind::Boulder ? 5 : 0;
    tr.flash = f.vflash ? f.vflash : k == FxKind::Burst || k == FxKind::Bolt ? 1 : 0;
    // Track the current footprint so a projectile's end flash stays at its last position.
    if (tr.flash || f.vmark_ms)
        tr.shape = geo_is_poly(actual.geo) ? fx_decal(script_poly(actual)) : fx_decal(footprint);
    if (fresh && tr.flash) marks_.push_back({tr.shape, now_, 0.25, true, col});
    if (fresh && v.particles) burst(base_element(sub), sub, {bx, ground(bx, bz), bz}, rad, col, 0.6f);
    if (fresh || std::hypot(x - tr.hist[0].x, z - tr.hist[0].z) > 6) {  // a new trail point every few units of travel
        std::move_backward(tr.hist.begin(), tr.hist.end() - 1, tr.hist.end());
        tr.hist[0] = {x, 0, z};
        tr.nh = std::min<int>(tr.nh + 1, int(tr.hist.size()));
    }
    tr.x = bx, tr.z = bz, tr.r = rad, tr.col = col, tr.mark_ms = f.vmark_ms, tr.sub = f.sub;
    // At full detail join the sampled positions into one tapered stroke. Break
    // at a teleport so a projectile never paints a line across the whole lane.
    const int count = std::min<int>(tr.nh, trail_n + 1);
    if (v.drawn && v.level >= 4 && quality_ > 0 && count >= 2 && k != FxKind::Auto && k != FxKind::TowerShot) {
        std::array<FxPoint, 12> points{};
        int n = 0;
        const auto element = base_element(sub);
        const bool flow = element == Element::Air || element == Element::Water;
        const FxColor tip = fx_mix(col, kWhite, flow ? .34f : .12f);
        for (int i = 0; i < std::min(count,int(points.size())); ++i) {
            const auto& p = tr.hist[std::size_t(i)];
            if (i && length(p - tr.hist[std::size_t(i-1)]) > std::max(200.f,rad*3)) break;
            const float q = 1.f - float(i)/float(count-1);
            const float lift = element == Element::Fire ? 10.f + 18.f*(1.f-q) : 5.f;
            points[std::size_t(n++)] = {{p.x, ground(p.x,p.z)+lift, p.z},
                std::min(70.f,rad)*(.08f+.56f*q), fx_fade(fx_mix(col,tip,q),q*(flow ? .48f : .37f))};
        }
        if (n >= 2) ribbon(std::span<const FxPoint>(points.data(),std::size_t(n)),FxBlend::Alpha);
    } else for (int i = 1; i < count; ++i) {
        const float q = 1.f - float(i) / float(trail_n + 1);
        FxDecal d = fx_disc_decal(tr.hist[std::size_t(i)].x, tr.hist[std::size_t(i)].z, rad * (0.4f + 0.5f * q));
        d.fill = fx_fade(col, 110.f / 255.f * q);
        decal(d);
    }
    if (f.vglow) {  // its own glow round the edge
        FxDecal d = geo_is_poly(sc.geo) ? fx_decal(script_poly(sc)) : fx_decal(s);
        d.edge = fx_fade(fx_mix(col, kWhite, 0.3f), float(f.vglow) / 2.f / 255.f), d.edge_px = 3.f + float(f.vglow) / 30.f;
        decal(d);
    }
}

// an effect that is gone: its impact flash, sparks and mark (the server stopped sending it)
void Effects::end_tracks() {
    for (auto it = tracks_.begin(); it != tracks_.end();) {
        Track& t = it->second;
        if (t.seen < now_ - 0.001 && t.nh > 0 && !t.burst_done) {
            t.burst_done = true;
            if (t.flash) marks_.push_back({t.shape.n ? t.shape : fx_disc_decal(t.x, t.z, t.r), now_, 0.3, true, t.col});
            burst(base_element(SubElement(t.sub)), SubElement(t.sub), {t.x, ground(t.x, t.z), t.z}, t.r, t.col);  // [U-503] impact
            if (t.mark_ms) {  // the mark it leaves: fire scorches, ice frosts, the rest darkens the ground
                FxDecal d = t.shape.n ? t.shape : fx_disc_decal(t.x, t.z, t.r);
                const SubElement sub = SubElement(t.sub);
                d.look = fire_family(sub) && sub != SubElement::Lightning ? FxDecalLook::Scorch : sub == SubElement::Ice ? FxDecalLook::Frost : FxDecalLook::Plain;
                d.seed = float(it->first % 997);
                marks_.push_back({d, now_, t.mark_ms / 1000.0, false, t.col});
            }
        }
        if (t.seen < now_ - 3.0) it = tracks_.erase(it);
        else ++it;
    }
    if (marks_.size() > 400) marks_.erase(marks_.begin(), marks_.end() - 400);
}

// ---------------------------------------------------------------- the drawn look ([U-558])
void Effects::look_drawn(const net::NetFx& f, Track& tr, FxColor col, float age, Vec3 lift) {
    const FxKind k = FxKind(f.kind);
    const SubElement sub = SubElement(f.sub);
    const Element el = base_element(sub);
    const float x = float(f.x), y = float(f.y);
    const float life = float(f.life) / 255.f;
    const float dl = std::max(1.f, std::hypot(float(f.dx), float(f.dy)));
    const float dirx = float(f.dx) / dl, diry = float(f.dy) / dl, nx = -diry, ny = dirx;
    const float R = float(std::max<int>({int(f.radius), f.width / 2, 12}));
    const std::uint32_t seed = f.seed + f.id * 31u;
    const bool moving = k == FxKind::Bolt || k == FxKind::Wave || k == FxKind::Boulder;
    const bool ring = Geo(f.geo) == Geo::Ring, burst_k = k == FxKind::Burst;
    const float fade = burst_k ? std::clamp(1.3f - age * 1.4f, 0.f, 1.f) : 1.f;
    const float brk = burst_k ? std::clamp((age - 0.55f) / 0.38f, 0.f, 1.f) : 0.f, keep = 1 - brk;
    const float t = t_;
    const Vec3 dir3{dirx, 0, diry}, nrm3{nx, 0, ny};
    const Vec3 cam_r = normalize(Vec3{cam_.view.m[0], 0, cam_.view.m[8]});  // (the screen's right along the ground: the 2D look's sideways)
    static constexpr int kDetail[4] = {50, 75, 100, 100};  // % of the flames / rocks / spikes by quality
    const auto detail = [&](int n) { return std::max(3, n * kDetail[quality_] / 100); };
    // a point with height over the ground (a projectile's points are lifted from the hand, ground points stay)
    const auto P = [&](float px, float py, float ph) {
        Vec3 p{px, ground(px, py) + ph, py};
        return ph > 0 ? p + lift : p;
    };
    const auto puff = [&](Vec3 at, float rad, FxColor fill, FxColor shade, bool lit = false) {
        if (rad < 0.6f) return;
        sprite({.at = at, .size = rad, .col = fill, .col2 = shade, .shape = FxShape::Puff, .soft = 6, .param = std::uint8_t(lit ? 1 : 0)});
    };

    if (sub == SubElement::Lightning) {  // ------- jagged white lines in cyan that writhe every frame, forks; no dark edge
        if (burst_k && age < 0.042f) sprite({.at = P(x, y, 2), .size = R * 1.8f, .col = {255, 255, 255, 200}, .blend = FxBlend::Add, .soft = 10, .flat = true});
        const bool shown = !burst_k || age < 0.17f || (age >= 0.21f && age < 0.42f) || age >= 0.46f;  // a strike: on, off, on
        if (!shown) return;
        const bool charging = !moving && ring;
        std::array<Vec3, 8> line{};
        if (!moving && Geo(f.geo) == Geo::Line && f.length > 0) {  // [U-709] a beam (a Line field from the caster): forks all along it
            const float len = float(f.length), side_w = float(std::max<int>(f.width, 40));
            for (int b = 0; b < 3; ++b) {
                for (int s = 0; s < 8; ++s) {
                    const float q = float(s) / 7, side = s ? (wig(seed, std::uint32_t(b * 16 + s), t) - 0.5f) * side_w : 0.f;
                    line[std::size_t(s)] = P(x + dirx * len * q + nx * side, y + diry * len * q + ny * side, 40);
                }
                bolt_line(line, 1.6f, kBoltOuter, kBoltInner, kWhite);
            }
            sprite({.at = P(x + dirx * len, y + diry * len, 40), .size = 14, .col = kWhite, .col2 = fx_fade(kBoltOuter, 255.f / 150.f), .shape = FxShape::Star,
                    .rot = t * 8.4f, .param = 5});
            return;
        }
        if (charging) {  // gathering: three broken arcs orbit the body
            const float rr = R * 0.95f, spin = t * 1.5f * kTau;
            for (int b = 0; b < 3; ++b) {
                const int gap = int(rnd01(seed, std::uint32_t(b + 60)) * 6);
                int m = 0;
                for (int s = 0; s <= 6; ++s) {
                    const float a = spin + float(b) * kTau / 3 + float(s) / 6 * 1.2217f, d = rr + (wig(seed, std::uint32_t(b * 16 + s), t) - 0.5f) * 0.16f * R;
                    line[std::size_t(m++)] = P(x + std::cos(a) * d, y + std::sin(a) * d, 30);
                    if (s == gap || s == 6) {  // (the gap breaks the arc in two)
                        if (m >= 2) bolt_line(std::span<const Vec3>(line.data(), std::size_t(m)), 1.6f, kBoltOuter, kBoltInner, kWhite);
                        m = 0;
                        if (s == gap) ++s;
                    }
                }
            }
            for (int i = 0; i < 6; ++i) {  // sparks on the circle
                const float a = wig(seed, std::uint32_t(i + 90), t) * kTau;
                sprite({.at = P(x + std::cos(a) * R * 0.95f, y + std::sin(a) * R * 0.95f, 30), .size = 2.f, .col = kWhite, .shape = FxShape::Disc});
            }
        } else {
            const float len = moving ? std::max(R * 3, 120.f) : R;
            for (int b = 0; b < (moving ? 2 : 5); ++b) {
                float ang = moving ? std::atan2(diry, dirx) + kTau / 2 + (wig(seed, std::uint32_t(b), t) - 0.5f) * 0.7f : wig(seed, std::uint32_t(b), t) * kTau;
                float px = x, py = y, ph = moving ? 40.f : 4.f + rnd01(seed, std::uint32_t(b)) * 20;
                line[0] = P(px, py, ph);
                for (int s = 0; s < 7; ++s) {
                    ang += (wig(seed, std::uint32_t(b * 16 + s), t) - 0.5f) * 1.9f;
                    const float st = len / 7;
                    px += std::cos(ang) * st, py += std::sin(ang) * st, ph += moving ? 0 : st * 0.35f;
                    line[std::size_t(s + 1)] = P(px, py, ph);
                    if (s == 2 || s == 4) {  // a fork: four short steps off to one side
                        const float side = wig(seed, std::uint32_t(b * 16 + s + 200), t) * 2 - 1;
                        float fa = ang + side * (0.5f + 0.4f * wig(seed, std::uint32_t(b * 16 + s + 300), t)), fx = px, fy = py, fh = ph;
                        std::array<Vec3, 5> fork{line[std::size_t(s + 1)]};
                        for (int j = 0; j < 4; ++j) {
                            fa += (wig(seed, std::uint32_t(b * 64 + s * 8 + j + 400), t) - 0.5f) * 0.8f;
                            fx += std::cos(fa) * 0.4f * st, fy += std::sin(fa) * 0.4f * st, fh += moving ? 0 : 0.4f * st * 0.35f;
                            fork[std::size_t(j + 1)] = P(fx, fy, fh);
                        }
                        bolt_line(fork, 1.f, kBoltOuter, kBoltOuter, kWhite);
                    }
                }
                bolt_line(line, 1.6f, kBoltOuter, kBoltInner, kWhite);
            }
        }
        // a white star with a thin cyan edge where it is
        sprite({.at = P(x, y, moving ? 40.f : 20.f), .size = moving ? R * 0.6f : R * 0.35f, .col = kWhite, .col2 = fx_fade(kBoltOuter, 255.f / 150.f), .shape = FxShape::Star,
                .rot = t * 8.4f, .param = 5});
        return;
    }
    if (el == Element::Water) {  // ------- water and ice
        if (sub == SubElement::Wood) return look_plant(f, tr, age, lift);  // [U-709]
        if (sub == SubElement::Ice) {
            if (moving) {  // a shard: a two-tone crystal with an edge, small ones and frost puffs behind it
                for (int i = 3; i >= 1; --i) {
                    const float d = R * (1.6f * float(i) + 0.8f);
                    puff(P(x - dirx * d, y - diry * d, 30), R * (0.42f - 0.08f * float(i)), kFrost, kFrostShade);
                }
                static constexpr float kSc[3] = {0.45f, 0.32f, 0.22f};
                for (int i = 3; i >= 1; --i)
                    shard(P(x - dirx * R * 1.6f * float(i), y - diry * R * 1.6f * float(i), 40), dir3, R * 2.6f * kSc[i - 1], R * 0.35f * kSc[i - 1], kIceLit, kIceDark, 1);
                shard(P(x, y, 40), dir3, R * 2.6f, R * 0.35f, kIceLit, kIceDark, 1);
                return;
            }
            // tall thin spikes rise one after another outward, frost puffs at their feet
            const float shatter = std::clamp((life - 0.82f) * 5.5f, 0.f, 1.f);
            FxDecal g = fx_disc_decal(x, y, R * 1.15f);
            g.fill = fx_fade(kFrost, 150.f / 255.f * fade), g.edge = fx_fade(kIceMid, fade), g.edge_px = 1.5f;
            decal(g);
            const int n = detail(std::clamp(int(R / 16), 5, 14));
            for (int i = 0; i < n; ++i) {
                const float a = rnd01(seed, std::uint32_t(i + 80)) * kTau, d = R * 0.75f * std::sqrt(rnd01(seed, std::uint32_t(i + 120))), dly = d / R * 0.15f;
                const float h = (55 + (1 - d / R) * R * 1.4f + rnd01(seed, std::uint32_t(i + 160)) * 30) * pop(age - dly, 0.08f) * (1 - shatter);
                const float w = (0.08f + 0.05f * rnd01(seed, std::uint32_t(i + 200))) * R + 6, sx = x + std::cos(a) * d, sy = y + std::sin(a) * d;
                if (h > 4) spike(P(sx, sy, 0), P(sx, sy, 0) + Vec3{std::cos(a) * h * 0.2f, h, std::sin(a) * h * 0.2f}, w, kIceLit, kIceDark, 1);
                const float g2 = pop(age - dly - 0.04f, 0.08f) * (1 - shatter);
                if (g2 > 0)
                    for (int side = -1; side <= 1; side += 2)
                        puff(P(sx, sy, 0) + cam_r * (float(side) * w * 0.8f) + Vec3{0, 4 + w * 0.5f, 0}, w * (0.9f + 0.3f * rnd01(seed, std::uint32_t(i * 2 + side + 240))) * g2, kFrost, kFrostShade);
            }
            if (shatter > 0 && !tr.shatter_done) tr.shatter_done = true, burst(Element::Water, SubElement::Ice, P(x, y, 0), R, {220, 240, 255, 255}, 3.f);
            return;
        }
        if (sub == SubElement::Steam) {  // pale cel clouds rising, a blue-grey curl hook on each, no edge
            const Vec3 up{cam_.view.m[1], cam_.view.m[5], cam_.view.m[9]}, right{cam_.view.m[0], cam_.view.m[4], cam_.view.m[8]};
            for (int i = 0; i < 10; ++i) {
                const float a = rnd01(seed, std::uint32_t(i)) * kTau + age * 0.3f, d = R * 0.8f * rnd01(seed, std::uint32_t(i + 30));
                const float q = std::fmod(age * 0.4f + float(i) * 0.1f, 1.f), rad = R * (0.22f + q * 0.18f);
                const float al = 1 - q;
                const Vec3 c = P(x + std::cos(a) * d, y + std::sin(a) * d, 20 + q * 90);
                group(c);
                puff(c, rad, fx_fade(kSteam, al * 0.6f), fx_fade(kSteamShade, al * 0.6f));  // [final-look] [U-682] see-through
                std::array<FxPoint, 7> hook{};  // a 100° hook on the puff, in the eye's plane
                const float a0 = rnd01(seed, std::uint32_t(i)) * kTau;
                for (int s = 0; s <= 6; ++s) {
                    const float b = a0 + float(s) / 6 * 1.745f;
                    hook[std::size_t(s)] = {c + (right * std::cos(b) + up * std::sin(b)) * (rad * 0.55f) + to_eye(c), 1.2f, fx_fade(kSteamShade, al)};
                }
                ribbon(hook, FxBlend::Alpha);
            }
            return;
        }
        // water, blood, mud: three tones and white ([U-558] water: the brighter blues of the reference)
        const bool blood = sub == SubElement::Blood, mud = sub == SubElement::Mud;
        const FxColor edge = blood ? FxColor{70, 5, 15, 255} : mud ? FxColor{55, 38, 22, 255} : kWaterEdge;
        const FxColor deep = blood ? FxColor{150, 18, 32, 240} : mud ? FxColor{110, 80, 50, 240} : kWaterDeep;
        const FxColor midc = blood ? FxColor{200, 40, 55, 240} : mud ? FxColor{150, 115, 75, 240} : kWaterMid;
        const FxColor light = blood ? FxColor{240, 110, 120, 240} : mud ? FxColor{190, 160, 115, 240} : kWaterLight;
        // a ribbon: a rim of its own hue, three tones, white streaks inside running along the flow
        const auto water_ribbon = [&](std::span<FxPoint> pts, float u0) {
            const auto layer = [&](float wk, float extra, FxColor c, float shift, FxPattern pat) {
                std::array<FxPoint, 32> q{};
                for (std::size_t i = 0; i < pts.size() && i < q.size(); ++i) q[i] = {pts[i].p, pts[i].half_w * wk + extra, c};
                ribbon(std::span<const FxPoint>(q.data(), std::min<std::size_t>(pts.size(), q.size())), FxBlend::Alpha, pat, shift, u0);
            };
            layer(1.f, 1.2f, edge, 0, FxPattern::Flat), layer(1.f, 0, deep, 0, FxPattern::Flat);
            layer(0.62f, 0, midc, 0.25f, FxPattern::Flat), layer(0.28f, 0, light, 0.9f, FxPattern::Flat);
            layer(1.f, 0, kWhite, 0, FxPattern::Streaks);
        };
        if (moving) {  // a ribbon of water that snakes behind its head, with spray thrown ahead
            std::array<FxPoint, 18> wp{};
            for (int i = 0; i < 18; ++i) {
                const float q = float(i) / 17, back = R * 4.8f * q, wob = std::sin(t * 9 + float(i) * 0.7f) * R * 0.45f * q;
                wp[std::size_t(i)] = {P(x - dirx * back - diry * wob, y - diry * back + dirx * wob, 30 + std::sin(t * 6 + float(i)) * 8 * q), R * (0.95f - q * 0.75f), kWhite};
            }
            water_ribbon(wp, -t * 120.f);
            sprite({.at = P(x, y, 32), .size = R * 0.95f, .col = midc, .col2 = midc, .shape = FxShape::Puff, .param = 1});
            for (int i = 0; i < 8; ++i) {  // spray: white teardrops thrown ahead, pointing back
                const float a = std::atan2(diry, dirx) + (wig(seed, std::uint32_t(i), t) - 0.5f) * 2.443f;
                const float d = R * (1.f + 0.6f * wig(seed, std::uint32_t(i + 9), t)), px = x + std::cos(a) * d, py = y + std::sin(a) * d, ph = 34 + wig(seed, std::uint32_t(i + 18), t) * 16;
                sprite(fx_flame(P(px, py, ph), P(px - dirx * R * 0.22f, py - diry * R * 0.22f, ph), R * 0.08f, fx_hex(0xFFFFFF, 235)));
            }
        } else if (ring) {  // a ring of water spinning at the feet: a closed ribbon that waves up and down
            std::array<FxPoint, 25> wp{};
            const float spin = t * 7.8f;
            for (int i = 0; i < 25; ++i) {
                const float a = float(i) / 24 * kTau + spin;
                wp[std::size_t(i)] = {P(x + std::cos(a) * R * 0.85f, y + std::sin(a) * R * 0.85f, 20 + std::sin(a * 3 + t * 5) * 9), R * 0.13f, kWhite};
            }
            water_ribbon(wp, spin * R * 0.85f);
        } else if (burst_k) {  // a splash: a crown of drops thrown up, rings on the ground
            FxDecal rings = fx_disc_decal(x, y, R * 1.3f);
            rings.look = FxDecalLook::Rings, rings.fill = fx_fade(kWhite, fade), rings.edge_px = 1.5f, rings.age = age, rings.q = {1 / 1.3f, 3, 0.3f / 1.3f, 1};
            decal(rings);
            const float tt = std::min(age * 1.3f, 1.6f);
            const FxColor tone[3] = {deep, midc, light};
            for (int i = 0; i < 14; ++i) {  // drops as small flames pointing the way they fly, in three blues
                const float a = float(i) / 14 * kTau + rnd01(seed, std::uint32_t(i)) * 0.4f, sp = R * (0.55f + rnd01(seed, std::uint32_t(i + 20)) * 0.6f);
                const float up = 120 + rnd01(seed, std::uint32_t(i + 40)) * R * 1.4f, h0 = up * tt - 160 * tt * tt;
                if (h0 <= 2 || keep <= 0) continue;
                const float px = x + std::cos(a) * sp * tt, py = y + std::sin(a) * sp * tt;
                sprite(fx_flame(P(px, py, h0), P(px - std::cos(a) * R * 0.25f, py - std::sin(a) * R * 0.25f, h0 - (up - 320 * tt) * 0.08f), R * 0.09f * keep, tone[i % 3]));
            }
            for (int i = 0; i < 10; ++i) {  // white dots above the crown
                const float a = (float(i) + 0.5f) / 10 * kTau + rnd01(seed, std::uint32_t(i + 60)) * 0.4f, sp = R * (0.5f + rnd01(seed, std::uint32_t(i + 70)) * 0.5f);
                const float up = 120 + rnd01(seed, std::uint32_t(i + 80)) * R * 1.4f, h0 = 1.3f * (up * tt - 160 * tt * tt);
                if (h0 > 2) sprite({.at = P(x + std::cos(a) * sp * tt, y + std::sin(a) * sp * tt, h0), .size = std::max(1.2f, R * 0.03f * keep), .col = kWhite, .shape = FxShape::Disc});
            }
            for (int i = 0; i < 10 && brk > 0; ++i) {  // the crown breaks into drops that fly on and fall
                const float a = rnd01(seed, std::uint32_t(i + 100)) * kTau, d = R * (0.6f + 0.3f * rnd01(seed, std::uint32_t(i + 110))) + R * 0.9f * brk;
                sprite({.at = P(x + std::cos(a) * d, y + std::sin(a) * d, 70 * (1 - brk * brk)), .size = std::max(1.2f, R * 0.06f * keep), .col = i % 2 ? light : kWhite,
                        .shape = FxShape::Disc});
            }
            const float blob = R * 0.55f * std::clamp(1.2f - age * 1.6f, 0.f, 1.f);
            if (blob > 1) sprite({.at = P(x, y, 18), .size = blob, .col = midc, .col2 = midc, .shape = FxShape::Puff, .param = 1});
            if (!tr.shatter_done) tr.shatter_done = true, burst(Element::Water, SubElement::Water, P(x, y, 0), R, {225, 245, 255, 255}, 5.f);
        } else {  // a pool: flat blue with a rim and white curls that drift round
            FxDecal d = fx_disc_decal(x, y, R);
            d.look = FxDecalLook::WaterPool, d.fill = deep, d.edge = midc;
            decal(d);
        }
        return;
    }
    if (el == Element::Fire) {  // ------- layered pointed flames: darkest outside, a near-white core; a thin edge of the rim's hue, no ink
        FirePal pal = sub == SubElement::BlueFire ? kBlueFire : kFire;
        if (sub == SubElement::Combustion)
            pal = {fx_mix(col, {215, 40, 20, 255}, 0.55f), fx_mix(col, {255, 140, 25, 255}, 0.55f), {255, 232, 110, 255}, {255, 248, 220, 255}, {95, 18, 8, 200}};
        const bool blue = sub == SubElement::BlueFire, comet = comet_q_ >= 1.f;  // the comet's power: bigger flames, a whiter core
        if (comet) pal.core = kCometCore;
        const float big = comet ? 1.25f : 1.f;
        if (moving) {  // a fireball: a head of three lobes, a long tail swinging, flecks tearing off behind
            const float Rb = R * big, sw = (wig(seed, 7, t) - 0.5f) * Rb * 0.7f;
            const auto fl = [&](float cx, float cy, float ch, float tx, float ty, float th, float rw, FxColor c) {
                sprite(fx_flame(P(cx, cy, ch), P(tx, ty, th), rw, c));
            };
            for (int pass = 0; pass < 2; ++pass) {  // the rim lobes: their edge first (a little bigger), then the fill
                const FxColor c = pass ? pal.rim : pal.edge;
                const float g = pass ? 0.f : 1.4f;
                for (int side = -1; side <= 1; side += 2) {
                    const float cx = x + nx * float(side) * Rb * 0.38f - dirx * Rb * 0.2f, cy = y + ny * float(side) * Rb * 0.38f - diry * Rb * 0.2f;
                    fl(cx, cy, 32, cx - dirx * (Rb * 2.6f + g) + nx * sw * 0.6f, cy - diry * (Rb * 2.6f + g) + ny * sw * 0.6f, 42, Rb * 0.62f + g, c);
                }
                fl(x, y, 32, x - dirx * (Rb * 4.5f + g) + nx * sw, y - diry * (Rb * 4.5f + g) + ny * sw, 44, Rb * 0.95f + g, c);
            }
            fl(x, y, 33, x - dirx * Rb * 3.f + nx * sw * 0.7f, y - diry * Rb * 3.f + ny * sw * 0.7f, 40, Rb * 0.72f, pal.orange);
            fl(x, y, 34, x - dirx * Rb * 1.8f + nx * sw * 0.4f, y - diry * Rb * 1.8f + ny * sw * 0.4f, 36, Rb * 0.45f, pal.yellow);
            fl(x + dirx * Rb * 0.15f, y + diry * Rb * 0.15f, 35, x - dirx * Rb * 0.9f, y - diry * Rb * 0.9f, 34, Rb * 0.28f, pal.core);
            for (int i = 0; i < 6; ++i) {  // flecks: born far behind, drifting back and shrinking
                const float q = std::fmod(t / 0.35f + float(i) / 6, 1.f), d = Rb * (3.f + 1.5f * rnd01(seed, std::uint32_t(i)) + 2 * q);
                const float side = (rnd01(seed, std::uint32_t(i + 20)) - 0.5f) * Rb * 1.4f, px = x - dirx * d + nx * side, py = y - diry * d + ny * side, sz = Rb * 0.22f * (1 - q);
                if (sz > 0.5f) fl(px, py, 40, px - dirx * sz * 3, py - diry * sz * 3, 44, sz, i % 2 ? pal.yellow : pal.orange);
            }
            return;
        }
        FxDecal g = fx_disc_decal(x, y, R * 1.05f);  // the ground lit under the fire
        g.fill = fx_fade(pal.orange, 70.f / 255.f * fade);
        decal(g);
        const int n = detail(std::clamp(int(R / 14), 5, 22));
        static constexpr float kH[4] = {1.f, 0.72f, 0.46f, 0.24f}, kW[4] = {1.f, 0.7f, 0.45f, 0.25f}, kB[4] = {0.8f, 0.6f, 0.4f, 0.25f};
        const FxColor tone[4] = {pal.rim, pal.orange, pal.yellow, pal.core};
        for (int i = 0; i < n; ++i) {  // each one snaps up a moment after the one before; each flame its own group (sorted by distance)
            const float a = rnd01(seed, std::uint32_t(i)) * kTau, d = R * 0.85f * std::sqrt(rnd01(seed, std::uint32_t(i + 40)));
            const float h = (50 + rnd01(seed, std::uint32_t(i + 80)) * R) * (0.85f + 0.3f * wig(seed, std::uint32_t(i + 300), t)) * pop(age - float(i) * 0.012f) * big * keep *
                            (blue ? 1.15f : 1.f);
            if (h < 6) continue;
            const float qx = x + std::cos(a) * d, qy = y + std::sin(a) * d;
            const float w = (13 + R * 0.08f) * big * keep * (blue ? 0.8f : 1.f), sw = (wig(seed, std::uint32_t(i), t) - 0.5f) * w * 1.6f;
            const Vec3 base = P(qx, qy, 0);
            group(base);
            sprite(fx_flame(base + Vec3{0, w * kB[0], 0}, base + Vec3{0, h + 1.4f, 0} + cam_r * sw, w + 1.4f, pal.edge));
            for (int l = 0; l < 4; ++l) sprite(fx_flame(base + Vec3{0, w * kB[l], 0}, base + Vec3{0, h * kH[l], 0} + cam_r * (sw * (1 - 0.15f * float(l))), w * kW[l], tone[l]));
        }
        for (int i = 0; i < 10 && brk > 0; ++i) {  // the fire tears into flecks flying out and up
            const float a = float(i) / 10 * kTau + rnd01(seed, std::uint32_t(i + 500)) * 0.5f, d = R * (0.4f + 0.4f * rnd01(seed, std::uint32_t(i + 510))) + R * 0.9f * brk;
            const float px = x + std::cos(a) * d, py = y + std::sin(a) * d, ph = 20 + 40 * brk, sz = R * 0.07f * keep * big;
            if (sz > 0.5f) sprite(fx_flame(P(px, py, ph), P(px + std::cos(a) * sz * 3, py + std::sin(a) * sz * 3, ph + sz), sz, i % 2 ? pal.yellow : pal.orange));
        }
        return;
    }
    if (el == Element::Earth) {  // ------- angular rocks with flat faces (inked: solid things), cel dust clouds
        const bool lava = sub == SubElement::Lava, metal = sub == SubElement::Metal;
        const FxColor lit = lava ? kLavaBubble : metal ? FxColor{210, 216, 226, 255} : FxColor{214, 184, 140, 255};
        const FxColor mid = lava ? fx_hex(0xA64A1A) : metal ? FxColor{140, 146, 158, 255} : FxColor{166, 132, 96, 255};
        const FxColor dark = lava ? fx_hex(0x44200E) : metal ? FxColor{80, 85, 96, 255} : FxColor{112, 86, 62, 255};
        if (moving) {  // a boulder that rolls, with dust behind it
            for (int i = 0; i < 5; ++i) {
                const float q = float(i + 1) / 6;
                puff(P(x - dirx * R * 4 * q, y - diry * R * 4 * q, 10 + q * 10), R * (0.35f + q * 0.4f), fx_fade(kDust, 1 - q), fx_fade(kDustShade, 1 - q), true);
            }
            boulder(P(x, y, R * 0.9f), R, t * 5, seed, mid, 1.6f);
            return;
        }
        if (lava && k == FxKind::Field) {  // a lava pool: cracks glow first, then the ground melts; dark crust plates float on red
            const float pool = std::clamp((age - 0.25f) / 0.2f, 0.f, 1.f);
            if (pool < 1) {
                FxDecal c = fx_disc_decal(x, y, R);
                c.look = FxDecalLook::Cracks, c.fill = kLavaRed, c.edge = kLavaHot, c.q = {std::min(1.f, age / 0.25f), 0, 0, 0}, c.seed = float(seed % 1000);
                decal(c);
            }
            if (pool > 0) {
                FxDecal d = fx_disc_decal(x, y, R);
                d.look = FxDecalLook::LavaPool, d.q = {pool, 0, 0, 0}, d.seed = float(seed % 1000);
                decal(d);
            }
            return;
        }
        // rocks break up out of the ground and stand; dust rolls out from their feet; pale shock rings on the ground
        if (burst_k || k == FxKind::Field) {
            FxDecal r = fx_disc_decal(x, y, R * 1.3f);
            r.look = FxDecalLook::Rings, r.fill = fx_hex(0xE6DCC4, 200), r.edge_px = 2, r.age = age, r.q = {0.35f, 2, 0.3f / 1.3f, 0};
            decal(r);
        }
        for (int i = 0; i < 10; ++i) {
            const float a = rnd01(seed, std::uint32_t(i + 120)) * kTau, q = std::min(1.f, age * 1.3f);
            puff(P(x + std::cos(a) * R * q, y + std::sin(a) * R * q, 8 + q * 14), R * (0.16f + q * 0.12f), fx_fade(kDust, (1 - q) * fade), fx_fade(kDustShade, (1 - q) * fade), true);
        }
        const int n = detail(std::clamp(int(R / 14), 5, 12));
        const float turn = float(std::int8_t(f.vpad)) * 3.f * 0.0174533f * age;  // [U-561] the ground turns: the rocks go round with it
        std::array<Vec3, 12> rocks{};
        for (int i = 0; i < n; ++i) {  // each snaps up in two frames, one after another (metal: no overshoot)
            const float a = rnd01(seed, std::uint32_t(i)) * kTau + turn, d = R * 0.78f * std::sqrt(rnd01(seed, std::uint32_t(i + 40)));
            const float rise = metal ? std::min(1.f, pop(age - float(i) * 0.02f, 0.08f)) : pop(age - float(i) * 0.02f, 0.08f);
            const float h = (40 + rnd01(seed, std::uint32_t(i + 80)) * R * 0.8f) * rise * keep;
            const float sx = x + std::cos(a) * d, sy = y + std::sin(a) * d;
            rocks[std::size_t(i)] = {sx, 0, sy};
            if (h > 3) rock(P(sx, sy, 0), h, 15 + R * 0.12f, {std::cos(a) * h * 0.22f, 0, std::sin(a) * h * 0.22f}, 0.45f, lit, mid, dark, lava ? 1 : metal ? 2 : 0, 1.6f,
                            rnd01(seed, std::uint32_t(i + 900)) * kTau);
        }
        for (int i = 0; i < 6 && age < 0.45f; ++i) {  // pebbles thrown out from the rocks
            const Vec3 from = rocks[std::size_t(int(rnd01(seed, std::uint32_t(i + 800)) * float(n)) % n)];
            const float a = std::atan2(from.z - y, from.x - x) + (rnd01(seed, std::uint32_t(i + 810)) - 0.5f) * 1.2f, d = R * 1.2f * age, ph = 260 * age - 600 * age * age;
            if (ph >= 0)
                sprite({.at = P(from.x + std::cos(a) * d, from.z + std::sin(a) * d, ph), .size = std::max(2.f, R * 0.05f), .col = mid, .shape = FxShape::Fleck, .rot = age * 10 + float(i)});
        }
        return;
    }
    if (el == Element::Air) {  // ------- cool pale-blue curved strokes (never white) that appear and vanish, a hook at the end
        if (k == FxKind::Wave && f.width >= 400) {  // [U-566] a wall of wind: curved strokes across its whole width, dust rolling at its foot
            const float half = float(f.width) / 2, px = -diry, py = dirx;
            for (int i = 0; i < 16; ++i) {
                const float u = (rnd01(seed, std::uint32_t(i)) * 2 - 1) * 0.95f, back = 10 + rnd01(seed, std::uint32_t(i + 30)) * 70;
                const float ph = std::fmod(t * 1.5f + rnd01(seed, std::uint32_t(i + 60)), 1.f), al = 0.75f * (1 - ph);
                puff(P(x + px * u * half - dirx * back, y + py * u * half - diry * back, 6 + ph * 30), 9 + ph * 12 + rnd01(seed, std::uint32_t(i + 90)) * 6, fx_fade(kDust, al),
                     fx_fade(kDustShade, al), true);
            }
            for (int row = 0; row < 3; ++row) {
                std::array<FxPoint, 24> p{}, p2{};
                const float back = float(row) * 45, rise = 20 + float(row) * 26;
                for (int i = 0; i < 24; ++i) {
                    const float u = float(i) / 23 * 2 - 1;
                    const float bow = (1 - u * u) * 50 + std::sin(t * 7 + u * 5 + float(row)) * 10;  // the middle runs ahead
                    const float th = (1 - std::abs(u) * 0.7f) * (5 + float(2 - row) * 2);
                    const Vec3 q = P(x + px * u * half + dirx * (bow - back), y + py * u * half + diry * (bow - back), rise);
                    p[std::size_t(i)] = {q, th + 1.8f, kAirRim}, p2[std::size_t(i)] = {q, th, kAirBody};
                }
                ribbon(p, FxBlend::Alpha), ribbon(p2, FxBlend::Alpha);
            }
            return;
        }
        const float spin = t * 6;
        const int arms = moving ? 3 : 4;
        for (int b = 0; b < arms; ++b) {  // each stroke lives about 0.3 s: it swells and thins away, then a new one starts somewhere else
            const float cyc = t * 3.3f + float(b) / float(arms), ph = cyc - std::floor(cyc), alive = std::sin(ph * 3.14159f);
            const float start = rnd01(seed + std::uint32_t(cyc), std::uint32_t(b)) * kTau;
            std::array<FxPoint, 24> p{}, p2{};
            for (int i = 0; i < 24; ++i) {
                const float q = float(i) / 23;
                const float a = spin + start + q * (k == FxKind::Tornado ? 9.f : 3.6f) + (q > 0.85f ? (q - 0.85f) / 0.15f * 1.2f : 0.f);  // a hook at the end
                const float rr = R * (k == FxKind::Tornado ? 0.25f + q * 0.75f : 0.35f + q * 0.65f) * (q > 0.85f ? 1 - (q - 0.85f) * 2.5f : 1.f);
                const Vec3 pt = P(x + std::cos(a) * rr, y + std::sin(a) * rr, k == FxKind::Tornado ? q * R * 2.6f : 18 + q * 22);
                const float thick = std::sin(q * 3.14159f) * (3 + R * 0.04f) * (moving ? 0.8f : 1.f) * alive;
                p[std::size_t(i)] = {pt, thick + 1.8f * alive, fx_fade(kAirRim, fade)}, p2[std::size_t(i)] = {pt, thick, fx_fade(kAirBody, fade)};
            }
            ribbon(p, FxBlend::Alpha), ribbon(p2, FxBlend::Alpha);
        }
        if (moving)
            for (int s = -1; s <= 1; ++s) {  // thin streaks trailing behind, dashed, running back
                const float ox = x + nx * R * 0.5f * float(s), oy = y + ny * R * 0.5f * float(s);
                const FxPoint line[2] = {{P(ox, oy, 30), 0.9f, kAirStreak}, {P(ox - dirx * R * 3, oy - diry * R * 3, 30), 0.9f, kAirStreak}};
                ribbon(line, FxBlend::Alpha, FxPattern::Dashes, 0, t * 18.f * R * 3 / 9);
            }
        return;
    }
    if (f.vcol && (k == FxKind::Field || (burst_k && f.armed))) {  // [U-709] a physical field / blast of its own colour (smoke, fumes, dust):
        for (int i = 0; i < 9; ++i) {                                // cel clouds of that colour rolling low and rising away
            const float a = rnd01(seed, std::uint32_t(i)) * kTau + age * 0.25f, q = std::fmod(age * (burst_k ? 0.9f : 0.35f) + float(i) / 9, 1.f);
            const float d = R * (burst_k ? 0.2f + 0.8f * std::min(1.f, age * 2.5f) : 0.75f) * std::sqrt(rnd01(seed, std::uint32_t(i + 30)));
            const float al = 0.8f * (1 - q * 0.7f) * (burst_k ? fade : 1.f);
            const Vec3 c = P(x + std::cos(a) * d, y + std::sin(a) * d, 10 + q * 45);
            group(c);
            puff(c, R * (0.3f + q * 0.18f), fx_fade(col, al), fx_fade(fx_mix(col, {30, 28, 20, 255}, 0.45f), al));
        }
        return;
    }
    // physical and the rest: a cel star of the impact ([U-558] it shrinks away instead of fading)
    if (keep > 0)
        sprite({.at = P(x, y, 26), .size = R * keep, .col = fx_fade(fx_mix(col, kWhite, 0.5f), 230.f / 255.f), .col2 = {40, 30, 30, 230}, .shape = FxShape::Star, .param = 6});
    (void)nrm3;
}

// [U-709] plants (Wood, of the water family) in both looks — solid things, drawn like the rocks: a vine snaking behind a thorny head, a
// row of shoots rolling with a wide wave, or moss on the ground with shoots springing up one after another and swaying; leaves drift
// (before it a plant skill looked like blue water)
void Effects::look_plant(const net::NetFx& f, Track& tr, float age, Vec3 lift) {
    const FxKind k = FxKind(f.kind);
    const float x = float(f.x), y = float(f.y), t = t_;
    const float dl = std::max(1.f, std::hypot(float(f.dx), float(f.dy)));
    const float dirx = float(f.dx) / dl, diry = float(f.dy) / dl, nx = -diry, ny = dirx;
    const float R = float(std::max<int>({int(f.radius), f.width / 2, 12}));
    const std::uint32_t seed = f.seed + f.id * 31u;
    const bool moving = k == FxKind::Bolt || k == FxKind::Wave || k == FxKind::Boulder;
    const float keep = k == FxKind::Burst ? std::clamp(1.f - (age - 0.55f) / 0.38f, 0.f, 1.f) : 1.f;  // (a blast's shoots sink at its end)
    constexpr FxColor kLeafLit = fx_hex(0x9AD45A), kLeaf = fx_hex(0x4F9A32), kLeafDark = fx_hex(0x2C5A1C), kBarkLit = fx_hex(0xA07850), kBark = fx_hex(0x5E4028);
    const auto P = [&](float px, float py, float ph) {
        Vec3 p{px, ground(px, py) + ph, py};
        return ph > 0 ? p + lift : p;
    };
    const auto leaf = [&](Vec3 at, float len, float turn, std::uint32_t i, float al = 1.f) {  // a pointed leaf, turning as it drifts
        const Vec3 d{std::cos(turn) * len, std::sin(turn * 1.3f) * len * 0.5f, std::sin(turn) * len};
        sprite(fx_flame(at, at + d, len * 0.38f, fx_fade(i % 3 ? kLeaf : kLeafLit, al)));
    };
    const auto shoot = [&](float sx, float sy, float h, float w, Vec3 lean, std::uint32_t i) {  // a bark foot, a green shoot, a leaf on it
        const Vec3 b = P(sx, sy, 0), top = b + lean + Vec3{0, h, 0};
        spike(b, b + (top - b) * 0.3f, w * 1.4f, kBarkLit, kBark, 1);
        spike(b, top, w, kLeafLit, kLeaf, 1);
        leaf(b + (top - b) * 0.65f, w * 2.6f, float(i) * 2.1f + t * 0.6f, i);
    };
    if (moving && !(k == FxKind::Wave && f.width >= 300)) {  // a vine: its rim, its body, a thorn at the head, leaves torn off behind it
        std::array<FxPoint, 16> rim{}, body{};
        for (std::size_t i = 0; i < rim.size(); ++i) {
            const float q = float(i) / 15, back = R * 4.5f * q, wob = std::sin(t * 8 + float(i) * 0.8f) * R * 0.4f * q;
            const Vec3 p = P(x - dirx * back - diry * wob, y - diry * back + dirx * wob, 30);
            const float hw = R * (0.38f - q * 0.26f);
            rim[i] = {p, hw + 1.6f, kLeafDark}, body[i] = {p, hw, kLeaf};
        }
        ribbon(rim, FxBlend::Alpha), ribbon(body, FxBlend::Alpha);
        shard(P(x, y, 32), {dirx, 0, diry}, R * 1.8f, R * 0.45f, kLeafLit, kLeafDark, 1);
        for (int i = 0; i < 5; ++i) {
            const float q = std::fmod(t * 1.6f + float(i) / 5, 1.f), d = R * (1 + 3.5f * q), side = (rnd01(seed, std::uint32_t(i + 20)) - 0.5f) * R * 1.2f;
            leaf(P(x - dirx * d + nx * side, y - diry * d + ny * side, 30 + 10 * q), R * 0.5f * (1 - q * 0.5f), t * 3 + float(i), std::uint32_t(i), 1 - q);
        }
        return;
    }
    if (moving) {  // a wide wave: shoots spring up across its front and sink behind it as it rolls on
        const float half = float(f.width) / 2;
        const int n = 8 + 4 * quality_;
        for (int i = 0; i < n; ++i) {
            const float u = (float(i) + 0.5f) / float(n) * 2 - 1, ph = std::fmod(t * 2.2f + rnd01(seed, std::uint32_t(i)), 1.f);
            const float h = (70 + rnd01(seed, std::uint32_t(i + 40)) * 80) * std::sin(ph * 3.14159f);
            if (h > 4) shoot(x + nx * u * half - dirx * ph * 60, y + ny * u * half - diry * ph * 60, h, 9 + R * 0.03f, {dirx * h * 0.35f, 0, diry * h * 0.35f}, std::uint32_t(i));
        }
        return;
    }
    FxDecal g = fx_disc_decal(x, y, R * 1.05f);  // moss under it
    g.fill = fx_fade(kLeaf, 90.f / 255.f * keep), g.edge = fx_fade(kLeafLit, keep), g.edge_px = 1.5f;
    decal(g);
    const int n = std::clamp(int(R / 18), 5, 14) * (quality_ + 2) / 5 + 2;
    for (int i = 0; i < n; ++i) {
        const float a = rnd01(seed, std::uint32_t(i + 80)) * kTau, d = R * 0.8f * std::sqrt(rnd01(seed, std::uint32_t(i + 120))), dly = d / R * 0.15f;
        const float h = (55 + (1 - d / R) * R * 1.2f + rnd01(seed, std::uint32_t(i + 160)) * 30) * pop(age - dly) * keep;
        const float sway = std::sin(t * 2.4f + float(i)) * h * 0.08f;
        if (h > 4) shoot(x + std::cos(a) * d, y + std::sin(a) * d, h, 10 + R * 0.1f + rnd01(seed, std::uint32_t(i + 200)) * 5,
                         {std::cos(a) * h * 0.3f + sway, 0, std::sin(a) * h * 0.3f}, std::uint32_t(i));
    }
    for (int i = 0; i < 6; ++i) {  // leaves drifting up out of it
        const float q = std::fmod(t * 0.45f + float(i) / 6, 1.f), a = rnd01(seed, std::uint32_t(i + 300)) * kTau + q;
        leaf(P(x + std::cos(a) * R * 0.6f, y + std::sin(a) * R * 0.6f, 10 + q * 90), 7 + R * 0.04f, t * 2 + float(i), std::uint32_t(i), (1 - q) * keep);
    }
    if (k == FxKind::Burst && !tr.shatter_done) tr.shatter_done = true, burst(Element::Water, SubElement::Wood, P(x, y, 0), R, kLeaf, 2.f);
}

// ---------------------------------------------------------------- the soft look ([U-556])
void Effects::look_soft(const net::NetFx& f, Track& tr, FxColor col, float age, Vec3 lift) {
    const FxKind k = FxKind(f.kind);
    const SubElement sub = SubElement(f.sub);
    const Element el = base_element(sub);
    const float x = float(f.x), y = float(f.y);
    const float life = float(f.life) / 255.f;
    const float dl = std::max(1.f, std::hypot(float(f.dx), float(f.dy)));
    const float dirx = float(f.dx) / dl, diry = float(f.dy) / dl;
    const float R = float(std::max<int>({int(f.radius), f.width / 2, 12}));
    const std::uint32_t seed = f.seed + f.id * 31u;
    const bool moving = k == FxKind::Bolt || k == FxKind::Wave || k == FxKind::Boulder;
    const bool ring = Geo(f.geo) == Geo::Ring;
    const float fade = k == FxKind::Burst ? std::clamp(1.3f - age * 1.4f, 0.f, 1.f) : 1.f;
    const FxColor foam{235, 248, 255, 255};
    const float t = t_;
    const auto P = [&](float px, float py, float ph) {
        Vec3 p{px, ground(px, py) + ph, py};
        return ph > 0 ? p + lift : p;
    };
    // a ball of light, or of mist, seen from anywhere; a flat glow / disc on the ground; a ring on the ground
    const auto puff = [&](Vec3 at, float rad, FxColor c, bool add) {
        if (rad > 0.5f && c.a > 0) sprite({.at = at, .size = rad, .col = c, .blend = add ? FxBlend::Add : FxBlend::Alpha, .soft = 12});
    };
    const auto on_ground = [&](float rad, FxColor c, bool add) {
        FxDecal d = fx_disc_decal(x, y, rad);
        d.look = FxDecalLook::Glow, d.fill = c, d.blend = add ? FxBlend::Add : FxBlend::Alpha;
        decal(d);
    };
    const auto ripples = [&](float rad, FxColor c, float period, int n, float from, bool repeat) {
        FxDecal d = fx_disc_decal(x, y, rad);
        d.look = FxDecalLook::Rings, d.fill = c, d.edge_px = 1.2f, d.age = age, d.q = {period, float(n), from, repeat ? 1.f : 0.f};
        decal(d);
    };

    if (sub == SubElement::Lightning) {  // ------- forks that change every frame
        if (!f.vcol) col = fx_hex(0x56D1DF);  // [U-558] a skill's lightning glows cyan (a natural strike is warm white)
        if (!moving && Geo(f.geo) == Geo::Line && f.length > 0) {  // [U-709] a beam (a Line field from the caster): forks all along it
            const float len = float(f.length), side_w = float(std::max<int>(f.width, 40));
            for (int b = 0; b < 3; ++b) {
                std::array<Vec3, 9> line{};
                for (int s = 0; s < 9; ++s) {
                    const float q = float(s) / 8, side = s ? (wig(seed, std::uint32_t(b * 16 + s), t, 28) - 0.5f) * side_w : 0.f;
                    line[std::size_t(s)] = P(x + dirx * len * q - diry * side, y + diry * len * q + dirx * side, 40);
                }
                bolt_line(line, 1.2f, fx_fade(col, 0.55f), fx_fade(col, 0.8f), kWhite, true);
            }
            return;
        }
        const float len = moving ? std::max(R * 3, 120.f) : R;
        for (int b = 0; b < (moving ? 3 : 7); ++b) {
            float ang = moving ? std::atan2(diry, dirx) + kTau / 2 + (wig(seed, std::uint32_t(b), t, 28) - 0.5f) * 0.9f : wig(seed, std::uint32_t(b), t, 28) * kTau;
            float px = x, py = y, ph = moving ? 40.f : 4.f + rnd01(seed, std::uint32_t(b)) * 20;
            std::array<Vec3, 9> line{P(px, py, ph)};
            for (int s = 0; s < 8; ++s) {
                ang += (wig(seed, std::uint32_t(b * 16 + s), t, 28) - 0.5f) * 1.5f;
                const float st = len / 8;
                px += std::cos(ang) * st, py += std::sin(ang) * st, ph += moving ? 0 : st * 0.35f;
                line[std::size_t(s + 1)] = P(px, py, ph);
            }
            bolt_line(line, 1.2f, fx_fade(col, 0.55f), fx_fade(col, 0.8f), kWhite, true);
        }
        puff(P(x, y, moving ? 40 : 20), moving ? R * 2.2f : R * 1.1f, fx_fade(col, (moving ? 130.f : 70.f) / 255.f), true);
        puff(P(x, y, moving ? 40 : 20), moving ? R * 0.7f : R * 0.25f, {255, 255, 255, 220}, true);
        return;
    }
    if (el == Element::Water) {
        if (sub == SubElement::Wood) return look_plant(f, tr, age, lift);  // [U-709]
        if (sub == SubElement::Ice) {
            const FxColor lit{170, 225, 255, 225}, dark{60, 130, 205, 225};
            if (moving) {  // a spear of ice with frost behind it
                for (int i = 0; i < 7; ++i) {
                    const float q = float(i) / 7;
                    puff(P(x - dirx * R * 3 * q, y - diry * R * 3 * q, 34), R * (0.8f - q * 0.5f), fx_fade(foam, 120.f / 255.f * (1 - q)), true);
                }
                shard(P(x, y, 42), {dirx, 0, diry}, R * 3.4f, R * 0.5f, lit, dark, 0, false, FxPattern::Smooth);
                shard(P(x - dirx * R * 1.6f + diry * R * 0.5f, y - diry * R * 1.6f - dirx * R * 0.5f, 34), {dirx, 0, diry}, R * 2.2f, R * 0.35f, lit, dark, 0, false, FxPattern::Smooth);
                return;
            }
            // crystals rise, stay and shatter; frost cracks on the ground
            FxDecal d = fx_disc_decal(x, y, R * 1.25f);
            d.look = FxDecalLook::Frost, d.fill = fx_fade(foam, 120.f / 255.f * std::min(1.f, age * 4)), d.seed = float(seed % 1000);
            decal(d);
            const float rise = std::clamp(age * 5.f, 0.f, 1.f), shatter = std::clamp((life - 0.82f) * 5.5f, 0.f, 1.f);
            const int n = std::clamp(int(R / 14), 6, 18) * (quality_ + 1) / 4 + 2;
            for (int i = 0; i < n; ++i) {
                const float a = rnd01(seed, std::uint32_t(i + 80)) * kTau, d2 = R * 0.75f * std::sqrt(rnd01(seed, std::uint32_t(i + 120)));
                const float h = (60 + (1 - d2 / R) * R * 1.6f + rnd01(seed, std::uint32_t(i + 160)) * 34) * rise * (1 - shatter);
                const float w = 9 + rnd01(seed, std::uint32_t(i + 200)) * 15 * (R / 120 + 0.5f);
                if (h > 4) {
                    const Vec3 b = P(x + std::cos(a) * d2, y + std::sin(a) * d2, 0);
                    shard(b + Vec3{std::cos(a) * h * 0.11f, h * 0.45f, std::sin(a) * h * 0.11f}, normalize(Vec3{std::cos(a) * 0.22f, 1, std::sin(a) * 0.22f}), h, w * 0.6f, lit, dark,
                          0, true, FxPattern::Smooth);
                }
            }
            puff(P(x, y, 40), R * 1.1f, fx_fade(foam, 70.f / 255.f * rise), true);
            if (shatter > 0 && !tr.shatter_done) tr.shatter_done = true, burst(Element::Water, SubElement::Ice, P(x, y, 0), R, {220, 240, 255, 255}, 3.f);
            return;
        }
        if (sub == SubElement::Steam) {
            for (int i = 0; i < 14; ++i) {
                const float a = rnd01(seed, std::uint32_t(i)) * kTau + age * 0.3f, d = R * rnd01(seed, std::uint32_t(i + 30));
                puff(P(x + std::cos(a) * d, y + std::sin(a) * d, 20 + std::fmod(age * 30 + float(i) * 13, 90.f)), R * 0.45f, {235, 240, 248, 40}, false);
            }
            return;
        }
        const FxColor deep = sub == SubElement::Blood ? FxColor{150, 20, 30, 210} : sub == SubElement::Mud ? FxColor{105, 78, 50, 220} : FxColor{50, 130, 225, 200};
        const FxColor white = sub == SubElement::Water ? foam : fx_mix(deep, kWhite, 0.4f);
        if (moving) {  // a rope of water: foam at the head, thin behind, droplets flying off
            for (int i = 0; i < 16; ++i) {
                const float q = float(i) / 16, back = R * 4.5f * q, wob = std::sin(t * 12 + float(i) * 0.9f) * R * 0.35f * q;
                const float px = x - dirx * back - diry * wob, py = y - diry * back + dirx * wob;
                puff(P(px, py, 30), R * (1.15f - q * 0.75f), fx_fade(deep, 170.f / 255.f * (1 - q * 0.7f)), false);
                puff(P(px, py, 34), R * (0.7f - q * 0.5f), fx_fade(white, 240.f / 255.f * (1 - q)), false);
            }
            puff(P(x, y, 32), R * 1.6f, fx_fade(white, 170.f / 255.f), true);
        } else if (ring) {  // a spinning ring of water at the feet
            const float rr = R * 0.82f, spin = t * 3.4f;
            on_ground(R * 1.25f, fx_fade(deep, 60.f / 255.f), false);
            const int n = 20 + 10 * quality_;
            for (int i = 0; i < n; ++i) {
                const float a = float(i) / float(n) * kTau + spin, wob = std::sin(float(i) * 1.7f + t * 6) * R * 0.05f;
                const float px = x + std::cos(a) * (rr + wob), py = y + std::sin(a) * (rr + wob);
                puff(P(px, py, 16 + std::sin(a * 3 + t * 5) * 7), R * 0.16f, fx_fade(deep, 170.f / 255.f), false);
                puff(P(px, py, 22 + std::sin(a * 3 + t * 5) * 8), R * 0.11f, fx_fade(white, 245.f / 255.f), false);
            }
            for (int w = 0; w < 3; ++w) {
                const float a = spin * 1.5f + float(w) * kTau / 3;
                puff(P(x + std::cos(a) * rr, y + std::sin(a) * rr, 40), R * 0.24f, fx_fade(white, 190.f / 255.f), true);
            }
            ripples(R, fx_fade(white, 200.f / 255.f), 2.f, 2, 0.78f, true);
        } else if (k == FxKind::Burst) {  // a burst of foam, ripples on the ground, spray going up and falling
            if (!f.armed) return on_ground(R * 0.7f, fx_fade(deep, 80.f / 255.f), false);
            on_ground(R * 1.3f, fx_fade(deep, 120.f / 255.f * fade), false);
            ripples(R * 1.3f, fx_fade(white, 210.f / 255.f * fade), 1 / 1.3f, 4, 0.3f / 1.3f, true);
            const int n = 18 + 6 * quality_;
            for (int i = 0; i < n; ++i) {  // the foam, rolling outward
                const float a = rnd01(seed, std::uint32_t(i)) * kTau, sp = 0.35f + rnd01(seed, std::uint32_t(i + 50));
                const float d = R * sp * std::min(1.f, age * 2.2f), h = (10 + rnd01(seed, std::uint32_t(i + 90)) * R * 1.1f) * std::sin(std::min(1.f, age * 1.4f) * 3.14159f);
                puff(P(x + std::cos(a) * d, y + std::sin(a) * d, h), R * (0.36f - 0.1f * sp), fx_fade(white, 245.f / 255.f * fade), false);
                puff(P(x + std::cos(a) * d, y + std::sin(a) * d, h + 4), R * 0.14f, fx_fade(white, 200.f / 255.f * fade), true);
            }
            for (int i = 0; i < 28; ++i) {  // spray: thrown up, falling back
                const float a = rnd01(seed, std::uint32_t(i + 300)) * kTau, sp = 60 + rnd01(seed, std::uint32_t(i + 340)) * R * 1.6f, up = 180 + rnd01(seed, std::uint32_t(i + 380)) * R * 3.4f;
                const float tt = std::min(age * 1.2f, 2.2f), h0 = up * tt - 260 * tt * tt;
                if (h0 <= 0 || tt < 0.04f) continue;
                const Vec3 p = P(x + std::cos(a) * sp * tt, y + std::sin(a) * sp * tt, h0);
                const Vec3 vel = normalize(Vec3{std::cos(a) * sp, up - 520 * tt, std::sin(a) * sp});
                sprite({.at = p, .size = 1.5f, .col = fx_fade(white, 235.f / 255.f), .shape = FxShape::Spark, .axis = vel * 6.f});
            }
            puff(P(x, y, 40), R * 1.2f, fx_fade(white, 230.f / 255.f * std::clamp(1 - age * 3, 0.f, 1.f)), true);
            if (!tr.shatter_done) tr.shatter_done = true, burst(Element::Water, SubElement::Water, P(x, y, 0), R, {225, 245, 255, 255}, 5.f);
        } else {  // a pool: slow rings, foam on the edge
            on_ground(R, fx_fade(deep, 110.f / 255.f), false);
            ripples(R, fx_fade(white, 170.f / 255.f), 2.f, 3, 0.f, true);
            for (int i = 0; i < 24; ++i) {
                const float a = float(i) / 24 * kTau + t * 0.6f;
                puff(P(x + std::cos(a) * R * 0.95f, y + std::sin(a) * R * 0.95f, 6), R * 0.1f, fx_fade(white, 170.f / 255.f), true);
            }
        }
        return;
    }
    if (el == Element::Fire) {  // ------- tongues of flame, in the colour of their heat
        const bool comet = comet_q_ >= 1.f;
        const float big = comet ? 1.25f : 1.f;
        const FxColor outer = col, inner = fx_mix(col, comet ? FxColor{255, 251, 234, 255} : FxColor{255, 250, 225, 255}, comet ? 0.85f : 0.7f);
        const auto tongue = [&](float px, float py, float h, float w, float phase) {  // stacked soft light, narrowing and swaying as it rises
            group(P(px, py, 0));
            for (int q = 0; q < 7; ++q) {
                const float u2 = float(q) / 6, sway = std::sin(t * 9 + phase + u2 * 3.5f) * w * 1.1f * u2, rad = w * 1.5f * (1.f - u2 * 0.82f);
                puff(P(px + sway, py, h * u2), rad, fx_fade(fx_mix(inner, outer, u2), (235 - u2 * 90) / 255.f), true);
            }
        };
        if (moving) {
            for (int i = 0; i < 12; ++i) {
                const float q = float(i) / 12, back = R * 5 * q;
                puff(P(x - dirx * back + (rnd01(seed, std::uint32_t(i)) - 0.5f) * R, y - diry * back, 30 + q * 26), R * (1.1f - q * 0.8f), fx_fade(outer, 205.f / 255.f * (1 - q)), true);
            }
            puff(P(x, y, 32), R * 2.2f, fx_fade(outer, 150.f / 255.f), true);
            puff(P(x, y, 32), R * 0.85f, inner, true);
            for (int i = 0; i < 5; ++i) {
                const float q = float(i) / 5;
                puff(P(x - dirx * R * 7 * q, y - diry * R * 7 * q, 44 + q * 40), R * (0.7f + q), {40, 34, 32, std::uint8_t(60 * (1 - q))}, false);
            }
            return;
        }
        const int n = std::clamp(int(R / 8), 8, 34) * (quality_ + 2) / 5;
        on_ground(R * 1.2f, fx_fade(outer, 90.f / 255.f * fade), true);
        for (int i = 0; i < n; ++i) {
            const float a = rnd01(seed, std::uint32_t(i)) * kTau, d = R * std::sqrt(rnd01(seed, std::uint32_t(i + 40)));
            const float h = (28 + rnd01(seed, std::uint32_t(i + 80)) * R * 0.9f) * (0.75f + 0.25f * std::sin(t * 11 + float(i))) * fade * big;
            if (h > 4) tongue(x + std::cos(a) * d, y + std::sin(a) * d, h, (8 + R * 0.05f) * big, float(i));
        }
        for (int i = 0; i < 6; ++i) {  // smoke
            const float ph = std::fmod(t * 0.45f + float(i) / 6, 1.f), a = float(i) * 1.7f;
            puff(P(x + std::cos(a) * R * 0.5f, y + std::sin(a) * R * 0.5f, 60 + ph * R * 1.4f), R * (0.3f + ph * 0.5f), {38, 34, 34, std::uint8_t(70 * (1 - ph) * fade)}, false);
        }
        return;
    }
    if (el == Element::Earth) {  // ------- rock shards and dust
        const bool lava = sub == SubElement::Lava, metal = sub == SubElement::Metal;
        const FxColor lit = lava ? FxColor{255, 150, 60, 255} : metal ? FxColor{195, 200, 210, 255} : FxColor{158, 130, 100, 255};
        const FxColor dark = lava ? FxColor{70, 28, 16, 255} : metal ? FxColor{86, 90, 100, 255} : FxColor{72, 58, 46, 255};
        if (moving) {
            for (int i = 0; i < 4; ++i) {
                const float a = t * 5 + float(i) * 1.57f;
                const Vec3 b = P(x + std::cos(a) * R * 0.5f, y + std::sin(a) * R * 0.5f, 0);
                rock(b, 20 + R * 1.1f, R * 0.5f, {std::cos(a) * R * 0.3f, 0, std::sin(a) * R * 0.3f}, 0.3f, lit, fx_mix(lit, dark, 0.5f), dark, lava ? 1 : 0, 0, a);
            }
            for (int i = 0; i < 7; ++i) {
                const float q = float(i) / 7;
                puff(P(x - dirx * R * 5 * q, y - diry * R * 5 * q, 12), R * (0.6f + q), fx_fade(fx_mix(lit, {180, 170, 150, 255}, 0.5f), 70.f / 255.f * (1 - q)), false);
            }
            return;
        }
        const int n = std::clamp(int(R / 16), 5, 14);
        const float rise = std::clamp(age * 6.f, 0.f, 1.f), turn = float(std::int8_t(f.vpad)) * 3.f * 0.0174533f * age;
        for (int i = 0; i < n; ++i) {
            const float a = rnd01(seed, std::uint32_t(i)) * kTau + turn, d = R * 0.8f * std::sqrt(rnd01(seed, std::uint32_t(i + 40)));
            const float h = (24 + rnd01(seed, std::uint32_t(i + 80)) * R * 0.7f) * rise * fade;
            if (h > 3)
                rock(P(x + std::cos(a) * d, y + std::sin(a) * d, 0), h, 10 + R * 0.08f, {std::cos(a) * h * 0.25f, 0, std::sin(a) * h * 0.25f}, 0.35f, lit, fx_mix(lit, dark, 0.5f), dark,
                     lava ? 1 : 0, 0, rnd01(seed, std::uint32_t(i + 900)) * kTau);
        }
        for (int i = 0; i < 14; ++i) {
            const float a = rnd01(seed, std::uint32_t(i + 120)) * kTau, q = std::min(1.f, age * 1.3f);
            puff(P(x + std::cos(a) * R * q, y + std::sin(a) * R * q, 8 + q * 16), R * 0.3f, fx_fade(fx_mix(lit, {190, 180, 160, 255}, 0.6f), 90.f / 255.f * (1 - q) * fade), false);
        }
        return;
    }
    if (el == Element::Air) {  // ------- spirals of wind you can almost not see
        const float spin = t * 7;
        const int arms = moving ? 3 : 5;
        for (int b = 0; b < arms; ++b) {
            std::array<FxPoint, 26> p{};
            for (int i = 0; i < 26; ++i) {
                const float q = float(i) / 26, a = spin + float(b) / float(arms) * kTau + q * 7;
                const float rr = R * (k == FxKind::Tornado ? 0.25f + q * 0.8f : q) * (moving ? 0.9f : 1.f);
                p[std::size_t(i)] = {P(x + std::cos(a) * rr, y + std::sin(a) * rr, k == FxKind::Tornado ? q * R * 2.6f : 14 + q * 28), 1.1f, {245, 250, 255, std::uint8_t(205 * (1 - q * 0.6f))}};
            }
            ribbon(p, FxBlend::Alpha, FxPattern::Glow);
        }
        puff(P(x, y, 24), R * 0.8f, {230, 240, 248, 45}, false);
        return;
    }
    if (f.vcol && (k == FxKind::Field || k == FxKind::Burst)) {  // [U-709] a physical field / blast of its own colour (smoke, fumes): soft clouds
        for (int i = 0; i < 10; ++i) {
            const float a = rnd01(seed, std::uint32_t(i)) * kTau + age * 0.25f, q = std::fmod(age * 0.4f + float(i) / 10, 1.f);
            const float d = R * 0.75f * std::sqrt(rnd01(seed, std::uint32_t(i + 30)));
            puff(P(x + std::cos(a) * d, y + std::sin(a) * d, 12 + q * 50), R * (0.35f + q * 0.2f), fx_fade(col, 0.55f * (1 - q) * fade), false);
        }
        return;
    }
    puff(P(x, y, 26), R, fx_fade(col, 150.f / 255.f), true);  // physical and the rest: a soft strike
}

// ---------------------------------------------------------------- [U-562] a natural strike from the sky
void Effects::sky_bolt(const net::NetFx& f, float age) {
    const float x = float(f.x), y = float(f.y), R = float(std::max<int>(f.radius, 40));
    const float dl = std::max(1.f, std::hypot(float(f.dx), float(f.dy)));
    const float sx = x - float(f.dx) / dl * 500, sy = y - float(f.dy) / dl * 500;  // where in the sky it comes from
    const float g = ground(x, y);
    // one white frame, a short warm glow, then the scorch (never a full-screen flash)
    if (age < 0.042f) sprite({.at = {x, g + 2, y}, .size = R * 1.8f, .col = fx_hex(0xFBFDF5, 200), .blend = FxBlend::Add, .soft = 10, .flat = true});
    else if (age < 0.17f) sprite({.at = {x, g + 2, y}, .size = R * 2.2f, .col = fx_hex(0xCFC182, 90), .blend = FxBlend::Add, .soft = 10, .flat = true});
    FxDecal sc = fx_disc_decal(x, y, R * 0.5f);
    sc.look = FxDecalLook::Scorch, sc.fill = {30, 26, 24, std::uint8_t(150 * std::clamp(1.5f - age, 0.f, 1.f))}, sc.seed = float(f.seed % 1000);
    decal(sc);
    if (!(age < 0.08f || (age >= 0.125f && age < 0.25f) || (age >= 0.29f && age < 0.5f))) return;  // two flashes and a last look
    const std::uint32_t seed = f.seed + f.id * 31u;
    std::array<Vec3, 13> main{};
    for (int s = 0; s <= 12; ++s) {
        const float q = float(s) / 12, jig = s == 0 || s == 12 ? 0.f : (wig(seed, std::uint32_t(s), t_, 16) - 0.5f) * 90;
        const float px = sx + (x - sx) * q + jig, py = sy + (y - sy) * q - jig * 0.5f;
        main[std::size_t(s)] = {px, g + 1100 * (1 - q), py};
    }
    // natural lightning is warm white (a skill's is cyan): players can tell a map hazard from a skill
    const FxColor outer = fx_hex(0xCFC182, 110), glow = fx_hex(0xF8F0C5, 220);
    static constexpr int kFrom[3] = {2, 4, 7};
    const Vec3 st = (Vec3{x, g, y} - Vec3{sx, g + 1100, sy}) * (0.35f / 12);
    for (int k = 0; k < 3; ++k) {  // small forks near the top
        const Vec3 b = main[std::size_t(kFrom[k])];
        const float side = wig(seed, std::uint32_t(40 + k), t_, 16) * 2 - 1;
        std::array<Vec3, 6> fork{};
        for (int s = 0; s <= 5; ++s) {
            const float jx = s ? (wig(seed, std::uint32_t(50 + k * 8 + s), t_, 16) - 0.5f) * 90 : 0, jy = s ? (wig(seed, std::uint32_t(90 + k * 8 + s), t_, 16) - 0.5f) * 90 : 0;
            fork[std::size_t(s)] = b + st * float(s) + Vec3{-st.z * side * float(s) * 1.2f + jx, 0, st.x * side * float(s) * 1.2f + jy};
        }
        bolt_line(fork, 1.4f, glow, glow, kWhite);
    }
    bolt_line(main, 2.4f, outer, glow, kWhite);
}

// ---------------------------------------------------------------- [U-614] the coreA objects; [U-638] an eruption's rock in the air
void Effects::skill_object(const net::NetFx& f, FxColor col, float age) {
    const FxKind k = FxKind(f.kind);
    const float x = float(f.x), z = float(f.y), g = ground(x, z);
    if (k == FxKind::Barrier) {  // a barrier: a shimmering standing band of its element with bright lines along its top
        const float dl = std::max(1.f, std::hypot(float(f.dx), float(f.dy))), sx = -float(f.dy) / dl, sz = float(f.dx) / dl, half = float(f.width) / 2;
        std::array<FxPoint, 9> wall{};
        for (int i = 0; i < 9; ++i) {
            const float u = float(i) / 8 * 2 - 1, px = x + sx * u * half, pz = z + sz * u * half;
            wall[std::size_t(i)] = {{px, ground(px, pz) + 30, pz}, 30, fx_fade(col, (90 + 40 * std::sin(float(now_) * 6.f + u * 2)) / 255.f)};
        }
        band(wall, {0, 1, 0}, FxBlend::Alpha, FxPattern::Flat, 8);
        for (int h = 0; h < 3; ++h) {
            std::array<FxPoint, 9> top{};
            for (int i = 0; i < 9; ++i) top[std::size_t(i)] = {wall[std::size_t(i)].p + Vec3{0, float(-20 + 20 * h), 0}, 1.4f, fx_fade(fx_mix(col, kWhite, 0.4f), (220 - 60 * h) / 255.f)};
            ribbon(top, FxBlend::Add);
        }
        return;
    }
    if (k == FxKind::Orb) {  // a controlled ball: a glowing sphere floating over its shadow, a ring turning round it
        const float rad = float(std::max<int>(f.radius, 16)), bob = 46.f + 6.f * std::sin(float(now_) * 3.f);
        FxDecal sh = fx_disc_decal(x, z, rad * 0.8f);
        sh.fill = {0, 0, 0, 80};
        decal(sh);
        const Vec3 c{x, g + bob, z};
        sprite({.at = c, .size = rad * 1.8f, .col = fx_fade(col, 90.f / 255.f), .blend = FxBlend::Add});
        dome(c, rad * 0.75f, fx_fade(fx_mix(col, kWhite, 0.35f), 235.f / 255.f), 1);
        std::array<FxPoint, 25> ring{};
        const float a0 = float(now_) * 2.5f;
        for (int i = 0; i < 25; ++i) {
            const float a = float(i) / 24 * kTau;
            ring[std::size_t(i)] = {c + Vec3{std::cos(a) * rad * 1.2f, std::sin(a + a0) * rad * 0.3f, std::sin(a) * rad * 1.2f}, 1.3f, fx_fade(col, 200.f / 255.f)};
        }
        ribbon(ring, FxBlend::Alpha);
        return;
    }
    if (k == FxKind::Dropped) {  // a thing in the air: where it lands (a ring closing in as it comes), it spins down onto it
        const float q = float(f.life) / 255.f, rad = float(f.radius);
        FxDecal d = fx_ring_decal(x, z, rad + 1, rad - 1);
        d.fill = fx_fade(col, 220.f / 255.f);
        decal(d);
        FxDecal d2 = fx_ring_decal(x, z, rad + (1 - q) * 60 + 1, rad + (1 - q) * 60 - 1);
        d2.fill = fx_fade(col, (90 + 120 * q) / 255.f);
        decal(d2);
        FxDecal sh = fx_disc_decal(x, z, std::max(1.f, rad * q));
        sh.fill = {0, 0, 0, 70};
        decal(sh);
        const Vec3 c{x, g + 40 + 260 * (1 - q), z};
        const float size = std::max<float>(float(f.radius), 18) * 0.8f, turn = float(now_) * 14.f;
        for (int b = 0; b < 2; ++b) {  // two crossing blades
            const float a = turn + float(b) * 1.5707963f;
            const Vec3 e{std::cos(a) * size, 0, std::sin(a) * size * 0.6f};
            const FxPoint blade[2] = {{c - e, 1.6f, col}, {c + e, 1.6f, col}};
            ribbon(blade, FxBlend::Alpha);
            sprite({.at = c + e, .size = 3, .col = col, .shape = FxShape::Disc});
        }
        return;
    }
    // [U-638] a burning rock of an eruption on its way (life = how far): thrown up out of the nearest crater, down onto its marked ring
    (void)age;
    const float q = float(f.life) / 255.f;
    float sx = x, sz = z, top = 400.f, best = 1e30f;
    for (const MapPlace& p : map_places(PlaceKind::Volcano)) {
        const CellPt c = p.mirror ? mirror(p.at) : p.at;
        const float px = float(c.first * kCellUnits + kCellUnits / 2), pz = float(c.second * kCellUnits + kCellUnits / 2);
        if (const float d = (px - x) * (px - x) + (pz - z) * (pz - z); d < best) best = d, sx = px, sz = pz, top = float(kMountainDepth) * float(p.radius * kCellUnits) * 1.05f * 1.15f;
    }
    const auto at = [&](float u) { return Vec3{sx + (x - sx) * u, ground(sx, sz) * (1 - u) + g * u + top * (1 - u) + 2'000.f * u * (1 - u), sz + (z - sz) * u}; };
    const Vec3 p = at(q);
    for (int s = 4; s >= 1; --s) {  // a trail of sparks and smoke behind it
        const Vec3 e = at(std::max(0.f, q - float(s) * 0.03f));
        sprite({.at = e, .size = 10.f + 6.f * float(s), .col = s > 2 ? FxColor{80, 70, 66, 110} : FxColor{255, 140, 50, 140}, .blend = s <= 2 ? FxBlend::Add : FxBlend::Alpha});
    }
    sprite({.at = p, .size = 44 * 3.f, .col = {255, 120, 40, 150}, .blend = FxBlend::Add});
    boulder(p, 44, q * 9.f, f.id, {58, 34, 26, 255}, 1);
    sprite({.at = p + to_eye(p) * 46.f, .size = 15, .col = {255, 170, 70, 230}, .shape = FxShape::Disc});  // the glowing heart
}

// ---------------------------------------------------------------- [U-561] the ground turns
void Effects::twist(const net::NetFx& f) {
    const auto it = tracks_.find(f.id);
    const float age = it != tracks_.end() ? float(now_ - it->second.born) : 0.f;
    const float x = float(f.x), z = float(f.y), R = float(std::max<int>(f.radius, 12));
    const float turn = float(std::int8_t(f.vpad)) * 3.f * 0.0174533f * age;
    FxDecal d = fx_disc_decal(x, z, R);
    d.look = FxDecalLook::Twist, d.fill = fx_hex(0x866E4B, 150), d.edge = fx_hex(0x351F0B, 230), d.age = age, d.q = {turn, 0, 0, 0};
    decal(d);
    for (int i = 0; i < 8; ++i) {  // rocks riding the bands, creeping inward
        const float q = std::fmod(0.95f - age * 0.15f + float(i) / 8, 1.f) * 0.85f + 0.12f, a = turn + float(i % 3) * kTau / 3 + q * 2.2f;
        const float px = x + std::cos(a) * R * q, pz = z + std::sin(a) * R * q;
        boulder({px, ground(px, pz) + std::max(4.f, R * 0.06f) * 0.5f, pz}, std::max(5.f, R * 0.06f), turn + float(i), f.seed + std::uint32_t(i), fx_hex(0x977541), 1.2f);
    }
}

// ---------------------------------------------------------------- the rest of what effects drew in 2D
void Effects::marked(float x, float z, float r, SubElement sub, bool weak_point) {
    if (weak_point) {
        auto d = fx_disc_decal(x, z, r * 1.08f);
        d.look = FxDecalLook::Plain;
        d.fill = fx_hex(0x291734, 190);
        d.edge = fx_hex(0xffdf8b, 255);
        d.edge_px = 2.5f;
        decal(d);
        auto core = fx_disc_decal(x, z, r * .53f);
        core.fill = fx_hex(sub == SubElement::BlueFire ? 0x65dfff : 0xff9556, 248);
        core.edge = fx_hex(0xfff7dc, 255);
        core.edge_px = 1.5f;
        decal(core);
        return;
    }
    const FxColor c = fx_hex(element_colour(base_element(sub)));
    FxDecal d = fx_disc_decal(x, z, r);
    d.look = FxDecalLook::Marked, d.fill = fx_fade(c, 30.f / 255.f), d.edge = fx_fade(c, 110.f / 255.f), d.edge_px = 1.5f, d.seed = float(int(x * 13 + z * 7) % 997);
    decal(d);
}

void Effects::storm(float x, float z, float r) {
    FxDecal d = fx_disc_decal(x, z, r * 1.15f);
    d.look = FxDecalLook::Storm, d.fill = fx_hex(0x111D17, 130);  // [U-558] storm light is dark green-grey
    decal(d);
    static constexpr int kDrops[4] = {30, 50, 70, 110};
    for (int k = 0; k < kDrops[quality_]; ++k) {  // rain: short slanting streaks falling through the air
        const std::uint32_t key = std::uint32_t(int(x) * 977 + int(z) + k);
        const float rx = (rnd01(key, 1) * 2 - 1) * r, rz = (rnd01(key, 2) * 2 - 1) * r;
        if (rx * rx + rz * rz > r * r) continue;
        const float ph = std::fmod(t_ * 1.6f + rnd01(std::uint32_t(k), 3), 1.f), h = 260 * (1 - ph);
        const float px = x + rx, pz = z + rz;
        sprite({.at = {px - 5, ground(px, pz) + h - 20, pz}, .size = 0.9f, .col = {175, 190, 180, 90}, .shape = FxShape::Spark, .axis = Vec3{-10, -40, 0} * 0.5f});
    }
    if (!cam_.ortho)  // [U-562][U-645] its clouds high over it (the turning cameras look up at them): soft dark puffs drifting slowly round
        for (std::uint32_t k = 0; k < 14; ++k) {
            const float a = rnd01(k, 7) * kTau + t_ * 0.02f, d = r * 0.8f * std::sqrt(rnd01(k, 8)), pr = r * (0.3f + 0.25f * rnd01(k, 9));
            const float px = x + std::cos(a) * d, pz = z + std::sin(a) * d;
            sprite({.at = {px, ground(px, pz) + 950 + 300 * rnd01(k, 10), pz}, .size = pr, .col = {64, 68, 76, 150}, .shape = FxShape::Glow, .aspect = 0.6f});
        }
}

// A single curved cut is already across the contact point at age zero. Its
// trailing edge catches up with the tip, leaving the silhouette clear again.
void Effects::contact_cut(Vec3 at, float size, FxColor col, float age, float sign, bool melee) {
    const float q = age / (melee ? .16f : .115f);
    if (q < 0 || q >= 1) return;
    const float s = std::clamp(size, 13.f, 68.f);
    const Vec3 right{cam_.view.m[0], cam_.view.m[4], cam_.view.m[8]};
    const Vec3 up{cam_.view.m[1], cam_.view.m[5], cam_.view.m[9]};
    const Vec3 axis = right * (.84f * sign) + up * .54f;
    const Vec3 normal = up * .84f - right * (.54f * sign);
    const Vec3 centre = at + to_eye(at) * s;
    const float head = .34f + .86f * q * (2.f - q);
    const float tail = -1.f + 2.2f * q * q;
    const float fade = 1.f - q * q;
    group(at);
    std::array<FxPoint, 10> stroke;
    for (std::size_t i = 0; i < stroke.size(); ++i) {
        const float u = float(i) / float(stroke.size() - 1);
        const float x = tail + (head - tail) * u;
        const Vec3 p = centre + axis * (x * s * (melee ? 1.36f : .96f)) + normal * (s * x * x * (melee ? .35f : .09f));
        const float width = s * .13f * fade * (4.f * u * (1.f - u));
        stroke[i] = {p, width, fx_fade(fx_mix(col, fx_hex(0x171527), .62f), .85f * fade)};
    }
    ribbon(stroke, FxBlend::Alpha);
    for (std::size_t i = 0; i < stroke.size(); ++i) {
        auto& pt = stroke[i];
        pt.half_w *= .58f;
        pt.col = fx_fade(fx_mix(col, kWhite, .38f * float(i) / float(stroke.size() - 1)), fade);
    }
    ribbon(stroke, FxBlend::Alpha);
}

void Effects::hit(Vec3 at, float size, FxColor col, float age, std::uint32_t seed) {
    if (!particles_) return contact_cut(at, size, col, age, seed & 1 ? 1.f : -1.f, false);
    // [U-633] a burst in the drawn style at the hit height: it snaps open (pointed rays round a near-white core, the element's colours,
    // no dark line), then breaks into flecks that fly out and fall; it moves every frame. 0.32 s.
    constexpr float kLife = 0.32f;
    if (age < 0 || age > kLife) return;
    const float q = age / kLife, s = size * pop(age, 0.06f);
    const FxColor light = fx_mix(col, kWhite, 0.55f), core = fx_mix(col, kWhite, 0.85f);
    const int rays = 5 + int(seed % 3);
    group(at);
    const Vec3 to = to_eye(at) * 2.f;  // (in front of the body it hits)
    if (q < 0.45f) {
        sprite({.at = at + to, .size = s, .col = fx_fade(col, 235.f / 255.f), .shape = FxShape::Star, .rot = wig(seed, 1, t_) * 0.5f, .param = std::uint8_t(rays)});
        sprite({.at = at + to * 1.5f, .size = s * 0.55f, .col = fx_fade(light, 235.f / 255.f), .shape = FxShape::Star, .rot = wig(seed, 2, t_) * 0.5f, .param = std::uint8_t(rays)});
        sprite({.at = at + to * 2.f, .size = s * 0.2f, .col = fx_fade(core, 245.f / 255.f), .shape = FxShape::Disc});
        return;
    }
    const float out = (q - 0.45f) / 0.55f;
    const Vec3 right{cam_.view.m[0], cam_.view.m[4], cam_.view.m[8]}, up{cam_.view.m[1], cam_.view.m[5], cam_.view.m[9]};
    for (int i = 0; i < rays + 3; ++i) {
        const float ang = kTau * (float(i) + rnd01(seed, std::uint32_t(i) + 99u)) / float(rays + 3), d = s * (0.45f + 0.7f * out);
        const Vec3 p = at + to + right * (std::cos(ang) * d) + up * (std::sin(ang) * d * 0.8f - s * 0.3f * out * out);
        sprite({.at = p, .size = s * 0.13f * (1 - out) + 1, .col = fx_fade(i % 2 ? light : col, 230.f / 255.f * (1 - out)), .shape = FxShape::Fleck, .rot = ang});
    }
}

// ---------------------------------------------------------------- [U-684] autoattacks: every champion's own projectile and impact
namespace {
struct AutoPal {
    FxColor core, mid, rim;  // the hot / light middle, the body, the dark outside
};
AutoPal auto_pal(AutoLook l) {
    switch (l) {
        case AutoLook::Fireball: return {kFire.core, kFire.orange, kFire.rim};
        case AutoLook::BlueFlame: return {kBlueFire.core, kBlueFire.orange, kBlueFire.rim};
        case AutoLook::Spark: return {kWhite, kBoltInner, kBoltOuter};
        case AutoLook::Powder: return {kFire.yellow, fx_hex(0x3a3a42), fx_hex(0x1c1c22)};
        case AutoLook::WaterOrb: return {kWaterLight, kWaterMid, kWaterDeep};
        case AutoLook::IceShard: return {kFrost, kIceLit, kIceDark};
        case AutoLook::Steam: return {kWhite, kSteam, kSteamShade};
        case AutoLook::Thorn: return {fx_hex(0xcfe89a), fx_hex(0x5a9a3c), fx_hex(0x2f5a22)};
        case AutoLook::Blood: return {fx_hex(0xff6a6a), fx_hex(0xb01828), fx_hex(0x5a0a14)};
        case AutoLook::RockShard: return {kDust, fx_hex(0x8b7355), fx_hex(0x5a4630)};
        case AutoLook::Lava: return {kLavaHot, kLavaRed, fx_hex(0x3a0a00)};
        case AutoLook::MetalShard: return {kWhite, fx_hex(0xb8c0c8), fx_hex(0x6a7078)};
        case AutoLook::MudBall: return {fx_hex(0x9a7a50), fx_hex(0x6e5232), fx_hex(0x40301c)};
        case AutoLook::Gust: return {kWhite, kAirBody, kAirRim};
        case AutoLook::WindBlade: return {kWhite, kAirStreak, kAirRim};
        case AutoLook::Arrow: return {fx_hex(0xe8e0d0), fx_hex(0x9a7a4a), fx_hex(0x5a4a30)};
        case AutoLook::Bullet: return {kWhite, fx_hex(0xffe08a), fx_hex(0xffa030)};
        case AutoLook::ChiDart: return {kWhite, fx_hex(0x7ae8d0), fx_hex(0xe8c060)};
        case AutoLook::Dagger: case AutoLook::Auto: case AutoLook::Count: break;
    }
    return {kWhite, fx_hex(0xd8dde4), fx_hex(0x7a828c)};
}
}  // namespace

void Effects::auto_projectile(const net::NetFx& f, Track& tr, Vec3 at, Vec3 dir, std::uint8_t look_id) {
    const AutoLook look = AutoLook(look_id);
    const AutoPal pal = auto_pal(look);
    const float s = std::max(10.f, float(f.radius)) * 1.7f;
    if (surfaces_) {
        const auto team = f.team == 0 ? fx_hex(0x67bee0) : fx_hex(0xc985d8);
        const bool champion = f.vchamp >= 0 && f.vslot == 9;
        const auto light = champion ? fx_mix(pal.core, team, .32f) : fx_mix(team, kWhite, .32f);
        const auto dark = champion ? fx_mix(pal.rim, team, .35f) : fx_mix(team, fx_hex(0x322c49), .45f);
        const float len = std::clamp(s * 2.4f, 27.f, 95.f);
        // Keep the selected attack silhouette when particles are disabled.
        // Minions and other unassigned shots retain their team crystal.
        if (champion) {
            switch (look) {
                case AutoLook::Arrow: case AutoLook::Bullet: case AutoLook::ChiDart: {
                    const float shaft = look == AutoLook::Arrow ? .84f : .45f;
                    const std::array<FxPoint, 2> stem{{{at - dir * (len * shaft), s * .06f, dark},
                                                       {at, s * .13f, light}}};
                    ribbon(stem, FxBlend::Alpha);
                    shard(at, dir, len * .58f, s * .28f, light, dark, 1.f);
                    return;
                }
                case AutoLook::WaterOrb: case AutoLook::Fireball: case AutoLook::BlueFlame:
                case AutoLook::Blood: case AutoLook::MudBall: case AutoLook::Steam:
                    sprite({.at = at, .size = s * .8f, .col = dark, .shape = FxShape::Disc});
                    sprite({.at = at + dir * (s * .12f), .size = s * .5f, .col = light, .shape = FxShape::Disc});
                    return;
                default: break;
            }
        }
        shard(at, dir, len, len * .24f, light, dark, 1.f);
        return;
    }
    const Vec3 side = normalize(Vec3{-dir.z, 0, dir.x});
    const std::uint32_t seed = f.id * 2654435761u + 7u;
    const float flown = std::hypot(float(f.x) - tr.start.x, float(f.y) - tr.start.z);  // (how far it has come: its trail is no longer than that)
    const auto trail = [&](float w, FxColor head, FxColor tail, FxBlend blend, FxPattern pat, float wobble = 0) {  // the way it came (a straight line behind it)
        if (flown < 1.f) return;
        const float len = std::min(s * 7.f, flown);
        std::array<FxPoint, 9> pts;
        for (int i = 0; i < 9; ++i) {
            const float q = float(i) / 8.f;
            pts[std::size_t(i)] = {at - dir * (len * q) + side * (std::sin(t_ * 18.f + float(i) * 1.3f) * wobble * q), w * (1.f - q * 0.85f), fx_mix(head, tail, q)};
        }
        ribbon(pts, blend, pat);
    };
    const auto glow = [&](float size, FxColor c) { sprite({.at = at, .size = size, .col = c, .blend = FxBlend::Add}); };
    const auto drip = [&](int count, float spread, float rise, FxColor c, FxShape shape, float size) {  // loose bits shed along the way
        if (!particles_) return;
        for (int i = 0; i < count; ++i) {
            const float k = float(std::fmod(double(t_) * 2.0 + double(i) / double(count) + double(rnd01(seed, std::uint32_t(i))), 1.0));
            if (k * s * 5.f > flown) continue;  // no particles behind the firing hand
            const Vec3 p = at - dir * (k * s * 5.f) + side * ((rnd01(seed, std::uint32_t(i + 40)) - 0.5f) * spread * (0.4f + k)) + Vec3{0, rise * k - 4.f * k * k * s * 0.3f, 0};
            sprite({.at = p, .size = size * 0.22f * (1 - k) + 0.8f, .col = fx_fade(c, 0.9f * (1 - k)), .shape = shape, .blend = shape == FxShape::Puff ? FxBlend::Alpha : FxBlend::Add});
        }
    };
    glow(s * 2.4f, fx_fade(pal.mid, 0.35f));
    switch (look) {
        case AutoLook::Fireball: case AutoLook::BlueFlame: case AutoLook::Lava: case AutoLook::Blood: {
            const bool lava = look == AutoLook::Lava, blood = look == AutoLook::Blood;
            const float len = s * (lava ? 2.2f : 3.4f), wob = std::sin(t_ * 25.f) * s * 0.25f;
            trail(s * 0.75f, fx_fade(pal.mid, 0.85f), fx_fade(pal.rim, 0.f), blood ? FxBlend::Alpha : FxBlend::Add, FxPattern::Glow);
            sprite(fx_flame(at, at - dir * len + side * wob, s * 1.15f, fx_fade(pal.rim, 0.95f), blood ? FxBlend::Alpha : FxBlend::Add));
            sprite(fx_flame(at, at - dir * len * 0.75f - side * wob * 0.6f, s * 0.85f, fx_fade(pal.mid, 0.95f), blood ? FxBlend::Alpha : FxBlend::Add));
            sprite({.at = at + dir * (s * 0.1f), .size = s * 0.55f, .col = pal.core, .shape = FxShape::Disc});
            if (lava) sprite({.at = at, .size = s * 0.95f, .col = fx_fade(pal.rim, 0.6f), .shape = FxShape::Ring, .param = 90});
            drip(5, s * 1.4f, 0.f, blood ? pal.mid : pal.core, FxShape::Spark, s);
            break;
        }
        case AutoLook::Spark: {
            std::array<Vec3, 8> line;
            for (int i = 0; i < 8; ++i) {
                const float k = float(i) / 7.f;
                line[std::size_t(i)] = at - dir * (k * std::min(s * 5.f, flown)) + side * ((wig(seed, std::uint32_t(i), t_, 30.f) - 0.5f) * s * 1.1f * k) + Vec3{0, (wig(seed, std::uint32_t(i + 9), t_, 30.f) - 0.5f) * s * 0.9f * k, 0};
            }
            bolt_line(line, 1.5f, kBoltOuter, kBoltInner, kWhite, true);
            sprite({.at = at, .size = s * 0.7f, .col = kWhite, .shape = FxShape::Star, .rot = t_ * 9.f, .param = 6});
            glow(s * 1.6f, fx_fade(pal.rim, 0.6f));
            break;
        }
        case AutoLook::Powder: {  // a round black bomb with its fuse burning, smoke behind it
            sprite({.at = at, .size = s * 0.95f, .col = pal.mid, .col2 = pal.rim, .shape = FxShape::Puff, .param = 1});
            const Vec3 fuse = at + Vec3{0, s * 1.0f, 0} - dir * (s * 0.2f);
            sprite({.at = fuse, .size = s * 0.45f, .col = pal.core, .shape = FxShape::Star, .blend = FxBlend::Add, .rot = t_ * 12.f, .param = 5});
            drip(4, s * 0.8f, s * 1.4f, fx_hex(0x8a8a90), FxShape::Puff, s * 1.6f);
            trail(s * 0.35f, fx_fade(pal.core, 0.6f), fx_fade(pal.rim, 0.f), FxBlend::Add, FxPattern::Glow);
            break;
        }
        case AutoLook::WaterOrb: {
            trail(s * 0.8f, fx_fade(pal.mid, 0.8f), fx_fade(pal.rim, 0.f), FxBlend::Alpha, FxPattern::Streaks);
            sprite({.at = at, .size = s * 1.05f, .col = fx_fade(pal.rim, 0.95f), .shape = FxShape::Disc});
            sprite({.at = at, .size = s * 0.85f, .col = fx_fade(pal.mid, 0.95f), .shape = FxShape::Disc});
            sprite({.at = at + Vec3{0, s * 0.25f, 0} + side * (s * 0.2f), .size = s * 0.32f, .col = fx_fade(pal.core, 0.95f), .shape = FxShape::Disc});
            sprite({.at = at, .size = s * 1.35f, .col = fx_fade(pal.core, 0.6f), .shape = FxShape::Ring, .param = 200});
            drip(5, s * 1.2f, 0.f, pal.mid, FxShape::Disc, s);
            break;
        }
        case AutoLook::IceShard: case AutoLook::RockShard: case AutoLook::MetalShard: case AutoLook::Thorn: {
            const bool ice = look == AutoLook::IceShard, rock = look == AutoLook::RockShard, thorn = look == AutoLook::Thorn;
            const float len = s * (thorn ? 5.6f : 4.6f), wide = s * (rock ? 1.15f : 0.62f);
            shard(at, dir, len, wide, pal.mid, pal.rim, 1.2f, !ice);
            sprite({.at = at + dir * (len * 0.25f), .size = s * 0.35f, .col = fx_fade(pal.core, 0.95f), .shape = FxShape::Star, .blend = FxBlend::Add, .rot = t_ * 6.f, .param = 4});
            trail(s * 0.5f, fx_fade(pal.core, 0.55f), fx_fade(pal.mid, 0.f), ice || look == AutoLook::MetalShard ? FxBlend::Add : FxBlend::Alpha, FxPattern::Glow);
            if (rock) drip(5, s * 1.6f, 0.f, kDust, FxShape::Puff, s * 1.2f);
            else drip(4, s * 1.4f, 0.f, pal.core, FxShape::Fleck, s);
            // [final-look] a thin bright streak inside the trail, and small splinters tumbling off behind it (each turning as it falls back)
            trail(s * 0.16f, fx_fade(kWhite, 0.8f), fx_fade(pal.core, 0.f), FxBlend::Add, FxPattern::Glow);
            for (int i = 0; i < 4; ++i) {
                const float k = float(std::fmod(double(t_) * 2.2 + double(i) / 4.0 + double(rnd01(seed, std::uint32_t(i + 70))), 1.0)), turn = t_ * 9.f + float(i) * 1.7f;
                if (s * (0.9f + 3.6f * k) > flown) continue;
                const Vec3 p = at - dir * (s * (0.9f + 3.6f * k)) + side * ((rnd01(seed, std::uint32_t(i + 80)) - 0.5f) * s * 1.1f * k) + Vec3{0, -s * 0.5f * k * k, 0};
                const Vec3 sd = normalize(dir * std::cos(turn) + side * std::sin(turn) + Vec3{0, 0.35f * std::sin(turn * 0.7f), 0});
                shard(p, sd, s * 0.9f * (1 - 0.6f * k), s * 0.2f, fx_fade(pal.mid, 1 - k), fx_fade(pal.rim, 1 - k), 0, false);
            }
            break;
        }
        case AutoLook::Steam: case AutoLook::MudBall: {
            const bool mud = look == AutoLook::MudBall;
            sprite({.at = at, .size = s * (mud ? 1.0f : 1.35f), .col = fx_fade(pal.mid, mud ? 1.f : 0.9f), .col2 = pal.rim, .shape = FxShape::Puff, .soft = 4, .param = 1});
            drip(mud ? 5 : 7, s * 1.5f, mud ? 0.f : s * 1.2f, pal.mid, mud ? FxShape::Disc : FxShape::Puff, s * (mud ? 1.f : 1.6f));
            break;
        }
        case AutoLook::Gust: {  // a bright ball in a spiral of air
            std::array<FxPoint, 14> sp;
            for (int i = 0; i < 14; ++i) {
                const float k = float(i) / 13.f, a = t_ * 14.f + k * 9.f;
                sp[std::size_t(i)] = {at - dir * (k * std::min(s * 5.f, flown)) + side * (std::cos(a) * s * 0.9f * (0.4f + k)) + Vec3{0, std::sin(a) * s * 0.9f * (0.4f + k), 0}, s * 0.28f * (1 - k) + 0.4f, fx_fade(pal.mid, 0.75f * (1 - k))};
            }
            ribbon(sp, FxBlend::Alpha, FxPattern::Glow);
            sprite({.at = at, .size = s * 0.8f, .col = fx_fade(pal.core, 0.95f), .shape = FxShape::Glow});
            sprite({.at = at, .size = s * 0.6f, .col = fx_fade(pal.mid, 0.95f), .shape = FxShape::Disc});
            break;
        }
        case AutoLook::WindBlade: {  // a thin crescent across its path
            std::array<FxPoint, 9> arc;
            for (int i = 0; i < 9; ++i) {
                const float k = float(i) / 8.f * 2.f - 1.f, bow = (1.f - k * k);
                arc[std::size_t(i)] = {at + side * (k * s * 1.9f) - dir * (bow * s * 0.9f * -1.f - s * 0.1f) - dir * (k * k * s * 1.6f) , s * 0.3f * (1.f - std::abs(k) * 0.7f), fx_fade(i == 4 ? pal.core : pal.mid, 0.95f)};
            }
            ribbon(arc, FxBlend::Alpha, FxPattern::Glow);
            trail(s * 0.45f, fx_fade(pal.mid, 0.5f), fx_fade(pal.rim, 0.f), FxBlend::Add, FxPattern::Glow);
            drip(4, s * 1.8f, 0.f, pal.core, FxShape::Spark, s);
            break;
        }
        case AutoLook::Arrow: {
            const float len = s * 3.2f;
            const std::array<FxPoint, 2> shaft{{{at - dir * len * 0.9f, s * 0.11f, pal.mid}, {at + dir * len * 0.25f, s * 0.11f, pal.mid}}};
            ribbon(shaft, FxBlend::Alpha);
            shard(at + dir * len * 0.25f, dir, s * 0.95f, s * 0.38f, pal.core, pal.rim, 1.f, true);
            for (const float sd : {-1.f, 1.f}) {  // the fletching
                const std::array<FxPoint, 2> fl{{{at - dir * len * 0.9f, s * 0.05f, kWhite}, {at - dir * len * 0.6f + side * (sd * s * 0.45f), s * 0.07f, kWhite}}};
                ribbon(fl, FxBlend::Alpha);
            }
            trail(s * 0.16f, fx_fade(f.sub == std::uint8_t(SubElement::Physical) ? kWhite : fx_colour(f), 0.5f), fx_fade(kWhite, 0.f), FxBlend::Add, FxPattern::Glow);
            break;
        }
        case AutoLook::Bullet: {
            const std::array<FxPoint, 2> slug{{{at - dir * (s * 1.1f), s * 0.28f, pal.mid}, {at + dir * (s * 0.7f), s * 0.2f, pal.core}}};
            ribbon(slug, FxBlend::Add);
            sprite({.at = at, .size = s * 0.45f, .col = pal.core, .shape = FxShape::Disc});
            trail(s * 0.2f, fx_fade(pal.mid, 0.9f), fx_fade(pal.rim, 0.f), FxBlend::Add, FxPattern::Glow);
            glow(s * 1.4f, fx_fade(pal.rim, 0.5f));
            break;
        }
        case AutoLook::ChiDart: {
            sprite({.at = at, .size = s * 1.1f, .col = fx_fade(pal.mid, 0.95f), .shape = FxShape::Star, .blend = FxBlend::Add, .rot = t_ * 7.f, .param = 4});
            sprite({.at = at, .size = s * 0.55f, .col = pal.core, .shape = FxShape::Disc});
            sprite({.at = at, .size = s * 1.5f, .col = fx_fade(pal.rim, 0.7f), .shape = FxShape::Ring, .blend = FxBlend::Add, .param = 220});
            trail(s * 0.45f, fx_fade(pal.mid, 0.7f), fx_fade(pal.rim, 0.f), FxBlend::Add, FxPattern::Glow);
            break;
        }
        case AutoLook::Dagger: case AutoLook::Auto: case AutoLook::Count: {
            shard(at, dir, s * 2.6f, s * 0.55f, pal.mid, pal.rim, 1.f, true);
            sprite({.at = at + dir * (s * 0.8f), .size = s * 0.6f, .col = kWhite, .shape = FxShape::Star, .blend = FxBlend::Add, .rot = t_ * 10.f, .param = 4});
            trail(s * 0.3f, fx_fade(kWhite, 0.6f), fx_fade(pal.rim, 0.f), FxBlend::Add, FxPattern::Glow);
            for (const float sd : {-1.f, 1.f}) {  // [final-look] two thin speed lines running beside the blade
                const std::array<FxPoint, 2> ln{{{at + side * (sd * s * 0.5f), s * 0.05f, fx_fade(kWhite, 0.7f)}, {at - dir * (s * 3.4f) + side * (sd * s * 0.3f), s * 0.02f, fx_fade(kWhite, 0.f)}}};
                ribbon(ln, FxBlend::Add);
            }
            break;
        }
    }
}

void Effects::auto_impact(std::uint8_t look_id, Vec3 at, Vec3 dir, float size, bool melee, float age, std::uint32_t seed) {
    if (!particles_) {
        const float across = dir.x * cam_.view.m[0] + dir.z * cam_.view.m[8];
        const float sign = std::abs(across) < .1f ? (seed & 1 ? 1.f : -1.f) : (across > 0 ? 1.f : -1.f);
        return contact_cut(at, size, auto_pal(AutoLook(look_id)).mid, age, sign, melee);
    }
    constexpr float kLife = 0.36f;
    if (age < 0 || age > kLife) return;
    const AutoLook look = AutoLook(look_id);
    const AutoPal pal = auto_pal(look);
    const float q = age / kLife, s = std::max(size, 10.f);
    const Vec3 side = normalize(Vec3{-dir.z, 0, dir.x});
    const Vec3 right{cam_.view.m[0], cam_.view.m[4], cam_.view.m[8]}, up{cam_.view.m[1], cam_.view.m[5], cam_.view.m[9]};
    const Vec3 p = at + to_eye(at) * 2.f;
    group(at);
    // the swing of a melee attack: an arc across the target, drawn from the attacker's side to the other in its palette
    if (melee && q < 0.7f) {
        const float k = q / 0.7f;
        std::array<FxPoint, 12> arc;
        for (int i = 0; i < 12; ++i) {
            const float u = float(i) / 11.f, a = (u - 0.5f) * 2.2f, head = std::clamp(k * 1.5f - u * 0.5f, 0.f, 1.f), tail = std::clamp((k - 0.35f) * 2.f, 0.f, 1.f);
            const float vis = std::min(head, 1.f - tail * (1.f - u));
            arc[std::size_t(i)] = {p - dir * (std::cos(a) * s * 1.5f - s * 0.9f) + side * (std::sin(a) * s * 1.6f) + Vec3{0, std::sin(a * 1.4f) * s * 0.5f, 0}, s * 0.34f * vis * (0.4f + 0.6f * std::sin(u * 3.1416f)),
                                   fx_fade(fx_mix(pal.mid, pal.core, u), 0.9f * std::clamp(vis, 0.f, 1.f) * (1.f - k * 0.5f))};
        }
        ribbon(arc, look == AutoLook::Blood || look == AutoLook::MudBall || look == AutoLook::RockShard ? FxBlend::Alpha : FxBlend::Add, FxPattern::Glow);
    }
    const float flash = std::clamp(1.f - q * 2.4f, 0.f, 1.f);
    if (flash > 0) {
        sprite({.at = p, .size = s * (0.6f + 1.4f * (1 - flash)), .col = fx_fade(pal.mid, 0.8f * flash), .shape = FxShape::Glow, .blend = FxBlend::Add});
        sprite({.at = p + to_eye(at), .size = s * 0.45f * flash + 1, .col = fx_fade(pal.core, flash), .shape = FxShape::Disc});
    }
    // what the look breaks into: bits flying out (gravity pulls the heavy ones down), and its own touches
    const bool heavy = look == AutoLook::RockShard || look == AutoLook::MudBall || look == AutoLook::WaterOrb || look == AutoLook::Blood || look == AutoLook::Lava || look == AutoLook::MetalShard;
    const bool smoky = look == AutoLook::Steam || look == AutoLook::Powder || look == AutoLook::RockShard || look == AutoLook::Gust;
    const int bits = 9;
    for (int i = 0; i < bits; ++i) {
        const float ang = kTau * (float(i) + rnd01(seed, std::uint32_t(i) + 5u)) / float(bits), d = s * (0.3f + 1.1f * q) * (0.6f + 0.6f * rnd01(seed, std::uint32_t(i) + 70u));
        const Vec3 pt = p + right * (std::cos(ang) * d) + up * (std::sin(ang) * d * 0.8f - (heavy ? s * 1.3f * q * q : 0.f));
        const FxShape shape = look == AutoLook::IceShard || look == AutoLook::Thorn || look == AutoLook::MetalShard ? FxShape::Fleck : look == AutoLook::WaterOrb || look == AutoLook::Blood || look == AutoLook::MudBall ? FxShape::Disc : FxShape::Spark;
        sprite({.at = pt, .size = s * 0.16f * (1 - q) + 0.8f, .col = fx_fade(i % 2 ? pal.mid : pal.core, 0.95f * (1 - q)), .shape = shape, .rot = ang});
    }
    if (smoky && q > 0.1f)
        for (int i = 0; i < 3; ++i) {
            const float ang = kTau * (float(i) / 3.f + rnd01(seed, 33u));
            sprite({.at = p + right * (std::cos(ang) * s * 0.5f * q) + up * (s * 0.5f * q + std::sin(ang) * s * 0.2f), .size = s * (0.5f + 0.7f * q), .col = fx_fade(look == AutoLook::RockShard ? kDust : pal.mid, 0.55f * (1 - q)),
                    .col2 = fx_fade(pal.rim, 0.5f * (1 - q)), .shape = FxShape::Puff});
        }
    if (look == AutoLook::Gust || look == AutoLook::ChiDart || look == AutoLook::Spark || look == AutoLook::Steam)  // a ring pushed out
        sprite({.at = p, .size = s * (0.5f + 1.6f * q), .col = fx_fade(pal.mid, 0.8f * (1 - q)), .shape = FxShape::Ring, .blend = FxBlend::Add, .param = 200});
    if (look == AutoLook::Spark && q < 0.5f)  // crackling arcs
        for (int b = 0; b < 3; ++b) {
            std::array<Vec3, 5> line;
            const float ang = kTau * (float(b) / 3.f + rnd01(seed, 90u + std::uint32_t(b)));
            for (int i = 0; i < 5; ++i) line[std::size_t(i)] = p + right * (std::cos(ang) * float(i) * s * 0.4f + (wig(seed, std::uint32_t(b * 8 + i), t_, 30.f) - 0.5f) * s * 0.5f) + up * (std::sin(ang) * float(i) * s * 0.4f);
            bolt_line(line, 1.3f, kBoltOuter, kBoltInner, kWhite, true);
        }
    if ((look == AutoLook::Dagger || look == AutoLook::Arrow || look == AutoLook::Bullet || look == AutoLook::WindBlade) && q < 0.4f) {  // a crossed glint
        sprite({.at = p, .size = s * (1.1f - q), .col = fx_fade(kWhite, 1.f - q * 2.5f), .shape = FxShape::Star, .blend = FxBlend::Add, .rot = 0.4f, .param = 4});
    }
}

void Effects::comet(float q) {
    // [U-565] the comet under the classic camera (it sees no sky; the other cameras have it in the sky, sky.frag): a white-hot head, a long
    // tail of red, orange and yellow flame up and to the right, sparks falling off it, where the 2D view had it (high on the right)
    if (q <= 0 || !cam_.ortho) return;
    const Ray r = cam_.ray(cam_.w * 0.72f, cam_.h * 0.13f);
    const Vec3 head = r.o + r.d * 200.f;
    const float upp = 2.f / (cam_.proj.m[0] * cam_.w);  // units per pixel
    const float scale = std::min(cam_.w, cam_.h) / 1080.f * upp;
    const float R = (12 + 22 * q) * scale, L = (160 + 420 * q) * scale;
    const Vec3 right{cam_.view.m[0], cam_.view.m[4], cam_.view.m[8]}, up{cam_.view.m[1], cam_.view.m[5], cam_.view.m[9]};
    const Vec3 tail = normalize(right * 0.86f + up * 0.5f);
    group(head);
    sprite({.at = head, .size = R * 5, .col = {255, 120, 60, std::uint8_t(90 * q)}, .blend = FxBlend::Add});
    const auto layer = [&](float rr, float ll, float wob, FxColor c) {  // a teardrop: round at the head, a long point back along the tail
        sprite(fx_flame(head, head + tail * ll + up * (std::sin(t_ * 3 + wob) * rr * 0.4f), rr, c));
    };
    layer(R * 1.7f, L, 0, fx_hex(0xD5601B, std::uint8_t(235 * q)));  // [U-558] the comet's colours from the reference
    layer(R * 1.3f, L * 0.72f, 1.3f, fx_hex(0xFACB4B, std::uint8_t(240 * q)));
    layer(R * 0.95f, L * 0.45f, 2.1f, fx_hex(0xFCEC95, std::uint8_t(250 * q)));
    sprite({.at = head, .size = R * 0.7f, .col = fx_fade(kCometCore, q), .shape = FxShape::Disc});
    for (int i = 0; i < 10; ++i) {  // sparks falling off the tail
        const float ph = std::fmod(t_ * 0.7f + float(i) * 0.1f, 1.f), along = L * (0.2f + 0.8f * float(i) / 10);
        sprite({.at = head + tail * along + right * ((rnd01(std::uint32_t(i), 5) - 0.5f) * R * 3) - up * (ph * R * 4), .size = 1.5f * scale + R * 0.06f,
                .col = {255, 200, 90, std::uint8_t(220 * q * (1 - ph))}, .shape = FxShape::Disc});
    }
}

void Effects::chain(Vec3 a, Vec3 b, FxColor col, bool links) {
    group((a + b) * 0.5f);
    if (!links) {  // [U-524] a grapple: an arm of water, a line of ice, a cable
        const FxPoint line[2] = {{a, 2.5f, col}, {b, 2.5f, col}};
        ribbon(line, FxBlend::Alpha);
        sprite({.at = b, .size = 6, .col = col, .shape = FxShape::Disc});
        return;
    }
    for (int i = 0; i <= 10; ++i)  // [U-456] chain links
        sprite({.at = lerp(a, b, float(i) / 10), .size = 3.5f, .col = fx_fade(fx_mix(col, {40, 40, 40, 255}, i % 2 ? 0.4f : 0.f), 230.f / 255.f), .shape = FxShape::Disc});
}

void Effects::windup(const Shape& s, const Shape* sweet, FxColor col, float q, int picture, float dx, float dz, int frames,
                     const Poly* poly, const Poly* sweet_poly) {
    FxDecal d = poly ? fx_decal(*poly) : fx_decal(s);
    if (picture >= 0) {
        FxDecal p = d;
        const int frame = std::clamp(int(q * float(frames)), 0, std::max(0, frames - 1));
        fx_fit_picture(p, picture, dx, dz, frame, frames);
        p.fill = fx_fade(kWhite, (40 + 110 * q) / 255.f);
        decal(p);
    } else {
        d.fill = fx_fade(col, (25 + 55 * q) / 255.f);
    }
    d.edge = fx_fade(col, (120 + 120 * q) / 255.f), d.edge_px = 1.5f;
    if (picture >= 0) d.fill = {0, 0, 0, 0};  // [U-676] (`= {}` is FxColor's default: opaque WHITE — the full-white graphic over W1 / W2's windup)
    if (surfaces_) mark_hitbox(d, dx, dz);
    decal(d);
    if (sweet_poly || (sweet && sweet->n)) {
        FxDecal e = sweet_poly ? fx_decal(*sweet_poly) : fx_decal(*sweet);
        if (surfaces_) e.look = FxDecalLook::Sweet;
        e.fill = fx_fade(fx_hex(0xff9a57), .13f + .15f * q);
        e.edge = {255, 196, 114, std::uint8_t(140 + 100 * q)}, e.edge_px = 1.5f;
        decal(e);
    }
}

void Effects::shield(Vec3 at, float r, FxColor col) {
    group(at);
    dome(at, r, fx_fade(col, 0.25f), 1);
}

}  // namespace em::r3d
