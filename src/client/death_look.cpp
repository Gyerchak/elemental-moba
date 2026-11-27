// [U-713] Deaths of minions and monsters (GameView). The server drops a minion or a monster from the snapshot the moment it dies; the
// client keeps its body as a corpse for its death and draws it in the 3D pass after the units (no change to the game or the wire):
//   - who died: a minion / monster of the last snapshot that is missing from this one while a killing hit on it came with it (the hits'
//     sum reached its health) — one that only left my sight has no such hit and simply goes;
//   - lane minions (~0.75 s): knocked back a little along the killing blow, the death clip played fast, a fade and a small sink, a small
//     burst in the colour of what killed them (League-like: quick and light, the lane stays readable);
//   - small jungle monsters (~1.1 s) a little slower, big ones (~1.7 s) slower still, with a thud of dust and their spirit leaving;
//   - every epic monster its own long death (3.5 … 5 s, kDeathLooks): drakes rear up and crash down in their element, the gloom implodes
//     into darkness, the herald and the idol shatter into spirit light, the web mother and the swamp ones sink into the ground, the
//     colossi crumble into boulders, the spirits rise and dissolve, the fire bosses burn out into ash.
// Its death sound (sounds/mobs/<model>_death.wav) plays when the body appears: before, it never did (the body never came dead).
#include <algorithm>
#include <cmath>
#include <unordered_set>

#include "client/game_view.hpp"
#include "core/senses.hpp"
#include "game/mobs/mob_looks.hpp"
#include "game/mobs/monsters.hpp"

