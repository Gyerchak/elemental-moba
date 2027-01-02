// [U-710] The fountain spirits as each viewer sees them (docs/RENDER3D.md "Fountain spirits"): the own team's with the Raava look (light:
// white, sky blue and gold), the enemies' with the Vaatu look (dark: crimson, purple and black); watching, every spirit takes the light
// look in its team's colour. Its size (asleep tiny 15 %, awake whole) comes with its unit (model_pct); before its first wake it has no unit:
// the sleeping spirit over the fountain is drawn here. Awake, an aura of its next element circles it; its autoattacks land with their
// element's impact (effects3d) plus a shiny (Raava) or dark (Vaatu) touch and a flash of the area they hit. The sections' own fountains
// shoot from the fountain: a League-like laser, a Dota-like bolt, a Smite-like burn.
#include <algorithm>
#include <array>
#include <cmath>

#include "client/game_view.hpp"
#include "game/match/game_rules.hpp"
#include "game/match/maps.hpp"
#include "game/match/fountain_cell.hpp"
#include "game/world.hpp"

namespace em {

using namespace gfx;

namespace {
// an element's aura: its main colour and its bright one
struct ElemLook {
    r3d::FxColor main, hot;
};
ElemLook elem_look(SubElement s) {
    switch (s) {
        case SubElement::Fire: return {{255, 105, 25, 255}, {255, 225, 120, 255}};
        case SubElement::Air: return {{175, 225, 255, 255}, {250, 255, 255, 255}};
        case SubElement::Water: return {{35, 125, 255, 255}, {150, 220, 255, 255}};
        default: return {{110, 160, 60, 255}, {215, 180, 110, 255}};  // earth: moss and sandstone
    }
}
r3d::FxColor fxc(Rgba c, float a) { return {c.r, c.g, c.b, std::uint8_t(std::clamp(a, 0.f, 1.f) * 255.f)}; }
// one mote of the element (circling in the aura, flying off a strike)
r3d::FxSprite mote(SubElement s, r3d::Vec3 at, float size, r3d::FxColor c) {
    switch (s) {
        case SubElement::Fire: return r3d::fx_flame(at, at + r3d::Vec3{0, size * 2.2f, 0}, size, c, r3d::FxBlend::Add);
        case SubElement::Water: return {.at = at, .size = size * 0.8f, .col = c, .shape = r3d::FxShape::Disc, .blend = r3d::FxBlend::Add, .aspect = 1.3f};
        case SubElement::Air: return {.at = at, .size = size * 1.2f, .col = c, .shape = r3d::FxShape::Spark, .blend = r3d::FxBlend::Add};
        default: return {.at = at, .size = size * 0.9f, .col = c, .shape = r3d::FxShape::Fleck, .blend = r3d::FxBlend::Alpha};
    }
}
}  // namespace

bool GameView::spirit_unit(const net::NetUnit& u) {
    return u.kind == std::uint8_t(UnitKind::Minion) && u.name_id < std::size(net::kMobNames) && std::string_view(net::kMobNames[u.name_id]) == "Fountain Spirit";
}
bool GameView::spirit_light(int team) const { return watching_ || team == my_team_; }
Rgba GameView::spirit_tint(int team) const { return watching_ ? mixc({255, 255, 255, 255}, team_colour(team), 55) : Rgba{255, 255, 255, 255}; }

// the spirits asleep over their fountains that have no unit yet (one is made at its first wake; every team sees it then: World::visible_to)
void GameView::sleeping_spirits3d(NetClient& net, double now_s) {
    if (World::fountain_kind() != FountainKind::Spirit || !dir_.shows(UnitKind::Minion)) return;
    (void)net;
    const float k = float(rule_value(RuleKey::SizeMinion)) / 10'000.f * 0.15f;  // (asleep: tiny, 15 % of its size, as its unit [U-728])
    for (int t = 0; t < 2; ++t) {
        if (std::ranges::any_of(draw_, [&](const DrawUnit& d) { return spirit_unit(d.u) && d.u.team == t; })) continue;
        const CellPt c = t == 0 ? cur_map().fountain : away_fountain(cur_map());
        const float x = float(c.first * kCellUnits + kCellUnits / 2), y = float(c.second * kCellUnits + kCellUnits / 2);
        stand3d(model3d(spirit_model(t)), Ph::Crystal, {2.f, 1.f, 2.f}, x, y, 0, float(kMapUnits / 2) - x, float(kMapUnits / 2) - y, k, spirit_tint(t), "idle", now_s);
    }
}

void GameView::fountain_fx3d(NetClient& net, double now_s) {
    r3d::Effects& fx = r3d_->effects();
    const float q = float(std::fmod(now_s, 1'000.0));
    const float minion_k = float(rule_value(RuleKey::SizeMinion)) / 10'000.f;
    // ---- the auras: a ring of the next element round each spirit awake, its motes circling, its shine or darkness
    for (const DrawUnit& du : draw_) {
        if (!spirit_unit(du.u) || !du.u.alive || du.u.pad_model < 2) continue;
        const auto it = u3d_.find(du.u.id);
        if (it == u3d_.end() || it->second.drawn != frame3d_) continue;
        const Unit3D& b = it->second;
        const float awake = std::clamp((float(du.u.model_pct) / 100.f / minion_k - 0.5f) * 2.f, 0.f, 1.f);
        const SubElement sub = kSpiritElements[std::size_t(du.u.pad_model - 2) % std::size(kSpiritElements)];
        const ElemLook L = elem_look(sub);
        const bool light = spirit_light(du.u.team);
        const r3d::Vec3 mid = b.foot + (b.top - b.foot) * 0.5f;
        const float R = std::max(b.radius * 1.2f, 45.f) * (0.6f + 0.4f * awake), spin = du.u.id % 2 ? 1.f : -1.f;
        fx.group(mid);
        std::array<r3d::FxPoint, 41> ring;
        for (std::size_t i = 0; i < ring.size(); ++i) {
            const float a = float(i) / float(ring.size() - 1) * 6.2831853f, wob = std::sin(a * 3.f + q * 4.f) * R * 0.07f;
            ring[i] = {{mid.x + std::cos(a) * (R + wob), mid.y + std::sin(a * 2.f + q * 2.5f) * R * 0.14f, mid.z + std::sin(a) * (R + wob)},
                       2.5f + 3.f * awake, r3d::fx_fade(i % 2 ? L.hot : L.main, (light ? 0.75f : 0.6f) * awake)};
        }
        fx.ribbon(ring, light ? r3d::FxBlend::Add : r3d::FxBlend::Alpha, r3d::FxPattern::Streaks, q * 1.7f * spin);
        for (int m = 0; m < 9; ++m) {  // the motes, round and round
            const float a = q * 1.8f * spin + float(m) * 0.698f;
            const r3d::Vec3 p{mid.x + std::cos(a) * R, mid.y + std::sin(q * 3.f + float(m)) * R * 0.18f, mid.z + std::sin(a) * R};
            fx.sprite(mote(sub, p, 6.f + 3.f * awake, r3d::fx_fade(m % 2 ? L.hot : L.main, 0.9f * awake)));
            if (m % 3 == 0) fx.trail(base_element(sub), sub, p, 16.f, L.main, 0.5f * awake);
        }
        if (light) {  // Raava: a soft halo and gold-white stars twinkling round it (watching: the team's colour)
            const Rgba glow = watching_ ? mixc({255, 255, 255, 255}, team_colour(du.u.team), 50) : Rgba{255, 236, 190, 255};
            fx.sprite({.at = mid, .size = R * 1.15f, .col = fxc(glow, 0.22f * awake), .shape = r3d::FxShape::Glow, .blend = r3d::FxBlend::Add, .soft = 20});
            for (int s = 0; s < 6; ++s) {
                const float a = -q * 0.9f * spin + float(s) * 1.047f, tw = 0.5f + 0.5f * std::sin(q * 6.f + float(s) * 2.3f);
                const r3d::Vec3 p{mid.x + std::cos(a) * R * 0.8f, mid.y + R * (0.25f + 0.2f * std::sin(q + float(s))), mid.z + std::sin(a) * R * 0.8f};
                fx.sprite({.at = p, .size = 5.f + 4.f * tw, .col = fxc(glow, (0.5f + 0.5f * tw) * awake), .col2 = {255, 255, 255, 200}, .shape = r3d::FxShape::Star,
                           .blend = r3d::FxBlend::Add, .param = 4});
            }
        } else {  // Vaatu: smoke of dark purple rolling off it, red glints
            for (int s = 0; s < 6; ++s) {
                const float ph = float(std::fmod(q * 0.6 + s / 6.0, 1.0)), a = float(s) * 1.047f + q * 0.4f * spin;
                const r3d::Vec3 p{mid.x + std::cos(a) * R * (0.5f + 0.5f * ph), mid.y + R * 0.6f * ph, mid.z + std::sin(a) * R * (0.5f + 0.5f * ph)};
                fx.sprite({.at = p, .size = 14.f + 18.f * ph, .col = {45, 10, 55, std::uint8_t(150.f * (1 - ph) * awake)}, .col2 = {10, 0, 12, 120},
                           .shape = r3d::FxShape::Puff, .blend = r3d::FxBlend::Alpha, .soft = 10});
                if (s % 2 == 0)
                    fx.sprite({.at = p, .size = 3.5f, .col = {255, 40, 30, std::uint8_t(220.f * (1 - ph) * awake)}, .shape = r3d::FxShape::Spark, .blend = r3d::FxBlend::Add});
            }
            fx.sprite({.at = mid, .size = R * 0.9f, .col = {150, 20, 40, std::uint8_t(60.f * awake)}, .shape = r3d::FxShape::Glow, .blend = r3d::FxBlend::Add, .soft = 20});
        }
    }
    // ---- the strikes: a spirit's newest autoattack (its main target; the area's hits are shown by the flash) and the sections' shots
    std::unordered_map<std::uint32_t, const LocalHit*> newest;
    for (const LocalHit& lh : net.hits)
        if ((lh.h.pad & kHitFountain) && lh.h.is_auto && lh.h.src)
            if (const LocalHit*& n = newest[lh.h.src]; !n || lh.born > n->born) n = &lh;
    for (const auto& [src, lh] : newest) {
        const float age = float(now_s - lh->born);
        const auto from = u3d_.find(src), to = u3d_.find(lh->h.dst);
        const auto sd = std::ranges::find_if(draw_, [&](const DrawUnit& d) { return d.u.id == src; });
        if (age < 0 || age > 0.7f || sd == draw_.end() || !spirit_unit(sd->u) || to == u3d_.end() || to->second.drawn != frame3d_) continue;
        const SubElement sub = SubElement(lh->h.sub);
        const ElemLook L = elem_look(sub);
        const bool light = spirit_light(sd->u.team);
        const r3d::Vec3 at = (to->second.foot + to->second.top) * 0.5f;
        const float k = 1.f - age / 0.7f;
        fx.group(at);
        if (from != u3d_.end()) {  // the stroke: from its body to the target, of its element (and its vibe's colour at the edge)
            const r3d::Vec3 a = from->second.foot + (from->second.top - from->second.foot) * 0.5f;
            const std::array<r3d::FxPoint, 3> stroke{r3d::FxPoint{a, 3.f, r3d::fx_fade(L.main, 0.2f * k)}, r3d::FxPoint{(a + at) * 0.5f + r3d::Vec3{0, 30, 0}, 12.f * k, r3d::fx_fade(L.hot, 0.8f * k)},
                                                     r3d::FxPoint{at, 6.f, r3d::fx_fade(light ? r3d::FxColor{255, 245, 220, 255} : r3d::FxColor{80, 0, 60, 255}, 0.9f * k)}};
            fx.ribbon(stroke, light ? r3d::FxBlend::Add : r3d::FxBlend::Alpha, r3d::FxPattern::Glow);
        }
        if (age < 0.05f) fx.burst(base_element(sub), sub, at, 40.f, L.main, 1.5f);
        for (int s = 0; s < 8; ++s) {  // the vibe: shining stars (Raava) / dark smoke and red sparks (Vaatu), flying out
            const float a = float(s) * 0.785f + float(lh->born), r = 20.f + 70.f * age;
            const r3d::Vec3 p{at.x + std::cos(a) * r, at.y + 10.f * std::sin(float(s)) + 30.f * age, at.z + std::sin(a) * r};
            if (light)
                fx.sprite({.at = p, .size = 9.f * k + 3.f, .col = {255, 240, 190, std::uint8_t(255.f * k)}, .col2 = {255, 255, 255, 220}, .shape = r3d::FxShape::Star,
                           .blend = r3d::FxBlend::Add, .param = 4});
            else
                fx.sprite({.at = p, .size = 12.f + 20.f * age, .col = {40, 8, 50, std::uint8_t(200.f * k)}, .col2 = {8, 0, 10, 150}, .shape = r3d::FxShape::Puff,
                           .blend = r3d::FxBlend::Alpha, .soft = 8});
            fx.sprite(mote(sub, p, 5.f * k + 2.f, r3d::fx_fade(light ? L.hot : r3d::FxColor{255, 50, 30, 255}, k)));
        }
        r3d::FxDecal ring = r3d::fx_ring_decal(at.x, at.z, float(World::spirit_hit_radius()) * (0.85f + 0.15f * k), float(World::spirit_hit_radius()) * (0.85f + 0.15f * k) - 10.f);
        ring.look = r3d::FxDecalLook::Glow, ring.blend = light ? r3d::FxBlend::Add : r3d::FxBlend::Alpha;
        ring.fill = r3d::fx_fade(light ? L.hot : r3d::FxColor{60, 0, 40, 255}, 0.7f * k);
        fx.decal(ring);
        r3d::FxDecal disc = r3d::fx_disc_decal(at.x, at.z, float(World::spirit_hit_radius()));
        disc.look = r3d::FxDecalLook::Glow, disc.blend = r3d::FxBlend::Add, disc.fill = r3d::fx_fade(L.main, 0.18f * k);
        fx.decal(disc);
    }
    // ---- the sections' own fountains: from the fountain of the team the target is not on (the two-team maps)
    const FountainKind kind = World::fountain_kind();
    if (kind != FountainKind::League && kind != FountainKind::Dota && kind != FountainKind::Smite) return;
    for (const LocalHit& lh : net.hits) {
        if (!(lh.h.pad & kHitFountain) || lh.h.src) continue;
        const float age = float(now_s - lh.born);
        const auto to = u3d_.find(lh.h.dst);
        const auto dd = std::ranges::find_if(draw_, [&](const DrawUnit& d) { return d.u.id == lh.h.dst; });
        if (age < 0 || age > 0.4f || to == u3d_.end() || to->second.drawn != frame3d_ || dd == draw_.end() || dd->u.team > 1) continue;
        const CellPt c = dd->u.team == 1 ? cur_map().fountain : away_fountain(cur_map());
        const float fx0 = float(c.first * kCellUnits + kCellUnits / 2), fy0 = float(c.second * kCellUnits + kCellUnits / 2);
        const r3d::Vec3 at = (to->second.foot + to->second.top) * 0.5f, top{fx0, r3d_->terrain().height(fx0, fy0) + 160.f, fy0};
        const float k = 1.f - age / 0.4f;
        fx.group(at);
        if (kind == FountainKind::League) {  // the obelisk's laser: a straight white-gold beam
            const std::array<r3d::Vec3, 2> beam{top, at};
            fx.bolt_line(beam, 7.f * k + 2.f, {255, 200, 80, std::uint8_t(140.f * k)}, {255, 235, 170, std::uint8_t(220.f * k)}, {255, 255, 255, std::uint8_t(255.f * k)}, true);
        } else if (kind == FountainKind::Dota && age <= 0.2f) {  // a bolt of green-white light
            const std::array<r3d::FxPoint, 2> bolt{r3d::FxPoint{top + (at - top) * std::clamp(age * 5.f - 0.2f, 0.f, 1.f), 3.f, {120, 255, 160, std::uint8_t(120.f * k)}},
                                                   r3d::FxPoint{top + (at - top) * std::clamp(age * 5.f, 0.f, 1.f), 9.f, {220, 255, 230, std::uint8_t(255.f * k)}}};
            fx.ribbon(bolt, r3d::FxBlend::Add, r3d::FxPattern::Glow);
        }
        if (age < 0.05f) fx.burst(kind == FountainKind::Smite ? Element::Fire : Element::None, kind == FountainKind::Smite ? SubElement::Fire : SubElement::Physical, at, 30.f,
                                  kind == FountainKind::Smite ? r3d::FxColor{255, 120, 40, 255} : r3d::FxColor{255, 240, 200, 255}, 0.8f);
    }
}

}  // namespace em
