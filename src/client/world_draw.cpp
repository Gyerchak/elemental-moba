#include "net/innate_markers.hpp"
// [U-667] What the 2D code still draws of the world, around the one 3D renderer (world3d.cpp): the GROUND layer laid on the 3D ground
// (shop territory, clouds, marks, tethers' circles, ghosts, shadows and hitboxes, paths, pings, sense waves) and the cues over the 3D
// picture (status signs, bars, names, modifiers, CC timers, emotes, damage numbers, rewards). Every model and effect is 3D.
#include <algorithm>
#include <functional>
#include <tuple>
#include <cmath>
#include <format>

#include "client/player_label.hpp"
#include "client/anim.hpp"
#include "client/modifiers.hpp"
#include "client/game_view.hpp"
#include "client/unit_scale.hpp"
#include "core/senses.hpp"
#include "game/mobs/mob_looks.hpp"
#include "game/mobs/smite_data.hpp"  // [U-690] (sec-smite)
#include "client/locale.hpp"
#include "game/match/dota_rules.hpp"  // [U-695] dota.side_shops
#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
#include "game/match/fountain_cell.hpp"
#include "game/mechanics/element_rules.hpp"

namespace em {

using namespace gfx;

namespace {
constexpr float kBarsFar = 3200;  // [U-637] world units from the turning camera: farther units show no bars / names
bool has_status(const net::NetUnit& u, StatusKind k) { return ((net::status_mask(u) >> int(k)) & 1) != 0; }
bool home_channel(const net::NetUnit& u) {
    return u.kind == std::uint8_t(UnitKind::Champion) && !u.casting && u.cast_stage != net::kOtherChannel;
}

// [U-622] THE GENERAL WAY to show an effect around a unit: one row per status, a style and a colour (draw_units draws every
// row the unit has). New statuses only need a row here.
enum class AuraStyle : std::uint8_t {
    Ring,    // a ring at the feet that pulses outwards
    Sign,    // a turning diamond sign above the head (marks)
    Orbit,   // dots circling at chest height
    Shell,   // a see-through shell around the body
};
struct StatusAura { StatusKind kind; AuraStyle style; Rgba colour; };
constexpr StatusAura kAuras[] = {
    {StatusKind::RegenCut, AuraStyle::Orbit, {150, 90, 60, 220}},      // [U-612]
    {StatusKind::ShieldBreak, AuraStyle::Ring, {220, 210, 120, 220}},
    {StatusKind::Mark, AuraStyle::Sign, {255, 200, 60, 240}},          // [U-622]
    {StatusKind::SpellShield, AuraStyle::Shell, {180, 140, 255, 200}}, // [U-614]
    {StatusKind::DamageReduction, AuraStyle::Orbit, {170, 190, 210, 220}},
    {StatusKind::Invulnerable, AuraStyle::Shell, {255,235,150,210}},  // [U-614] coreB
    {StatusKind::Undying, AuraStyle::Ring, {235,60,50,230}},  // [U-614] coreB
    {StatusKind::Frenzy, AuraStyle::Ring, {255,80,40,230}},  // [U-614] coreB
    {StatusKind::Unsensed, AuraStyle::Orbit, {150,160,190,180}},  // [U-614] coreB
    {StatusKind::Revealed, AuraStyle::Sign, {255,240,120,220}},  // [U-614] coreB
    {StatusKind::Guard, AuraStyle::Shell, {160,190,255,190}},  // [U-614] coreB
    {StatusKind::Reflect, AuraStyle::Shell, {255,160,235,180}},  // [U-614] coreB
};

// [U-223] damage text colour: physical orange, every element its own colour, sweet spot magenta [U-222]
Rgba damage_colour(const net::NetHit& h) {
    if (h.pad & 8) return {255, 60, 40};   // critical strike (kHitCrit) [U-463]
    if (h.pad & 1) return {255, 80, 220};  // sweet spot (kHitSweet)
    if (h.pad & 2) return {255, 150, 60};  // physical (kHitPhysical)
    switch (SubElement(h.sub)) {
        case SubElement::Lightning: return {255, 240, 90};
        case SubElement::Ice: return {170, 230, 255};
        case SubElement::Lava: return {255, 110, 30};
        case SubElement::Metal: case SubElement::MetalArmor: return {195, 200, 210};
        case SubElement::BlueFire: return {90, 160, 255};
        default: break;
    }
    switch (base_element(SubElement(h.sub))) {
        case Element::Water: return {80, 170, 255};
        case Element::Earth: return {205, 165, 95};
        case Element::Fire: return {255, 95, 45};
        case Element::Air: return {235, 245, 255};
        case Element::None: return {255, 150, 60};
    }
    return {255, 255, 255};
}
void outlined(SDL_Renderer* r, float x, float y, std::string_view s, Rgba c, float scale) {
    const Rgba o{0, 0, 0, c.a};
    for (auto [dx, dy] : {std::pair{-1.f, 0.f}, {1.f, 0.f}, {0.f, -1.f}, {0.f, 1.f}}) text(r, x + dx, y + dy, s, o, scale);
    text(r, x, y, s, c, scale);
}
}  // namespace

// ---------------------------------------------------------------- walls raised by skills [U-288][U-438][U-443]
// this frame's damaged wall cells (statics3d darkens them) and the cells each wall segment covers (its own pieces, not cell by cell)
void GameView::terrain_begin(NetClient& net) {
    wall_pct_.clear();
    for (const auto& wh : net.cur.walls) wall_pct_[std::uint32_t(wh.y) * kGridSize + std::uint32_t(wh.x)] = wh.pct;
    seg_cells_.clear();
    for (const auto& sg : net.cur.segs) {
        const float ax = float(sg.dx) / kOne, ay = float(sg.dy) / kOne, hl = float(sg.len) / 2 + 16, ht = float(sg.thick) / 2 + 16;
        const int r = int((hl + ht) / kCellUnits) + 1, ccx = sg.x / kCellUnits, ccy = sg.y / kCellUnits;
        for (int y = ccy - r; y <= ccy + r; ++y)
            for (int x = ccx - r; x <= ccx + r; ++x) {
                const float px = float(x * kCellUnits + 16 - sg.x), py = float(y * kCellUnits + 16 - sg.y);
                if (std::abs(px * ax + py * ay) <= hl && std::abs(-px * ay + py * ax) <= ht) seg_cells_.insert(std::uint32_t(y) * kGridSize + std::uint32_t(x));
            }
    }
}

GameView::WallLook GameView::wall_look(Wall w, int level, bool segment) {
    const float k = terrain_scale();  // [U-649] as high next to a champion as before
    if (segment) {
        if (w == Wall::Ice) return {(30.f + 18.f * float(level)) * k, {150, 205, 235, 190}, {205, 238, 252, 210}};
        if (w == Wall::Metal) return {(36.f + 20.f * float(level)) * k, {110, 116, 128, 255}, {185, 191, 205, 255}};
        return {(32.f + 22.f * float(level)) * k, {84, 78, 70, 255}, {122, 114, 102, 255}};
    }
    if (w == Wall::Ice) return {50 * k, {190, 235, 250, 170}, {205, 238, 252, 190}};
    if (w == Wall::Metal) return {70 * k, {120, 126, 138, 255}, {190, 196, 210, 255}};
    return {60 * k, {84, 78, 70, 255}, {120, 112, 100, 255}};
}

std::pair<float, float> GameView::cell_turn(int x, int y) {  // [U-663] a tree / rock of a cell looks its own way (the same in every camera)
    const float a = float((std::uint32_t(x) * 2'654'435'761u ^ std::uint32_t(y) * 40'503u) % 360) * 3.14159265f / 180;
    return {std::cos(a), std::sin(a)};
}

// [U-659][U-660][U-667] every building (the air temple, the shops …): its nation's 3D model, turned as the classic view shows it (3/4);
// returns its screen box (building_hit)
SDL_FRect GameView::draw_building(const std::string& kind, int team, float x, float y, float k, Rgba tint) {
    return stand3d(nation3d(kind, team), Ph::Tower, {6, 8, 6}, x, y, 0, building_turn(), building_turn(), k, tint);
}

bool GameView::building_hit(const SDL_FRect& box, float x, float y, float reach, float wx, float wy, float mx, float my) {
    if (std::hypot(wx - x, wy - y) <= reach) return true;                          // the ground hitbox
    return mx >= box.x && mx <= box.x + box.w && my >= box.y && my <= box.y + box.h;  // and the picture as drawn (any camera, like a unit's [U-627])
}

// [U-617][U-659] a shop: its nation's building, as big as the other buildings (the size rule); the name over it. [U-657][U-660] a secret
// shop (Dota-like) is its own building (models/secret_shop), the same size
void GameView::draw_shop(int i, Rgba tint) {
    const bool secret = i >= 2, side = i >= side_shop_from();  // ([U-695] a side shop of the old Dota-like patches: a neutral shop)
    const auto [sx, sy] = shop_at(i);
    if (shop_box_.size() <= std::size_t(i)) shop_box_.resize(std::size_t(i) + 1);
    const SDL_FRect box = shop_box_[std::size_t(i)] =
        draw_building(side ? "shop" : secret ? "secret_shop" : "shop", secret ? int(Team::Neutral) : i, sx, sy, structure_scale(), tint);
    const std::string_view name = side ? "SIDE SHOP" : secret ? "SECRET SHOP" : "SHOP";
    if (box.h >= 30 && dir_.names) text(r_, std::round(box.x + (box.w - text_w(tr(name))) / 2), std::round(box.y - 14), tr(name), {255, 230, 140});  // ([U-666] the director's names switch)
}

// [U-350][U-663] a spirit portal (i 0 / 1: the map's and its mirror): its ring of standing stones (a model: portal) and over it the
// column of soft light reaching up to the sky (an effect), shimmering
void GameView::draw_portal(int i, Rgba light) {
    const auto [wx, wy] = portal_at(i);
    stand3d(model3d("portal"), Ph::Lump, {7, 2, 7}, wx, wy, 0, i ? -1.f : 1.f, 0, 1, light);  // [U-667]
    const float shimmer = 0.5f + 0.5f * float(std::sin(tick_f_ * 0.02));
    light_column(wx, wy, 30, {170, 210, 255, std::uint8_t(35 + 25 * shimmer)}, {235, 245, 255, std::uint8_t(60 + 40 * shimmer)});
}

std::pair<float, float> GameView::portal_at(int i) const {
    const CellPt p = i == 0 ? cur_map().portal : mirror(cur_map().portal);
    return {float(p.first * kCellUnits), float(p.second * kCellUnits)};
}

// [U-663][U-667] a column of light standing at (x, y) from the ground up to 900, `half` units wide on each side (a third of it the bright
// core), fading out at the top: the 3D effects' glows, long along the column
void GameView::light_column(float x, float y, float half, Rgba outer, Rgba core) {
    r3d::Effects& fx = r3d_->effects();
    const r3d::Vec3 mid{x, r3d_->terrain().height(x, y) + 450, y};
    fx.group(mid);
    for (const auto& [w, c] : {std::pair{half, outer}, std::pair{half / 3, core}})
        fx.sprite({.at = mid, .size = w, .col = {c.r, c.g, c.b, c.a}, .shape = r3d::FxShape::Glow, .blend = r3d::FxBlend::Add, .axis = {0, 450, 0}});
}

std::pair<float, float> GameView::shop_at(int i) const {
    if (i < 2) {
        const auto [sx, sy] = shop_point(Team(i));
        return {float(sx), float(sy)};
    }
    const int side = side_shop_from();  // [U-695] after the secret shops: the side shops
    const CellPt c = i >= side ? cur_map().dota.side_shops[std::size_t(i - side) / 2] : cur_map().secret_shops[std::size_t(i - 2) / 2];
    const CellPt p = (i - (i >= side ? side : 2)) % 2 ? mirror(c) : c;
    return {float(p.first * kCellUnits + 16), float(p.second * kCellUnits + 16)};
}

int GameView::side_shop_from() const { return 2 + (allows(Mech::SecretShop) ? 2 * int(cur_map().secret_shops.size()) : 0); }
// [U-695] the side shops (Dota-like patches before 7.23: rule dota.side_shops) come after the secret shops
int GameView::shop_count() const {
    return side_shop_from() + (allows(Mech::SecretShop) && dota_rule(RuleKey::DotaSideShops) ? 2 * int(cur_map().dota.side_shops.size()) : 0);
}

bool GameView::shop_clicked(float wx, float wy, float mx, float my) const {
    for (int i = 0; i < shop_count(); ++i)
        if (i >= 2 || i == (my_team_ & 1)) {  // (mine, or [U-657] any secret shop; one not drawn this frame: its ground hitbox)
            const SDL_FRect box = std::size_t(i) < shop_box_.size() ? shop_box_[std::size_t(i)] : SDL_FRect{};
            if (const auto [sx, sy] = shop_at(i); building_hit(box, sx, sy, float(kShopHitbox) * structure_scale(), wx, wy, mx, my)) return true;
        }
    return false;
}

bool GameView::swamp_tree_at(const NetClient& net, int x, int y) const {
    return net.seen.at(x, y).tree() == Tree::Alive && (x == 0 || net.seen.at(x - 1, y).tree() != Tree::Alive) &&
           (y == 0 || net.seen.at(x, y - 1).tree() != Tree::Alive);
}

// ---------------------------------------------------------------- [U-290] fog fade
// The fog is rebuilt 10× a second; between rebuilds every pixel moves from the old value to the new one, so the
// edge of the fog glides with the champions instead of jumping in steps.
void GameView::update_fog_fade(double now_s) {
    if (fog_fade_from_ < 0 || fog_shown_px_.size() != fog_px_.size()) return;
    const int t = std::clamp(int((now_s - fog_fade_from_) / 0.1 * 256), 0, 256);
    if (t == fog_fade_t_) return;
    fog_fade_t_ = t;
    bool changed = false;
    for (const std::uint32_t i : fog_changed_) {  // [U-592] (the others are equal: nothing to fade)
        const std::uint32_t a = fog_from_px_[i], b = fog_px_[i];
        // [U-389] only the alpha fades; the colour is the visible side's (a fade from "clear" 0,0,0,0 used to pass
        // through a dark wrong colour → a faint dark halo at the fog edge)
        const int aa = int(a >> 24), ab = int(b >> 24);
        const std::uint32_t rgb = (ab > 0 ? b : a) & 0x00ffffffu;
        const std::uint32_t next = rgb | std::uint32_t(aa + (ab - aa) * t / 256) << 24;
        changed |= fog_shown_px_[i] != next;
        fog_shown_px_[i] = next;
    }
    if (changed && fog_rect_.w > 0)  // [U-778] Skip a second full upload after start, and identical rounded fades.
        SDL_UpdateTexture(fog_tex_, &fog_rect_, fog_shown_px_.data() + std::size_t(fog_rect_.y) * kGridSize + std::size_t(fog_rect_.x), kGridSize * 4);
}

// ---------------------------------------------------------------- [U-288][U-341] a wall breaking: its pieces (the 3D effects')
// broken by a hit → chunks fly the hit's way and drop; by time → it crumbles down in place, dust at its foot
void GameView::draw_wall_damage(NetClient& net) {
    r3d::Effects& fx = r3d_->effects();
    for (const auto& a : net.wall_anims) {
        const float t = float(last_frame_ - a.born);
        if (t < 0 || t > 1.1f) continue;
        const float wx = float(a.b.x * kCellUnits + 16), wy = float(a.b.y * kCellUnits + 16), g = r3d_->terrain().height(wx, wy);
        const r3d::FxColor col = a.b.kind == std::uint8_t(Wall::Ice) ? r3d::FxColor{200, 238, 255, 255} : a.b.kind == std::uint8_t(Wall::Metal) ? r3d::FxColor{170, 176, 188, 255}
                                                                                                      : r3d::FxColor{120, 110, 98, 255};
        const auto al = std::uint8_t(std::clamp(255.f * (1.1f - t), 0.f, 255.f));
        const bool pushed = a.b.dx != 0 || a.b.dy != 0;
        fx.group({wx, g + 30, wy});
        for (int k = 0; k < 6; ++k) {
            const float spread = float((a.b.x * 13 + a.b.y * 7 + k * 29) % 40 - 20);
            float px = wx, py = wy, h;
            if (pushed) {  // thrown along the hit, a little apart, in an arc
                const float dist = (60.f + float(k) * 12.f) * t;
                px += float(a.b.dx) / 1000.f * dist + float(-a.b.dy) / 1000.f * spread * t;
                py += float(a.b.dy) / 1000.f * dist + float(a.b.dx) / 1000.f * spread * t;
                h = std::max(0.f, 50.f * t * (1.f - t) * 4.f + 30.f * (1.f - t));
            } else {  // crumbling: pieces slide down the wall and spread a bit
                px += spread * 0.6f * t;
                py += float((k * 17) % 20 - 10) * 0.6f * t;
                h = std::max(0.f, 55.f * (1.f - t * 1.4f));
            }
            fx.sprite({.at = {px, r3d_->terrain().height(px, py) + h, py}, .size = (5.f + float(k % 3) * 2.f) * 0.6f, .col = {col.r, col.g, col.b, al},
                       .shape = r3d::FxShape::Fleck, .rot = float(k) + t * 6});
        }
        if (!pushed && t < 0.6f)  // dust at the foot
            fx.sprite({.at = {wx, g + 12, wy}, .size = 20.f + 40.f * t, .col = {150, 140, 125, std::uint8_t(120 * (1.f - t / 0.6f))}, .shape = r3d::FxShape::Puff});
    }
}

// ---------------------------------------------------------------- clouds: steam, smoke, sand, snow [U-241]
void GameView::draw_clouds(NetClient& net) {
    // [U-350] the spirit portals at both poles: their light on the ground ([U-663] the stone ring and the column: draw_portal, standing)
    for (const auto& p : {cur_map().portal, mirror(cur_map().portal)}) {
        if (cur_map().portal.first < 0) break;  // [U-420] a map without portals
        const float wx = float(p.first * kCellUnits), wy = float(p.second * kCellUnits);
        ground_fill(r_, view_, wx, wy, 120, {200, 230, 255, 50}, 40);
        ground_ring(r_, view_, wx, wy, 120, {220, 240, 255, 160}, 40);
    }
    for (const auto& c : net.cur.clouds) {
        if (c.kind == 6) {  // [U-350] someone is coming through the portal: a ring on the ground ([U-663][U-667] its beam: draw_world3d)
            const float pulse = 0.5f + 0.5f * float(std::sin(tick_f_ * 0.06));
            ground_ring(r_, view_, float(c.x), float(c.y), 90.f + 20.f * pulse, {230, 245, 255, 220}, 40);
            continue;
        }
        if (c.kind == 7 && !mud_seen_.contains(std::uint64_t(std::uint32_t(c.x)) << 32 | std::uint32_t(c.y))) {  // [U-525] a puddle sank in: a soft sound
            if (mud_seen_.size() > 256) mud_seen_.clear();
            mud_seen_.insert(std::uint64_t(std::uint32_t(c.x)) << 32 | std::uint32_t(c.y));
            if (const DrawUnit* me = me_unit()) audio_.play_at(res_.sound("world/mud"), (float(c.x) - me->x) * (view_.flip ? -1.f : 1.f), float(c.y) - me->y, 1'500.f);
        }
        if (c.kind == 7) {  // [U-513] mud: dark wet earth, lumps and a dull shine (its own look, not a puddle)
            const float cr = float(c.radius);
            ground_fill(r_, view_, float(c.x), float(c.y), cr, {74, 54, 34, 215}, 28);
            ground_ring(r_, view_, float(c.x), float(c.y), cr, {48, 34, 20, 235}, 28);
            for (int k = 0; k < 7; ++k) {  // lumps (their places follow from the patch, so they never jump)
                const std::uint32_t h = std::uint32_t(c.x * 31 + c.y * 17 + k * 97);
                const float a = float(h % 628) / 100.f, rr = cr * (0.2f + float(h / 7 % 60) / 100.f);
                ground_fill(r_, view_, float(c.x) + std::cos(a) * rr, float(c.y) + std::sin(a) * rr, cr * (0.1f + float(h / 11 % 12) / 100.f),
                            k % 2 ? Rgba{98, 72, 46, 230} : Rgba{56, 40, 25, 230}, 12);
            }
            ground_fill(r_, view_, float(c.x) - cr * 0.3f, float(c.y) - cr * 0.25f, cr * 0.2f, {170, 150, 120, 45}, 14);
            continue;
        }
        if (c.kind == std::uint8_t(CloudKind::Marked)) continue;  // [U-603] ([U-667] marked ground: effects3d)
        if (c.kind == std::uint8_t(CloudKind::Embers)) {  // [U-741] a tree catching fire: a warm glow (its embers: effects3d)
            ground_fill(r_, view_, float(c.x), float(c.y), float(c.radius), {255, 130, 40, 90}, 16);
            continue;
        }
        // [U-741] a burning tree's own smoke rises over it (world3d: puffs over its flames); as a dark patch on the ground it hid the fire
        if (const int cx = c.x / kCellUnits, cy = c.y / kCellUnits; c.kind == std::uint8_t(CloudKind::Smoke) && c.x % kCellUnits == kCellUnits / 2 &&
                                                                     c.y % kCellUnits == kCellUnits / 2 && Grid::in_bounds(cx, cy) && net.seen.at(cx, cy).tree_burning())
            continue;
        if (c.kind == 5) {  // [U-293] an ice patch: white-blue, with cracks of light
            ground_fill(r_, view_, float(c.x), float(c.y), float(c.radius), {200, 235, 255, 150}, 28);
            ground_ring(r_, view_, float(c.x), float(c.y), float(c.radius), {240, 250, 255, 200}, 28);
            continue;
        }
        if (c.kind == 4) {  // [U-292] a puddle: flat water on the ground with a light shine
            ground_fill(r_, view_, float(c.x), float(c.y), float(c.radius), {70, 140, 210, 110}, 28);
            ground_ring(r_, view_, float(c.x), float(c.y), float(c.radius), {170, 210, 255, 140}, 28);
            ground_fill(r_, view_, float(c.x) - float(c.radius) * 0.3f, float(c.y) - float(c.radius) * 0.2f, float(c.radius) * 0.25f,
                        {220, 240, 255, 70}, 16);
            continue;
        }
        const Rgba col = c.kind == 0 ? Rgba{225, 230, 238, 120} : c.kind == 1 ? Rgba{70, 70, 74, 150}
                       : c.kind == 2 ? Rgba{205, 180, 120, 140} : Rgba{245, 248, 255, 150};
        for (int k = 0; k < 5; ++k) {
            const float a = float(k) * 1.256f + float(std::fmod(tick_f_ * 0.002, 6.2831853));
            ground_fill(r_, view_, float(c.x) + std::cos(a) * float(c.radius) * 0.35f, float(c.y) + std::sin(a) * float(c.radius) * 0.35f,
                        float(c.radius) * 0.7f, col, 18);
        }
    }
}

// ---------------------------------------------------------------- falcon reports: ghosts [U-235]
void GameView::draw_ghosts(NetClient& net) {
    for (const auto& g : net.cur.ghosts) {
        const bool ally = g.team == net.my_team;
        ground_fill(r_, view_, float(g.x), float(g.y), g.kind == std::uint8_t(UnitKind::Minion) ? 14.f : 26.f, {150, 150, 155, 110}, 14);
        if (g.kind == std::uint8_t(UnitKind::Champion) && g.champ >= 0) {
            const float s = 26, sx = view_.sx(float(g.x)) - s / 2, sy = view_.sy_h(float(g.y), 80) - s;
            draw_icon(g.champ, sx, sy, s, true);
            rect(r_, sx - 2, sy - 2, s + 4, s + 4, ally ? Rgba{90, 220, 110} : Rgba{150, 150, 150});  // green ally / grey enemy
        }
    }
}

// ---------------------------------------------------------------- units [U-129][U-130][U-175][U-176][U-226]
// [U-548][U-647][U-667] a champion standing on champion select's stage, big and animated: its real 3D model (its skin's own when it has
// one) at `px_per_m` screen pixels per metre, never wider than `max_w`. While the model loads, draw the selected champion's
// icon. `anim` (cast / attack) plays once from `anim_at`, then idle.
// Returns its box.
SDL_FRect GameView::draw_lobby_model(int champ, const std::string& skin, float x, float feet_y, float px_per_m, float max_w, double now_s, std::uint8_t shade,
                                     std::string_view anim, double anim_at, float turn, float tilt) {
    if (champ < 0) return {};
    const SDL_FRect box = lobby_model3d(champ, skin, x, feet_y, px_per_m, max_w, now_s, shade, anim, anim_at, turn, tilt);
    if (box.w > 0) return box;
    const float s = std::min(max_w * 0.5f, px_per_m);
    draw_icon(champ, x - s / 2, feet_y - s * 1.3f, s, false);
    return {x - s / 2, feet_y - s * 1.3f, s, s};
}

std::string GameView::model_id(const net::NetUnit& u) const {
    switch (UnitKind(u.kind)) {
        case UnitKind::Champion: return Resources::champion_id(u.champ);
        case UnitKind::Minion: {
            if (u.pad_model == std::uint16_t(net::InnateMarker::Guard)) return "turret";
            if (u.pad_model == std::uint16_t(net::InnateMarker::Spirit)) return "veil_wraith";
            if (spirit_unit(u)) return spirit_model(u.team);  // [U-710] the viewer's team decides: Raava's look or Vaatu's
            if (u.name_id > 0) {  // [U-614] a summoned spirit / animal
                const std::string id = Resources::slug(net::kMobNames[std::min<int>(u.name_id, int(std::size(net::kMobNames)) - 1)]);
                // [avl-b3] [U-719] E6 the newer summon looks without a model of their own (a pack gives one) borrow the closest one
                static constexpr std::pair<std::string_view, std::string_view> kBorrow[] = {
                    {"fang", "companion_dragon"}, {"light_spirit", "wandering_spirit"}, {"darkened_spirit", "dark_spirit"},
                    {"standard_bearer", "minion_melee"}, {"shirshu", "angry_beast"}, {"metal_monument", "earth_pillar"}};  // ([avl-b5] June's shirshu, Huan's monument)
                for (const auto& [own, other] : kBorrow)
                    if (id == own && res_.file("models3d/" + id + ".glb").empty()) return std::string(other);
                return id;
            }
            static const char* kM[] = {"minion_melee", "minion_ranged", "minion_siege", "minion_super"};
            return kM[std::min<int>(u.mtype, 3)];
        }
        case UnitKind::Turret: return "turret";
        case UnitKind::Inhibitor: return allows(Mech::SmiteStructures) ? "smite_phoenix" : "inhibitor";  // [U-690] (sec-smite) the phoenix …
        case UnitKind::Nexus: return allows(Mech::SmiteStructures) ? "smite_titan" : "nexus";              // … and the titan
        case UnitKind::Monster:
        case UnitKind::Boss: {
            const std::string id = Resources::slug(net::kMobNames[std::min<int>(u.name_id, int(std::size(net::kMobNames)) - 1)]);
            // [U-695] Keep the slug. Model loading handles older packs without the new files.
            return id == "bandit_archer" ? std::string("bandit") : id;  // (shares the bandit model until it has its own)
        }
    }
    return {};
}

AnimSlot GameView::anim_of(const net::NetUnit& u) const {
    auto has = [&](StatusKind k) { return has_status(u, k); };
    if (!u.alive) return AnimSlot::Death;
    if (u.emote != 255) return AnimSlot::Emote;
    if (has(StatusKind::Frozen) || has(StatusKind::Stasis)) return AnimSlot::Frozen;  // ([U-589] stasis: held still the same way)
    if (has(StatusKind::Sleep)) return AnimSlot::Asleep;      // [U-524]
    if (has(StatusKind::Fear) || has(StatusKind::Terrify)) return AnimSlot::Feared;
    if (has(StatusKind::Charm)) return AnimSlot::Charmed;
    if (has(StatusKind::Bloodbound)) return AnimSlot::Bloodbent;
    if (has(StatusKind::Stun)) return AnimSlot::Stunned;
    if (has(StatusKind::Airborne)) return AnimSlot::FlyEnemy;
    if (has(StatusKind::Flying)) return AnimSlot::FlySelf;
    if (has(StatusKind::Swimming)) return AnimSlot::Swim;
    if (has(StatusKind::Channel)) return AnimSlot::Recall;
    if (has(StatusKind::Blind)) return AnimSlot::Blinded;
    if (has(StatusKind::Silence) || has(StatusKind::Mute) || has(StatusKind::Disarm) || has(StatusKind::Subdue)) return AnimSlot::Silenced;
    if (has(StatusKind::Burn)) return AnimSlot::Burning;
    if (u.casting) return AnimSlot::Cast;
    if (has(StatusKind::Slow)) return AnimSlot::Slowed;
    return AnimSlot::Walk;
}

// [U-486][U-667] the animation KEY for what a unit does now (client/anim.hpp; a sheet or a 3D model falls back / remaps it), how far into
// it (t: seconds; frozen = 0), hold = stay on its last pose; walking: the caller times the steps by the unit's walk phase
GameView::AnimKey GameView::anim_key(const net::NetUnit& u, AnimSlot anim, const AnimMem& am, double now_s) const {
    AnimKey k{"idle", now_s, false, false};
    std::string& an = k.name;
    double& t = k.t;
    bool& hold = k.hold;
    const bool form = (u.anim_flags & 1) != 0, dashing = (u.anim_flags & 2) != 0, hasted = (u.anim_flags & 4) != 0;
    const bool spirit = u.kind == std::uint8_t(UnitKind::Champion) && u.champ >= 0 && u.champ < int(champions().size()) && champions()[std::size_t(u.champ)].spirit_return;
    if (!u.alive && spirit) an = "idle";  // [avl-b6] [U-719] a spirit is never shown killed: it stands and sinks away (unit3d)
    else if (!u.alive) an = "death", t = now_s - am.died, hold = true;
    else if (u.emote != 255 && u.emote < std::size(kEmoteNames)) an = "emote_" + std::string(kEmoteNames[u.emote]);
    else if (anim == AnimSlot::Frozen || anim == AnimSlot::Stunned || anim == AnimSlot::Bloodbent) {
        an = anim == AnimSlot::Frozen ? "frozen" : anim == AnimSlot::Stunned ? "stunned" : "bloodbent";
        t = 0;  // frozen still
    } else if (anim == AnimSlot::FlyEnemy) an = "airborne";
    else if (anim == AnimSlot::Recall && !u.casting) an = home_channel(u) ? "recall" : "channel", t = now_s - am.motion.channel_from;
    else if (u.casting) {
        constexpr const char* kSlotKey[] = {"p", "q", "w", "e", "r", "t", "y", "f", "g"};
        const int sl = std::min<int>(u.casting - 1, int(std::size(kSlotKey)) - 1);
        an = std::string("cast_") + kSlotKey[std::max(0, sl)];
        // cast_w1 / cast_w2 / cast_w3 ([U-763] the server says whether the skill being cast has more casts: any key, a Q option, a form's)
        if (u.cast_stage & net::kCastMulti) an += std::to_string((u.cast_stage & ~net::kCastMulti) + 1);
        t = now_s - am.motion.cast_from, hold = true;
    } else if (am.attack.active()) {
        const bool empowered = (u.anim_flags & 8) && u.champ >= 0 && std::size_t(u.champ) < champions().size() &&
                               champions()[std::size_t(u.champ)].p.duelist_era;
        an = empowered ? "attack_empowered" : am.attack.crit ? "crit" : am.attack.alternate ? "attack2" : "attack";
        t = am.attack.phase / am.attack.rate, hold = true;
    } else if (dashing) an = "dash";
    else if (now_s - am.moved < 0.065) {
        an = hasted ? "run" : "walk", k.walking = true;
    } else if (anim == AnimSlot::Asleep) an = "asleep";  // [U-524]
    else if (anim == AnimSlot::Charmed) an = "charmed";
    else if (anim == AnimSlot::Silenced) an = "silenced";
    else if (anim == AnimSlot::Burning) an = "burning";
    else if (anim == AnimSlot::Swim) an = "swim";
    if (form && (u.alive || an == "death")) an = "form_" + an;  // Keep the correct rig even when a form has no death clip.
    return k;
}

// [U-260][U-508][U-524][U-589][U-633][U-644] the look of what happens to a unit, as a tint of its model: frozen = iced, burning = glowing
// red, wet / slowed = bluish, fear, charm, sleep, hex, polymorph, a golden statue; invisible / in a bush = see-through (alpha); dead =
// grey; a short flash in the colour of a hit. tc = its team colour (minions take it)
Rgba GameView::unit_tint(const NetClient& net, const DrawUnit& du, AnimSlot anim, const AnimMem& am, Rgba tc, double now_s) const {
    const net::NetUnit& u = du.u;
    const UnitKind kind = UnitKind(u.kind);
    const bool statue = has_status(u, StatusKind::Stasis);
    // [U-260] the look of what happens to it: frozen = iced skin, burning = glowing red, wet / slowed = bluish
    Rgba tint{255, 255, 255, 255};
    if (dye_minion(u)) tint = mixc(tint, tc, 55);
    if (has_status(u, StatusKind::Wet) || has_status(u, StatusKind::Slow)) tint = mixc(tint, {170, 200, 255, 255}, 35);
    if (anim == AnimSlot::Burning || has_status(u, StatusKind::Burn))
        tint = mixc(tint, {255, 110, 40, 255}, int(35 + 20 * std::sin(now_s * 14)));
    if (anim == AnimSlot::Frozen) tint = statue ? mixc(tint, {255, 196, 60, 255}, 88) : mixc(tint, {150, 215, 255, 255}, 70);  // ([U-589] gold)
    // [U-508] statuses that had no look at all: fear = dark purple, hex / polymorph = small + coloured, invisible = see-through (only allies get it)
    if (has_status(u, StatusKind::Fear) || has_status(u, StatusKind::Terrify)) tint = mixc(tint, {120, 60, 170, 255}, 55);
    if (has_status(u, StatusKind::Charm)) tint = mixc(tint, {255, 170, 210, 255}, 45);  // [U-524]
    if (has_status(u, StatusKind::Sleep)) tint = mixc(tint, {130, 130, 200, 255}, 45);
    if (has_status(u, StatusKind::Hex)) tint = mixc(tint, {110, 230, 110, 255}, 60);
    if (has_status(u, StatusKind::Polymorph)) tint = mixc(tint, {255, 160, 220, 255}, 60);
    if (has_status(u, StatusKind::Invisible)) tint.a = 110;
    stealth_tint(u, tint, now_s);  // [sec-vision] [U-688] camouflage, wards
    // [fin-bending] [U-59] cold: pale blue, freezing: icier; [U-614] bleeding: a dark red pulse
    if (has_status(u, StatusKind::Cooling) || has_status(u, StatusKind::FreezingDamage)) tint = mixc(tint, {185, 225, 255, 255}, 40);
    if (has_status(u, StatusKind::Freezing)) tint = mixc(tint, {150, 205, 255, 255}, 58);
    if (has_status(u, StatusKind::Bleed)) tint = mixc(tint, {200, 30, 40, 255}, int(25 + 15 * std::sin(now_s * 6)));
    {  // [U-644] standing in a bush: drawn at about 75 % (like League of Legends), for everyone who sees it
        const int bx = int(du.x) / kCellUnits, by = int(du.y) / kCellUnits;
        if (u.alive && kind != UnitKind::Turret && kind != UnitKind::Inhibitor && kind != UnitKind::Nexus && Grid::in_bounds(bx, by) &&
            net.grid.at(bx, by).bush() == Bush::Alive)
            tint.a = std::min<std::uint8_t>(tint.a, 191);
    }
    if (!u.alive) tint = {150, 150, 150, 220};
    if (const float ht = float(now_s - am.hit); u.alive && ht >= 0 && ht < 0.15f)  // [U-633] being hit: a short flash of its own picture
        tint = mixc(tint, mixc(am.hit_col, {255, 255, 255, 255}, 50), int(70 * (1 - ht / 0.15f)));
    if (const double ft = now_s - feel_hit_; set_.hit_flash && u.id == feel_target_ && u.alive && ft >= 0 && ft < set_.hit_flash_ms / 1000.0)  // [U-765] the hit feel
        tint = mixc(tint, {255, 255, 255, tint.a}, int(set_.hit_flash_pct * (1 - ft * 1000.0 / set_.hit_flash_ms)));
    return tint;
}

float GameView::unit_height(const net::NetUnit& u) {
    switch (UnitKind(u.kind)) {
        case UnitKind::Champion: return 70.f;
        case UnitKind::Minion: return 44.f;
        case UnitKind::Turret: return 330.f;  // [U-541] the art models are taller
        case UnitKind::Inhibitor: return 70.f;
        case UnitKind::Nexus: return 300.f;
        case UnitKind::Monster: return u.body == 4 ? 46.f : 60.f;
        case UnitKind::Boss: return 80.f;
    }
    return 50.f;
}

void GameView::draw_units(NetClient& net, double now_s) {
    float z = view_.zoom;  // ([U-552] the turning camera gives each unit its own)
    // [U-778] Store the sort key with its unit. The turning camera used to
    // allocate a hash node per unit, look it up on every comparison and then
    // project the same foot again for the actual drawing.
    struct Ordered { const DrawUnit* unit; float depth; WorldPt foot; };
    std::vector<Ordered> order;
    order.reserve(draw_.size());
    for (const DrawUnit& du : draw_) {
        if (!dir_.shows(UnitKind(du.u.kind))) continue;  // [U-549]
        const WorldPt foot = cam3d_.on ? cam3d_.project(du.x, du.y, 0) : WorldPt{};
        order.push_back({&du, cam3d_.on ? foot.s : view_.sy(du.y), foot});
    }
    // [U-338] Keep equal-depth cues in fixed id order to prevent flicker.
    std::ranges::sort(order, [](const Ordered& a, const Ordered& b) {
        return a.depth != b.depth ? a.depth < b.depth : a.unit->u.id < b.unit->u.id;
    });
    const SkyState sky = map_sky(net.start_ms + net.cur.now_ms);
    if (anim_mem_.size() > 3'000) anim_mem_.clear(), u3d_.clear(), stealth_seen_.clear(), shimmer_heard_.clear();  // old minions / monsters (ids are never reused) ([sec-vision])
    const float rate = net.paused() ? 0.f : net.spectator ? float(net.replay_speed) / 100.f : 1.f;
    const float elapsed = float(std::clamp((now_s - net.cur.arrived) * rate, 0.0, 0.1));
    if (motion_clock_.sample(net.cur.now_ms, elapsed)) {
        anim_mem_.clear();
        u3d_.clear();
    }
    // Older servers only expose the local windup, projectile births and damage.
    // Resolve these before sampling any bones. Never use impact to restart a ranged clip.
    const bool legacy = std::ranges::none_of(draw_, [](const DrawUnit& d) { return !AttackFrame{d.u.attack_phase, d.u.attack_span}.legacy(); });
    if (legacy) {
        if (auto_fx_seen_.size() > 2'000) auto_fx_seen_.clear();
        for (const net::NetFx& f : fx_draw_) {
            if (FxKind(f.kind) != FxKind::Auto || f.vchamp < 0 || f.vslot != 9 || !auto_fx_seen_.insert(f.id).second) continue;
            const DrawUnit* from = nullptr;
            float best = 400;
            for (const DrawUnit& du : draw_)
                if (du.u.alive && du.u.kind == std::uint8_t(UnitKind::Champion) && du.u.champ == f.vchamp && du.u.team == f.team)
                    if (const float d = std::hypot(du.x - float(f.x), du.y - float(f.y)); d < best) best = d, from = &du;
            if (!from) continue;
            AnimMem& am = anim_mem_[from->u.id];
            if (am.legacy_release < now_s) am.legacy_alt = !am.legacy_alt;
            am.legacy_release = now_s, am.legacy_crit = false;
        }
        for (const LocalHit& h : net.hits)
            if (h.h.is_auto) {
                AnimMem& am = anim_mem_[h.h.src];
                if (h.born <= am.legacy_hit || h.born - am.legacy_release < 3) continue;
                am.legacy_alt = !am.legacy_alt, am.legacy_crit = (h.h.pad & 8) != 0, am.legacy_hit = h.born;
            }
    }
    for (const LocalHit& h : net.hits)
        if (h.h.is_auto && h.h.src == net.my_unit && h.h.amount > 0 && h.born > feel_hit_) feel_hit_ = h.born, feel_target_ = h.h.dst;
    for (const LocalHit& h : net.hits)  // [U-633] who was just hit → its picture flashes in the colour of the hit
        if (h.h.amount > 0)
            if (AnimMem& am = anim_mem_[h.h.dst]; h.born > am.hit)
                am.hit = h.born, am.hit_col = h.h.pad & 2 ? Rgba{255, 190, 120, 255} : hex(element_colour(base_element(SubElement(h.h.sub))));
    std::vector<std::function<void()>> deferred;  // [U-389]
    std::int32_t iso_range = 0;  // [U-614] I have a skill with an "isolated" condition row: lonely enemies get a mark
    for (int sl = 1; sl < kSkillSlots; ++sl)
        if (const SkillDef* sd = skill_of(net, sl))
            for (const SkillDef::Cond& c : sd->conds)
                if (CondIf(c.what) == CondIf::Isolated && !c.negate) iso_range = std::max<std::int32_t>(iso_range, c.value > 0 ? c.value : 400);
    const DrawUnit* me_du = me_unit();
    pic_box_.clear(), shop_box_.clear();  // [U-627][U-659] (drawn again below)
    for (const Ordered& entry : order) {
        const DrawUnit& du = *entry.unit;
        bool bars_far = false;  // [U-637] too far for its bars and name in the turning camera (they piled up along the horizon)
        if (cam3d_.on) {  // [U-552] its cues in their own small view, placed by the camera
            if (camera_hides(net, du)) continue;
            const WorldPt& fp = entry.foot;
            if (!fp.ok) continue;
            bars_far = cam3d_.f / fp.s > kBarsFar;  // [U-637]
            view_.cx = du.x, view_.cy = du.y, view_.zoom = fp.s, view_.sw = fp.x * 2, view_.sh = fp.y * 2;
            // [U-637] and the camera's own tilt there (not the classic view's: its "from above" had no height, so units became flat discs)
            view_.gy = fp.flat, view_.hz = std::max(0.35f, std::sqrt(std::max(0.f, 1.f - fp.flat * fp.flat)));  // (never 0: straight below the eye too)
            z = view_.zoom;
        }
        const auto& u = du.u;
        const UnitKind kind = UnitKind(u.kind);
        // A pickup has its own stationary plinth and looping glow. It has no
        // combat animation, health bar, corpse or target ring.
        if (ground_altars_ && kind == UnitKind::Minion && u.name_id < std::size(net::kMobNames) &&
            std::string_view(net::kMobNames[u.name_id]) == kObjUnitNames[std::size_t(ModeObjKind::Wisp)]) {
            const int relic = model3d("wisp_bloom");
            if (relic >= 0 && r3d_->model(relic)) {
                if (u.alive) stand3d(relic, Ph::Lump, {}, du.x, du.y, 0, 0, 1, 100.f / kUnitsPerMetre, {255,255,255,255}, "idle", now_s);
                continue;
            }
        }
        const bool building = kind == UnitKind::Turret || kind == UnitKind::Inhibitor || kind == UnitKind::Nexus;  // ([U-660] draw_building)
        // [U-258] animation memory for the model sprite (before the "dead" check: the death animation plays 2 s)
        AnimMem& am = anim_mem_[u.id];
        if (kind == UnitKind::Champion && am.motion.frame + 1 != frame3d_) {
            // A veiled unit's movement uses the silhouette clock. Never
            // continue its old visible strike or windup after a sight gap.
            am.moved = -10;
            am.attack = {};
            am.motion.casting = 0;
            am.motion.instant_key.clear();
        }
        const AttackPose previous = am.attack;
        am.attack = AttackFrame{u.attack_phase, u.attack_span}.sample(elapsed, am.attack);
        if (legacy && u.alive) {
            const auto& me = net.cur.me;
            if (u.id == net.my_unit && me.windup_total_ms > 0) {
                const float duration = float(me.windup_total_ms) * .001f;
                const float t = std::clamp(1.f + (elapsed - float(me.windup_left_ms) * .001f) / duration, 0.f, 1.f);
                am.attack = {kStrikeAt * t, kStrikeAt / duration, !am.legacy_alt, false};
            } else {
                const float age = float(now_s - std::max(am.legacy_release, am.legacy_hit));
                constexpr float tail_rate = (1.f - kStrikeAt) / .32f;
                if (age >= 0 && age < .32f) am.attack = {kStrikeAt + age * tail_rate, tail_rate, am.legacy_alt, am.legacy_crit};
            }
        }
        const double pose_now = kind == UnitKind::Champion ? motion_clock_.now : now_s;
        if (u.walk != am.walk) am.walk = u.walk, am.moved = pose_now;
        auto& motion = am.motion;
        motion.strike(previous, am.attack, u.attack_span ? net::motion_skill(u) : 0);
        motion.cast(u.casting, u.cast_stage, pose_now, net.cur.now_ms, u.cast_ms);
        if (kind == UnitKind::Champion) {
            // The server lands a completed two-team recall at the fountain centre.
            // Use snapshot coordinates, since the visible position interpolates.
            const auto [cx, cy] = u.team == 0 ? cur_map().fountain : away_fountain(cur_map());
            const bool home = u.team < 2 && u.x == cx * kCellUnits + kCellUnits / 2 && u.y == cy * kCellUnits + kCellUnits / 2;
            motion.observe(frame3d_, pose_now, net.cur.now_ms <= 1000, u.alive, am.was_alive,
                           u.anim_flags & 1, am.was_form, has_status(u, StatusKind::Channel), home_channel(u), home, u.emote);
        } else {
            const bool channel = has_status(u, StatusKind::Channel);
            if (channel && !motion.channel) motion.channel_from = now_s;
            motion.channel = channel;
        }
        if (am.was_alive && !u.alive) am.died = pose_now, ++motion.deaths;
        am.was_alive = u.alive != 0;
        if (auto& es = emote_seen_.try_emplace(u.id, 255).first->second; u.emote != es) {  // [U-414] a new emote: its own sound (sounds/emote_<name>.wav)
            es = u.emote;
            if (u.emote < std::size(kEmoteNames)) {
                const auto event = kEmoteNames[u.emote];
                const bool mapped = kind == UnitKind::Champion && u.champ >= 0 && std::size_t(u.champ) < champions().size() &&
                    !(u.vis & (net::kVisShimmer | net::kVisObscured)) && res_.champion_audio_enabled() &&
                    audio_.champion(res_, u.champ, skin3d(net, u), event,
                                    (du.x - (me_du ? me_du->x : view_.cx)) * (view_.flip ? -1.f : 1.f),
                                    du.y - (me_du ? me_du->y : view_.cy), float(kHearLoud));
                if (!mapped) audio_.play(res_.sound("emote_" + std::string(event)), SoundCat::Ui, 0.8f);
            } else if (u.emote >= net::kOwnEmoteSlot0 && u.emote < net::kOwnEmoteSlot0 + net::kOwnEmotes) {  // [U-414] its own sound
                const int oi = u.emote - net::kOwnEmoteSlot0;
                const Sound* snd = nullptr;
                if (u.id == net.my_unit) {
                    if (oi < int(my_emotes_.size())) snd = res_.sound_from_wav(0xE0000000u + std::uint32_t(6 + oi), my_emotes_[std::size_t(oi)].wav);
                } else if (set_.show_other_emotes) {
                    if (auto it = net.own_emotes.find(u.id); it != net.own_emotes.end())
                        snd = res_.sound_from_wav(u.id * 8u + std::uint32_t(oi), it->second[std::size_t(oi)].second);
                }
                if (snd) audio_.play(snd, SoundCat::Ui, 0.8f);
            }
        }
        if (const bool form = (u.anim_flags & 1) != 0; form != am.was_form) {  // [U-639] a transformation's entrance: a ring as wide as its reach
            am.was_form = form;
            if (form && u.alive && kind == UnitKind::Champion && u.champ >= 0 && std::size_t(u.champ) < champions().size()) {
                const ChampionDef& cd = champions()[std::size_t(u.champ)];
                for (const SkillDef* sd : {&cd.w, &cd.e, &cd.r, &cd.t, &cd.y})
                    if (sd->kind == SkillKind::Transform) {
                        const Rgba c = sd->vis.colour ? hex(sd->vis.colour) : team_colour(u.team);
                        fx_marks_.push_back({du.x, du.y, float(sd->radius > 0 ? sd->radius : 240) / 1.5f, now_s, 0.6, std::uint32_t(c.r) << 16 | std::uint32_t(c.g) << 8 | c.b});
                        burst3d(base_element(sd->sub), sd->sub, du.x, du.y, float(sd->radius > 0 ? sd->radius : 240) * 0.5f, c, 1.f);
                        break;
                    }
            }
        }
        if (am.seen_status != net::status_mask(u)) {  // [U-525] a crowd control starts: its own sound, where it happens (a pack can replace each one)
            static constexpr std::pair<StatusKind, const char*> kCcSounds[] = {
                {StatusKind::Sleep, "status/sleep"}, {StatusKind::Drowsy, "status/drowsy"}, {StatusKind::Charm, "status/charm"}, {StatusKind::Taunt, "status/taunt"},
                {StatusKind::Terrify, "status/terrify"}, {StatusKind::Fear, "status/fear"}, {StatusKind::Hex, "status/hex"}, {StatusKind::Polymorph, "status/polymorph"},
                {StatusKind::Silence, "status/silence"}, {StatusKind::Mute, "status/chi_block"}, {StatusKind::Disarm, "status/disarm"}, {StatusKind::Subdue, "status/chi_block"}, {StatusKind::Break, "status/break"}};
            const std::uint64_t fresh = net::status_mask(u) & ~am.seen_status;
            for (const auto& [k, name] : kCcSounds)
                if ((fresh >> int(k)) & 1) {
                    if (const DrawUnit* me = me_unit()) audio_.play_at(res_.sound(name), (du.x - me->x) * (view_.flip ? -1.f : 1.f), du.y - me->y, 2'000.f);
                    else audio_.play(res_.sound(name), SoundCat::Effects, 0.7f);
                }
            am.seen_status = net::status_mask(u);
        }
        // ([U-495] a dead champion's body stays until it respawns: the old rule hid it after 2 s)
        const AnimSlot anim = anim_of(u);
        const Dir face{u.fx, u.fy};
        const Shape body = place_body(body_by_index(u.body), std::int32_t(du.x), std::int32_t(du.y), face, u.walk, u.size_pct);
        Rgba tc = u.alive ? team_colour(u.team) : Rgba{60, 60, 60, 200};
        const bool statue = has_status(u, StatusKind::Stasis);  // [U-589] a golden statue
        if (anim == AnimSlot::Frozen) tc = statue ? mixc(tc, {255, 205, 70, 255}, 80) : mixc(tc, {200, 240, 255, 255}, 65);
        float H = unit_height(u) * visible_size(u);  // [U-536]
        float lift = anim == AnimSlot::FlySelf ? 60.f : 0.f;
        float air_tilt = 0;
        {  // [U-508] knocked up: a real arc over its whole time (up, down), a tumble, dust when it leaves and lands the ground
            AnimMem& air = anim_mem_[u.id];
            const bool up = anim == AnimSlot::FlyEnemy;
            if (up && !air.in_air) {
                air.in_air = true, air.air_from = now_s;
                air.air_dur = u.cc_kind == std::uint8_t(StatusKind::Airborne) && u.cc_left_cs > 0 ? std::max(0.25, u.cc_left_cs / 100.0) : 0.6;
                burst3d(Element::Earth, SubElement::Earth, du.x, du.y, 26, {150, 130, 100, 255}, 0.7f);
            } else if (!up && air.in_air) {
                air.in_air = false;
                burst3d(Element::Earth, SubElement::Earth, du.x, du.y, 30, {150, 130, 100, 255}, 1.f);
            }
            if (up) {
                const float q = std::clamp(float((now_s - air.air_from) / air.air_dur), 0.f, 1.f);
                lift = 110.f * std::sin(q * 3.14159f);
                air_tilt = 28.f * std::sin(q * 6.28318f) * (u.id % 2 ? 1.f : -1.f);
            }
        }
        if (anim == AnimSlot::Swim) H *= 0.45f;                                                        // half under water
        const bool mounted = u.riding && std::ranges::any_of(comp_draw_, [&](const net::NetCompanion& c) { return c.owner == u.id && c.carrying; });
        if (mounted) lift += 45.f;  // [U-407] on the companion's back (not while only waiting for it [U-429])
        if (anim == AnimSlot::Emote && u.emote == 2) lift += 8.f * float(std::abs(std::sin(now_s * 9)));  // dance bob
        if (u.pad_model == 1) {  // [U-556] riding the ice
            lift += 14.f;
            if (u.alive) trail3d(Element::Water, SubElement::Ice, du.x, du.y, 26.f, {230, 245, 255, 255}, 4.f);
        }
        // [U-541][U-576] the developer view: minions show their team on the ground, my hitbox its edge
        if (set_.dev_mode && kind == UnitKind::Minion && u.alive) ground_ring(r_, view_, du.x, du.y, 34.f, with_alpha(team_colour(u.team), 170), 24);
        if (set_.dev_mode && u.id == net.my_unit) outline_shape(r_, view_, body, {255, 230, 80, 200}, 1.f);
        {
            if (anim == AnimSlot::Swim) ground_ring(r_, view_, du.x, du.y, 50 + 10 * float(std::sin(now_s * 4)), {200, 230, 255, 160}, 24);
            {  // [U-667] the 3D model (unit3d): its box on the screen for clicks, bars and hits
                const float fall = building && !u.alive ? std::clamp(float(now_s - am.died) / 1.2f, 0.f, 1.f) : 0.f;
                const AnimKey action = anim_key(u, anim, am, pose_now);
                if (!action.name.ends_with("idle") || mounted || !u.alive) motion.transition.clear();
                if (kind == UnitKind::Champion) {
                    const bool can_show = !mounted && !am.attack.active() && u.cc_kind == 255 && !motion.channel &&
                        (anim == AnimSlot::Walk || anim == AnimSlot::Burning);
                    motion.instant(net::InstantCast::read(u), net.cur.now_ms, pose_now, can_show);
                }
                const SDL_FRect drawn = unit3d(du, action, am, lift, air_tilt, unit_tint(net, du, anim, am, tc, now_s), mounted,
                                               visible_size(u), fall, kind == UnitKind::Champion ? skin3d(net, u) : std::string(), now_s);
                if (u.alive) {
                    pic_box_[u.id] = drawn;
                    // Match status signs and hand cues to the grounded, posed
                    // body instead of the placeholder's fixed height.
                    if (const auto it = u3d_.find(u.id); it != u3d_.end() && it->second.drawn == frame3d_) {
                        const auto& pose = it->second;
                        lift = pose.foot.y - pose.radius;
                        if (pose.top.y > pose.foot.y) H = pose.top.y + .5f * pose.radius - lift;
                    }
                }
            }
            if (u.alive) {  // [U-396] status animations (every status that changes the body gets a visible cue)
                const float sx0 = view_.sx(du.x);
                const float rb = float(body_reach(body_by_index(u.body), u.size_pct));
                const float ph = float(std::fmod(now_s, 1.0));
                // ([U-667] a shield: effects3d's dome)
                // ([U-396] water column, haste, root: skill_cues3d)
                if (has_status(u, StatusKind::Redirect))  // crackling sparks around the hands
                    for (int k = 0; k < 4; ++k) {
                        const float a = float(now_s * 9) + float(k) * 1.57f;
                        line(r_, sx0, view_.sy_h(du.y, lift + H * 0.6f), sx0 + std::cos(a) * 22 * z, view_.sy_h(du.y, lift + H * 0.6f) + std::sin(a) * 10 * z,
                             {170, 210, 255, 230});
                    }
                if (has_status(u, StatusKind::Wet))  // drops falling off
                    for (int k = 0; k < 3; ++k) {
                        const float f = float(std::fmod(now_s * 1.2 + k * 0.33, 1.0));
                        fill_circle(r_, sx0 + float(k * 9 - 9) * z, view_.sy_h(du.y, lift + H * (1 - f)), 2 * z + 1, {120, 180, 255, std::uint8_t(220 * (1 - f))}, 6);
                    }
                if (has_status(u, StatusKind::Sleep) || has_status(u, StatusKind::Drowsy)) {  // [U-524] Z z z rising from the head (drowsy: fewer, fainter)
                    const bool deep = has_status(u, StatusKind::Sleep);
                    for (int k = 0; k < (deep ? 3 : 1); ++k) {
                        const float f = float(std::fmod(now_s * 0.7 + k * 0.33, 1.0));
                        text(r_, sx0 + (6 + 12 * f) * z, view_.sy_h(du.y, lift + H + 10 + 40 * f), "Z", {200, 210, 255, std::uint8_t((deep ? 240 : 140) * (1 - f))}, 1.f + f * 0.8f);
                    }
                }
                if (has_status(u, StatusKind::Charm))  // [U-524] hearts rising
                    for (int k = 0; k < 3; ++k) {
                        const float f = float(std::fmod(now_s * 0.9 + k * 0.33, 1.0)), hx = sx0 + float(k - 1) * 12 * z, hy = view_.sy_h(du.y, lift + H + 8 + 34 * f);
                        const Rgba c{255, 120, 190, std::uint8_t(230 * (1 - f))};
                        fill_circle(r_, hx - 2.2f * z, hy, 2.6f * z + 0.5f, c, 8), fill_circle(r_, hx + 2.2f * z, hy, 2.6f * z + 0.5f, c, 8);
                        line(r_, hx - 4.6f * z, hy + 1, hx, hy + 6 * z, c), line(r_, hx + 4.6f * z, hy + 1, hx, hy + 6 * z, c);
                    }
                if (has_status(u, StatusKind::Taunt))  // [U-524] a red mark and a rage ring
                    ground_ring(r_, view_, du.x, du.y, rb + 10 + 6 * ph, {255, 90, 50, std::uint8_t(220 * (1 - ph))}, 24);
                if (has_status(u, StatusKind::Terrify))  // [U-524] shaking dark rings
                    for (int k = 0; k < 2; ++k)
                        ground_ring(r_, view_, du.x + std::sin(float(now_s) * 31 + float(k)) * 5, du.y + std::cos(float(now_s) * 27 + float(k)) * 5, rb + 8 + float(k) * 7, {120, 40, 110, 200}, 20);
                if (has_status(u, StatusKind::Fear))  // [U-508] dark wisps circling above the head
                    for (int k = 0; k < 4; ++k) {
                        const float a = float(now_s * 4) + float(k) * 1.57f;
                        fill_circle(r_, sx0 + std::cos(a) * 16 * z, view_.sy_h(du.y, lift + H + 22) + std::sin(a) * 5 * z, 3 * z + 1, {150, 70, 210, 230}, 8);
                    }
                if (has_status(u, StatusKind::Hex) || has_status(u, StatusKind::Polymorph)) {  // [U-508] a puff of magic around the small body
                    const Rgba c = has_status(u, StatusKind::Hex) ? Rgba{130, 240, 130, 200} : Rgba{255, 170, 225, 200};
                    for (int k = 0; k < 5; ++k) {
                        const float f = float(std::fmod(now_s * 0.9 + k * 0.2, 1.0)), a = float(k) * 1.257f + float(now_s);
                        fill_circle(r_, sx0 + std::cos(a) * 18 * z, view_.sy_h(du.y, lift + 40 * f), (3 - 2 * f) * z + 1, with_alpha(c, std::uint8_t(200 * (1 - f))), 8);
                    }
                }
                if (has_status(u, StatusKind::Disarm) || has_status(u, StatusKind::Subdue)) {  // [U-508] a crossed weapon over the head
                    const float cy = view_.sy_h(du.y, lift + H + 26);
                    line(r_, sx0 - 8 * z, cy - 8 * z, sx0 + 8 * z, cy + 8 * z, {235, 90, 70, 240});
                    line(r_, sx0 + 8 * z, cy - 8 * z, sx0 - 8 * z, cy + 8 * z, {235, 90, 70, 240});
                }
                if (has_status(u, StatusKind::Break))  // [U-508] passives off: a broken ring at the feet
                    for (int k = 0; k < 4; ++k) {
                        const float a = float(k) * 1.57f + 0.3f;
                        const float x1 = du.x + std::cos(a) * (rb + 12), y1 = du.y + std::sin(a) * (rb + 12);
                        const float x2 = du.x + std::cos(a + 0.9f) * (rb + 12), y2 = du.y + std::sin(a + 0.9f) * (rb + 12);
                        line(r_, view_.sx(x1), view_.sy(y1), view_.sx(x2), view_.sy(y2), {200, 180, 120, 220});
                    }
                if (has_status(u, StatusKind::DebuffImmune))  // [U-508] a golden shell
                    fill_ellipse(r_, sx0, view_.sy_h(du.y, lift + H * 0.5f), (rb + 16) * z, (H * 0.5f + 18) * z * view_.hz + 6 * z, {255, 215, 90, std::uint8_t(60 + 25 * std::sin(now_s * 3))}, 20);
                for (const StatusAura& a : kAuras) {  // [U-622] the general status looks
                    if (!has_status(u, a.kind)) continue;
                    switch (a.style) {
                        case AuraStyle::Ring: ground_ring(r_, view_, du.x, du.y, rb + 6 + 10 * ph, with_alpha(a.colour, std::uint8_t(a.colour.a * (1 - ph))), 24); break;
                        case AuraStyle::Sign: {
                            const float cy = view_.sy_h(du.y, lift + H + 30), s = (7 + 2 * std::sin(float(now_s) * 5)) * z, t = float(now_s) * 2;
                            const float c = std::cos(t) * s, sn = std::sin(t) * s;
                            const float px[4] = {sx0 + c, sx0 - sn * 0.6f, sx0 - c, sx0 + sn * 0.6f}, py[4] = {cy, cy - s, cy, cy + s};
                            for (int k = 0; k < 4; ++k) line(r_, px[k], py[k], px[(k + 1) % 4], py[(k + 1) % 4], a.colour);
                            fill_circle(r_, sx0, cy, 2 * z + 1, a.colour, 8);
                            break;
                        }
                        case AuraStyle::Orbit:
                            for (int k = 0; k < 3; ++k) {
                                const float an = float(now_s * 3) + float(k) * 2.09f;
                                fill_circle(r_, sx0 + std::cos(an) * (rb + 6) * z, view_.sy_h(du.y, lift + H * 0.5f) + std::sin(an) * 5 * z, 2.5f * z + 1, a.colour, 8);
                            }
                            break;
                        case AuraStyle::Shell:
                            // Preserve the silhouette through the spell shield.
                            if (a.kind == StatusKind::SpellShield && kind == UnitKind::Champion) {
                                ground_ring(r_, view_, du.x, du.y, rb+12, with_alpha(a.colour,128), 36);
                                break;
                            }
                            fill_ellipse(r_, sx0, view_.sy_h(du.y, lift + H * 0.5f), (rb + 14) * z, (H * 0.5f + 16) * z * view_.hz + 6 * z,
                                         with_alpha(a.colour, std::uint8_t(a.colour.a / 3 + 20 * std::sin(now_s * 3))), 20);
                            break;
                    }
                }
                stealth_cues(net, du, lift, H, now_s);  // [sec-vision] [U-688] camouflage cues, wards, sweepers (stealth_look.cpp)
                if ((u.anim_flags & 8) && !fx_surfaces_ && set_.fx_particles > 0) {  // Optional hand cue
                    const float hx = du.x + float(u.fx) / kOne * (rb + 6), hy = du.y + float(u.fy) / kOne * (rb + 6);
                    const float pr = (5 + 2 * std::sin(float(now_s) * 9)) * z;
                    fill_circle(r_, view_.sx(hx), view_.sy_h(hy, lift + H * 0.55f), pr + 3 * z, {255, 190, 70, 90}, 10);
                    fill_circle(r_, view_.sx(hx), view_.sy_h(hy, lift + H * 0.55f), pr, {255, 235, 150, 230}, 10);
                }
                if (iso_range && me_du && u.team != me_du->u.team && UnitKind(u.kind) == UnitKind::Champion &&  // [U-614] isolated: a violet ring
                    std::ranges::none_of(draw_, [&](const DrawUnit& o) {
                        return o.u.id != u.id && o.u.alive && o.u.team == u.team && UnitKind(o.u.kind) != UnitKind::Turret && UnitKind(o.u.kind) != UnitKind::Inhibitor && UnitKind(o.u.kind) != UnitKind::Nexus &&
                               (o.x - du.x) * (o.x - du.x) + (o.y - du.y) * (o.y - du.y) <= float(iso_range) * float(iso_range);
                    }))
                    ground_ring(r_, view_, du.x, du.y, rb + 14, {190, 90, 255, 230}, 24);
                if (u.anim_flags & 16)  // [U-614] the next skill is empowered: a golden ring that turns at the feet
                    for (int k = 0; k < 6; ++k) {
                        const float an = float(now_s * 1.6) + float(k) * 1.047f;
                        ground_fill(r_, view_, du.x + std::cos(an) * (rb + 9), du.y + std::sin(an) * (rb + 9), 4, {255, 190, 60, 200}, 8);
                    }
                if (has_status(u, StatusKind::Airborne))  // dust where it was thrown up
                    ground_fill(r_, view_, du.x, du.y, rb + 10, {150, 130, 100, 70}, 18);
                // [U-399] an earthbender lifts the rock out of the ground first: it rises in front during the cast
                if (u.casting && kind == UnitKind::Champion && u.champ >= 0 &&
                    champions()[std::size_t(u.champ)].element == Element::Earth) {
                    const SubElement csub = champions()[std::size_t(u.champ)].sub;
                    const float t = float(pose_now - am.motion.cast_from), up = std::min(1.f, t / 0.35f);
                    const float rx = du.x + float(u.fx) / kOne * (rb + 22), ry = du.y + float(u.fy) / kOne * (rb + 22);
                    const Rgba rc = csub == SubElement::Lava ? Rgba{230, 110, 40, 255} : csub == SubElement::Metal ? Rgba{165, 170, 182, 255} : Rgba{125, 105, 85, 255};
                    if (t < 0.45f) ground_fill(r_, view_, rx, ry, 14 + 26 * up, {120, 100, 80, std::uint8_t(140 * (1 - up))}, 14);  // the ground breaks
                    const float rr = 10 * z * (0.6f + 0.4f * up);
                    const float ry_s = view_.sy_h(ry, -10 + (H * 0.55f + 20) * up);
                    fill_circle(r_, view_.sx(rx), ry_s, rr, rc, 10);
                    fill_circle(r_, view_.sx(rx) - rr * 0.3f, ry_s - rr * 0.3f, rr * 0.45f, mixc(rc, {255, 255, 255, 255}, 25), 8);
                }
            }
            if (kind == UnitKind::Champion || kind == UnitKind::Minion || kind == UnitKind::Monster || kind == UnitKind::Boss) {
                const float hr = (kind == UnitKind::Minion ? 9.f : 12.f) * float(u.size_pct) / 100.f;
                const float fwd = (kind == UnitKind::Boss || u.body == 4 ? 40.f : 12.f) * float(u.size_pct) / 100.f;
                const float hx = du.x + float(face.x) * fwd / kOne, hy = du.y + float(face.y) * fwd / kOne;
                const float hy_s = view_.sy_h(hy, lift + H + hr);
                // ---- placeholder animation cues, one per slot [U-226]
                const float hx_s = view_.sx(hx);
                switch (anim) {
                    case AnimSlot::Cast:  // raised hand with a glow in the element's colour
                        fill_circle(r_, hx_s + 14 * z, hy_s - 10 * z, 6 * z, with_alpha(hex(element_colour(champions()[std::size_t(std::max<int>(0, u.champ))].element)), 220), 10);
                        break;
                    case AnimSlot::Stunned:  // stars around the head
                        for (int k = 0; k < 3; ++k) {
                            const float a = float(now_s * 5) + float(k) * 2.09f;
                            fill_circle(r_, hx_s + std::cos(a) * 16 * z, hy_s - 14 * z + std::sin(a) * 4 * z, 3 * z + 1, {255, 240, 90, 255}, 6);
                        }
                        break;
                    case AnimSlot::Frozen: break;  // [final-look] (the ice prison / the golden statue: 3D crystals, skill_cues3d; a flat rectangle was drawn here)
                    case AnimSlot::Blinded:  // hands over the eyes
                        fill_rect(r_, hx_s - 12 * z, hy_s - 3 * z, 24 * z, 5 * z, {40, 40, 40, 230});
                        break;
                    case AnimSlot::Bloodbent:  // red strings pulling
                        for (int k = -1; k <= 1; ++k) line(r_, hx_s + float(k) * 8 * z, hy_s - 30 * z, hx_s + float(k) * 4 * z, hy_s, {200, 20, 40, 220});
                        break;
                    case AnimSlot::Recall:  // blue column
                        fill_rect(r_, hx_s - 18 * z, hy_s - 80 * z, 36 * z, H * z * view_.hz + 80 * z, {120, 170, 255, 70});
                        break;
                    case AnimSlot::Burning:
                        fill_circle(r_, hx_s - 8 * z, hy_s + 10 * z, 5 * z + 1, {255, 120, 30, 220}, 8);
                        break;
                    case AnimSlot::Slowed:  // heavy feet
                        ground_ring(r_, view_, du.x, du.y, 30, {120, 160, 255, 160}, 16);
                        break;
                    case AnimSlot::Silenced:
                        text(r_, hx_s - 4, hy_s - 26 * z, "...", {200, 120, 255});
                        break;
                    case AnimSlot::Emote: {
                        // [U-681] well above the model as drawn (its screen box, any camera) and over its bar and name: never on the champion
                        const auto epb = pic_box_.find(u.id);
                        const float ehy = epb != pic_box_.end() && epb->second.h > 0 ? epb->second.y - 120 + 40 * z : hy_s - 56;
                        if (u.emote >= net::kOwnEmoteSlot0 && u.emote < net::kOwnEmoteSlot0 + net::kOwnEmotes) {  // [U-414] an own emote
                            const int oi = u.emote - net::kOwnEmoteSlot0;
                            SDL_Texture* pic = nullptr;
                            if (u.id == net.my_unit) {
                                if (oi < int(my_emotes_.size())) pic = res_.texture_from_bmp(0xE0000000u + std::uint32_t(6 + oi), my_emotes_[std::size_t(oi)].png);
                            } else if (set_.show_other_emotes) {
                                if (auto it = net.own_emotes.find(u.id); it != net.own_emotes.end() && !it->second[std::size_t(oi)].first.empty())
                                    pic = res_.texture_from_bmp(u.id * 8u + std::uint32_t(oi), it->second[std::size_t(oi)].first);
                            }
                            if (pic) {
                                const float s2 = 56 * std::max(0.6f, z);
                                const SDL_FRect d{std::round(hx_s - s2 / 2), std::round(ehy - 40 * z - s2), s2, s2};
                                SDL_RenderTexture(r_, pic, nullptr, &d);
                            }
                        } else if (u.emote < std::size(kEmoteNames)) {
                            // [U-414] the emote's picture from the resource pack (emotes/<name>/emote.png; a pack can reskin it),
                            // else its name in a bubble
                            const std::string id(kEmoteNames[u.emote]);
                            if (SDL_Texture* pic = res_.texture("emotes/" + id + "/emote.png")) {
                                const float s2 = 56 * std::max(0.6f, z);
                                const SDL_FRect d{std::round(hx_s - s2 / 2), std::round(ehy - 40 * z - s2), s2, s2};
                                SDL_RenderTexture(r_, pic, nullptr, &d);
                            } else {
                                const std::string e = tr(id);
                                fill_rect(r_, hx_s - text_w(e) / 2 - 4, ehy - 40 * z - 14, text_w(e) + 8, 14, {255, 255, 255, 220});
                                text(r_, hx_s - text_w(e) / 2, ehy - 40 * z - 11, e, {20, 20, 20});
                            }
                        }
                        break;
                    }
                    default: break;
                }
            }
            if (set_.dev_mode) text(r_, view_.sx(du.x) + 12, view_.sy(du.y) - 4, anim_name(anim), {200, 255, 200, 160});  // dev: the slot name [U-198]
        }
        const auto mark = net::InnateMarker(u.pad_model);
        if (!bars_far && dir_.bars && u.alive && net::owns_mark(u.pad_model, net::kMarkRifle))
            circle(r_, view_.sx(du.x), view_.sy(du.y), 14.f, {174,222,255,220}, 24);
        if (mark == net::InnateMarker::Ruin && !bars_far && dir_.bars) {
            const float px = view_.sx(du.x), py = view_.sy(du.y);
            const Rgba ink = net.cur.me.cd_left_ms[0] ? Rgba{176,167,143} : Rgba{255,207,96};
            circle(r_, px, py, 11.f, ink, 24);
            outlined(r_, px - text_w("P")/2, py-5, "P", ink, 1);
        }
        if (!u.alive || mark == net::InnateMarker::Mimic) continue;
        const View unit_view = view_;  // [U-552]
        deferred.push_back([=, this, &net] {  // [U-389] bars / names / CC timers after every unit's cues
        view_ = unit_view;
        if (!dir_.bars || spirit_unit(u)) return;  // [U-549] ([U-710] a fountain spirit: nothing hurts it, no bar)
        // ---- bars [U-155][U-166]
        const bool is_struct = u.kind >= std::uint8_t(UnitKind::Turret) && u.kind <= std::uint8_t(UnitKind::Nexus);
        const float bw = kind == UnitKind::Champion ? 96 : is_struct ? 110 : kind == UnitKind::Boss ? 120 : 40;
        const float bh = kind == UnitKind::Champion ? 10 : is_struct ? 8 : 5;
        const float bx = view_.sx(du.x) - bw / 2;
        float by = view_.sy_h(du.y, lift + H + (view_.hz > 0 ? 30.f : 0.f)) - float(body_reach(body_by_index(u.body), u.size_pct)) * z * (view_.hz > 0 ? 0.4f : 1.f) - 18;
        {  // [U-637] over its model as drawn ([U-667] its real head); none when far away or off the screen
            if (const auto pb = pic_box_.find(u.id); pb != pic_box_.end() && pb->second.h > 0) {
                const auto& box=pb->second;
                const float space=kind==UnitKind::Champion ? std::clamp(.24f*box.h + .18f*box.w, 14.f, 52.f) : 0.f;
                by=box.y-bh-8.f-space;
            }
            if (bars_far || bx + bw < 0 || by + bh < 0 || (cam3d_.on && (bx > cam3d_.cx * 2 || by > cam3d_.cy * 2))) return;
        }
        if (mark == net::InnateMarker::Grove || mark == net::InnateMarker::Ripe ||
            mark == net::InnateMarker::Guard || mark == net::InnateMarker::Spirit) {
            const auto label = tr(mark == net::InnateMarker::Ripe ? "Release" : mark == net::InnateMarker::Grove ? "Growing" :
                                  mark == net::InnateMarker::Guard ? "Guard" : "Ice spirit");
            const Rgba ink = mark == net::InnateMarker::Ripe ? Rgba{181,245,129} : Rgba{176,219,249};
            outlined(r_, bx+(bw-text_w(label))/2, by-14, label, ink, 1);
        }
        const Rgba hc = u.team == net.my_team ? (u.id == net.my_unit ? Rgba{90, 220, 70} : Rgba{70, 160, 255})
                        : u.team == 2 ? Rgba{230, 170, 60} : Rgba{230, 60, 50};
        draw_health_bar(bx, by, bw, bh, u.hp / 100, u.hp_max / 100, u.shield, u.shield_sub, hc, kind == UnitKind::Champion || is_struct || kind == UnitKind::Boss);
        // [U-692] A gold pennant beside the bearer, clear of the last-hit marker.
        if (kind == UnitKind::Minion && u.name_id < std::size(net::kMobNames) && std::string_view(net::kMobNames[u.name_id]) == "Standard Bearer") {
            fill_rect(r_, bx - 8, by - 8, 2, bh + 8, {60, 33, 12, 255});
            fill_tri(r_, {bx - 7, by - 8}, {bx - 18, by - 5}, {bx - 7, by - 1}, {255, 210, 65, 255});
        }
        // [U-765] the last-hit marker: my next autoattack kills it (the server's list: only where the server allows it, and I want it)
        if (set_.last_hit_marker && net.last_hit_ok && kind != UnitKind::Champion && !is_struct)
            for (std::size_t i = 0; i < std::min<std::size_t>(net.cur.me.last_hit_n, std::size(net.cur.me.last_hit)); ++i)
                if (net.cur.me.last_hit[i] == u.id) {
                    const auto a = std::uint8_t(170 + 85 * std::sin(double(SDL_GetTicks()) * 0.012));
                    rect(r_, bx - 2, by - 2, bw + 4, bh + 4, {255, 215, 70, a});
                    rect(r_, bx - 3, by - 3, bw + 6, bh + 6, {255, 215, 70, std::uint8_t(a / 2)});
                    fill_tri(r_, {bx + bw / 2 - 6, by - 13}, {bx + bw / 2 + 6, by - 13}, {bx + bw / 2, by - 5}, {255, 215, 70, a});
                }
        if (kind == UnitKind::Boss || (kind == UnitKind::Monster && u.size_pct > 100)) {  // [U-364] big / epic monsters: the exact HP
            const std::string hs = std::format("{} / {}", u.hp / 100, u.hp_max / 100);
            text(r_, bx + (bw - text_w(hs, 0.7f)) / 2, by + std::max(0.f, (bh - 7) / 2), hs, {255, 255, 255}, 0.7f);  // inside the bar [U-389]
        }
        float below = by + bh + 2;
        if (kind == UnitKind::Champion && u.res_max > 0 && u.champ >= 0) {  // resource bar for every champion
            const ResourceKind rk = champions()[std::size_t(u.champ)].resource;
            const Rgba rc = resource_colour(std::uint8_t(rk), SDL_GetTicks());  // [U-268] calm flame / chaotic rage
            fill_rect(r_, bx - 1, below - 1, bw + 2, 6, {0, 0, 0, 220});
            fill_rect(r_, bx, below, bw * float(std::clamp(u.res, 0, u.res_max)) / float(u.res_max), 4, rc);
            below += 6;
        }
        if (u.id == net.my_unit && kind == UnitKind::Champion && set_.attack_timer_bar) {  // [U-765] my attack timer (always there: the rows below keep still)
            const net::NetMe& me = net.cur.me;  // the swing fills (moving now cancels it, or waits: finish the swing), the recovery empties (safe to move)
            const bool swing = me.windup_total_ms > 0;
            const float f = swing ? 1.f - float(me.windup_left_ms) / float(me.windup_total_ms)
                                  : me.recover_total_ms > 0 ? float(me.recover_left_ms) / float(me.recover_total_ms) : 0.f;
            fill_rect(r_, bx - 1, below - 1, bw + 2, 5, {0, 0, 0, 200});
            fill_rect(r_, bx, below, bw * std::clamp(f, 0.f, 1.f), 3, swing ? Rgba{255, 240, 175} : Rgba{135, 135, 150});
            below += 5;
        } else if (kind == UnitKind::Minion && u.res_max > 0 && u.res_max <= 2'000 && model_id(u) == "spirit_lotus_pond") {
            // [U-695] a Spirit Lotus Pond: its lotuses, one pip each (both teams see them, like Dota's pools)
            const int most = u.res_max / 100, have = std::clamp(u.res / 100, 0, most);
            const float pw = std::min(10.f, (bw - 2) / float(most));
            for (int i = 0; i < most; ++i)
                fill_rect(r_, bx + 1 + float(i) * pw, below, pw - 2, 5, i < have ? Rgba{255, 150, 210} : Rgba{60, 40, 55, 200});
            below += 7;
        }
        // [U-237][U-255] modifiers under the bars: sky first (gold frame), then terrain, then statuses (red frame =
        // debuff). Tags of 3 letters; what does not fit → "+N". Minions: statuses only.
        {
            std::vector<ModView> mods;
            if (kind == UnitKind::Champion && u.champ >= 0) {
                const Element el = champions()[std::size_t(u.champ)].element;
                for (ModView& m : env_modifiers(el, sky))
                    if (!m.minor) mods.push_back(std::move(m));
                const int cx = int(du.x) / kCellUnits, cy = int(du.y) / kCellUnits;
                if (Grid::in_bounds(cx, cy))
                    for (ModView& m : terrain_modifiers(net.seen.at(cx, cy), el, cx, cy)) mods.push_back(std::move(m));
            }
            status_modifiers(net::status_mask(u), mods);
            float mx = bx;
            const float chip = 26;
            for (std::size_t i = 0; i < mods.size(); ++i) {
                if (mx + chip > bx + std::max(bw, 3 * chip)) {
                    text(r_, mx + 1, below + 3, std::format("+{}", mods.size() - i), {255, 255, 255});
                    break;
                }
                const ModView& m = mods[i];
                fill_rect(r_, mx, below + 1, chip - 2, 11, mixc(m.colour, {0, 0, 0, 255}, 60));
                rect(r_, mx, below + 1, chip - 2, 11, m.environment ? Rgba{255, 210, 90} : m.debuff ? Rgba{230, 70, 70} : Rgba{80, 220, 110});
                text(r_, mx + 1, below + 3, tr(m.tag), {255, 255, 255});
                mx += chip;
            }
        }
        // [U-193] crowd-control timer above the bar, like LoL
        if (set_.cc_timers && u.cc_kind != 255 && u.cc_left_cs > 0) {
            auto& mx = cc_max_[u.id];
            auto& last = cc_last_[u.id];  // [U-389] a new CC (other kind / more time) restarts the bar
            if (u.cc_kind != last.first || u.cc_left_cs > last.second) mx = u.cc_left_cs;
            last = {u.cc_kind, u.cc_left_cs};
            mx = std::max(mx, u.cc_left_cs);
            const float f = float(u.cc_left_cs) / float(std::max<std::uint16_t>(1, mx));
            fill_rect(r_, bx, by - 9, bw, 5, {0, 0, 0, 220});
            fill_rect(r_, bx, by - 9, bw * f, 5, status_colour(u.cc_kind));
        } else {
            cc_max_.erase(u.id);
        }
        if (kind == UnitKind::Champion) {
            const auto it = net.roster.find(u.id);
            if (set_.show_names && dir_.names && it != net.roster.end()) text(r_, bx, by - 22, std::format("{} {}", u.level, player_label(it->second.name)), {240, 240, 240});
        }
        });
    }
    for (auto& f : deferred) f();
}

// ---------------------------------------------------------------- paths of me + my allies [U-203]
// [U-582] on the main map only in the developer view, or faintly while ` (the attack range key) is held; always on the minimap
void GameView::draw_paths(NetClient& net) {
    if (!set_.show_paths || chat_open_) return;
    const bool held = SDL_GetKeyboardState(nullptr)[set_.keys[std::size_t(Action::AttackRange)]];
    if (!set_.dev_mode && !held) return;
    const std::uint8_t a = set_.dev_mode ? 130 : 60;  // ` held: faint
    for (const auto& p : net.cur.paths) {
        const DrawUnit* du = nullptr;
        for (const DrawUnit& d : draw_)
            if (d.u.id == p.unit) du = &d;
        if (!du) continue;
        const Rgba c = p.unit == net.my_unit ? Rgba{255, 255, 255, a} : Rgba{110, 220, 120, std::uint8_t(a / 3)};  // allies very faint
        float px = du->x, py = du->y;
        for (int i = 0; i < p.n; ++i) {
            const float nx = float(p.pts[i][0] * kCellUnits + 16), ny = float(p.pts[i][1] * kCellUnits + 16);
            line(r_, view_.sx(px), view_.sy(py), view_.sx(nx), view_.sy(ny), c);
            px = nx;
            py = ny;
        }
        ground_ring(r_, view_, px, py, 14, c, 12);
    }
}

// ---------------------------------------------------------------- [U-333] the planned way (Shift + right click)
// A thin line from me through every point, a small ring on each (the last one bigger). For a moment after a click it is the
// clicked plan; then the server's list (it removes each point when I reach it).
void GameView::draw_plan(NetClient& net, double now_s) {
    if (now_s - plan_t_ > 0.3 + net.ping_ms / 1000.0) {
        const net::NetMe& me = net.cur.me;
        plan_.clear();
        for (int i = 0; i < me.way_n; ++i) plan_.push_back({float(me.way[i][0]), float(me.way[i][1])});
    }
    const DrawUnit* mu = me_unit();
    if (plan_.empty() || !mu || !mu->u.alive) return;
    const Rgba c{120, 255, 120, 190};
    float px = mu->x, py = mu->y;
    for (std::size_t i = 0; i < plan_.size(); ++i) {
        const auto [x, y] = plan_[i];
        line(r_, view_.sx(px), view_.sy(py), view_.sx(x), view_.sy(y), c);
        ground_ring(r_, view_, x, y, i + 1 == plan_.size() ? 14.f : 9.f, c, 16);
        px = x, py = y;
    }
}

// [U-232] the developer view: a line from each minion to the unit it attacks now (its team's colour), a small ring on that unit
void GameView::draw_minion_targets() {
    if (!set_.dev_mode) return;
    std::unordered_map<std::uint32_t, const DrawUnit*> at;
    for (const DrawUnit& d : draw_) at[d.u.id] = &d;
    for (const DrawUnit& d : draw_) {
        if (d.u.kind != std::uint8_t(UnitKind::Minion) || !d.u.alive || !d.u.target) continue;
        const auto t = at.find(d.u.target);
        if (t == at.end()) continue;
        const Rgba c = with_alpha(team_colour(d.u.team), 190);
        line(r_, view_.sx(d.x), view_.sy(d.y), view_.sx(t->second->x), view_.sy(t->second->y), c);
        ground_ring(r_, view_, t->second->x, t->second->y, 6, c, 8);
    }
}

// ---------------------------------------------------------------- [U-657][U-663] Dota-like things on the map
// Items and neutral items lying on the ground (a tied pouch / a small chest: models, the item's icon floating over it), runes (each
// its own glowing model, floating, its name when near) and couriers (the winged courier model, its team's light under it, its owner's
// name). Each has a ground part (shadow, glow: on the ground layer) and a standing part ([U-667] its 3D model: draw_pickup, statics3d).
namespace {
constexpr Rgba kRuneCol[] = {{70, 120, 255, 255}, {255, 70, 50, 255}, {255, 225, 80, 255}, {175, 120, 255, 255}, {80, 220, 90, 255},
                             {240, 100, 230, 255}, {150, 210, 255, 255}, {255, 190, 40, 255}, {60, 170, 230, 255}, {210, 170, 255, 255}};
static_assert(std::size(kRuneCol) == std::size_t(RuneKind::Count));
[[nodiscard]] bool is_rune(const net::NetPickup& p) { return p.kind == 2 && p.what >= 0 && p.what < std::int16_t(RuneKind::Count); }
}  // namespace

void GameView::draw_pickups(NetClient& net) {
    for (std::size_t i = 0; i < net.cur.pickups.size(); ++i) {
        const net::NetPickup& p = net.cur.pickups[i];
        const WorldPt g = world_pt(float(p.x), float(p.y), 0);
        if (!g.ok) continue;
        if (is_rune(p)) {  // its light on the ground
            const Rgba c = kRuneCol[std::size_t(p.what)];
            soft_disc(r_, g.x, g.y, 40 * g.s, 40 * g.s * g.flat, {c.r, c.g, c.b, 110}, true);
        } else if (p.kind <= 1) {
            fill_ellipse(r_, g.x, g.y, 18 * g.s, 18 * g.s * g.flat, {0, 0, 0, 100}, 16);
        } else if (p.kind == 4) {  // [fin-kits] a champion's own pickup: its warm light on the ground
            soft_disc(r_, g.x, g.y, 34 * g.s, 34 * g.s * g.flat, {255, 220, 120, 100}, true);
        } else if (p.kind == 5) {  // [U-690] (sec-smite) a pot / vase: its shadow
            fill_ellipse(r_, g.x, g.y, 20 * g.s, 20 * g.s * g.flat, {0, 0, 0, 90}, 14);
        } else if (p.kind == 6 && p.what > 0 && p.what < smite::kBuffCount) {  // a fallen buff: its colour on the ground
            const std::uint32_t c = smite::kBuffs[std::size_t(p.what)].colour;
            soft_disc(r_, g.x, g.y, 46 * g.s, 46 * g.s * g.flat, {std::uint8_t(c >> 16), std::uint8_t(c >> 8), std::uint8_t(c), 130}, true);
        } else if (p.kind == 8) {  // a ritual / capture site: its ring, the owner's colour, the capture's progress
            const int owner = p.extra & 3;
            const Rgba oc = owner ? team_colour(owner - 1) : Rgba{200, 210, 255, 255};
            ground_ring(r_, view_, float(p.x), float(p.y), 300, with_alpha(oc, (p.extra & 4) ? 200 : 70), 64);
            if (p.what != 0) ground_ring(r_, view_, float(p.x), float(p.y), 300.f * float(std::abs(p.what)) / 1000.f, with_alpha(team_colour(p.what < 0 ? 0 : 1), 220), 48);
        } else if (p.kind == 9) {  // a base teleporter: its team's ring
            ground_ring(r_, view_, float(p.x), float(p.y), 90, with_alpha(team_colour(p.extra), 160), 32);
        } else if (p.kind == 3) {  // a courier: its shadow and its team's light under it
            const auto it = net.roster.find(p.id);
            const Rgba tc = team_colour(it != net.roster.end() ? it->second.team : 2);
            fill_ellipse(r_, g.x, g.y, 16 * g.s, 16 * g.s * g.flat, {0, 0, 0, 80}, 12);
            ground_ring(r_, view_, float(p.x), float(p.y), 26, with_alpha(tc, 150), 20);
        } else if (p.kind == 27) {  // [U-689] [sec-epic] a Gale zone (what = radius / 10): a pale wind ring
            soft_disc(r_, g.x, g.y, float(p.what) * 10 * g.s, float(p.what) * 10 * g.s * g.flat, {200, 235, 255, 45}, true);
            ground_ring(r_, view_, float(p.x), float(p.y), float(p.what) * 10, {220, 245, 255, 150}, 40);
        } else if (p.kind == 28) {  // a Tide Shrine (what = radius / 10): its team's water ring
            soft_disc(r_, g.x, g.y, float(p.what) * 10 * g.s, float(p.what) * 10 * g.s * g.flat, {80, 170, 255, 40}, true);
            ground_ring(r_, view_, float(p.x), float(p.y), float(p.what) * 10, with_alpha(team_colour(p.extra), 170), 40);
        } else if (p.kind >= 20 && p.kind <= 26) {  // the other objective things: their light on the ground
            static constexpr Rgba kGlow[] = {{110, 230, 210, 110}, {230, 40, 70, 90}, {255, 120, 30, 110}, {255, 210, 90, 80}, {150, 220, 255, 80},
                                             {255, 150, 60, 80}, {130, 150, 255, 120}};
            soft_disc(r_, g.x, g.y, 34 * g.s, 34 * g.s * g.flat, kGlow[p.kind - 20], true);
        }
    }
    // [U-689] [sec-epic] the dragon pit's insignia: the next drake's colour on the ground of the pit while it waits
    if (net.cur.objectives.on && net.cur.objectives.next_drake < 6)
        for (const net::NetCamp& c : net.cur.camps)
            if (c.epic == 2 + int(ObjKind::Drake) && c.respawn_s > 0) {
                static constexpr Rgba kKind[] = {{255, 110, 40, 120}, {60, 150, 255, 120}, {165, 130, 90, 120}, {200, 240, 255, 120}, {130, 140, 255, 120}, {100, 200, 90, 120}};
                const Rgba k = kKind[net.cur.objectives.next_drake];
                const float wx = float(c.x * kCellUnits + 16), wy = float(c.y * kCellUnits + 16);
                if (const WorldPt g = world_pt(wx, wy, 0); g.ok) soft_disc(r_, g.x, g.y, 140 * g.s, 140 * g.s * g.flat, with_alpha(k, 70), true);
                ground_ring(r_, view_, wx, wy, 150, k, 48);
                ground_ring(r_, view_, wx, wy, 120, with_alpha(k, 80), 48);
            }
}

void GameView::draw_pickup(NetClient& net, std::size_t i, double now_s, Rgba light) {
    if (i >= net.cur.pickups.size()) return;
    const net::NetPickup& p = net.cur.pickups[i];
    const float x = float(p.x), y = float(p.y), bob = 6.f * float(std::sin(now_s * 3 + p.id));
    const float near_k = cam3d_.on ? std::clamp(1.f - (std::hypot(x - cam3d_.ex, y - cam3d_.ey) - 1200.f) / 600.f, 0.f, 1.f) : view_.zoom > 0.5f ? 1.f : 0.f;  // names only near
    if (is_rune(p)) {
        const Rgba c = kRuneCol[std::size_t(p.what)];
        if (const WorldPt t = world_pt(x, y, 56 + bob); t.ok) soft_disc(r_, t.x, t.y, 40 * t.s, 40 * t.s, {c.r, c.g, c.b, 90}, true);  // its glow (light)
        const SDL_FRect box = stand3d(model3d(std::format("rune_{}", p.what)), Ph::Crystal, {0.7f, 0.7f, 0.7f}, x, y, 26 + bob, 0, 0, 1.7f, light);  // [U-667] (it always shows its face)
        if (near_k > 0 && box.w > 0) {
            const std::string n = tr(kRuneNames[std::size_t(p.what)]);
            text(r_, box.x + box.w / 2 - text_w(n) / 2, box.y - 14, n, with_alpha(c, std::uint8_t(255 * near_k)));
        }
    } else if (p.kind == 5) {  // [U-690] (sec-smite) a pot / vase / crate / bandit stash: walk into it or hit it with a skill
        const auto [fx, fy] = cell_turn(int(p.id % 977), int(p.id / 977 % 977));
        stand3d(model3d(std::string(smite::kProps[std::size_t(std::clamp<int>(p.what, 0, smite::kPropKinds - 1))].model)), Ph::Box, {0.5f, 0.6f, 0.5f}, x, y, 0, fx, fy, 1.5f, light);
    } else if (p.kind == 6 && p.what > 0 && p.what < smite::kBuffCount) {  // a fallen buff: a floating orb of its colour
        const smite::BuffDef& b = smite::kBuffs[std::size_t(p.what)];
        const Rgba c{std::uint8_t(b.colour >> 16), std::uint8_t(b.colour >> 8), std::uint8_t(b.colour), 255};
        if (const WorldPt t = world_pt(x, y, 50 + bob); t.ok) {
            soft_disc(r_, t.x, t.y, 30 * t.s, 30 * t.s, {c.r, c.g, c.b, 200}, true);
            if (near_k > 0) text(r_, t.x - text_w(tr(b.name)) / 2, t.y - 34 * t.s - 14, tr(b.name), with_alpha(c, std::uint8_t(255 * near_k)));
        }
    } else if (p.kind == 8) {  // a ritual / capture site: the moon shrine
        stand3d(model3d("smite_ritual_site"), Ph::Crystal, {2.f, 1.f, 2.f}, x, y, 0, 0, 0, 1.6f, light, "idle", now_s);
    } else if (p.kind == 9) {  // a base teleporter
        stand3d(model3d("smite_teleporter"), Ph::Crystal, {1.5f, 2.f, 1.5f}, x, y, 0, 0, 0, 1.6f, light, "idle", now_s);
    } else if (p.kind == 0 && held_item_visible(p.what) && kItems[std::size_t(p.what)].name == "Rune-Fire Charge") {  // the flame seer's bomb
        stand3d(model3d("rune_fire_charge"), Ph::Crystal, {0.6f, 0.6f, 0.6f}, x, y, 10 + bob * 0.5f, 0, 0, 1.4f, light);
        if (const WorldPt t = world_pt(x, y, 60 + bob); t.ok && near_k > 0) text(r_, t.x - text_w(tr("Rune-Fire Charge")) / 2, t.y - 16, tr("Rune-Fire Charge"), {255, 170, 90, std::uint8_t(255 * near_k)});
    } else if (p.kind == 0 || p.kind == 1) {  // an item on the ground: the pouch (a neutral item: the chest), its icon floating over it
        const auto [fx, fy] = cell_turn(int(p.id % 977), int(p.id / 977 % 977));
        stand3d(model3d(p.kind == 0 ? "item_pouch" : "item_chest"), Ph::Box, {0.5f, 0.4f, 0.5f}, x, y, 0, fx, fy, 1.5f, light);  // [U-667]
        const WorldPt t = world_pt(x, y, 62 + bob * 0.5f);
        if (!t.ok) return;
        const float sz = std::clamp(30 * t.s, 14.f, 64.f), ix = t.x - sz / 2, iy = t.y - sz;
        if (p.kind == 0 && held_item_visible(p.what)) {
            draw_item_icon(r_, p.what, ix, iy, sz);
        } else if (p.kind == 1 && p.what >= 0 && std::size_t(p.what) < neutral_items().size()) {
            const auto& neutral = neutral_items()[std::size_t(p.what)];
            if (!(allowed_features() & kFeatNeutralItems) || !item_allowed(neutral.item)) return;
            if (SDL_Texture* tex = res_.item_icon(neutral.item.name)) {
                const SDL_FRect dst{ix, iy, sz, sz};
                SDL_RenderTexture(r_, tex, nullptr, &dst);
            } else if (neutral.mint) {  // [U-693] a brass seal with a square jade centre
                fill_circle(r_, ix + sz / 2, iy + sz / 2, sz * 0.50f, {72, 43, 9, 255}, 16);
                fill_circle(r_, ix + sz / 2, iy + sz / 2, sz * 0.43f, {255, 207, 89, 255}, 16);
                fill_rect(r_, ix + sz * 0.33f, iy + sz * 0.33f, sz * 0.34f, sz * 0.34f, {19, 85, 68, 255});
            } else {
                fill_rect(r_, ix, iy, sz, sz, {70, 120, 60, 255});
            }
            rect(r_, ix, iy, sz, sz, {150, 230, 120});  // a neutral item: a green frame
        }
    } else if (p.kind == 4) {  // [fin-kits] a champion's own pickup (a chime): floating and glowing; walking over it takes it
        if (const WorldPt t = world_pt(x, y, 50 + bob); t.ok) soft_disc(r_, t.x, t.y, 34 * t.s, 34 * t.s, {255, 220, 120, 90}, true);
        const SDL_FRect box = stand3d(model3d("spirit_chime"), Ph::Crystal, {0.5f, 0.6f, 0.5f}, x, y, 30 + bob, 0, 0, 1.4f, light, "idle", now_s);
        if (near_k > 0 && box.w > 0) {
            const std::string n = tr("Spirit Chime");
            text(r_, box.x + box.w / 2 - text_w(n) / 2, box.y - 14, n, {255, 225, 140, std::uint8_t(230 * near_k)});
        }
    } else if (p.kind >= 20 && p.kind <= 28 && p.kind != 27) {  // [U-689] [sec-epic] the objectives' things (models: tools/art/epic_models.py)
        static constexpr const char* kModel[] = {"spirit_eye", "bloodlotus", "ember_cinder", "honeyfruit", "scryer_bloom", "blast_cone", "spirit_gate", "", "tide_shrine"};
        static constexpr const char* kName[] = {"Spirit Eye", "Bloodlotus", "Ember Cinder", "Honeyfruit", "Scryer's Bloom", "Blast Cone", "Spirit Gate", "", "Tide Shrine"};
        const int k = p.kind - 20;
        const bool bud = p.kind == 21 && p.extra < 2;  // a rose still growing
        const float size = p.kind == 21 ? (bud ? 0.5f : p.what >= 3 ? 1.5f : 1.0f) : p.kind == 26 || p.kind == 28 ? 1.6f : 1.0f;
        const float lift = p.kind == 20 || p.kind == 22 ? 24 + bob : 0;
        const SDL_FRect box = stand3d(model3d(kModel[k]), Ph::Crystal, {0.5f, 0.6f, 0.5f}, x, y, lift, 0, 0, size, light, "idle", now_s);
        if (near_k > 0 && box.w > 0 && !bud) {
            const std::string n = p.kind == 21 && p.what >= 3 ? tr("Great Bloodlotus") : tr(kName[k]);
            text(r_, box.x + box.w / 2 - text_w(n) / 2, box.y - 14, n, {255, 235, 190, std::uint8_t(230 * near_k)});
        }
    } else if (p.kind == 3) {  // a courier: flying, its wings beating (it flies on while it brings / goes home)
        const auto it = net.roster.find(p.id);
        auto& [last, face] = courier_face_[p.id];
        if (const float dx = x - last.first, dy = y - last.second; dx * dx + dy * dy > 18.f * 18.f) face = {dx, dy}, last = {x, y};
        const SDL_FRect box = stand3d(model3d("courier"), Ph::Body, {1, 0.7f, 1}, x, y, 110 + bob, face.first, face.second, 1.3f, light, p.extra / 16 ? "walk" : "idle", now_s);  // [U-667]
        if (near_k > 0 && box.w > 0 && it != net.roster.end() && p.id == net.my_unit) {  // (only mine is named: they wait together at home)
            const std::string n = trf("{}'s courier", it->second.name);
            text(r_, box.x + box.w / 2 - text_w(n) / 2, box.y - 14, n, {230, 230, 230, std::uint8_t(220 * near_k)});
        }
    }
}

const net::NetPickup* GameView::pickup_at(const NetClient& net, float wx, float wy) const {
    const net::NetPickup* best = nullptr;
    float bd = 90.f;  // units around the click
    for (const net::NetPickup& p : net.cur.pickups)
        if (const float d = std::hypot(float(p.x) - wx, float(p.y) - wy); p.kind <= 2 && d < bd) bd = d, best = &p;
    return best;
}

// [U-407][U-663] travel companions: where each glides to, its call, its shadow on the ground layer ([U-667] its 3D model companion_<name>:
// draw_companion, statics3d); the rider stands on its back while it carries them home
void GameView::draw_companions(double now_s) {
    struct KeepPrev {  // the owners seen this frame become "seen before" for the next frame
        GameView& g;
        ~KeepPrev() {
            g.comp_prev_.clear();
            for (const auto& c : g.comp_draw_) g.comp_prev_.push_back(c.owner);
        }
    } keep{*this};
    for (std::size_t i = 0; i < comp_draw_.size(); ++i) {
        const net::NetCompanion& c = comp_draw_[i];
        // [U-543] snapshots come less often than frames: it glides between them instead of hopping, and it is not fooled by still frames
        auto [sm, new_sm] = companion_smooth_.try_emplace(c.owner, std::pair<float, float>{float(c.x), float(c.y)});
        const float far2 = (float(c.x) - sm->second.first) * (float(c.x) - sm->second.first) + (float(c.y) - sm->second.second) * (float(c.y) - sm->second.second);
        const float follow = far2 > 900.f * 900.f ? 1.f : 1.f - float(std::exp(-frame_ms_ / 70.0));  // (a jump: at once) [U-597] the same at every frame rate
        sm->second.first += (float(c.x) - sm->second.first) * follow, sm->second.second += (float(c.y) - sm->second.second) * follow;
        if (c.kind == net::kSkillCompanion) continue;
        const CompanionKind k = CompanionKind(std::min<int>(c.kind, int(CompanionKind::Count) - 1));
        if (std::ranges::find(comp_prev_, c.owner) == comp_prev_.end())  // [U-407] its call when it shows up (sounds/companion_<kind>.wav)
            audio_.play(res_.sound(std::format("companion_{}", int(k))), SoundCat::Effects, 0.8f);
        // [U-389] the facing changes only when it really moved (it stood still = keep the last direction)
        auto [lx, fresh] = companion_last_x_.try_emplace(c.owner, float(c.x));
        auto [ly, fresh2] = companion_last_y_.try_emplace(c.owner, float(c.y));
        const float ddx = float(c.x) - lx->second, ddy = float(c.y) - ly->second;
        if (ddx * ddx + ddy * ddy > 18.f * 18.f) companion_face_[c.owner] = {ddx, ddy}, lx->second = float(c.x), ly->second = float(c.y);  // (a real step, not a wobble)
        if (ddx != 0 || ddy != 0) companion_moved_[c.owner] = now_s;
        const bool flies = k == CompanionKind::SkyBison || k == CompanionKind::Dragon;
        ground_fill(r_, view_, sm->second.first, sm->second.second, flies ? 60.f : 40.f, {0, 0, 0, 70}, 18);  // shadow
    }
}

void GameView::draw_companion(std::size_t i, double now_s, Rgba light) {
    if (i >= comp_draw_.size()) return;
    const net::NetCompanion& c = comp_draw_[i];
    if (c.kind == net::kSkillCompanion) return;
    const auto sm = companion_smooth_.find(c.owner);
    if (sm == companion_smooth_.end()) return;
    const float wx = sm->second.first, wy = sm->second.second;
    const CompanionKind k = CompanionKind(std::min<int>(c.kind, int(CompanionKind::Count) - 1));
    static const char* kModel[] = {"companion_sky_bison", "companion_polar_bear_dog", "companion_monkey_cat", "companion_shirshu",
                                   "companion_badgermole", "companion_dragon", "companion_rhino_lizard", "companion_running_lizard", "companion_deer_cat"};
    const bool flies = k == CompanionKind::SkyBison || k == CompanionKind::Dragon;
    const auto face = companion_face_[c.owner];
    const double moved = companion_moved_[c.owner];
    const float h = (flies ? 70.f : 0.f) + float(std::sin(now_s * 10)) * 3;
    const char* an = c.carrying || now_s - moved < 0.25 ? "walk" : "idle";
    const SDL_FRect box = stand3d(model3d(kModel[std::size_t(k)]), Ph::Body, {1.4f, 1.6f, 3}, wx, wy, h, face.first, face.second, 1, light, an, now_s);  // [U-663][U-667]
    if (!c.carrying && box.w > 0) {  // coming: the name over it
        const std::string n = tr(kCompanionNames[std::size_t(k)]);
        text(r_, box.x + box.w / 2 - text_w(n, 0.8f) / 2, box.y - 12, n, {230, 230, 230}, 0.8f);
    }
}

void GameView::draw_pings(NetClient& net) {
    const double now_ms = std::max(double(net.cur.now_ms), (play_s_ + 0.1) * 1000.0);  // [U-597] the steady clock: the rings grow every frame
    for (const auto& p : net.cur.pings) {
        const float age = float(now_ms - double(p.ms)) / 1000.f;
        if (age > 4.5f) continue;
        static constexpr Rgba kPingCol[] = {{120, 220, 255}, {255, 70, 70}, {255, 220, 60}, {90, 220, 120}, {255, 150, 60}, {200, 120, 255}};
        const Rgba c = kPingCol[std::min<int>(p.kind, 5)];
        const std::uint8_t a = std::uint8_t(std::clamp(255.f * (1 - age / 4.5f), 0.f, 255.f));
        ground_ring(r_, view_, float(p.x), float(p.y), 30 + 40 * std::fmod(age, 1.f), with_alpha(c, a), 24);
        const std::string name = tr(kPingNames[std::min<int>(p.kind, 5)]);
        outlined(r_, view_.sx(float(p.x)) - text_w(name) / 2, view_.sy(float(p.y)) - 30, name, with_alpha(c, a), 1);
        // sound + chat line once [U-201]
        const auto key = std::pair{p.from, p.ms};
        if (std::ranges::find(pings_seen_, key) == pings_seen_.end()) {
            pings_seen_.push_back(key);
            if (pings_seen_.size() > 64) pings_seen_.erase(pings_seen_.begin());
            audio_.play(res_.sound(std::format("ping_{}", p.kind)), SoundCat::Ui, 0.9f);
        }
    }
}

// ---------------------------------------------------------------- sense waves [U-141..U-143][U-151]
void GameView::draw_waves(NetClient& net, double now_s) {
    const float z = view_.zoom;
    for (const LocalWave& lw : net.waves) {
        const float t = float(now_s - lw.born);
        const float sx = view_.sx(float(lw.w.x)), sy = view_.sy(float(lw.w.y));
        const std::uint8_t a = std::uint8_t(std::clamp(220.f * (1.f - t / 1.5f), 0.f, 220.f));
        switch (WaveKind(lw.w.kind)) {
            case WaveKind::Seismic:
                for (int k = 0; k < 3; ++k) ground_ring(r_, view_, float(lw.w.x), float(lw.w.y), 20 + 90 * t + 18 * float(k), {200, 150, 80, a}, 28);
                break;
            case WaveKind::SeismicBending: {
                const float s = (20 + 70 * t) * z;
                rect(r_, sx - s, sy - s * view_.gy, 2 * s, 2 * s * view_.gy, {230, 200, 110, a});
                break;
            }
            case WaveKind::Heat:
                for (int k = 0; k < 2; ++k) ground_ring(r_, view_, float(lw.w.x), float(lw.w.y), 10 + 70 * t + 22 * float(k), {255, 120, 40, a}, 24);
                break;
            case WaveKind::Sound:
                for (int k = 0; k < 2; ++k) ground_ring(r_, view_, float(lw.w.x), float(lw.w.y), 12 + 50 * t + 14 * float(k), {220, 220, 230, std::uint8_t(a * 2 / 3)}, 20);
                break;
            case WaveKind::SoundLoud:
                for (int k = 0; k < 3; ++k) ground_ring(r_, view_, float(lw.w.x), float(lw.w.y), 20 + 110 * t + 20 * float(k), {255, 250, 200, a}, 28);
                break;
            case WaveKind::Wind: {
                const float fl = view_.flip ? -1.f : 1.f;
                const float dx = fl * float(lw.w.dx) / kOne, dy = fl * view_.gy * float(lw.w.dy) / kOne;
                for (int k = -3; k <= 3; ++k) {
                    const float ang = std::atan2(dy, dx) + float(k) * 0.25f;
                    const float rr = (30 + 60 * t) * z;
                    line(r_, sx + std::cos(ang) * rr, sy + std::sin(ang) * rr, sx + std::cos(ang) * (rr + 8), sy + std::sin(ang) * (rr + 8), {240, 250, 255, a});
                }
                break;
            }
        }
    }
}

// ---------------------------------------------------------------- damage numbers [U-192][U-221..U-223]
void GameView::draw_hits(NetClient& net, double now_s) {
    if (!set_.damage_numbers) return;
    for (const LocalHit& lh : net.hits) {
        const float t = float(now_s - lh.born);
        const DrawUnit* dst = nullptr;
        const DrawUnit* src = nullptr;
        for (const DrawUnit& du : draw_) {
            if (du.u.id == lh.h.dst) dst = &du;
            if (du.u.id == lh.h.src) src = &du;
        }
        if (!dst) continue;
        if (cam3d_.on) {  // [U-552]
            const WorldPt hp = cam3d_.project(dst->x, dst->y, 0);
            if (!hp.ok) continue;
            view_.cx = dst->x, view_.cy = dst->y, view_.zoom = hp.s, view_.sw = hp.x * 2, view_.sh = hp.y * 2;
        }
        float dx = view_.sx(dst->x), dy = view_.sy_h(dst->y, 70);
        const auto box = pic_box_.find(dst->u.id);  // [U-633] the picture as drawn: the hit lands on it, the numbers rise from its top
        if (set_.dev_mode && lh.h.is_auto && src && t < 0.18f) {  // [U-545][U-570] the developer view: a line from the attacker, a white dot
            const float sx2 = view_.sx(src->x), sy2 = view_.sy_h(src->y, 50);
            for (int k = -1; k <= 1; ++k) line(r_, sx2 + float(k), sy2, dx + float(k), dy, {255, 255, 255, 220});
            fill_circle(r_, dx, dy, 10.f * (1 - t * 4), {255, 255, 255, 180}, 12);
        }
        if (box != pic_box_.end() && !set_.dev_mode) dx = box->second.x + box->second.w / 2, dy = box->second.y + 20;  // (numbers: above the head)
        const bool mine = lh.h.src == net.my_unit, on_me = lh.h.dst == net.my_unit;
        if (!mine && !on_me && dst->u.kind == std::uint8_t(UnitKind::Minion)) continue;  // keep the screen clean
        const int popup = (lh.h.pad >> 8) & 0x07;  // [U-734] the skill's own look of its numbers (kPopupNames: 1 small, 2 big, 3 quiet, 4 none)
        if (popup == 4) continue;
        // big hits are flashier (bigger, bounce) — NOT crits [U-221]
        const bool big = lh.h.amount * 4 >= dst->u.hp_max / 100 || lh.h.amount >= 300 || popup == 2;
        const bool sweet = (lh.h.pad & 1) != 0;
        Rgba c = damage_colour(lh.h);
        if (on_me) c = mixc(c, {255, 60, 60, 255}, 40);
        const std::uint8_t al = std::uint8_t(std::clamp(255.f * (1.f - t / 0.9f), 0.f, 255.f));
        const bool dot = (lh.h.pad & 4) != 0;  // [U-254] damage over time (burn): small, drifts right, no bounce
        const float scale = (dot ? (mine || on_me ? 1.4f : 1.1f) : (big ? 3.f : mine || on_me ? 2.f : 1.5f) * (t < 0.08f ? 1.3f : 1.f)) * (popup == 1 ? 0.7f : 1.f);
        const float side = dot ? 26.f + 30.f * t : float(int(lh.h.dst + lh.h.amount) % 9 - 4) * 4 * t * 10;
        const bool crit = (lh.h.pad & 8) != 0;  // [U-463] crits: bigger, "!!"
        if ((lh.h.pad & kHitMix) || popup == 3) {  // [U-716] a combined ability's hit (kHitMix; [U-734] or popup Quiet): quiet and see-through, smaller than a crit, a short life, rising gently
            if (t > 0.7f) continue;
            net::NetHit own = lh.h;  // (in its element's colour even when it crits: the crit red stays the crits' own)
            own.pad = std::int16_t(own.pad & ~8);
            const std::string ms = std::format("{}{}", lh.h.amount, crit ? "!" : "");
            const float msc = (mine || on_me ? 1.45f : 1.15f) * (crit ? 1.15f : 1.f), mw = text_w(ms, msc) + 12 * msc;
            float mx = dx + side * 0.4f, my = dy - 26 - 34 * t;
            if (box != pic_box_.end() && !set_.dev_mode) {  // [U-723] beside the body it hit (the side no other body is on), not over the fight
                const SDL_FRect& b = box->second;
                const auto clear = [&](float cx) {
                    for (const auto& [id, o] : pic_box_)
                        if (id != lh.h.dst && cx - mw / 2 < o.x + o.w && o.x < cx + mw / 2 && my < o.y + o.h && o.y - 30 < my + 20) return false;
                    return true;
                };
                const float r = b.x + b.w + 4 + mw / 2, l = b.x - 4 - mw / 2;
                mx = clear(r) || !clear(l) ? r : l, my = b.y + std::min(b.h * 0.25f, 30.f) - 24 * t;
            }
            mix_tag(mx, my, ms, on_me ? mixc(damage_colour(own), {255, 60, 60, 255}, 40) : damage_colour(own), msc, std::uint8_t(std::clamp(190.f * (1.f - t / 0.7f), 0.f, 190.f)));
            continue;
        }
        const std::string s = crit ? std::format("{}!!", lh.h.amount) : sweet ? std::format("{}!", lh.h.amount) : std::format("{}", lh.h.amount);
        if (crit) {
            outlined(r_, dx - text_w(s, scale * 1.3f) / 2 + side, dy - 30 - 60 * t + 40 * t * t, s, with_alpha(c, al), scale * 1.3f);
            continue;
        }
        outlined(r_, dx - text_w(s, scale) / 2 + side, dy - 30 - 60 * t + 40 * t * t, s, with_alpha(c, al), scale);
    }
}

// [U-538] [U-726] an effect as its look is drawn: the look script on top of its hitbox (the skill's own look keys at the hitbox's phase,
// how big it looks: [U-763] its cast stage's own size); none = the hitbox itself; the developer view shows the real size
net::NetFx GameView::look_script_of(const net::NetFx& f, const net::NetFxPoly* poly) const {
    if (const SkillDef* d = set_.dev_mode ? nullptr : fx_def(f))
        if (const SkillDef::Visual v = fx_look(*d, f); d->look_nkeys || v.size_pct != 100) return net::with_script(f, look_script(net::fx_script(f, poly), *d, v));
    return f;
}

// [U-639] a transformation's entrance: a ring as wide as its reach flashing out on the ground
void GameView::draw_fx_marks(double now_s) {
    std::erase_if(fx_marks_, [&](const FxMark& m) { return now_s - m.t0 > m.dur; });
    for (const FxMark& m : fx_marks_) {
        const float q = float((now_s - m.t0) / m.dur);
        const Rgba c = hex(m.col);
        ground_ring(r_, view_, m.x, m.y, m.r * (0.6f + 0.9f * q), with_alpha(mixc(c, {255, 255, 255, 255}, 45), std::uint8_t(230 * (1 - q))), 32);
        ground_fill(r_, view_, m.x, m.y, m.r * (0.5f + 0.5f * q), with_alpha(c, std::uint8_t(90 * (1 - q))), 20);
    }
}

// [U-456] a chain: a line from the caster to the target, the circle it must leave, and how long it has left
void GameView::draw_tethers(NetClient& net, double /*now_s*/) {
    {  // [U-525] a new grapple: its sound
        int lines = 0;
        for (const net::NetTether& t : net.cur.tethers) lines += t.radius == 0;
        if (lines > tether_lines_) audio_.play(res_.sound("world/grapple"), SoundCat::Effects, 0.7f);
        tether_lines_ = lines;
    }
    for (const net::NetTether& t : net.cur.tethers) {
        Rgba c = t.team == net.my_team ? Rgba{120, 190, 255, 255} : Rgba{255, 90, 70, 255};
        const float q = t.total_ms > 0 ? std::clamp(float(t.left_ms) / float(t.total_ms), 0.f, 1.f) : 0.f;
        if (t.radius == 0) continue;  // [U-524] a grapple ([U-667] its line: effects3d's chain)
        ground_ring(r_, view_, float(t.ax), float(t.ay), float(t.radius), with_alpha(c, 200), 64);
        ground_fill(r_, view_, float(t.ax), float(t.ay), float(t.radius) * (1 - q), with_alpha(c, 45), 48);  // fills up until it pulls
        const std::string s = std::format("{:.1f}", std::max(0, t.left_ms) / 1000.0);  // ([U-667] its links: effects3d's chain)
        outlined(r_, view_.sx(float(t.dx)) - text_w(s) / 2, view_.sy(float(t.dy)) - 30, s, c, 1);
    }
}

// ---------------------------------------------------------------- [U-667] the ground layer: what lies on the ground (draw_world3d lays it on
// the 3D ground: the classic view's own pixels, the turning cameras' from above around where they look)
void GameView::draw_world(NetClient& net, double now_s) {
    {  // [U-149][U-617] the shop range around my shop building
        const auto [sx, sy] = shop_point(Team(net.my_team));
        ground_fill(r_, view_, float(sx), float(sy), float(kShopRange), {255, 215, 90, 28}, 96);
        ground_ring(r_, view_, float(sx), float(sy), float(kShopRange), {255, 215, 90, 170}, 96);
    }
    for (int i = 2; i < shop_count(); ++i) {  // [U-657] the ring of every secret shop (Dota-like) ([U-695] a side shop's: gold)
        const auto [x, y] = shop_at(i);
        ground_ring(r_, view_, x, y, float(kSecretShopRange), i >= side_shop_from() ? Rgba{255, 215, 90, 110} : Rgba{190, 130, 255, 110}, 64);
    }
    for (const DrawUnit& du : draw_)  // enemy turret ranges, for my safety
        if (set_.dev_mode && du.u.alive && du.u.kind == std::uint8_t(UnitKind::Turret) && du.u.team != net.my_team)  // [U-576] developer view only
            ground_ring(r_, view_, du.x, du.y, 680 + 75, {255, 80, 60, 70}, 64);
    terrain_begin(net);  // [U-438][U-443] the damaged wall cells, the segments' cells (statics3d)
    if (dir_.clouds) draw_clouds(net);
    draw_fx_marks(now_s);
    // skills [U-131]: the effects themselves are 3D (effects3d)
    if (SDL_getenv("EM_FX_SHOWCASE")) {  // (a sheet of every element and kind around the camera: to look at the Realistic look without a match)
        static const SubElement kS[] = {SubElement::Water, SubElement::Ice, SubElement::Fire, SubElement::BlueFire, SubElement::Earth, SubElement::Air, SubElement::Lightning, SubElement::Lava};
        static const FxKind kK[] = {FxKind::Burst, FxKind::Bolt, FxKind::Field};
        std::uint32_t id = 900'000;
        for (int a = 0; a < 8; ++a)
            for (int b = 0; b < 4; ++b) {
                net::NetFx f{};
                ++id;
                f.id = id + std::uint32_t(now_s / 1.6) * 64, f.seed = id;  // (again and again, so a burst is seen)
                f.sub = std::uint8_t(kS[a]), f.kind = std::uint8_t(b == 3 ? FxKind::Field : kK[b]);
                f.x = std::int32_t(view_.cx + (float(a) - 3.5f) * 250), f.y = std::int32_t(view_.cy + (float(b) - 1.5f) * 250);
                f.radius = b == 1 ? 26 : 95, f.width = 52, f.length = 300, f.dx = 32'000, f.dy = 0, f.armed = true, f.life = 90, f.vchamp = -1;
                f.geo = b == 3 ? std::uint8_t(Geo::Ring) : std::uint8_t(Geo::Auto), f.inner = b == 3 ? 50 : 0;
                if (kS[a] == SubElement::Earth && b == 2) f.vpad = 25;  // [U-561] Ground Twist in the sheet
                if (kS[a] == SubElement::Air && b == 1) f.kind = std::uint8_t(FxKind::Wave), f.width = 720;  // [U-566] Gale Wall in the sheet
                fx_draw_.push_back(f);
            }
        if (net.mixes.empty()) {  // [U-640] the labels of skills that met, above the sheet: a combination, a unique outcome, an enemy clash
            const int kyren = int(std::ranges::find_if(champions(), [](const ChampionDef& c) { return c.avatar && !c.dark; }) - champions().begin());
            const net::NetMix kM[] = {{0, 0, 0, 0, 3, 3, 2, std::uint8_t(MixFx::Firestorm), 0, -1}, {0, 0, 0, 0, 8, 0, 2, std::uint8_t(MixFx::Steam), 0, -1},
                                      {0, 0, 0, 1, 0, 3, 2, 0, 0, ChampId(kyren)}, {0, 0, 0, 2, 0, 0, 34, 0, 0, -1}};
            for (int k = 0; k < 4; ++k) {
                net::NetMix m = kM[k];
                m.x = std::int32_t(view_.cx + (float(k) - 1.5f) * 420), m.y = std::int32_t(view_.cy - 330);
                net.mixes.push_back({m, now_s - 0.4});
            }
        }
        net::NetFx bolt{};  // [U-562] a natural strike, below the sheet
        bolt.id = 899'000 + std::uint32_t(now_s / 0.3), bolt.seed = 7, bolt.kind = std::uint8_t(FxKind::Burst), bolt.sub = std::uint8_t(SubElement::Lightning), bolt.team = std::uint8_t(Team::Neutral);
        bolt.x = std::int32_t(view_.cx + 500), bolt.y = std::int32_t(view_.cy + 125), bolt.radius = 120, bolt.dx = 20'000, bolt.dy = -9'000, bolt.armed = true, bolt.life = 90, bolt.vchamp = -1;
        fx_draw_.push_back(bolt);
        for (int a = 0; a < 8; a += 2) {  // [U-726] cones from a caster, below the sheet: their look lies on the cone, not at the caster
            net::NetFx c = bolt;
            c.id = 896'000 + std::uint32_t(a) + std::uint32_t(now_s / 1.6) * 64, c.seed = 11u + std::uint32_t(a), c.kind = std::uint8_t(FxKind::Cone), c.sub = std::uint8_t(kS[a]);
            c.team = 0, c.x = std::int32_t(view_.cx + (float(a) - 3.5f) * 250 - 100), c.y = std::int32_t(view_.cy + 560), c.radius = 0, c.width = 180, c.length = 230;
            c.dx = 32'000, c.dy = 0;
            fx_draw_.push_back(c);
        }
        net::NetFx rock = bolt;  // [U-638] an eruption's rock in the air (from the nearest crater) onto its marked ring
        rock.id = 897'000, rock.sub = std::uint8_t(SubElement::Lava), rock.armed = false, rock.life = std::uint8_t(int(now_s * 90) % 256);
        rock.x = std::int32_t(view_.cx - 500), rock.y = std::int32_t(view_.cy + 300), rock.radius = std::int16_t(elements::kEruptionRockRadius);
        fx_draw_.push_back(rock);
        for (int q = 0; q < 3; ++q) {  // [U-614] a barrier, a controlled ball, a thing falling onto its landing ring
            net::NetFx o{};
            o.id = 898'000 + std::uint32_t(q), o.seed = 5u + std::uint32_t(q), o.vchamp = -1, o.armed = q != 2, o.dx = 0, o.dy = 32'000;
            o.kind = std::uint8_t(q == 0 ? FxKind::Barrier : q == 1 ? FxKind::Orb : FxKind::Dropped);
            o.sub = std::uint8_t(q == 0 ? SubElement::Air : q == 1 ? SubElement::Water : SubElement::Physical);
            o.x = std::int32_t(view_.cx - 250 + 250 * q), o.y = std::int32_t(view_.cy - 540), o.radius = q == 1 ? 26 : 50, o.width = 420;
            o.life = std::uint8_t(int(now_s * 120) % 256);
            fx_draw_.push_back(o);
        }
    }
    draw_tethers(net, now_s);
    draw_skill_objects(net, now_s);  // [U-614]
    draw_ghosts(net);
    draw_companions(now_s);       // [U-407] their shadows
    draw_pickups(net);            // [U-657] their glows and shadows
    if (set_.dev_mode) dev_cells(net);  // [U-685] trees, rocks and walls as flat squares
    unit_ground3d(net);           // the units' shadows and hitboxes
    draw_paths(net);
    draw_plan(net, now_s);   // [U-333]
    draw_minion_targets();   // [U-232]
    draw_pings(net);
    draw_waves(net, now_s);
    update_fog_fade(now_s);  // [U-290] (the light map of the 3D world, the minimap's fog)
    if (cam3d_.on) draw_world_over(net, now_s);  // (the classic view draws these over its picture: draw_world3d)
}

void GameView::draw_world_over(NetClient& net, double now_s) {
    draw_rewards(net, now_s);
    if (now_s - click_t_ < 0.5) {  // [U-582] the click on the spot: a ring closing in and four arrows pointing at it
        const float k = float(now_s - click_t_) * 2, rr = 18 * (1 - k) + 4;
        const Rgba cc{120, 255, 120, std::uint8_t(220 * (1 - k * 0.6f))};
        ground_ring(r_, view_, click_x_, click_y_, rr, cc);
        for (const auto [dx, dy] : {std::pair{1.f, 0.f}, {-1.f, 0.f}, {0.f, 1.f}, {0.f, -1.f}}) {
            const float tip = rr + 4, tail = rr + 14 + 10 * (1 - k);
            const float tx = click_x_ + dx * tip, ty = click_y_ + dy * tip;
            line(r_, view_.sx(click_x_ + dx * tail), view_.sy(click_y_ + dy * tail), view_.sx(tx), view_.sy(ty), cc);
            line(r_, view_.sx(tx + (dx * 5 - dy * 4)), view_.sy(ty + (dy * 5 + dx * 4)), view_.sx(tx), view_.sy(ty), cc);
            line(r_, view_.sx(tx + (dx * 5 + dy * 4)), view_.sy(ty + (dy * 5 - dx * 4)), view_.sx(tx), view_.sy(ty), cc);
        }
    }
}

void GameView::draw_wheels() {
    if (ping_wheel_ && ui_) {  // [U-246][U-414] the wheel while dragging: icons (icons/pings/<kind>.png), the chosen one lit
        const float cx = ping_x_, cy = ping_y_;
        fill_circle(r_, cx, cy, 110, {0, 0, 0, 110}, 40);
        circle(r_, cx, cy, 70, {255, 255, 255, 160}, 40);
        // same sectors as the release code: up danger, right on my way, down assist, left missing, up-left bait
        const float dx = ui_->mx - cx, dy = ui_->my - cy;
        int pick = 0;
        if (dx * dx + dy * dy > 30 * 30) {
            const float a = std::atan2(dy, dx);
            pick = a < -2.36f ? 2 : a < -1.96f ? 5 : a < -0.78f ? 1 : a < 0.78f ? 3 : a < 2.36f ? 4 : 2;
        }
        static constexpr Rgba kCol[] = {{120, 220, 255}, {255, 70, 70}, {255, 220, 60}, {90, 220, 120}, {255, 150, 60}, {200, 120, 255}};
        const struct { int k; float dx, dy; } opts[] = {{1, 0, -80}, {3, 80, 0}, {4, 0, 80}, {2, -80, 0}, {5, -60, -60}};
        for (const auto& o : opts) {
            const bool lit = pick == o.k;
            const float ox = cx + o.dx, oy = cy + o.dy;
            fill_circle(r_, ox, oy, lit ? 24.f : 19.f, with_alpha(kCol[o.k], lit ? 230 : 140), 20);
            if (SDL_Texture* ic = res_.texture(std::format("icons/pings/{}.png", o.k))) {
                const SDL_FRect d{ox - 16, oy - 16, 32, 32};
                SDL_RenderTexture(r_, ic, nullptr, &d);
            }
            const std::string n = tr(kPingNames[std::size_t(o.k)]);
            outlined(r_, ox - text_w(n) / 2, oy + 26, n, {255, 255, 255, 255}, 1);
        }
        line(r_, cx, cy, ui_->mx, ui_->my, {255, 255, 255, 200});
    }
    if (emote_wheel_ && ui_) {  // [U-414] the emote wheel: 6 emotes, pictures from the resource pack
        const float cx = ping_x_, cy = ping_y_;
        fill_circle(r_, cx, cy, 120, {0, 0, 0, 110}, 40);
        const float dx = ui_->mx - cx, dy = ui_->my - cy;
        const int n = wheel_count();
        const float step = 6.2831853f / float(n);
        const int pick = dx * dx + dy * dy > 30 * 30 ? (int(std::lround(std::atan2(dx, -dy) / step)) % n + n) % n : -1;
        for (int k = 0; k < n; ++k) {
            const float a = float(k) * step, ox = cx + std::sin(a) * 85, oy = cy - std::cos(a) * 85;
            const bool lit = pick == k;
            fill_circle(r_, ox, oy, lit ? 30.f : 24.f, lit ? Rgba{255, 230, 120, 230} : Rgba{60, 60, 80, 200}, 20);
            if (k >= 6) {  // [U-414] my own emotes after the official ones
                const OwnEmote& oe = my_emotes_[std::size_t(k - 6)];
                if (SDL_Texture* pic = res_.texture_from_bmp(0xE0000000u + std::uint32_t(k), oe.png)) {
                    const SDL_FRect d{ox - 20, oy - 20, 40, 40};
                    SDL_RenderTexture(r_, pic, nullptr, &d);
                } else {
                    outlined(r_, ox - text_w(oe.name) / 2, oy - 5, oe.name, {255, 255, 255, 255}, 1);
                }
                continue;
            }
            const std::string id(kEmoteNames[std::size_t(k)]);
            if (SDL_Texture* pic = res_.texture("emotes/" + id + "/icon.png")) {
                const SDL_FRect d{ox - 20, oy - 20, 40, 40};
                SDL_RenderTexture(r_, pic, nullptr, &d);
            } else {
                outlined(r_, ox - text_w(tr(id)) / 2, oy - 5, tr(id), {255, 255, 255, 255}, 1);
            }
        }
        line(r_, cx, cy, ui_->mx, ui_->my, {255, 255, 255, 200});
    }
}

}  // namespace em