namespace em {

using namespace gfx;
using r3d::FxColor;
using r3d::Vec3;

namespace {
enum class Style : std::uint8_t { Minion, Small, Big, Heavy, Crash, Implode, Shatter, Sink, Crumble, Rise, Burnout };
struct DeathLook {
    std::string_view id;  // an epic monster's own (its name as a slug); the first four rows: by kind
    Style style;
    SubElement sub;       // its element: its bursts, its light
    std::uint32_t col;    // 0: its model's colour (mob_looks), else the colour of what killed it
    float life, clip;     // seconds until it is gone; how fast its death clip plays
};
constexpr DeathLook kDeathLooks[] = {
    {"", Style::Minion, SubElement::Physical, 0, 0.75f, 2.0f},
    {"", Style::Small, SubElement::Physical, 0, 1.1f, 1.4f},
    {"", Style::Big, SubElement::Earth, 0, 1.7f, 1.0f},
    {"", Style::Heavy, SubElement::Earth, 0, 3.4f, 0.6f},  // an epic monster without its own
    // the core epic monsters
    {"face_stealer", Style::Implode, SubElement::Air, 0x6a58b0, 4.2f, 0.5f},
    {"swamp_monster", Style::Sink, SubElement::Mud, 0x70a040, 4.4f, 0.6f},
    {"lion_turtle", Style::Sink, SubElement::Water, 0x9fd8e8, 5.2f, 0.45f},
    {"sun_dragons", Style::Crash, SubElement::Fire, 0xff6a20, 4.8f, 0.55f},
    // the League-like objectives
    {"ember_drake", Style::Crash, SubElement::Fire, 0xff6a20, 4.4f, 0.65f},
    {"tide_drake", Style::Crash, SubElement::Water, 0x3c96ff, 4.4f, 0.65f},
    {"stone_drake", Style::Crumble, SubElement::Earth, 0xa58250, 4.6f, 0.6f},
    {"gale_drake", Style::Crash, SubElement::Air, 0xdcf0ff, 4.4f, 0.65f},
    {"storm_drake", Style::Crash, SubElement::Lightning, 0xfff05a, 4.4f, 0.65f},
    {"mire_drake", Style::Sink, SubElement::Mud, 0x7aa848, 4.4f, 0.6f},
    {"elder_sun_dragon", Style::Crash, SubElement::Fire, 0xffd070, 5.2f, 0.5f},
    {"great_gloom", Style::Implode, SubElement::Air, 0x7040c0, 4.6f, 0.5f},
    {"spirit_herald", Style::Shatter, SubElement::Air, 0xa0e0ff, 4.0f, 0.7f},
    {"web_mother", Style::Sink, SubElement::Earth, 0x8a60b0, 4.2f, 0.6f},
    {"hungering_spirit", Style::Rise, SubElement::Fire, 0xff7040, 3.8f, 0.4f},
    {"ravaging_spirit", Style::Rise, SubElement::Lava, 0xd04a30, 3.8f, 0.4f},
    {"thorned_spirit", Style::Rise, SubElement::Wood, 0x80d060, 3.8f, 0.4f},
    // the Dota-like ones
    {"ancient_colossus", Style::Crumble, SubElement::Earth, 0xb09070, 5.0f, 0.5f},
    {"spirit_idol", Style::Shatter, SubElement::Air, 0xf0e0a0, 3.6f, 0.8f},
    // the Smite-like ones
    {"ember_sovereign", Style::Burnout, SubElement::Fire, 0xff5020, 4.6f, 0.55f},
    {"ashen_oni", Style::Burnout, SubElement::Fire, 0xc04020, 4.2f, 0.6f},
    {"primal_cinder_beast", Style::Burnout, SubElement::Lava, 0xff8030, 4.2f, 0.6f},
    {"magma_colossus", Style::Crumble, SubElement::Lava, 0xff6020, 4.8f, 0.5f},
    {"awakened_colossus", Style::Crumble, SubElement::Lava, 0xffa040, 5.2f, 0.45f},
    {"flame_seer", Style::Burnout, SubElement::BlueFire, 0x5aa0ff, 4.0f, 0.65f},
    {"ox_spirit_king", Style::Crash, SubElement::Earth, 0xc09060, 4.4f, 0.6f},
    {"moon_spirit_queen", Style::Rise, SubElement::Water, 0xc8d8ff, 4.0f, 0.4f},
    {"elder_cinder", Style::Burnout, SubElement::Fire, 0xff7a30, 4.4f, 0.55f},
    {"siege_golem", Style::Crumble, SubElement::Metal, 0xa0a8b8, 4.4f, 0.55f},
};

[[nodiscard]] float smooth(float x) {
    x = std::clamp(x, 0.f, 1.f);
    return x * x * (3 - 2 * x);
}
[[nodiscard]] float ramp(float t, float a, float b) { return smooth((t - a) / (b - a)); }  // 0 before a … 1 after b
[[nodiscard]] FxColor fxc(Rgba c, float k = 1) { return {c.r, c.g, c.b, std::uint8_t(float(c.a) * std::clamp(k, 0.f, 1.f))}; }
[[nodiscard]] std::uint32_t hash(std::uint32_t x) {
    x ^= x >> 16, x *= 0x7feb352d, x ^= x >> 15, x *= 0x846ca68b;
    return x ^ (x >> 16);
}
[[nodiscard]] float rnd(std::uint32_t seed, int k) { return float(hash(seed * 977u + std::uint32_t(k) * 7919u) & 0xFFFF) / 65535.f; }

// the death a unit gets: its epic row (by its own name), else by its kind and size
[[nodiscard]] std::uint8_t death_look_of(const net::NetUnit& u) {
    const UnitKind kind = UnitKind(u.kind);
    if (kind == UnitKind::Minion) return 0;
    const std::string_view name = net::kMobNames[std::min<int>(u.name_id, int(std::size(net::kMobNames)) - 1)];
    const int mi = monster_index(name);
    const MonsterSize size = mi >= 0 ? kMonsters[std::size_t(mi)].size : MonsterSize::Small;
    if (kind == UnitKind::Boss || size == MonsterSize::Epic) {
        const std::string id = Resources::slug(name);
        for (std::size_t i = 4; i < std::size(kDeathLooks); ++i)
            if (kDeathLooks[i].id == id) return std::uint8_t(i);
        return 3;
    }
    return size == MonsterSize::Great ? 2 : 1;
}
}  // namespace

void GameView::track_corpses(NetClient& net, double now_s) {
    std::erase_if(corpses_, [&](const Corpse& c) { return now_s - c.died > c.life; });
    const auto mob = [](const net::NetUnit& u) {
        const UnitKind k = UnitKind(u.kind);
        return u.alive && (k == UnitKind::Minion || k == UnitKind::Monster || k == UnitKind::Boss);
    };
    if (net.cur.arrived != corpse_snap_) {  // a new snapshot: who of the last one is missing, and was killed
        corpse_snap_ = net.cur.arrived;
        std::unordered_set<std::uint32_t> here;
        for (const DrawUnit& d : draw_)
            if (mob(d.u)) here.insert(d.u.id);
        for (auto it = mob_seen_.begin(); it != mob_seen_.end();) {
            if (here.contains(it->first)) {
                ++it;
                continue;
            }
            const MobSeen& m = it->second;
            std::int64_t dmg = 0;
            const LocalHit* last = nullptr;  // the killing blow (the last hit on it)
            for (const LocalHit& h : net.hits)
                if (h.h.dst == it->first && h.born > m.at) dmg += h.h.amount, last = &h;
            const std::int64_t hp = m.du.u.hp, slack = std::max<std::int64_t>(100, std::int64_t(m.du.u.hp_max) / 50);  // (hundredths)
            if (last && dmg * 100 + slack >= hp && dir_.shows(UnitKind(m.du.u.kind)) && corpses_.size() < 160) {
                Corpse c{.du = m.du, .died = now_s};
                c.du.u.alive = 0;
                c.look = death_look_of(m.du.u);
                c.life = kDeathLooks[c.look].life;
                c.sub = SubElement(std::min<int>(last->h.sub, int(SubElement::Physical)));
                for (const DrawUnit& s : draw_)  // knocked back along the blow (lane minions most, big bodies hardly)
                    if (s.u.id == last->h.src) {
                        const float dx = c.du.x - s.x, dy = c.du.y - s.y, d = std::hypot(dx, dy);
                        const float push = c.look == 0 ? 26.f : c.look == 1 ? 16.f : c.look == 2 ? 8.f : 0.f;
                        if (d > 1) c.kx = dx / d * push, c.ky = dy / d * push;
                    }
                if (const auto b = u3d_.find(it->first); b != u3d_.end() && b->second.top.y > b->second.foot.y)  // its height as drawn
                    c.tall = b->second.top.y - b->second.foot.y + b->second.radius * 1.5f, c.wide = b->second.radius;
                else
                    c.tall = unit_height(c.du.u) * float(c.du.u.model_pct) / 100.f, c.wide = c.tall * 0.3f;
                // its own death sound (as the deaths in play_sounds would have played it, had it come dead)
                if (const DrawUnit* me = me_unit()) {
                    const std::string own = "mobs/" + model_id(c.du.u) + "_death";
                    audio_.play_at(res_.sound(res_.sound(own) ? own : "death"), (c.du.x - me->x) * (view_.flip ? -1.f : 1.f), c.du.y - me->y, float(kHearLoud));
                }
                corpses_.push_back(c);
            }
            it = mob_seen_.erase(it);
        }
    }
    for (const DrawUnit& d : draw_)  // where each one is drawn now (the corpse starts there), and the snapshot it came in
        if (mob(d.u)) mob_seen_[d.u.id] = {d, net.cur.arrived};
}

void GameView::draw_corpses(double now_s) {
    if (!r3d_ || set_.dev_mode || corpses_.empty()) return;  // ([U-685] the developer view draws no models)
    r3d::Effects& fx = r3d_->effects();
    const bool parts = dir_.particles && set_.fx_particles > 0;
    for (Corpse& c : corpses_) {
        const DeathLook& L = kDeathLooks[c.look];
        const float t = float(now_s - c.died), T = c.life, h = std::max(20.f, c.tall), w = std::max(8.f, c.wide);
        const net::NetUnit& u = c.du.u;
        AnimMem& am = anim_mem_[u.id];
        am.died = c.died, am.was_alive = false, am.death_speed = L.clip;
        DrawUnit du = c.du;
        const float kb = 1 - (1 - std::min(1.f, t / 0.22f)) * (1 - std::min(1.f, t / 0.22f));  // the knock-back, easing out
        du.x += c.kx * kb, du.y += c.ky * kb;
        const float ground = r3d_->terrain().height(du.x, du.y);
        const Vec3 foot{du.x, ground, du.y};
        const std::uint32_t seed = u.id;
        const float side = u.id % 2 ? 1.f : -1.f;
        // ---- its colours: its element's (an epic), its model's, or what killed it
        const std::uint32_t own = L.col ? L.col : mob_colour(model_id(u));
        const Rgba body = own ? hex(own) : UnitKind(u.kind) == UnitKind::Minion ? team_colour(u.team) : Rgba{200, 190, 170, 255};
        const SubElement ks = L.style >= Style::Heavy ? (L.style == Style::Heavy ? SubElement::Earth : L.sub) : c.sub;
        const Rgba kc = L.style >= Style::Crash ? hex(L.col) : c.sub == SubElement::Physical ? Rgba{235, 215, 180, 255} : hex(element_colour(base_element(c.sub)));
        const Element kel = base_element(ks);
        const Rgba dust{150, 132, 104, 255};
        // ---- the pose of this moment: raised / sunk, rolled, its size, how much of it is left, darkened towards a colour
        float lift = 0, tilt = 0, size = 1, alpha = 1, dark = 0;
        Rgba dark_to{70, 66, 62, 255};
        const auto shake = [&](float until, float deg, float hz) { return t < until ? deg * std::sin(t * hz) * (1 - t / until) : 0.f; };
        switch (L.style) {
            case Style::Minion:
                alpha = 1 - ramp(t, 0.4f, 0.75f), lift = -0.25f * h * ramp(t, 0.45f, 0.75f), dark = 0.25f * ramp(t, 0.f, 0.6f);
                break;
            case Style::Small:
                alpha = 1 - ramp(t, 0.65f, 1.1f), lift = -0.25f * h * ramp(t, 0.7f, 1.1f), dark = 0.3f * ramp(t, 0.f, 0.8f);
                break;
            case Style::Big:
                alpha = 1 - ramp(t, 1.15f, 1.7f), lift = -0.3f * h * ramp(t, 1.05f, 1.7f), dark = 0.3f * ramp(t, 0.f, 1.f);
                break;
            case Style::Heavy:
                tilt = shake(0.6f, 6, 26), alpha = 1 - ramp(t, T - 0.9f, T), lift = -0.4f * h * ramp(t, T - 1.2f, T), dark = 0.35f * ramp(t, 0.f, 2.f);
                break;
            case Style::Crash:  // rears up, crashes down onto its side, lies, then its element carries it away
                lift = t < 0.35f ? 0.2f * h * smooth(t / 0.35f) : t < 0.9f ? 0.2f * h * (1 - ((t - 0.35f) / 0.55f) * ((t - 0.35f) / 0.55f)) : 0.f;
                tilt = shake(0.4f, 8, 30) + side * 26 * ramp(t, 0.4f, 0.95f);
                lift -= 0.3f * h * ramp(t, T - 1.4f, T), alpha = 1 - ramp(t, T - 1.5f, T - 0.15f);
                break;
            case Style::Implode:  // shudders, is pulled into itself (smaller, darker, lifted), then bursts and is gone
                tilt = shake(0.9f, 7, 24), size = 1 - 0.85f * ramp(t, 0.9f, 3.2f), lift = 0.15f * h * ramp(t, 0.9f, 3.2f);
                dark = 0.75f * ramp(t, 0.3f, 2.6f), dark_to = mixc(hex(L.col), {0, 0, 0, 255}, 65), alpha = 1 - ramp(t, 2.95f, 3.3f);
                break;
            case Style::Shatter:  // staggers while it lights up from within, then breaks into spirit light
                tilt = shake(1.5f, 6, 28), dark = 0.55f * ramp(t, 0.4f, 1.5f), dark_to = mixc(hex(L.col), {255, 255, 255, 255}, 40);
                alpha = 1 - ramp(t, 1.55f, 1.8f);
                break;
            case Style::Sink:  // falls, then sinks slowly into the ground
                tilt = shake(0.5f, 5, 22), lift = -1.05f * h * ramp(t, 1.3f, T - 0.3f), alpha = 1 - ramp(t, T - 1.f, T - 0.1f);
                dark = 0.35f * ramp(t, 0.5f, 2.5f), dark_to = mixc(hex(L.col), {0, 0, 0, 255}, 60);
                break;
            case Style::Crumble:  // kneels heavily, turns to stone and crumbles away into the ground
                tilt = shake(0.9f, 5, 20), lift = -0.95f * h * ramp(t, 2.f, T - 0.4f), alpha = 1 - ramp(t, T - 1.5f, T - 0.4f);
                dark = 0.5f * ramp(t, 0.5f, 2.5f), dark_to = L.sub == SubElement::Lava ? Rgba{120, 60, 40, 255} : Rgba{110, 100, 90, 255};
                break;
            case Style::Rise:  // floats up and fades, growing a little, lit by its own colour
                lift = 0.55f * h * ramp(t, 0.2f, T - 0.3f), size = 1 + 0.15f * ramp(t, 0.5f, T), alpha = 1 - ramp(t, 0.6f, T - 0.5f);
                dark = 0.5f * ramp(t, 0.f, 1.f), dark_to = mixc(hex(L.col), {255, 255, 255, 255}, 50);
                break;
            case Style::Burnout:  // burns black, then falls in as ash
                dark = 0.85f * ramp(t, 0.4f, 2.2f), dark_to = {38, 30, 28, 255}, lift = -0.5f * h * ramp(t, 2.3f, T - 0.3f);
                size = 1 - 0.15f * ramp(t, 2.2f, T), alpha = 1 - ramp(t, 2.6f, T - 0.6f);
                break;
        }
        if (alpha > 0.01f) {
            Rgba tint = UnitKind(u.kind) == UnitKind::Minion ? mixc({255, 255, 255, 255}, team_colour(u.team), 55) : Rgba{255, 255, 255, 255};
            tint = mixc(tint, dark_to, int(100 * dark));
            tint.a = std::uint8_t(255 * alpha);
            unit3d(du, anim_key(u, AnimSlot::Death, am, now_s), am, lift, tilt, tint, false, float(u.model_pct) / 100.f * size, 0, std::string(), now_s);
        }
        // ---- its effects: the moments once (fired bits), what lasts every frame
        const auto once = [&](int bit, float at) {
            if (t < at || ((c.fired >> bit) & 1)) return false;
            c.fired |= 1u << bit;
            return true;
        };
        const Vec3 mid = foot + Vec3{0, std::max(4.f, 0.45f * h + lift), 0};
        const auto burst = [&](Element el, SubElement sub, Vec3 at, float r, Rgba col, float power) {
            if (parts) fx.burst(el, sub, at, r, fxc(col), power);
        };
        const auto trail = [&](Element el, SubElement sub, Vec3 at, float r, Rgba col, float boost) {
            if (parts) fx.trail(el, sub, at, r, fxc(col), boost);
        };
        fx.group(foot);
        switch (L.style) {
            case Style::Minion:
                if (once(0, 0)) burst(kel, ks, mid, 18, kc, 0.55f), burst(Element::Air, SubElement::Air, mid, 12, body, 0.4f);
                if (once(1, 0.3f)) burst(Element::Earth, SubElement::Earth, foot, 16, dust, 0.45f);
                break;
            case Style::Small:
                if (once(0, 0)) burst(kel, ks, mid, 24, kc, 0.7f), burst(Element::Air, SubElement::Air, mid, 18, body, 0.6f);
                if (once(1, 0.55f)) burst(Element::Earth, SubElement::Earth, foot, 22, dust, 0.6f);
                break;
            case Style::Big:
                if (once(0, 0)) burst(kel, ks, mid, 34, kc, 0.9f), burst(Element::Air, SubElement::Air, mid, 26, body, 0.8f);
                if (once(1, 0.85f)) burst(Element::Earth, SubElement::Earth, foot, 50, dust, 1.2f);
                if (t > 1.05f && t < 1.6f) trail(Element::Air, SubElement::Air, mid, w, body, 2.5f);  // its spirit leaves
                break;
            case Style::Heavy:
                if (once(0, 0)) burst(Element::Air, SubElement::Air, mid, 60, body, 1.4f);
                if (once(1, 1.3f)) burst(Element::Earth, SubElement::Earth, foot, 80, dust, 1.5f);
                if (t > 2.f && t < T - 0.4f) trail(Element::Air, SubElement::Air, mid, w * 1.5f, body, 3.f);
                break;
            case Style::Crash: {
                const Rgba ec = hex(L.col);
                if (once(0, 0)) burst(kel, L.sub, mid, 50, ec, 1.2f);
                if (once(1, 0.9f)) burst(kel, L.sub, foot, 90, ec, 2.f), burst(Element::Earth, SubElement::Earth, foot, 100, dust, 1.6f);
                if (t > 0.9f) {  // the ground it fell on: scorched, wet, cracked, frosted by its element
                    r3d::FxDecal d = r3d::fx_disc_decal(du.x, du.y, w * 2.4f + 30);
                    const float k = 1 - ramp(t, T - 1.2f, T);
                    d.seed = float(seed % 997), d.age = t - 0.9f;
                    if (kel == Element::Fire) d.look = r3d::FxDecalLook::Scorch, d.fill = {30, 26, 24, std::uint8_t(160 * k)};
                    else if (kel == Element::Water) d.look = r3d::FxDecalLook::WaterPool, d.fill = fxc(mixc(ec, {0, 0, 0, 255}, 45), 0.6f * k), d.edge = fxc(ec, 0.7f * k);
                    else if (kel == Element::Earth) d.look = r3d::FxDecalLook::Cracks, d.fill = fxc(mixc(ec, {0, 0, 0, 255}, 55), k), d.edge = fxc(ec, k), d.q = {ramp(t, 0.9f, 1.3f), 0, 0, 0};
                    else d.fill = fxc(ec, 0.25f * k);
                    fx.decal(d);
                }
                if (t > 0.9f && t < T - 1.5f) trail(kel, L.sub, mid, w, ec, 1.5f);                  // its element still flickers on it
                if (t > T - 1.6f && t < T - 0.2f) trail(kel, L.sub, mid, w * 1.4f, ec, 4.f);         // … and carries it away
                break;
            }
            case Style::Implode: {
                const Rgba ec = hex(L.col);
                if (once(0, 0)) burst(Element::Air, SubElement::Air, mid, 50, ec, 1.f);
                if (t > 0.9f && t < 3.25f) {  // dark wisps spiral into its middle; its core glows brighter
                    const float q = ramp(t, 0.9f, 3.2f), core = 0.45f * h + 0.15f * h * q;
                    for (int k = 0; k < 10; ++k) {
                        const float f = float(std::fmod(t * 0.9 + rnd(seed, k), 1.0)), a = float(k) * 0.628f + t * 3.f + f * 4.f;
                        const float rr = w * 3.2f * (1 - f) + 4;
                        fx.sprite({.at = foot + Vec3{std::cos(a) * rr, core + (1 - f) * 0.4f * h * (rnd(seed, k + 20) - 0.5f), std::sin(a) * rr},
                                   .size = 5.f + 7.f * (1 - f), .col = fxc(mixc(ec, {10, 0, 20, 255}, 55), 0.75f * f), .shape = r3d::FxShape::Puff, .soft = 6.f});
                    }
                    fx.sprite({.at = foot + Vec3{0, core, 0}, .size = w * (0.6f + 1.4f * q), .col = fxc(mixc(ec, {255, 255, 255, 255}, 35), 0.25f + 0.6f * q),
                               .shape = r3d::FxShape::Glow, .blend = r3d::FxBlend::Add});
                }
                if (once(1, 3.2f)) burst(Element::Air, SubElement::Air, foot + Vec3{0, 0.6f * h, 0}, 90, mixc(ec, {20, 0, 40, 255}, 40), 2.2f),
                                   burst(Element::Air, SubElement::Air, foot + Vec3{0, 0.6f * h, 0}, 60, {235, 220, 255, 255}, 1.2f);
                if (t > 3.2f) {  // the flash, then its shadow on the ground fading
                    const float q = (t - 3.2f) / (T - 3.2f);
                    if (q < 0.3f) fx.sprite({.at = foot + Vec3{0, 0.6f * h, 0}, .size = w * 4.f * (0.4f + 2 * q), .col = fxc({235, 220, 255, 255}, 1 - q / 0.3f),
                                             .shape = r3d::FxShape::Glow, .blend = r3d::FxBlend::Add});
                    r3d::FxDecal d = r3d::fx_disc_decal(du.x, du.y, w * 2.f + 20);
                    d.fill = fxc(mixc(ec, {0, 0, 0, 255}, 75), 0.55f * (1 - q));
                    fx.decal(d);
                }
                break;
            }
            case Style::Shatter: {
                const Rgba ec = hex(L.col);
                if (once(0, 0)) burst(Element::Air, SubElement::Air, mid, 40, ec, 1.f);
                if (t < 1.6f)  // light breaks out of it: cracks of glow flickering over the body
                    for (int k = 0; k < 6; ++k) {
                        const float fl = 0.5f + 0.5f * std::sin(t * (11.f + float(k) * 3.f) + float(k));
                        const Vec3 p = foot + Vec3{(rnd(seed, k) - 0.5f) * w * 1.6f, h * (0.2f + 0.7f * rnd(seed, k + 9)), (rnd(seed, k + 4) - 0.5f) * w * 1.6f};
                        fx.sprite({.at = p, .size = 4.f + 6.f * ramp(t, 0.2f, 1.5f), .col = fxc(mixc(ec, {255, 255, 255, 255}, 50), fl * ramp(t, 0.1f, 0.8f)),
                                   .shape = r3d::FxShape::Star, .blend = r3d::FxBlend::Add, .param = 4});
                    }
                if (once(1, 1.6f)) burst(Element::Air, SubElement::Air, mid, 70, ec, 2.f), burst(Element::Water, SubElement::Ice, mid, 50, mixc(ec, {255, 255, 255, 255}, 50), 1.2f);
                if (t > 1.6f) {  // its pieces fly out, fall and fade; the flash
                    const float s = t - 1.6f, k = 1 - ramp(t, T - 1.2f, T);
                    if (s < 0.35f) fx.sprite({.at = mid, .size = w * 3.5f * (0.5f + 2 * s), .col = fxc({255, 255, 255, 255}, 1 - s / 0.35f), .shape = r3d::FxShape::Glow, .blend = r3d::FxBlend::Add});
                    for (int i = 0; i < 14; ++i) {
                        const float a = float(i) * 0.4488f + rnd(seed, i) * 0.4f, up = 60.f + 120.f * rnd(seed, i + 30), out = 70.f + 110.f * rnd(seed, i + 60);
                        Vec3 p = mid + Vec3{std::cos(a) * out * s, up * s - 230.f * s * s, std::sin(a) * out * s};
                        p.y = std::max(p.y, ground + 3);
                        const Vec3 dir = r3d::normalize(Vec3{std::cos(a + s * 6), 0.6f + rnd(seed, i + 90), std::sin(a + s * 6)});
                        fx.shard(p, dir, 9.f + 9.f * rnd(seed, i + 120), 4.f, fxc(mixc(ec, {255, 255, 255, 255}, 45), 0.85f * k), fxc(ec, 0.7f * k), 0.f, false);
                    }
                }
                break;
            }
            case Style::Sink: {
                const Rgba ec = hex(L.col);
                if (once(0, 0)) burst(kel, L.sub, mid, 40, ec, 1.1f);
                if (t > 0.8f) {  // the ground opens under it: a dark pool / a web of cracks growing, then closing
                    const float k = ramp(t, 0.8f, 1.6f) * (1 - ramp(t, T - 0.8f, T));
                    r3d::FxDecal d = r3d::fx_disc_decal(du.x, du.y, (w * 2.2f + 26) * (0.6f + 0.4f * ramp(t, 0.8f, 2.f)));
                    d.seed = float(seed % 997), d.age = t;
                    if (kel == Element::Earth) d.look = r3d::FxDecalLook::Cracks, d.fill = fxc(mixc(ec, {0, 0, 0, 255}, 70), k), d.edge = fxc(ec, k), d.q = {ramp(t, 0.8f, 1.8f), 0, 0, 0};
                    else d.look = r3d::FxDecalLook::WaterPool, d.fill = fxc(mixc(ec, {0, 0, 0, 255}, 55), 0.75f * k), d.edge = fxc(ec, 0.8f * k);
                    fx.decal(d);
                }
                if (t > 1.3f && t < T - 0.4f) trail(kel == Element::Earth ? Element::Air : Element::Water, kel == Element::Earth ? SubElement::Air : SubElement::Water, foot + Vec3{0, 4, 0}, w * 1.3f, ec, 2.5f);
                break;
            }
            case Style::Crumble: {
                const Rgba ec = hex(L.col);
                const bool lava = L.sub == SubElement::Lava;
                if (once(0, 0)) burst(kel, L.sub, mid, 50, ec, 1.f);
                if (once(1, 1.2f)) burst(Element::Earth, SubElement::Earth, foot, 90, dust, 1.6f);
                for (int i = 0; i < 9; ++i) {  // boulders break off it, fall, roll a little and sink with it
                    const float from = 1.5f + 1.3f * float(i) / 9.f + 0.15f * rnd(seed, i), s = t - from;
                    if (s < 0) continue;
                    const float a = float(i) * 0.698f + rnd(seed, i + 5), out = w * (0.5f + 0.9f * rnd(seed, i + 11)), r = 5.f + 0.08f * h * (0.6f + rnd(seed, i + 17));
                    const float y0 = h * (0.35f + 0.5f * rnd(seed, i + 23)), fall = std::min(1.f, s / 0.45f);
                    const float y = ground + r * 0.7f + (y0 - r * 0.7f) * (1 - fall * fall) - 0.9f * h * ramp(t, T - 1.4f, T - 0.2f);
                    fx.boulder({du.x + std::cos(a) * out * (1 + 0.4f * fall), y, du.y + std::sin(a) * out * (1 + 0.4f * fall)}, r, s * 2.f * (1 - fall * 0.8f), seed + std::uint32_t(i),
                               fxc(lava ? mixc(ec, {60, 40, 35, 255}, 55) : mixc(ec, {90, 85, 80, 255}, 45)), 1.f);
                    if (once(2 + i, from + 0.45f)) burst(Element::Earth, SubElement::Earth, {du.x + std::cos(a) * out * 1.4f, ground, du.y + std::sin(a) * out * 1.4f}, 22, dust, 0.6f);
                }
                if (lava && t > 1.f && t < T - 0.6f) trail(Element::Fire, SubElement::Lava, mid, w, ec, 2.f);  // glowing cracks: embers
                break;
            }
            case Style::Rise: {
                const Rgba ec = hex(L.col);
                if (once(0, 0)) burst(Element::Air, SubElement::Air, foot, 60, ec, 1.2f);
                if (t < T - 0.4f) trail(Element::Air, SubElement::Air, mid, w * 1.2f, ec, 4.f);
                if (t > T * 0.55f) {  // a column of its light where it was
                    const float q = ramp(t, T * 0.55f, T * 0.75f) * (1 - ramp(t, T - 0.6f, T));
                    fx.sprite({.at = foot + Vec3{0, h * 1.1f, 0}, .size = w * 0.8f, .col = fxc(mixc(ec, {255, 255, 255, 255}, 40), 0.55f * q), .shape = r3d::FxShape::Glow,
                               .blend = r3d::FxBlend::Add, .axis = {0, h * 1.1f, 0}});
                }
                break;
            }
            case Style::Burnout: {
                const Rgba ec = hex(L.col);
                if (once(0, 0)) burst(kel, L.sub, mid, 50, ec, 1.4f);
                if (t < 2.5f) {  // flames over the whole body, highest at 1.2 s, then dying down
                    const float q = ramp(t, 0.f, 1.2f) * (1 - ramp(t, 1.6f, 2.5f));
                    for (int k = 0; k < 9; ++k) {
                        const float ph = float(std::fmod(t * 1.4 + rnd(seed, k), 1.0)), a = float(k) * 0.698f;
                        const Vec3 at = foot + Vec3{std::cos(a) * w * 0.7f, h * (0.1f + 0.6f * rnd(seed, k + 3)) * (1 - 0.4f * ramp(t, 2.f, 2.5f)), std::sin(a) * w * 0.7f};
                        fx.sprite(r3d::fx_flame(at, at + Vec3{0, h * 0.35f * (1 - ph) + 6, 0}, w * 0.35f * (1 - 0.5f * ph) + 2,
                                                fxc(mixc(ec, {255, 220, 120, 255}, int(60 * ph)), q * (1 - ph)), r3d::FxBlend::Add));
                    }
                }
                if (t > 0.2f && t < T - 0.6f) trail(Element::Fire, L.sub, mid, w, ec, 2.5f);  // embers rising
                if (once(1, 2.2f)) burst(Element::Earth, SubElement::Earth, foot, 70, {90, 84, 80, 255}, 1.5f);  // it falls in as ash
                if (t > 2.2f) {
                    r3d::FxDecal d = r3d::fx_disc_decal(du.x, du.y, w * 2.f + 24);
                    d.look = r3d::FxDecalLook::Scorch, d.seed = float(seed % 997), d.fill = {30, 26, 24, std::uint8_t(170 * (1 - ramp(t, T - 1.f, T)))};
                    fx.decal(d);
                }
                break;
            }
        }
    }
}

}  // namespace em
