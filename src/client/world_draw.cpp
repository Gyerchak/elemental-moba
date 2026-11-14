// Everything drawn IN the world (under the HUD), back to front:
//   map → shop territory → terrain models → clouds → skills → falcon ghosts → units (+ animation cues, bars,
//   modifiers, CC timers, emotes) → paths → pings → sense waves → damage numbers → fog / night → falcons.
#include <algorithm>
#include <functional>
#include <tuple>
#include <cmath>
#include <format>

#include "client/anim.hpp"
#include "client/modifiers.hpp"
#include "client/game_view.hpp"
#include "game/mobs/mob_looks.hpp"
#include "client/locale.hpp"
#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
#include "game/mechanics/element_rules.hpp"

namespace em {

using namespace gfx;

namespace {
constexpr float kBarsFar = 3200;  // [U-637] world units from the turning camera: farther units show no bars / names
bool has_status(const net::NetUnit& u, StatusKind k) { return ((net::status_mask(u) >> int(k)) & 1) != 0; }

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

// ---------------------------------------------------------------- trees, bushes, walls as simple models [U-202]
// [U-389] terrain models (trees, bushes, rocks, walls) are drawn ROW BY ROW interleaved with the units (see
// draw_units): a unit standing behind a tree / wall is now hidden by it, one in front covers it. Rows reach further
// on the side where tall models stand below the screen edge (their tops still show) → no pop-in.
void GameView::terrain_begin(NetClient& net) {
    wall_pct_.clear();  // [U-438] damaged wall cells this frame
    for (const auto& wh : net.cur.walls) wall_pct_[std::uint32_t(wh.y) * kGridSize + std::uint32_t(wh.x)] = wh.pct;
    // [U-443] wall segments: which cells they cover (those are not drawn one by one) and in which row each is drawn
    seg_cells_.clear();
    seg_rows_.clear();
    for (std::size_t i = 0; i < net.cur.segs.size(); ++i) {
        const auto& s = net.cur.segs[i];
        const float ax = float(s.dx) / kOne, ay = float(s.dy) / kOne, hl = float(s.len) / 2 + 16, ht = float(s.thick) / 2 + 16;
        const int r = int((hl + ht) / kCellUnits) + 1, ccx = s.x / kCellUnits, ccy = s.y / kCellUnits;
        for (int y = ccy - r; y <= ccy + r; ++y)
            for (int x = ccx - r; x <= ccx + r; ++x) {
                const float px = float(x * kCellUnits + 16 - s.x), py = float(y * kCellUnits + 16 - s.y);
                if (std::abs(px * ax + py * ay) <= hl && std::abs(-px * ay + py * ax) <= ht) seg_cells_.insert(std::uint32_t(y) * kGridSize + std::uint32_t(x));
            }
        seg_rows_[ccy].push_back(i);
    }
    terr_on_ = view_.hz > 0 && set_.tree_models && view_.zoom >= 0.2f;
    if (!terr_on_) return;
    const int up = int(std::ceil(300.f * terrain_scale() * view_.hz / std::max(0.1f, view_.gy) / kCellUnits)) + 1;  // tall models ([U-649] as tall as they are drawn)
    const int lo_y = int(std::min(view_.wy(0), view_.wy(view_.sh)) / kCellUnits), hi_y = int(std::max(view_.wy(0), view_.wy(view_.sh)) / kCellUnits);
    terr_x0_ = std::clamp(int(std::min(view_.wx(0), view_.wx(view_.sw)) / kCellUnits) - 3, 0, kGridSize - 1);
    terr_x1_ = std::clamp(int(std::max(view_.wx(0), view_.wx(view_.sw)) / kCellUnits) + 3, 0, kGridSize - 1);
    // the screen bottom is high world y (normal) or low world y (flipped): give that side the big margin
    terr_y0_ = std::clamp(lo_y - (view_.flip ? up : 2), 0, kGridSize - 1);
    terr_y1_ = std::clamp(hi_y + (view_.flip ? 2 : up), 0, kGridSize - 1);
    terr_k_ = 0;
}

// [U-443] one wall segment as a rotated block: four sides (far ones first) and the top, at its real angle
void GameView::draw_segment(const net::NetWallSeg& s) {
    const float ax = float(s.dx) / kOne, ay = float(s.dy) / kOne, sx_ = -ay, sy_ = ax;
    const float hl = float(s.len) / 2, ht = float(s.thick) / 2;
    const WallLook look = wall_look(Wall(s.kind), s.level, true);  // [U-637]
    const float h = look.h;
    const float gx[4] = {float(s.x) - ax * hl - sx_ * ht, float(s.x) + ax * hl - sx_ * ht, float(s.x) + ax * hl + sx_ * ht, float(s.x) - ax * hl + sx_ * ht};
    const float gyw[4] = {float(s.y) - ay * hl - sy_ * ht, float(s.y) + ay * hl - sy_ * ht, float(s.y) + ay * hl + sy_ * ht, float(s.y) - ay * hl + sy_ * ht};
    const Rgba side = look.side, top = look.top;
    auto quad = [&](SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_FPoint d, Rgba col) {
        for (const SDL_FPoint& q : {a, b, c, d})  // [U-467] no screen-wide smear from a bad corner
            if (!std::isfinite(q.x) || !std::isfinite(q.y) || std::abs(q.x) > 60'000.f || std::abs(q.y) > 60'000.f) return;
        const SDL_FColor fc{col.r / 255.f, col.g / 255.f, col.b / 255.f, col.a / 255.f};
        const SDL_Vertex v[4] = {{a, fc, {}}, {b, fc, {}}, {c, fc, {}}, {d, fc, {}}};
        const int idx[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(r_, nullptr, v, 4, idx, 6);
    };
    SDL_FPoint g[4], t[4];
    for (int k = 0; k < 4; ++k) g[k] = {view_.sx(gx[k]), view_.sy(gyw[k])}, t[k] = {view_.sx(gx[k]), view_.sy_h(gyw[k], h)};
    int order[4] = {0, 1, 2, 3};  // sides sorted far → near (by their screen depth)
    std::sort(order, order + 4, [&](int a, int b) { return g[a].y + g[(a + 1) % 4].y < g[b].y + g[(b + 1) % 4].y; });
    for (int k : order) {
        const int n = (k + 1) % 4;
        const float shade = 0.75f + 0.25f * std::abs(g[n].x - g[k].x) / std::max(1.f, std::hypot(g[n].x - g[k].x, g[n].y - g[k].y));
        quad(g[k], g[n], t[n], t[k], {std::uint8_t(side.r * shade), std::uint8_t(side.g * shade), std::uint8_t(side.b * shade), side.a});
    }
    quad(t[0], t[1], t[2], t[3], top);
    // [U-438] its HP state: cracks on the top and the near side
    const int lost = 100 - s.pct, state = lost * 3 < 100 ? 0 : lost * 3 < 200 ? 1 : 2;
    for (int k = 0; k < (state == 0 ? 0 : state == 1 ? 2 : 5); ++k) {
        const float f = 0.15f + 0.17f * float(k);
        const SDL_FPoint p0{t[0].x + (t[1].x - t[0].x) * f, t[0].y + (t[1].y - t[0].y) * f}, p1{t[3].x + (t[2].x - t[3].x) * (f + 0.06f), t[3].y + (t[2].y - t[3].y) * (f + 0.06f)};
        line(r_, p0.x, p0.y, (p0.x + p1.x) / 2 + 3, (p0.y + p1.y) / 2, {15, 15, 15, 230});
        line(r_, (p0.x + p1.x) / 2 + 3, (p0.y + p1.y) / 2, p1.x, p1.y, {15, 15, 15, 230});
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

// [U-663] THE way to draw a model that stands on the map, in every camera (the classic view is one of them): sheet s, animation `anim`
// at t seconds (hold: stay on its last frame), its foot point (x, y) `lift` units above the ground, facing (fx, fy) (0, 0 = towards
// the camera), k its size ([U-665] one view at a time, never two mixed). Returns the screen box of its picture (clicks pick by it:
// unit_at, building_hit). [X-296]
// [U-666] The view comes from the CAMERA, the same rule for every model (units, buildings, trees …): the side = its facing against
// the way the camera looks, the camera height = the rendered pitch nearest to how far the camera looks down. Moving or zooming the
// camera never changes a picture, only turning or tilting it (then every model turns together). Before, the line from the eye to each
// model chose its side and height: as the camera panned and zoomed, buildings flipped between sides and heights (shaking).
SDL_FRect GameView::draw_model(const SpriteSheet& s, const std::string& anim, double t, bool hold, float x, float y, float lift, float fx, float fy, float k,
                               Rgba tint) {
    constexpr float kPi = 3.14159265f;
    float sx, sy, scale, lx, ly, deg;  // (lx, ly): the way the camera looks on the ground; deg: how far it looks down
    if (cam3d_.on && !ground_pass_) {
        const WorldPt p = cam3d_.project(x, y, lift);
        if (!p.ok) return {};
        lx = cam3d_.cyw, ly = cam3d_.syw, deg = cam3d_.pitch * 180 / kPi;
        sx = p.x, sy = p.y, scale = p.s * k;
    } else {  // the classic view looks north (south when turned for the Earth team)
        lx = 0, ly = view_.flip ? 1.f : -1.f, deg = std::asin(std::clamp(view_.gy, 0.f, 1.f)) * 180 / kPi;
        sx = view_.sx(x), sy = view_.sy_h(y, lift), scale = view_.zoom * k;
    }
    const float side = fx == 0 && fy == 0 ? kPi / 2 : std::atan2(-(fx * lx + fy * ly), -fx * ly + fy * lx);  // the facing on the screen (0 = right, clockwise)
    flush_meshes();  // (the wall blocks and grass gathered so far lie behind it)
    const int n = std::max(1, s.dirs), dir = (int(std::lround(side / (2 * kPi / float(n)))) % n + n) % n, pitch = s.pitch_of(deg);
    if (const SpriteSheet::Anim* a = s.dirs >= 16 && cam3d_.on && !ground_pass_ ? s.find(anim) : nullptr) {  // a still model with the eye inside its body (first person in a shop): it fades away
        const float reach = (a->x1 - a->x0) * s.ortho_of(*a) * kUnitsPerMetre * k * 0.5f, d = std::hypot(x - cam3d_.ex, y - cam3d_.ey);
        tint.a = std::uint8_t(float(tint.a) * std::clamp((d - reach * 0.8f) / (reach * 0.4f), 0.f, 1.f));
        if (tint.a == 0) return Sprites::drawn = {};
    }
    // [U-665] its nearest view only, switched at once: the old view faded out over the new one for 0.18 s showed two sides at once
    // (a ghost while the camera turned); 24 sides are dense enough to switch cleanly
    Sprites::draw(r_, s, anim, t, dir, sx, sy, scale, tint, hold, pitch);
    // [U-666] (a test: EM_MODEL_TRACE=1 writes per model and frame where its foot point and size should be — where the ground under
    // it is drawn — and where its picture landed: frame time, sides, world x y, exact x y size, drawn x y size, side, height level)
    static const bool trace = SDL_getenv("EM_MODEL_TRACE") != nullptr;
    if (const SpriteSheet::Anim* a = trace ? s.find(anim) : nullptr) {
        const int v = s.view(dir, pitch);
        const SDL_FRect b = v < int(a->at_view.size()) ? a->at_view[std::size_t(v)] : SDL_FRect{a->x0, a->y0, a->x1, a->y1};
        const float drawn = b.w > b.x ? Sprites::drawn.w / (b.w - b.x) : 0.f;
        std::fprintf(stderr, "MT %.6f %d %.0f %.0f %.3f %.3f %.3f %.3f %.3f %.3f %d %d\n", last_frame_, s.dirs, x, y, sx, sy, s.ortho_of(*a) * kUnitsPerMetre * scale,
                     Sprites::drawn.x + drawn * (s.ax - b.x), Sprites::drawn.y + drawn * (s.ay_of(*a) - b.y), drawn, dir, pitch);
    }
    return Sprites::drawn;
}

std::pair<float, float> GameView::cell_turn(int x, int y) {  // [U-663] a tree / rock of a cell looks its own way (the same in every camera)
    const float a = float((std::uint32_t(x) * 2'654'435'761u ^ std::uint32_t(y) * 40'503u) % 360) * 3.14159265f / 180;
    return {std::cos(a), std::sin(a)};
}

// [U-659][U-660] every building (turrets, inhibitors, nexus, the air temple, the shops …): its nation's model, turned as the classic view
// shows it (3/4: building_turn), with a soft shadow as wide as its picture; destroyed (fall 0 → 1): it leans and sinks into the ground
SDL_FRect GameView::draw_building(const std::string& kind, int team, float x, float y, float k, Rgba tint, float fall) {
    std::string id;
    const SpriteSheet* sh = nation_sheet(kind, team, id);
    const SpriteSheet::Anim* idle = sh ? sh->find("idle") : nullptr;
    if (!idle) return {};
    const float q = fall * fall * (3 - 2 * fall);
    flush_meshes();  // (what stands farther away, before this shadow)
    if (set_.fx_shadows) real_ground(x, y, (idle->x1 - idle->x0) * sh->ortho_of(*idle) * kUnitsPerMetre * k / 2 * (1 - 0.4f * q), {0, 0, 0, 120}, false);
    Sprites::sink = 0.78f * q, Sprites::tilt = 7 * q;
    const SDL_FRect box = draw_model(*sh, "idle", 0, false, x, y, 0, building_turn(), building_turn(), k, tint);
    Sprites::sink = Sprites::tilt = 0;
    return box;
}

const SpriteSheet* GameView::nation_sheet(const std::string& kind, int team, std::string& id) {
    if (team == int(Team::FireNation) || team == int(Team::EarthNation))
        if (const SpriteSheet* s = sprites_.get(id = kind + (team == int(Team::EarthNation) ? "_earth" : "_fire"))) return s;
    return sprites_.get(id = kind);
}

bool GameView::building_hit(const SDL_FRect& box, float x, float y, float reach, float wx, float wy, float mx, float my) {
    if (std::hypot(wx - x, wy - y) <= reach) return true;                          // the ground hitbox
    return mx >= box.x && mx <= box.x + box.w && my >= box.y && my <= box.y + box.h;  // and the picture as drawn (any camera, like a unit's [U-627])
}

// [U-617][U-659] a shop: its nation's building, as big as the other buildings (the size rule); the name over it. [U-657][U-660] a secret
// shop (Dota-like) is its own building (models/secret_shop), the same size
void GameView::draw_shop(int i, Rgba tint) {
    const bool secret = i >= 2;
    const auto [sx, sy] = shop_at(i);
    if (shop_box_.size() <= std::size_t(i)) shop_box_.resize(std::size_t(i) + 1);
    const SDL_FRect box = shop_box_[std::size_t(i)] =
        draw_building(secret ? "secret_shop" : "shop", secret ? int(Team::Neutral) : i, sx, sy, structure_scale(), tint);
    const std::string_view name = secret ? "SECRET SHOP" : "SHOP";
    if (box.h >= 30 && dir_.names) text(r_, std::round(box.x + (box.w - text_w(tr(name))) / 2), std::round(box.y - 14), tr(name), {255, 230, 140});  // ([U-666] the director's names switch)
}

std::pair<float, float> GameView::shop_at(int i) const {
    if (i < 2) {
        const auto [sx, sy] = shop_point(Team(i));
        return {float(sx), float(sy)};
    }
    const CellPt c = cur_map().secret_shops[std::size_t(i - 2) / 2], p = (i - 2) % 2 ? mirror(c) : c;
    return {float(p.first * kCellUnits + 16), float(p.second * kCellUnits + 16)};
}

int GameView::shop_count() const { return 2 + (allows(Mech::SecretShop) ? 2 * int(cur_map().secret_shops.size()) : 0); }

bool GameView::shop_clicked(float wx, float wy, float mx, float my) const {
    for (int i = 0; i < shop_count(); ++i)
        if (i >= 2 || i == (my_team_ & 1)) {  // (mine, or [U-657] any secret shop; one not drawn this frame: its ground hitbox)
            const SDL_FRect box = std::size_t(i) < shop_box_.size() ? shop_box_[std::size_t(i)] : SDL_FRect{};
            if (const auto [sx, sy] = shop_at(i); building_hit(box, sx, sy, float(kShopHitbox) * structure_scale(), wx, wy, mx, my)) return true;
        }
    return false;
}

void GameView::terrain_until(NetClient& net, float screen_y) {
    if (!terr_on_) return;
    for (; terr_k_ <= terr_y1_ - terr_y0_; ++terr_k_) {
        const int y = view_.flip ? terr_y1_ - terr_k_ : terr_y0_ + terr_k_;  // back to front on screen
        if (view_.sy(float(y * kCellUnits + 16)) > screen_y) return;
        draw_terrain_row(net, y);
        for (const auto& [at, model] : cur_map().decor)  // [U-350] a building of the map, in its row ([U-631] 3/4 view, like the buildings)
            for (const CellPt p : {at, mirror(at)})
                if (p.second == y) draw_building(std::string(model), int(Team::Neutral), float(p.first * kCellUnits + 16), float(p.second * kCellUnits + 16), 1);
        for (const MapPlace& p : map_places(PlaceKind::Volcano)) {  // [U-638] a volcano, in the row of its middle (the nearest row drawn)
            const int cy = (p.mirror ? mirror(p.at) : p.at).second, r = p.radius;
            if (cy + r >= terr_y0_ && cy - r <= terr_y1_ && std::clamp(cy, terr_y0_, terr_y1_) == y) draw_volcano(p);
        }
        for (int i = 0; i < shop_count(); ++i)  // [U-617] the shops, in their row ([U-659] buildings like the others; [U-657] the secret shops)
            if (int(shop_at(i).second) / kCellUnits == y) draw_shop(i);
        if (const auto it = seg_rows_.find(y); it != seg_rows_.end())  // [U-443] the segments centred on this row
            for (std::size_t i : it->second) draw_segment(net.cur.segs[i]);
    }
}

void GameView::draw_terrain_row(NetClient& net, int y) {
    const SpriteSheet* tree = sprites_.get("tree");  // [U-258]
    const float z = view_.zoom, tk = terrain_scale();  // [U-649] trees as high next to a champion as before
    const int x0 = terr_x0_, x1 = terr_x1_;
    const bool trees = z >= 0.3f;  // far out: only the rocks / walls (no sudden switch for everything) [U-389]
        for (int x = x0; x <= x1; ++x) {
            const Cell c = net.seen.at(x, y);
            const float wx = float(x * kCellUnits + 16), wy = float(y * kCellUnits + 16);
            const float sx = view_.sx(wx), gy = view_.sy(wy);
            if (trees && c.tree() == Tree::Alive && place_at(PlaceKind::Swamp, x, y)) {  // [U-638] a gnarled swamp tree over its 2 × 2 cells
                if (swamp_tree_at(net, x, y))
                    swamp_tree(x, y, z, [&](float dx, float dy, float h) { return SDL_FPoint{view_.sx(wx + 16 + dx), view_.sy_h(wy + 16 + dy, h)}; });
            } else if (trees && c.tree() == Tree::Alive && ((x * 7 + y * 13) % 3 == 0)) {  // a tree on every 3rd tree cell
                if (tree) {  // [U-258] Blender model; size varies a little per cell ([U-663] and its turn)
                    const float sz = 0.5f + float((x * 31 + y * 17) % 5) * 0.04f;
                    const auto [fx, fy] = cell_turn(x, y);
                    draw_model(*tree, "idle", 0, false, wx, wy, 0, fx, fy, sz * tk, mixc({255, 255, 255, 255}, {200, 230, 190, 255}, (x * 13 + y) % 40));
                } else {
                    fill_rect(r_, sx - 3 * z * tk, view_.sy_h(wy, 50 * tk), 6 * z * tk, gy - view_.sy_h(wy, 50 * tk), {70, 50, 30, 255});
                    fill_circle(r_, sx, view_.sy_h(wy, 75 * tk), 34 * z * tk, {32, 88, 38, 255}, 14);
                    fill_circle(r_, sx - 6 * z * tk, view_.sy_h(wy, 85 * tk), 20 * z * tk, {44, 110, 48, 255}, 12);
                }
            } else if (trees && c.bush() == Bush::Alive) {  // [U-634] long grass on every bush cell (the grown ones too)
                grass_tuft(x, y, z, [&](float dx, float dy, float h) { return SDL_FPoint{view_.sx(wx + dx), view_.sy_h(wy + dy, h)}; });
            } else if (c.wall() != Wall::None && seg_cells_.contains(std::uint32_t(y) * kGridSize + std::uint32_t(x))) {
                // [U-443] part of a wall segment: drawn as one rotated block (draw_segment), not cell by cell
            } else if ((c.walk() == Walk::Blocked && c.surface() == Surface::Stone && c.elevation() >= 1 && c.wall() == Wall::Stone) ||  // ([U-638] not a volcano's mountain: draw_volcano)
                       (c.wall() == Wall::Ice && c.walk() == Walk::Blocked && c.surface() == Surface::Glacier)) {
                // [U-443][U-346] a natural map rock, [U-611] an iceberg: [U-637] the same 3D lump as in the turning cameras
                // (shape and size from the cell), with its foot shadow; the lumps of a ridge / a berg merge
                const bool berg = c.surface() == Surface::Glacier;
                const RockSize rs = rock_size(x, y, berg);
                const float rr = rs.radius * z;
                fill_ellipse(r_, sx, gy - 2 * z, rr * 1.2f, rr * 0.55f * view_.gy, berg ? Rgba{70, 120, 170, 120} : Rgba{50, 46, 42, 190}, 14);  // foot shadow
                draw_rock(x, y, berg);
                draw_wall_cracks(x, y, view_.sy_h(wy, rs.height));
            } else if (c.wall() == Wall::Stone || c.wall() == Wall::Ice || c.wall() == Wall::Metal) {  // a raised block ([U-637] its look: wall_look)
                const WallLook w = wall_look(c.wall(), 0, false);
                const float top = view_.sy_h(wy, w.h);
                fill_rect(r_, sx - 16 * z, top, 32 * z, gy - top, w.side);
                if (c.wall() != Wall::Ice) fill_rect(r_, sx - 16 * z, top - 6 * z * view_.gy, 32 * z, 12 * z * view_.gy, w.top);
                if (c.wall() == Wall::Metal) line(r_, sx - 10 * z, top + 4 * z, sx - 10 * z, gy - 4 * z, {225, 230, 240, 200});  // [U-288] steel plates with a shine
                draw_wall_cracks(x, y, top);
            }
        }
    flush_grass();
}

// [U-634] long grass: thin blades, light yellow-green (the trees are dark blue-green), lower than the trees, swaying a little.
// The blades of the cells in front are drawn after a unit standing inside, so they hide its feet and legs. Far away: fewer blades.
void GameView::grass_tuft(int x, int y, float px, const std::function<SDL_FPoint(float, float, float)>& at) {
    const int n = px < 0.12f ? 0 : px < 0.35f ? 8 : 14;
    const float gk = terrain_scale() * 1.15f;  // [U-643] way higher (over the enlarged champions' knees) and wider than its cell
    std::uint32_t h = std::uint32_t(x) * 73'856'093u ^ std::uint32_t(y) * 19'349'663u;
    const auto rnd = [&] { h = h * 1'664'525u + 1'013'904'223u; return float(h >> 8 & 0xFFFF) / 65535.f; };
    const float t = float(SDL_GetTicks() % 100'000) / 1000.f;
    const float wind = std::sin(t * 1.3f + float(x) * 0.35f + float(y) * 0.2f) * 4.f;  // neighbouring cells sway together, like a gust
    // [U-638] in a swamp the brush is reeds: about twice as tall (for the ×3 champions), darker, thinner, with brown cattail heads
    const bool reed = place_at(PlaceKind::Swamp, x, y) != nullptr;
    if (n == 0) {  // a dot of colour is enough this far out
        const SDL_FPoint p = at(0, 0, 14 * gk);
        const int k = int(grass_v_.size());
        const SDL_FColor dot = reed ? SDL_FColor{104 / 255.f, 118 / 255.f, 58 / 255.f, 230 / 255.f} : SDL_FColor{150 / 255.f, 172 / 255.f, 66 / 255.f, 230 / 255.f};
        grass_v_.push_back({p, dot, {}});
        for (int i = 0; i < 8; ++i) {  // (into the blades' buffer: drawn in its turn, like them)
            const float a = float(i) * 0.785398f;
            grass_v_.push_back({{p.x + std::cos(a) * 28 * px, p.y + std::sin(a) * 16 * px}, dot, {}});
            grass_i_.insert(grass_i_.end(), {k, k + 1 + i, k + 1 + (i + 1) % 8});
        }
        return;
    }
    const auto col = [](Rgba c) { return SDL_FColor{float(c.r) / 255.f, float(c.g) / 255.f, float(c.b) / 255.f, float(c.a) / 255.f}; };
    for (int i = 0; i < n; ++i) {
        const float dy = -26.f + 52.f * (float(i) + rnd()) / float(n);  // back rows first ([U-643] over the cells around too)
        // ([U-638] reeds: taller than the grass, thinner)
        const float dx = (rnd() - 0.5f) * 60.f, hgt = ((reed ? 52.f : 38.f) + rnd() * (reed ? 30.f : 26.f)) * gk, w = ((reed ? 1.9f : 2.6f) + rnd() * 1.8f) * 1.6f;
        const float lean = ((rnd() - 0.5f) * 12.f + wind * (0.7f + 0.6f * rnd())) * gk;
        const float shade = 0.82f + 0.3f * rnd();
        const auto sh = [&](Rgba c) { return Rgba{std::uint8_t(std::min(255.f, float(c.r) * shade)), std::uint8_t(std::min(255.f, float(c.g) * shade)), std::uint8_t(std::min(255.f, float(c.b) * shade)), c.a}; };
        const SDL_FColor base = col(sh(reed ? Rgba{70, 86, 38, 255} : Rgba{104, 128, 42, 255})), mid = col(sh(reed ? Rgba{108, 126, 56, 255} : Rgba{160, 180, 66, 255}));
        const SDL_FColor tip = col(sh(reed ? Rgba{164, 162, 94, 255} : Rgba{214, 220, 120, 255}));
        const int k = int(grass_v_.size());
        grass_v_.push_back({at(dx - w, dy, 0), base, {}});
        grass_v_.push_back({at(dx + w, dy, 0), base, {}});
        grass_v_.push_back({at(dx + w * 0.6f + lean * 0.35f, dy, hgt * 0.55f), mid, {}});
        grass_v_.push_back({at(dx - w * 0.6f + lean * 0.35f, dy, hgt * 0.55f), mid, {}});
        grass_v_.push_back({at(dx + lean, dy, hgt), tip, {}});
        grass_i_.insert(grass_i_.end(), {k, k + 1, k + 2, k, k + 2, k + 3, k + 3, k + 2, k + 4});
        if (reed && i % 3 == 0) {  // a cattail: a brown head a little below the tip
            const SDL_FColor head = col(sh({104, 66, 36, 255}));
            const float hx = dx + lean * 0.8f, hw = w * 1.7f;
            const int j = int(grass_v_.size());
            grass_v_.push_back({at(hx - hw, dy, hgt * 0.72f), head, {}});
            grass_v_.push_back({at(hx + hw, dy, hgt * 0.72f), head, {}});
            grass_v_.push_back({at(hx + hw, dy, hgt * 0.88f), head, {}});
            grass_v_.push_back({at(hx - hw, dy, hgt * 0.88f), head, {}});
            grass_i_.insert(grass_i_.end(), {j, j + 1, j + 2, j, j + 2, j + 3});
        }
    }
}

void GameView::flush_grass() {
    if (grass_i_.empty()) return;
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r_, nullptr, grass_v_.data(), int(grass_v_.size()), grass_i_.data(), int(grass_i_.size()));
    grass_v_.clear(), grass_i_.clear();
}

bool GameView::swamp_tree_at(const NetClient& net, int x, int y) const {
    return net.seen.at(x, y).tree() == Tree::Alive && (x == 0 || net.seen.at(x - 1, y).tree() != Tree::Alive) &&
           (y == 0 || net.seen.at(x, y - 1).tree() != Tree::Alive);
}

// [U-638] a gnarled swamp tree: spreading roots, a crooked leaning trunk, a few bent limbs with dark leaf clumps, grey-green
// moss hanging down. Trunk and limbs are bands as wide on the screen from every side (like the reeds' blades), the clumps are
// round on the screen, so the same tree stands under the turning camera. About 1.7 × a (×3) champion's height.
void GameView::swamp_tree(int x, int y, float px, const std::function<SDL_FPoint(float, float, float)>& at) {
    std::uint32_t h = std::uint32_t(x) * 2'654'435'761u ^ std::uint32_t(y) * 40'503u;
    const auto rnd = [&] { h = h * 1'664'525u + 1'013'904'223u; return float(h >> 8 & 0xFFFF) / 65535.f; };
    const auto col = [](Rgba c) { return SDL_FColor{float(c.r) / 255.f, float(c.g) / 255.f, float(c.b) / 255.f, float(c.a) / 255.f}; };
    const float t = float(SDL_GetTicks() % 100'000) / 1000.f, sway = std::sin(t * 0.9f + float(x) * 0.3f) * 3.f;
    struct P3 { float x, y, h; };
    auto band = [&](P3 a, P3 b, float wa, float wb, Rgba ca, Rgba cb) {  // a limb from a to b, wa / wb wide (world units)
        const SDL_FPoint p = at(a.x, a.y, a.h), q = at(b.x, b.y, b.h);
        const float dx = q.x - p.x, dy = q.y - p.y, l = std::max(0.01f, std::hypot(dx, dy)), nx = -dy / l, ny = dx / l;
        const float sa = wa * px / 2, sb = wb * px / 2;
        const int k = int(grass_v_.size());
        grass_v_.push_back({{p.x + nx * sa, p.y + ny * sa}, col(ca), {}});
        grass_v_.push_back({{p.x - nx * sa, p.y - ny * sa}, col(ca), {}});
        grass_v_.push_back({{q.x - nx * sb, q.y - ny * sb}, col(cb), {}});
        grass_v_.push_back({{q.x + nx * sb, q.y + ny * sb}, col(cb), {}});
        grass_i_.insert(grass_i_.end(), {k, k + 1, k + 2, k, k + 2, k + 3});
    };
    auto clump = [&](P3 c, float r, Rgba in, Rgba out) {  // round on the screen, ragged; a lit part up-left (the light of the rocks)
        const SDL_FPoint m0 = at(c.x, c.y, c.h);
        for (int layer = 0; layer < 2; ++layer) {
            const float rr = r * px * (layer ? 0.55f : 1.f);
            const SDL_FPoint m{m0.x - (layer ? rr * 0.45f : 0.f), m0.y - (layer ? rr * 0.45f : 0.f)};
            const int k = int(grass_v_.size());
            grass_v_.push_back({m, col(layer ? mixc(in, {190, 200, 120, 255}, 25) : in), {}});
            for (int i = 0; i < 10; ++i) {
                const float a = float(i) / 10 * 6.2831853f, wob = 0.7f + 0.45f * rnd();
                grass_v_.push_back({{m.x + std::cos(a) * rr * wob, m.y + std::sin(a) * rr * wob * 0.8f}, col(layer ? in : out), {}});
                grass_i_.insert(grass_i_.end(), {k, k + 1 + i, k + 1 + (i + 1) % 10});
            }
        }
    };
    const float s = 1.25f + 0.25f * rnd();  // its size (for the ×3 champions)
    const Rgba bark{58, 46, 36, 255}, bark_hi{92, 76, 56, 255}, leaf_dark{48, 66, 38, 245}, leaf{88, 106, 58, 245}, moss{150, 162, 118, 210};
    for (int i = 0; i < 4; ++i) {  // roots: arched into the mud
        const float a = float(i) / 4 * 6.2831853f + rnd(), l = (34.f + rnd() * 20.f) * s;
        band({0, 0, 26 * s}, {std::cos(a) * l, std::sin(a) * l * 0.6f, 0}, 16 * s, 5 * s, bark, bark);
    }
    const float lean = (rnd() - 0.5f) * 50.f * s;
    const P3 trunk[4] = {{0, 0, 0}, {lean * 0.3f, 0, 70 * s}, {lean * 0.8f - 10 * s, 0, 140 * s}, {lean + sway, 0, 200 * s}};
    constexpr float kW[4] = {40, 30, 24, 18};
    for (int i = 0; i < 3; ++i) band(trunk[i], trunk[i + 1], kW[i] * s, kW[i + 1] * s, i == 0 ? bark : bark_hi, bark_hi);
    std::array<P3, 3> ends{};
    for (int i = 0; i < 3; ++i) {  // bent limbs, each with a crook halfway
        const P3 from = trunk[i == 0 ? 2 : 3];
        const float a = float(i) / 3 * 6.2831853f + rnd() * 0.8f, out = (70.f + rnd() * 50.f) * s;
        const P3 knee{from.x + std::cos(a) * out * 0.5f, from.y + std::sin(a) * out * 0.3f, from.h + (10.f + rnd() * 30.f) * s};
        ends[std::size_t(i)] = {from.x + std::cos(a + 0.5f) * out + sway, from.y + std::sin(a + 0.5f) * out * 0.5f, knee.h + (20.f + rnd() * 30.f) * s};
        band(from, knee, 13 * s, 9 * s, bark_hi, bark_hi);
        band(knee, ends[std::size_t(i)], 9 * s, 4 * s, bark_hi, bark);
    }
    for (const P3& e : ends) clump(e, (28.f + rnd() * 14.f) * s, leaf, leaf_dark);
    clump({trunk[3].x, trunk[3].y, trunk[3].h + 20 * s}, 38 * s, leaf, leaf_dark);
    for (const P3& e : ends)  // moss hanging from the limbs, swaying a little
        for (int k = 0; k < 2; ++k) {
            const P3 top{e.x * (0.55f + 0.2f * float(k)), e.y * (0.55f + 0.2f * float(k)), e.h - 12 * s};
            band(top, {top.x + sway * 1.5f, top.y, top.h - (50.f + rnd() * 60.f) * s}, 4 * s, 1.5f * s, moss, with_alpha(moss, 60));
        }
}

// ---------------------------------------------------------------- [U-290] fog fade
// The fog is rebuilt 10× a second; between rebuilds every pixel moves from the old value to the new one, so the
// edge of the fog glides with the champions instead of jumping in steps.
void GameView::update_fog_fade(double now_s) {
    if (fog_fade_from_ < 0 || fog_shown_px_.size() != fog_px_.size()) return;
    const int t = std::clamp(int((now_s - fog_fade_from_) / 0.1 * 256), 0, 256);
    if (t == fog_fade_t_) return;
    fog_fade_t_ = t;
    for (const std::uint32_t i : fog_changed_) {  // [U-592] (the others are equal: nothing to fade)
        const std::uint32_t a = fog_from_px_[i], b = fog_px_[i];
        // [U-389] only the alpha fades; the colour is the visible side's (a fade from "clear" 0,0,0,0 used to pass
        // through a dark wrong colour → a faint dark halo at the fog edge)
        const int aa = int(a >> 24), ab = int(b >> 24);
        const std::uint32_t rgb = (ab > 0 ? b : a) & 0x00ffffffu;
        fog_shown_px_[i] = rgb | std::uint32_t(aa + (ab - aa) * t / 256) << 24;
    }
    if (fog_rect_.w > 0)
        SDL_UpdateTexture(fog_tex_, &fog_rect_, fog_shown_px_.data() + std::size_t(fog_rect_.y) * kGridSize + std::size_t(fog_rect_.x), kGridSize * 4);
}

// ---------------------------------------------------------------- [U-288] cracks on damaged walls
void GameView::draw_wall_damage(NetClient& net) {
    const float z = view_.zoom;
    // [U-341] falling pieces: broken by a hit → chunks fly the hit's way and drop; by time → it crumbles down in place
    for (const auto& a : net.wall_anims) {
        const float t = float(last_frame_ - a.born);
        if (t < 0 || t > 1.1f) continue;
        const float wx = float(a.b.x * kCellUnits + 16), wy = float(a.b.y * kCellUnits + 16);
        const Rgba col = a.b.kind == std::uint8_t(Wall::Ice) ? Rgba{200, 238, 255, 255} : a.b.kind == std::uint8_t(Wall::Metal) ? Rgba{170, 176, 188, 255}
                                                                                       : Rgba{120, 110, 98, 255};
        const std::uint8_t al = std::uint8_t(std::clamp(255.f * (1.1f - t), 0.f, 255.f));
        const bool pushed = a.b.dx != 0 || a.b.dy != 0;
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
            const float sz = (5.f + float(k % 3) * 2.f) * z;
            fill_rect(r_, view_.sx(px) - sz / 2, view_.sy_h(py, h) - sz / 2, sz, sz, with_alpha(col, al));
        }
        if (!pushed && t < 0.6f)  // dust at the foot
            ground_fill(r_, view_, wx, wy, 20.f + 40.f * t, {150, 140, 125, std::uint8_t(120 * (1.f - t / 0.6f))}, 18);
    }
}

// [U-379][U-438] the crack look of one damaged wall cell, drawn right ON the wall (inside its terrain row: drawn
// before, the wall itself covered it). Three states: untouched (< 1/3 lost) · mildly cracked · almost torn apart.
void GameView::draw_wall_cracks(int x, int y, float top) {
    const auto it = wall_pct_.find(std::uint32_t(y) * kGridSize + std::uint32_t(x));
    if (it == wall_pct_.end()) return;
    const float z = view_.zoom;
    const float sx = view_.sx(float(x * kCellUnits + 16)), gy = view_.sy(float(y * kCellUnits + 16));
    const int lost = 100 - it->second;
    const int state = lost * 3 < 100 ? 0 : lost * 3 < 200 ? 1 : 2;
    if (state == 0) return;
    fill_rect(r_, sx - 16 * z, top, 32 * z, gy - top, {20, 20, 20, std::uint8_t(state == 1 ? 40 : 120)});
    const int cracks = state == 1 ? 2 : 5;
    for (int k = 0; k < cracks; ++k) {
        const float cx = sx + float((x * 7 + k * 11) % 20 - 10) * z;
        line(r_, cx, top + 2, cx + 5 * z, top + (gy - top) * 0.4f, {10, 10, 10, 230});
        line(r_, cx + 5 * z, top + (gy - top) * 0.4f, cx - 3 * z, gy - 2, {10, 10, 10, 230});
    }
    if (state == 2)  // chunks already missing at the top edge
        for (int k = 0; k < 3; ++k) fill_rect(r_, sx + float((y * 5 + k * 9) % 24 - 12) * z, top - 1, 6 * z, 7 * z, {0, 0, 0, 160});
}

// ---------------------------------------------------------------- clouds: steam, smoke, sand, snow [U-241]
void GameView::draw_clouds(NetClient& net) {
    // [U-350] the spirit portals: a column of soft light at both poles, always (like the spirit portals in Korra)
    for (const auto& p : {cur_map().portal, mirror(cur_map().portal)}) {
        if (cur_map().portal.first < 0) break;  // [U-420] a map without portals
        const float wx = float(p.first * kCellUnits), wy = float(p.second * kCellUnits);
        const float sx = view_.sx(wx), gy = view_.sy(wy), top = view_.sy_h(wy, 900);
        const float shimmer = 0.5f + 0.5f * float(std::sin(tick_f_ * 0.02));
        fill_rect(r_, sx - 30 * view_.zoom, top, 60 * view_.zoom, gy - top, {170, 210, 255, std::uint8_t(35 + 25 * shimmer)});
        fill_rect(r_, sx - 10 * view_.zoom, top, 20 * view_.zoom, gy - top, {235, 245, 255, std::uint8_t(60 + 40 * shimmer)});
        ground_fill(r_, view_, wx, wy, 120, {200, 230, 255, 50}, 40);
        ground_ring(r_, view_, wx, wy, 120, {220, 240, 255, 160}, 40);
    }
    std::vector<net::NetCloud> showcase;  // (EM_FX_SHOWCASE: [U-603] marked ground of four elements below the sheet)
    if (SDL_getenv("EM_FX_SHOWCASE"))
        for (int a = 0; a < 4; ++a)
            showcase.push_back({std::int32_t(view_.cx + (float(a) - 1.5f) * 320), std::int32_t(view_.cy - 500), 110, std::uint8_t(CloudKind::Marked),
                                std::uint8_t(a == 0 ? SubElement::Earth : a == 1 ? SubElement::Water : a == 2 ? SubElement::Fire : SubElement::Air)});
    for (const std::vector<net::NetCloud>* list : {&net.cur.clouds, &showcase})
    for (const auto& c : *list) {
        if (c.kind == 6) {  // [U-350] someone is coming through the portal: the beam pulses bright
            const float pulse = 0.5f + 0.5f * float(std::sin(tick_f_ * 0.06));
            const float sx = view_.sx(float(c.x)), gy = view_.sy(float(c.y)), top = view_.sy_h(float(c.y), 900);
            fill_rect(r_, sx - 22 * view_.zoom, top, 44 * view_.zoom, gy - top, {200, 230, 255, std::uint8_t(60 + 90 * pulse)});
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
        if (c.kind == std::uint8_t(CloudKind::Marked)) {  // [U-603] marked ground: a faint tint of its element, its edge, light scratches
            const std::uint32_t ec = element_colour(base_element(SubElement(std::min<int>(c.pad, int(SubElement::Physical)))));
            const std::uint8_t cr = std::uint8_t(ec >> 16), cg = std::uint8_t(ec >> 8), cb = std::uint8_t(ec);
            const float rad = float(c.radius);
            ground_fill(r_, view_, float(c.x), float(c.y), rad, {cr, cg, cb, 30}, 32);
            ground_ring(r_, view_, float(c.x), float(c.y), rad, {cr, cg, cb, 110}, 40);
            for (int k = 0; k < 12; ++k) {  // the worked texture: small marks scattered the same way every frame
                const std::uint32_t h = std::uint32_t(c.x * 13 + c.y * 7 + k * 131);
                const float a = float(h % 628) / 100.f, rr = rad * float(h / 7 % 85) / 100.f;
                ground_fill(r_, view_, float(c.x) + std::cos(a) * rr, float(c.y) + std::sin(a) * rr, std::max(4.f, rad * 0.05f), {cr, cg, cb, 55}, 8);
            }
            continue;
        }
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
// [U-258] which model sprite a unit uses
// [U-548][U-647] a champion standing on the lobby's stage, big and animated: its best front picture (its skin's model → models_lobby →
// models_hd → models) at `px_per_m` screen pixels per metre, never wider than `max_w`; the texture is made for `tex_px_per_m` (the
// stage's size: crisp, one texture for every place on the stage). [U-636] Loaded in the background (a worse picture when the best one
// takes long); [U-665] until then the model this place showed before stays, or nothing: never the icon (it flashed up between two
// models); the icon only for a champion without any model. `anim` (cast / attack) plays once from `anim_at`, then idle. Returns the
// picture's box.
SDL_FRect GameView::draw_lobby_model(int champ, const std::string& skin, float x, float feet_y, float px_per_m, float max_w, int tex_px_per_m, double now_s,
                                     std::uint8_t shade, std::string_view anim, double anim_at) {
    if (champ < 0) return {};
    const std::string id = Resources::champion_id(champ);
    std::vector<std::string> dirs;
    if (!skin.empty()) dirs.push_back("champions/" + id + "/skins/" + skin + "/model");
    for (const char* d : {"models_lobby/", "models_hd/", "models/"}) dirs.push_back(d + id);
    const SpriteSheet* sheet = nullptr;
    bool coming = false;  // a model of it is on the way
    std::string& shown = lobby_shown_[{std::lround(x), std::lround(feet_y)}];
    for (const std::string& d : dirs) {
        double waited = -1;
        if ((sheet = sprites_.preview(d, tex_px_per_m, now_s, waited))) {
            shown = d;
            break;
        }
        coming = coming || waited >= 0;
        if (waited >= 0 && waited < 0.4) break;  // on the way: a moment for it before a worse one is taken
    }
    if (!sheet && coming) {  // the one shown here before, standing still in idle until the new one is ready
        double waited = -1;
        if (shown.empty() || !(sheet = sprites_.preview(shown, tex_px_per_m, now_s, waited))) return {};
        anim = {};
    }
    if (!sheet) {
        const float s = std::min(max_w * 0.5f, px_per_m);
        draw_icon(champ, x - s / 2, feet_y - s * 1.3f, s, false);
        return {x - s / 2, feet_y - s * 1.3f, s, s};
    }
    // never wider than the room; never more than 1.5 × its own pixels (a sheet without a big view stays smaller, not blurry)
    const float ortho = std::max(0.1f, sheet->ortho_m), ppm = std::min({px_per_m, max_w / ortho, 1.5f * float(sheet->px) * sheet->tex_scale / ortho});
    const SpriteSheet::Anim* once = anim.empty() ? nullptr : sheet->find(std::string(anim));
    const bool playing = once && now_s - anim_at < double(once->n) / double(std::max(1, once->fps));
    const auto keep = std::tuple{Sprites::pixel, Sprites::tilt};
    Sprites::pixel = 1, Sprites::tilt = 0;  // (whole screen pixels)
    Sprites::draw(r_, *sheet, playing ? std::string(anim) : "idle", playing ? now_s - anim_at : now_s, 0, x, feet_y, ppm / kUnitsPerMetre, {shade, shade, shade, 255}, playing);
    std::tie(Sprites::pixel, Sprites::tilt) = keep;
    return Sprites::drawn;
}

std::string GameView::model_id(const net::NetUnit& u) const {
    switch (UnitKind(u.kind)) {
        case UnitKind::Champion: return Resources::champion_id(u.champ);
        case UnitKind::Minion: {
            if (u.name_id > 0) return Resources::slug(net::kMobNames[std::min<int>(u.name_id, int(std::size(net::kMobNames)) - 1)]);  // [U-614] a summoned spirit / animal
            static const char* kM[] = {"minion_melee", "minion_ranged", "minion_siege", "minion_super"};
            return kM[std::min<int>(u.mtype, 3)];
        }
        case UnitKind::Turret: return "turret";
        case UnitKind::Inhibitor: return "inhibitor";
        case UnitKind::Nexus: return "nexus";
        case UnitKind::Monster:
        case UnitKind::Boss: {
            const std::string id = Resources::slug(net::kMobNames[std::min<int>(u.name_id, int(std::size(net::kMobNames)) - 1)]);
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

void GameView::draw_units(NetClient& net, double now_s) {
    float z = view_.zoom;  // ([U-552] the turning camera gives each unit its own)
    std::vector<const DrawUnit*> order;
    for (const DrawUnit& du : draw_)
        if (dir_.shows(UnitKind(du.u.kind))) order.push_back(&du);  // [U-549]
    // back to front; equal heights keep a FIXED order (by id) — an unstable sort swapped them every frame (flicker) [U-338]
    // [U-637] the turning camera: by the nearest point of a building's body (a big tower beside me is in front of me, though its
    // middle is farther); no one can stand inside that body, so whatever is behind its near edge is behind the building
    std::unordered_map<std::uint32_t, float> near_s;
    if (cam3d_.on)
        for (const DrawUnit* d : order) {
            const net::NetUnit& u = d->u;
            float r = 0, x = d->x, y = d->y;
            if (u.kind >= std::uint8_t(UnitKind::Turret) && u.kind <= std::uint8_t(UnitKind::Nexus)) r = float(body_reach(body_by_index(u.body), u.size_pct));
            if (const float l = std::hypot(cam3d_.ex - x, cam3d_.ey - y); r > 0 && l > r) x += (cam3d_.ex - x) / l * r, y += (cam3d_.ey - y) / l * r;
            near_s[u.id] = cam3d_.project(x, y, 0).s;
        }
    std::ranges::sort(order, [&](const DrawUnit* a, const DrawUnit* b) {
        const float ya = cam3d_.on ? near_s[a->u.id] : view_.sy(a->y), yb = cam3d_.on ? near_s[b->u.id] : view_.sy(b->y);
        return ya != yb ? ya < yb : a->u.id < b->u.id;
    });
    auto height_of = [](const net::NetUnit& u) {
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
    };
    const SkyState sky = map_sky(net.start_ms + net.cur.now_ms);
    if (anim_mem_.size() > 3'000) anim_mem_.clear(), hand_.clear();  // old minions / monsters (ids are never reused)
    if (fx_born_.size() > 2'000) fx_born_.clear();  // [U-399]
    for (const LocalHit& h : net.hits)  // [U-258] who just autoattacked → attack animation
        if (h.h.is_auto) {
            AnimMem& am = anim_mem_[h.h.src];
            if (h.born > am.attacked) ++am.attack_n, am.crit = (h.h.pad & 8) != 0;  // [U-486] a new swing
            am.attacked = std::max(am.attacked, h.born);
        }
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
    for (const DrawUnit* dp : order) {
        const DrawUnit& du = *dp;
        bool bars_far = false;  // [U-637] too far for its bars and name in the turning camera (they piled up along the horizon)
        if (cam3d_.on) {  // [U-552] each unit stands in its own small view, placed by the camera
            if (camera_hides(net, du)) continue;
            const WorldPt fp = cam3d_.project(du.x, du.y, 0);
            if (!fp.ok) continue;
            uprights_until(net, near_s[du.u.id]);  // (what is farther away first)
            bars_far = cam3d_.f / fp.s > kBarsFar;  // [U-637]
            view_.cx = du.x, view_.cy = du.y, view_.zoom = fp.s * cam_unit_scale_, view_.sw = fp.x * 2, view_.sh = fp.y * 2;
            // [U-637] and the camera's own tilt there (not the classic view's: its "from above" had no height, so units became flat discs)
            view_.gy = fp.flat, view_.hz = std::max(0.35f, std::sqrt(std::max(0.f, 1.f - fp.flat * fp.flat)));  // (never 0: straight below the eye too)
            z = view_.zoom;
        } else {
            terrain_until(net, view_.sy(du.y));  // [U-389] every terrain row behind this unit first
        }
        const auto& u = du.u;
        const UnitKind kind = UnitKind(u.kind);
        const bool building = kind == UnitKind::Turret || kind == UnitKind::Inhibitor || kind == UnitKind::Nexus;  // ([U-660] draw_building)
        // [U-258] animation memory for the model sprite (before the "dead" check: the death animation plays 2 s)
        AnimMem& am = anim_mem_[u.id];
        if (u.walk != am.walk) am.walk = u.walk, am.moved = now_s;
        if (am.was_alive && !u.alive) am.died = now_s;
        am.was_alive = u.alive != 0;
        if (u.casting && !am.was_casting) am.cast_from = now_s;
        if (auto& es = emote_seen_[u.id]; u.emote != es) {  // [U-414] a new emote: its own sound (sounds/emote_<name>.wav)
            es = u.emote;
            if (u.emote < std::size(kEmoteNames))
                audio_.play(res_.sound("emote_" + std::string(kEmoteNames[u.emote])), SoundCat::Ui, 0.8f);  // sounds/emote_<name>.wav
            else if (u.emote >= net::kOwnEmoteSlot0 && u.emote < net::kOwnEmoteSlot0 + net::kOwnEmotes) {  // [U-414] its own sound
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
        am.was_casting = u.casting != 0;
        if (const bool form = (u.anim_flags & 1) != 0; form != am.was_form) {  // [U-639] a transformation's entrance: a ring as wide as its reach
            am.was_form = form;
            if (form && u.alive && kind == UnitKind::Champion && u.champ >= 0 && std::size_t(u.champ) < champions().size()) {
                const ChampionDef& cd = champions()[std::size_t(u.champ)];
                for (const SkillDef* sd : {&cd.w, &cd.e, &cd.r, &cd.t, &cd.y})
                    if (sd->kind == SkillKind::Transform) {
                        const Rgba c = sd->vis.colour ? hex(sd->vis.colour) : team_colour(u.team);
                        fx_marks_.push_back({du.x, du.y, float(sd->radius > 0 ? sd->radius : 240) / 1.5f, now_s, 0.6, std::uint32_t(c.r) << 16 | std::uint32_t(c.g) << 8 | c.b, true});
                        particles_.burst(base_element(sd->sub), sd->sub, du.x, du.y, float(sd->radius > 0 ? sd->radius : 240) * 0.5f, c, 1.f);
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
        const Rgba fill = kind == UnitKind::Champion && u.champ >= 0 ? mixc(tc, hex(champions()[std::size_t(u.champ)].colour), 45) : tc;
        float H = height_of(u) * float(u.model_pct) / 100.f;  // [U-536]
        float lift = anim == AnimSlot::FlySelf ? 60.f : 0.f;
        float air_tilt = 0;
        {  // [U-508] knocked up: a real arc over its whole time (up, down), a tumble, dust when it leaves and lands the ground
            AnimMem& air = anim_mem_[u.id];
            const bool up = anim == AnimSlot::FlyEnemy;
            if (up && !air.in_air) {
                air.in_air = true, air.air_from = now_s;
                air.air_dur = u.cc_kind == std::uint8_t(StatusKind::Airborne) && u.cc_left_cs > 0 ? std::max(0.25, u.cc_left_cs / 100.0) : 0.6;
                particles_.burst(Element::Earth, SubElement::Earth, du.x, du.y, 26, {150, 130, 100, 255}, 0.7f);
            } else if (!up && air.in_air) {
                air.in_air = false;
                particles_.burst(Element::Earth, SubElement::Earth, du.x, du.y, 30, {150, 130, 100, 255}, 1.f);
            }
            if (up) {
                const float q = std::clamp(float((now_s - air.air_from) / air.air_dur), 0.f, 1.f);
                lift = 110.f * std::sin(q * 3.14159f);
                air_tilt = 28.f * std::sin(q * 6.28318f) * (u.id % 2 ? 1.f : -1.f);
            }
        }
        if (anim == AnimSlot::Swim) H *= 0.45f;                                                        // half under water
        if (u.riding && std::ranges::any_of(comp_draw_, [&](const net::NetCompanion& c) { return c.owner == u.id && c.carrying; }))
            lift += 45.f;  // [U-407] on the companion's back (not while only waiting for it [U-429])
        if (anim == AnimSlot::Emote && u.emote == 2) lift += 8.f * float(std::abs(std::sin(now_s * 9)));  // dance bob
        if (u.pad_model == 1) {  // [U-556] riding the ice
            lift += 14.f;
            if (u.alive) for (int q = 0; q < 2; ++q) particles_.trail(Element::Water, SubElement::Ice, du.x, du.y, 26.f, float(std::min(frame_ms_, 50.0)) / 1000.f, {230, 245, 255, 255}, 2.f);
        }
        const Rgba edge = kind == UnitKind::Champion ? (u.id == net.my_unit ? Rgba{255, 230, 80} : Rgba{20, 20, 20}) : Rgba{30, 30, 30, 200};
        const SpriteSheet* sheet = nullptr;
        if (view_.hz > 0) {
            // [U-97][U-258] my champion with my chosen skin: that skin's own model if the pack has one
            if (u.id == net.my_unit && u.champ >= 0) {
                const std::string& skin = set_.prefs(champions()[std::size_t(u.champ)].name).skin;
                if (!skin.empty()) sheet = sprites_.get_dir("champions/" + Resources::champion_id(u.champ) + "/skins/" + skin + "/model");
            }
            if (!sheet && (u.anim_flags & 1) && u.champ >= 0 && u.champ < int(champions().size()) && !champions()[std::size_t(u.champ)].form_look.empty())
                for (std::size_t c = 0; c < champions().size() && !sheet; ++c)  // [U-614] the second form looks like another champion
                    if (champions()[c].name == champions()[std::size_t(u.champ)].form_look) sheet = sprites_.get(Resources::champion_id(int(c)));
            if (!sheet) {  // [U-541] the buildings have a look for each nation
                std::string id;
                sheet = building ? nation_sheet(model_id(u), u.team, id) : sprites_.get(model_id(u));
            }
            // [U-541] minions show their team on the ground (developer view)
            if (kind == UnitKind::Minion && u.alive && set_.dev_mode) ground_ring(r_, view_, du.x, du.y, 34.f, with_alpha(team_colour(u.team), 170), 24);  // [U-576] circles: developer view only
        }
        if (view_.hz > 0) {
            // footprint = the real hitbox on the ground: a grey shadow at the chosen opacity [U-176]
            const std::uint8_t ha = std::uint8_t(std::clamp(set_.hitbox_opacity, 0, 100) * 255 / 100);
            fill_shape(r_, view_, body, {110, 110, 110, ha});  // [U-522] one clean shape
            if (u.id == net.my_unit && set_.dev_mode) outline_shape(r_, view_, body, {255, 230, 80, std::uint8_t(std::max<int>(ha, 60))}, 1.f);  // [U-576]
            if (anim == AnimSlot::Swim) ground_ring(r_, view_, du.x, du.y, 50 + 10 * float(std::sin(now_s * 4)), {200, 230, 255, 160}, 24);
            if (sheet) {  // [U-258] the Blender model, as a sprite
                if (set_.fx_shadows && !building) {  // [U-501] a soft shadow grounds the model; [U-508] it stays on the ground, fainter, when the unit is in the air ([U-660] a building's: draw_building)
                    const float sr = float(body_reach(body_by_index(u.body), u.size_pct)) * 1.7f;
                    soft_disc(r_, view_.sx(du.x), view_.sy(du.y), view_.rx(sr), view_.ry(sr), {0, 0, 0, std::uint8_t(std::clamp(120.f - lift * 0.7f, 30.f, 120.f))});
                }
                // [U-486] the animation KEY for what the unit does (client/anim.hpp); the sheet falls back / remaps it
                std::string an = "idle";
                double t = now_s;
                bool hold = false;
                const bool form = (u.anim_flags & 1) != 0, dashing = (u.anim_flags & 2) != 0, hasted = (u.anim_flags & 4) != 0;
                if (!u.alive) an = "death", t = now_s - am.died, hold = true;
                else if (u.emote != 255 && u.emote < std::size(kEmoteNames)) an = "emote_" + std::string(kEmoteNames[u.emote]);
                else if (anim == AnimSlot::Frozen || anim == AnimSlot::Stunned || anim == AnimSlot::Bloodbent) {
                    an = anim == AnimSlot::Frozen ? "frozen" : anim == AnimSlot::Stunned ? "stunned" : "bloodbent";
                    t = 0;  // frozen still
                } else if (anim == AnimSlot::FlyEnemy) an = "airborne";
                else if (anim == AnimSlot::Recall) an = "recall", t = now_s - am.cast_from;
                else if (u.casting) {
                    constexpr const char* kSlotKey[] = {"p", "q", "w", "e", "r", "t", "y", "f", "g"};
                    const int sl = std::min<int>(u.casting - 1, int(std::size(kSlotKey)) - 1);
                    an = std::string("cast_") + kSlotKey[std::max(0, sl)];
                    const ChampionDef* cdp = u.champ >= 0 && u.champ < int(champions().size()) ? &champions()[std::size_t(u.champ)] : nullptr;
                    const SkillDef* sd = cdp && sl >= 0 ? (sl == 0 ? &cdp->p : sl == 2 ? &cdp->w : sl == 3 ? &cdp->e : sl == 4 ? &cdp->r : sl == 5 ? &cdp->t : sl == 6 ? &cdp->y : nullptr) : nullptr;
                    if (sd && sd->casts > 1) an += std::to_string(u.cast_stage + 1);  // cast_w1 / cast_w2 / cast_w3
                    t = now_s - am.cast_from, hold = true;
                } else if (now_s - am.attacked < 0.32) {
                    an = am.crit ? "crit" : am.attack_n % 2 ? "attack2" : "attack";  // alternating swings, crits their own
                    t = now_s - am.attacked, hold = true;
                } else if (dashing) an = "dash";
                else if (now_s - am.moved < 0.15) {
                    an = hasted ? "run" : "walk";
                    if (const SpriteSheet::Anim* w = sheet->find(form ? "form_" + an : an))  // frames follow the real steps
                        t = double(u.walk % 1024) / 1024.0 * w->n / std::max(1, w->fps);
                } else if (anim == AnimSlot::Asleep) an = "asleep";  // [U-524]
                else if (anim == AnimSlot::Charmed) an = "charmed";
                else if (anim == AnimSlot::Silenced) an = "silenced";
                else if (anim == AnimSlot::Burning) an = "burning";
                else if (anim == AnimSlot::Swim) an = "swim";
                if (form && u.alive) an = "form_" + an;  // transformed: form_walk, form_attack … (falls back to the normal one)
                // [U-260] the look of what happens to it: frozen = iced skin, burning = glowing red, wet / slowed = bluish
                Rgba tint{255, 255, 255, 255};
                if (kind == UnitKind::Minion) tint = mixc(tint, tc, 55);
                if (has_status(u, StatusKind::Wet) || has_status(u, StatusKind::Slow)) tint = mixc(tint, {170, 200, 255, 255}, 35);
                if (anim == AnimSlot::Burning || has_status(u, StatusKind::Burn))
                    tint = mixc(tint, {255, 110, 40, 255}, int(35 + 20 * std::sin(now_s * 14)));
                if (anim == AnimSlot::Frozen) tint = statue ? mixc(tint, {255, 196, 60, 255}, 88) : mixc(tint, {150, 215, 255, 255}, 70);  // ([U-589] gold)
                // [U-508] statuses that had no look at all: fear = dark purple, hex / polymorph = small + coloured, invisible = see-through (only allies get it)
                const bool critter = has_status(u, StatusKind::Hex) || has_status(u, StatusKind::Polymorph);
                if (has_status(u, StatusKind::Fear) || has_status(u, StatusKind::Terrify)) tint = mixc(tint, {120, 60, 170, 255}, 55);
                if (has_status(u, StatusKind::Charm)) tint = mixc(tint, {255, 170, 210, 255}, 45);  // [U-524]
                if (has_status(u, StatusKind::Sleep)) tint = mixc(tint, {130, 130, 200, 255}, 45);
                if (has_status(u, StatusKind::Hex)) tint = mixc(tint, {110, 230, 110, 255}, 60);
                if (has_status(u, StatusKind::Polymorph)) tint = mixc(tint, {255, 160, 220, 255}, 60);
                if (has_status(u, StatusKind::Invisible)) tint.a = 110;
                {  // [U-644] standing in a bush: drawn at about 75 % (like League of Legends), for everyone who sees it
                    const int bx = int(du.x) / kCellUnits, by = int(du.y) / kCellUnits;
                    if (u.alive && kind != UnitKind::Turret && kind != UnitKind::Inhibitor && kind != UnitKind::Nexus && Grid::in_bounds(bx, by) &&
                        net.grid.at(bx, by).bush() == Bush::Alive)
                        tint.a = std::min<std::uint8_t>(tint.a, 191);
                }
                if (!u.alive) tint = {150, 150, 150, 220};
                if (const float ht = float(now_s - am.hit); u.alive && ht >= 0 && ht < 0.15f)  // [U-633] being hit: a short flash of its own picture
                    tint = mixc(tint, mixc(am.hit_col, {255, 255, 255, 255}, 50), int(70 * (1 - ht / 0.15f)));
                if (cam3d_.on) tint = mulc(tint, cell_light(du.x, du.y));  // [U-637] under the same night / fog as the classic view
                float gy = view_.sy_h(du.y, lift);
                if (anim == AnimSlot::Swim) gy += 14 * z;  // half in the water
                Sprites::tilt = air_tilt;
                if (!set_.fx_animations && u.alive) t = 0, hold = false;  // [U-521] still pictures
                // [U-631] a building stands still; [U-637][U-660] drawn by draw_building like every building of the map (its sheet turned
                // 3/4 in the classic view, its 3D model in the turning cameras); destroyed: it leans and sinks over its death frames
                if (building) {
                    const SpriteSheet::Anim* da = sheet->find("death");
                    const float fall = u.alive || !da ? 0.f : std::clamp(float(now_s - am.died) * float(da->fps) / float(std::max(1, da->n)), 0.f, 1.f);
                    Sprites::drawn = draw_building(model_id(u), u.team, du.x, du.y, float(u.model_pct) / 100.f, tint, fall);
                } else {  // [U-663] draw_model, like everything that stands ([U-536] its size; half in the water while swimming)
                    Sprites::drawn = draw_model(*sheet, an, t, hold, du.x, du.y, anim == AnimSlot::Swim ? lift - 14 / std::max(0.35f, view_.hz) : lift, float(u.fx),
                                                float(u.fy), float(u.model_pct) / 100.f * (critter ? 0.6f : 1.f), tint);
                }
                Sprites::tilt = 0;
                if (u.alive) pic_box_[u.id] = Sprites::drawn;  // [U-627]
                if (const SpriteSheet::Anim* ia = sheet->find("idle")) {  // [U-632] its hand: from the sheet (`hand`), else hands of a figure / the top of a building
                    const float tall = (sheet->ay_of(*ia) - ia->y0) * sheet->ortho_of(*ia) * kUnitsPerMetre / 0.62f * float(u.model_pct) / 100.f;  // (the camera's tilt: 0.62)
                    hand_[u.id] = {tall * (sheet->hand_up >= 0 ? sheet->hand_up : building ? 0.9f : 0.6f), tall * (sheet->hand_fwd >= 0 ? sheet->hand_fwd : building ? 0.f : 0.2f)};
                }
                // [U-260] flames on a burning unit
                if (u.alive && has_status(u, StatusKind::Burn))
                    for (int k = 0; k < 7; ++k) {
                        const float ph = float(std::fmod(now_s * 1.6 + k * 0.143, 1.0));
                        const float fx2 = view_.sx(du.x) + float((k * 37) % 21 - 10) * z * 1.6f;
                        const float fy2 = gy - ph * H * z * view_.hz * 1.1f;
                        fill_circle(r_, fx2, fy2, (6 - 4 * ph) * z + 1, {255, std::uint8_t(200 - 150 * ph), 40, std::uint8_t(230 * (1 - ph))}, 8);
                    }
            } else {
                SDL_FRect box{1e9f, 1e9f, -1e9f, -1e9f};  // [U-627] (x0, y0, x1, y1 while growing)
                for (int i = 0; i < body.n; ++i) {  // the standing body (old placeholder: cylinders)
                    const float bx = view_.sx(float(body.c[i].x)), gy = view_.sy_h(float(body.c[i].y), lift);
                    const float rr = view_.rx(float(body.c[i].r)), top = gy - H * z * view_.hz;
                    box = {std::min(box.x, bx - rr), std::min(box.y, top - view_.ry(float(body.c[i].r))), std::max(box.w, bx + rr), std::max(box.h, gy + view_.ry(float(body.c[i].r)))};
                    fill_rect(r_, bx - rr, top, rr * 2, gy - top, mixc(fill, {0, 0, 0, 255}, 25));
                    fill_ellipse(r_, bx, gy, rr, view_.ry(float(body.c[i].r)), mixc(fill, {0, 0, 0, 255}, 25), 16);
                    fill_ellipse(r_, bx, top, rr, view_.ry(float(body.c[i].r)), fill, 16);
                }
                if (u.alive && body.n > 0) pic_box_[u.id] = {box.x, box.y, box.w - box.x, box.h - box.y};
            }
            if (u.alive) {  // [U-396] status animations (every status that changes the body gets a visible cue)
                const float sx0 = view_.sx(du.x), gy0 = view_.sy(du.y);
                const float rb = float(body_reach(body_by_index(u.body), u.size_pct));
                const float ph = float(std::fmod(now_s, 1.0));
                if (has_status(u, StatusKind::WaterRide)) {  // a column of water carries the rider: rising rings + spray
                    const float top = view_.sy_h(du.y, lift);
                    fill_rect(r_, sx0 - 16 * z, top, 32 * z, gy0 - top, {70, 150, 240, 150});
                    for (int k = 0; k < 4; ++k) {
                        const float f = float(std::fmod(now_s * 1.5 + k * 0.25, 1.0));
                        fill_ellipse(r_, sx0, gy0 - (gy0 - top) * f, 18 * z * (1.2f - f * 0.4f), 5 * z, {190, 230, 255, std::uint8_t(200 * (1 - f))}, 14);
                    }
                    ground_ring(r_, view_, du.x, du.y, rb + 18 + 10 * ph, {150, 210, 255, std::uint8_t(200 * (1 - ph))}, 24);
                }
                if (has_status(u, StatusKind::Shield)) {  // a shimmering bubble
                    const std::uint8_t a = std::uint8_t(70 + 40 * std::sin(now_s * 4));
                    fill_ellipse(r_, sx0, view_.sy_h(du.y, lift + H * 0.5f), (rb + 14) * z, (H * 0.5f + 16) * z * view_.hz + 6 * z, {200, 230, 255, a}, 24);
                }
                if (has_status(u, StatusKind::Haste))  // wind streaks behind the body
                    for (int k = 0; k < 3; ++k) {
                        const float bx = sx0 - float(u.fx) / kOne * (20 + 12 * float(k)) * z, by = view_.sy_h(du.y - float(u.fy) / kOne * (20 + 12 * float(k)), lift + 10 + 12 * float(k));
                        line(r_, bx, by, bx - float(u.fx) / kOne * 22 * z, by - float(u.fy) / kOne * 6 * z, {230, 240, 255, std::uint8_t(180 - 50 * k)});
                    }
                if (has_status(u, StatusKind::Root))  // stone / vines grip the feet
                    for (int k = 0; k < 6; ++k) {
                        const float a = float(k) * 1.047f;
                        const float px = du.x + std::cos(a) * rb, py = du.y + std::sin(a) * rb;
                        line(r_, view_.sx(px), view_.sy(py), view_.sx(px), view_.sy_h(py, 18), {110, 140, 70, 230});
                    }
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
                            fill_ellipse(r_, sx0, view_.sy_h(du.y, lift + H * 0.5f), (rb + 14) * z, (H * 0.5f + 16) * z * view_.hz + 6 * z,
                                         with_alpha(a.colour, std::uint8_t(a.colour.a / 3 + 20 * std::sin(now_s * 3))), 20);
                            break;
                    }
                }
                if (u.anim_flags & 8) {  // [U-614] empowered autoattacks wait: a pulsing glow in the striking hand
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
                    const float t = float(now_s - am.cast_from), up = std::min(1.f, t / 0.35f);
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
                if (!sheet) fill_circle(r_, view_.sx(hx), hy_s, hr * z, mixc(fill, {255, 255, 255, 255}, 35), 14);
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
                    case AnimSlot::Frozen:  // ice block ([U-589] stasis: a gold sheen with a slow glint running up the statue)
                        if (statue) {
                            fill_rect(r_, hx_s - 22 * z, hy_s - 10 * z, 44 * z, H * z * view_.hz + 20 * z, {255, 205, 80, 70});
                            const float glint = float(std::fmod(now_s * 0.8, 1.0));
                            fill_rect(r_, hx_s - 22 * z, hy_s - 10 * z + (H * z * view_.hz + 20 * z) * (1.f - glint), 44 * z, 4 * z + 1, {255, 245, 190, 160});
                        } else {
                            fill_rect(r_, hx_s - 24 * z, hy_s - 10 * z, 48 * z, H * z * view_.hz + 20 * z, {190, 235, 255, 110});
                        }
                        break;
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
                    case AnimSlot::Emote:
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
                                const SDL_FRect d{std::round(hx_s - s2 / 2), std::round(hy_s - 40 * z - s2), s2, s2};
                                SDL_RenderTexture(r_, pic, nullptr, &d);
                            }
                        } else if (u.emote < std::size(kEmoteNames)) {
                            // [U-414] the emote's picture from the resource pack (emotes/<name>/emote.png; a pack can reskin it),
                            // else its name in a bubble
                            const std::string id(kEmoteNames[u.emote]);
                            if (SDL_Texture* pic = res_.texture("emotes/" + id + "/emote.png")) {
                                const float s2 = 56 * std::max(0.6f, z);
                                const SDL_FRect d{std::round(hx_s - s2 / 2), std::round(hy_s - 40 * z - s2), s2, s2};
                                SDL_RenderTexture(r_, pic, nullptr, &d);
                            } else {
                                const std::string e = tr(id);
                                fill_rect(r_, hx_s - text_w(e) / 2 - 4, hy_s - 40 * z - 14, text_w(e) + 8, 14, {255, 255, 255, 220});
                                text(r_, hx_s - text_w(e) / 2, hy_s - 40 * z - 11, e, {20, 20, 20});
                            }
                        }
                        break;
                    default: break;
                }
            }
        } else {  // developer view: flat circles, full hitboxes [U-198]
            if (lift > 0)
                for (int i = 0; i < body.n; ++i) fill_circle(r_, view_.sx(float(body.c[i].x)) + 6, view_.sy(float(body.c[i].y)) + 10, float(body.c[i].r) * z, {0, 0, 0, 70});
            for (int i = 0; i < body.n; ++i) fill_circle(r_, view_.sx(float(body.c[i].x)), view_.sy(float(body.c[i].y)) - (lift > 0 ? 8 : 0), float(body.c[i].r) * z, fill);
            outline_shape(r_, view_, body, edge, kind == UnitKind::Champion ? 2.f : 1.f);
            if (kind == UnitKind::Champion || kind == UnitKind::Minion || kind == UnitKind::Monster || kind == UnitKind::Boss) {
                const float hr = (kind == UnitKind::Minion ? 6.f : 8.f) * float(u.size_pct) / 100.f;
                const float fwd = (kind == UnitKind::Boss || u.body == 4 ? 40.f : 20.f) * float(u.size_pct) / 100.f;
                fill_circle(r_, view_.sx(du.x + float(face.x) * fwd / kOne), view_.sy(du.y + float(face.y) * fwd / kOne), hr * z, with_alpha(mixc(fill, {255, 255, 255, 255}, 35), 150), 12);
            }
            text(r_, view_.sx(du.x) + 12, view_.sy(du.y) - 4, anim_name(anim), {200, 255, 200, 160});  // dev: the slot name
        }
        if (!u.alive) continue;
        const View unit_view = view_;  // [U-552]
        deferred.push_back([=, this, &net] {  // [U-389] bars / names / CC timers after ALL sprites and terrain rows
        view_ = unit_view;
        if (!dir_.bars) return;  // [U-549]
        // ---- bars [U-155][U-166]
        const bool is_struct = u.kind >= std::uint8_t(UnitKind::Turret) && u.kind <= std::uint8_t(UnitKind::Nexus);
        const float bw = kind == UnitKind::Champion ? 96 : is_struct ? 110 : kind == UnitKind::Boss ? 120 : 40;
        const float bh = kind == UnitKind::Champion ? 10 : is_struct ? 8 : 5;
        const float bx = view_.sx(du.x) - bw / 2;
        float by = view_.sy_h(du.y, lift + H + (view_.hz > 0 ? 30.f : 0.f)) - float(body_reach(body_by_index(u.body), u.size_pct)) * z * (view_.hz > 0 ? 0.4f : 1.f) - 18;
        if (cam3d_.on) {  // [U-637] over its picture / model as drawn; none when far away or off the screen
            if (const auto pb = pic_box_.find(u.id); pb != pic_box_.end() && pb->second.h > 0) by = pb->second.y - bh - 8;
            if (bars_far || bx + bw < 0 || bx > cam3d_.cx * 2 || by + bh < 0 || by > cam3d_.cy * 2) return;
        }
        const Rgba hc = u.team == net.my_team ? (u.id == net.my_unit ? Rgba{90, 220, 70} : Rgba{70, 160, 255})
                        : u.team == 2 ? Rgba{230, 170, 60} : Rgba{230, 60, 50};
        draw_health_bar(bx, by, bw, bh, u.hp / 100, u.hp_max / 100, u.shield, u.shield_sub, hc, kind == UnitKind::Champion || is_struct || kind == UnitKind::Boss);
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
                text(r_, mx + 1, below + 3, m.tag, {255, 255, 255});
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
            if (set_.show_names && dir_.names && it != net.roster.end()) text(r_, bx, by - 22, std::format("{} {}", u.level, it->second.name), {240, 240, 240});
        }
        });
    }
    if (cam3d_.on) uprights_until(net, 1e9f);
    else terrain_until(net, 1e9f);  // the rows in front of every unit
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

// ---------------------------------------------------------------- pings [U-246]
// [U-657] Dota-like things on the map: items and neutral items lying on the ground, runes (a glowing orb in the rune's colour, its
// name when near) and couriers (a small bird flying in its team's colour, its owner's name)
void GameView::draw_pickups(NetClient& net, double now_s) {
    static constexpr Rgba kRuneCol[] = {{70, 120, 255, 255}, {255, 70, 50, 255}, {255, 225, 80, 255}, {175, 120, 255, 255}, {80, 220, 90, 255},
                                        {240, 100, 230, 255}, {150, 210, 255, 255}, {255, 190, 40, 255}, {60, 170, 230, 255}, {210, 170, 255, 255}};
    static_assert(std::size(kRuneCol) == std::size_t(RuneKind::Count));
    for (const net::NetPickup& p : net.cur.pickups) {
        const float bob = 6.f * float(std::sin(now_s * 3 + p.id));
        const WorldPt g = world_pt(float(p.x), float(p.y), 0);
        if (!g.ok) continue;
        if (p.kind == 2 && p.what >= 0 && p.what < std::int16_t(RuneKind::Count)) {  // a rune
            const Rgba c = kRuneCol[std::size_t(p.what)];
            const WorldPt t = world_pt(float(p.x), float(p.y), 40 + bob);
            soft_disc(r_, g.x, g.y, 40 * g.s, 40 * g.s * g.flat, {c.r, c.g, c.b, 110}, true);
            if (!t.ok) continue;
            soft_disc(r_, t.x, t.y, 26 * t.s, 26 * t.s, {c.r, c.g, c.b, 150}, true);
            fill_circle(r_, t.x, t.y, 12 * t.s, c, 18);
            circle(r_, t.x, t.y, 12 * t.s, {255, 255, 255, 210}, 18);
            if (view_.zoom > 0.5f) {
                const std::string n = tr(kRuneNames[std::size_t(p.what)]);
                text(r_, t.x - text_w(n) / 2, t.y - 26 * t.s - 10, n, {c.r, c.g, c.b, 255});
            }
        } else if (p.kind == 0 || p.kind == 1) {  // an item on the ground
            const float sz = std::max(14.f, 30 * g.s);
            fill_ellipse(r_, g.x, g.y, sz * 0.7f, sz * 0.7f * g.flat, {0, 0, 0, 100}, 16);
            const float ix = g.x - sz / 2, iy = g.y - sz - 4 * g.s + bob * 0.3f * g.s;
            if (p.kind == 0 && p.what >= 0 && p.what < std::int16_t(kItems.size())) {
                draw_item_icon(r_, p.what, ix, iy, sz);
            } else if (p.kind == 1 && p.what >= 0 && std::size_t(p.what) < neutral_items().size()) {
                const ItemDef& d = neutral_items()[std::size_t(p.what)].item;
                if (SDL_Texture* tex = res_.item_icon(d.name)) {
                    const SDL_FRect dst{ix, iy, sz, sz};
                    SDL_RenderTexture(r_, tex, nullptr, &dst);
                } else {
                    fill_rect(r_, ix, iy, sz, sz, {70, 120, 60, 255});
                }
                rect(r_, ix, iy, sz, sz, {150, 230, 120});  // a neutral item: a green frame
            }
        } else if (p.kind == 3) {  // a courier: a small bird, wings beating
            const auto it = net.roster.find(p.id);
            const Rgba tc = team_colour(it != net.roster.end() ? it->second.team : 2);
            const WorldPt t = world_pt(float(p.x), float(p.y), 110 + bob);
            fill_ellipse(r_, g.x, g.y, 14 * g.s, 14 * g.s * g.flat, {0, 0, 0, 80}, 12);
            if (!t.ok) continue;
            const float w = 22 * t.s, flap = 10 * t.s * float(std::sin(now_s * 12 + p.id));
            fill_ellipse(r_, t.x, t.y, 10 * t.s, 7 * t.s, {235, 220, 190, 255}, 14);
            line(r_, t.x - 4 * t.s, t.y, t.x - w, t.y - flap, tc), line(r_, t.x + 4 * t.s, t.y, t.x + w, t.y - flap, tc);
            line(r_, t.x - 4 * t.s, t.y + 1, t.x - w, t.y - flap + 2, tc), line(r_, t.x + 4 * t.s, t.y + 1, t.x + w, t.y - flap + 2, tc);
            fill_rect(r_, t.x - 4 * t.s, t.y + 5 * t.s, 8 * t.s, 6 * t.s, {150, 100, 50, 255});  // the parcel it carries
            if (view_.zoom > 0.5f && it != net.roster.end() && p.id == net.my_unit) {  // (only mine is named: they wait together at home)
                const std::string n = trf("{}'s courier", it->second.name);
                text(r_, t.x - text_w(n) / 2, t.y - 22 * t.s - 10, n, {230, 230, 230, 220});
            }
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

// [U-407] travel companions: a simple drawn animal per kind (placeholder until the models are made); the rider
// stands on its back while it carries them home
void GameView::draw_companions(NetClient& net, double now_s) {
    const float z = view_.zoom;
    struct KeepPrev {  // the owners seen this frame become "seen before" for the next frame
        GameView& g;
        ~KeepPrev() {
            g.comp_prev_.clear();
            for (const auto& c : g.comp_draw_) g.comp_prev_.push_back(c.owner);
        }
    } keep{*this};
    for (const auto& c : comp_draw_) {
        // [U-543] snapshots come less often than frames: it glides between them instead of hopping, and it is not fooled by still frames
        auto [sm, new_sm] = companion_smooth_.try_emplace(c.owner, std::pair<float, float>{float(c.x), float(c.y)});
        const float far2 = (float(c.x) - sm->second.first) * (float(c.x) - sm->second.first) + (float(c.y) - sm->second.second) * (float(c.y) - sm->second.second);
        const float follow = far2 > 900.f * 900.f ? 1.f : 1.f - float(std::exp(-frame_ms_ / 70.0));  // (a jump: at once) [U-597] the same at every frame rate
        sm->second.first += (float(c.x) - sm->second.first) * follow, sm->second.second += (float(c.y) - sm->second.second) * follow;
        const float wx = sm->second.first, wy = sm->second.second;
        const float sx = view_.sx(wx), gy = view_.sy(wy);
        const float edge = 200 + 200 * z;  // [U-630] the biggest companion picture (5 m) at this zoom: it may show while its feet are off the screen
        if (sx < -edge || gy < -edge || sx > view_.sw + edge || gy > view_.sh + edge) continue;
        const float bob = float(std::sin(now_s * 10)) * 3 * z;
        const CompanionKind k = CompanionKind(std::min<int>(c.kind, int(CompanionKind::Count) - 1));
        if (std::ranges::find(comp_prev_, c.owner) == comp_prev_.end())  // [U-407] its call when it shows up (sounds/companion_<kind>.wav)
            audio_.play(res_.sound(std::format("companion_{}", int(k))), SoundCat::Effects, 0.8f);
        const bool flies = k == CompanionKind::SkyBison || k == CompanionKind::Dragon;
        const float h = flies ? 70.f : 0.f, top = view_.sy_h(wy, h) + bob;
        ground_fill(r_, view_, wx, wy, flies ? 60.f : 40.f, {0, 0, 0, 70}, 18);  // shadow
        // the model (tools/art/make_models.py: companion_<name>) — the drawn shapes below are the fallback
        static const char* kModel[] = {"companion_sky_bison", "companion_polar_bear_dog", "companion_monkey_cat", "companion_shirshu",
                                       "companion_badgermole", "companion_dragon", "companion_rhino_lizard", "companion_running_lizard", "companion_deer_cat"};
        if (const SpriteSheet* sh = view_.hz > 0 ? sprites_.get(kModel[std::size_t(k)]) : nullptr) {
            // [U-389] the facing changes only when it really moved (it stood still = keep the last direction)
            auto [lx, fresh] = companion_last_x_.try_emplace(c.owner, float(c.x));
            auto [ly, fresh2] = companion_last_y_.try_emplace(c.owner, float(c.y));
            const float ddx = float(c.x) - lx->second, ddy = float(c.y) - ly->second;
            auto& face = companion_face_[c.owner];
            double& moved_at = companion_moved_[c.owner];
            if (ddx * ddx + ddy * ddy > 18.f * 18.f) face = {ddx, ddy}, lx->second = float(c.x), ly->second = float(c.y);  // (a real step, not a wobble: no turning back and forth)
            if (ddx != 0 || ddy != 0) moved_at = now_s;
            draw_model(*sh, c.carrying || now_s - moved_at < 0.25 ? "walk" : "idle", now_s, false, wx, wy, h, face.first, face.second, 1, {255, 255, 255, 255});  // [U-663]
            continue;
        }
        switch (k) {
            case CompanionKind::SkyBison:  // big white body, brown arrow, six legs
                fill_ellipse(r_, sx, top, 58 * z, 30 * z, {245, 240, 230, 255}, 24);
                fill_ellipse(r_, sx + 46 * z, top - 8 * z, 20 * z, 16 * z, {240, 235, 225, 255}, 16);
                fill_rect(r_, sx - 30 * z, top - 26 * z, 70 * z, 6 * z, {150, 100, 60, 255});
                for (int l = 0; l < 3; ++l) fill_rect(r_, sx - 30 * z + float(l) * 26 * z, top + 20 * z, 8 * z, 12 * z, {230, 225, 215, 255});
                break;
            case CompanionKind::PolarBearDog:
                fill_ellipse(r_, sx, top - 22 * z, 40 * z, 22 * z, {250, 250, 252, 255}, 20);
                fill_ellipse(r_, sx + 34 * z, top - 34 * z, 15 * z, 13 * z, {250, 250, 252, 255}, 14);
                for (int l = 0; l < 4; ++l) fill_rect(r_, sx - 28 * z + float(l) * 17 * z, top - 6 * z, 7 * z, 10 * z, {235, 235, 240, 255});
                break;
            case CompanionKind::MonkeyCat:
                fill_ellipse(r_, sx, top - 16 * z, 22 * z, 14 * z, {200, 140, 70, 255}, 16);
                fill_circle(r_, sx + 18 * z, top - 26 * z, 10 * z, {210, 150, 80, 255}, 12);
                line(r_, sx - 20 * z, top - 18 * z, sx - 36 * z, top - 36 * z + bob, {190, 130, 60, 255});
                break;
            case CompanionKind::Shirshu:  // long low body, no eyes, a long tongue
                fill_ellipse(r_, sx, top - 16 * z, 46 * z, 15 * z, {120, 105, 140, 255}, 20);
                fill_ellipse(r_, sx + 42 * z, top - 18 * z, 13 * z, 10 * z, {135, 120, 150, 255}, 14);
                line(r_, sx + 54 * z, top - 16 * z, sx + 68 * z, top - 12 * z + bob, {220, 90, 120, 255});
                break;
            case CompanionKind::Badgermole:  // digs: a mound of earth moving with it
                fill_ellipse(r_, sx, top - 10 * z, 40 * z, 18 * z, {110, 90, 70, 255}, 20);
                fill_ellipse(r_, sx + 30 * z, top - 18 * z, 14 * z, 11 * z, {90, 75, 60, 255}, 14);
                for (int d = 0; d < 4; ++d) fill_circle(r_, sx - 30 * z - float(d) * 10 * z, gy - float(d % 2) * 4 * z, 4 * z, {130, 110, 85, 200}, 6);
                break;
            case CompanionKind::RhinoLizard:  // [U-560] wide, low, a horn on the nose, spines on the back
                fill_ellipse(r_, sx, top - 16 * z, 50 * z, 19 * z, {102, 117, 90, 255}, 22);
                fill_ellipse(r_, sx + 44 * z, top - 20 * z, 16 * z, 12 * z, {110, 125, 96, 255}, 14);
                line(r_, sx + 56 * z, top - 26 * z, sx + 66 * z, top - 40 * z, {220, 203, 142, 255});
                for (int s = 0; s < 4; ++s) line(r_, sx - 24 * z + float(s) * 14 * z, top - 33 * z, sx - 20 * z + float(s) * 14 * z, top - 42 * z, {220, 203, 142, 255});
                break;
            case CompanionKind::RunningLizard:  // [U-560] thin, high legs, a frill behind the head, a long tail
                fill_ellipse(r_, sx, top - 28 * z, 30 * z, 10 * z, {184, 116, 60, 255}, 18);
                fill_ellipse(r_, sx + 30 * z, top - 34 * z, 11 * z, 8 * z, {190, 122, 66, 255}, 12);
                fill_ellipse(r_, sx + 22 * z, top - 38 * z, 4 * z, 11 * z, {58, 42, 32, 255}, 10);
                line(r_, sx - 28 * z, top - 28 * z, sx - 58 * z, top - 20 * z + bob, {184, 116, 60, 255});
                for (int l = 0; l < 2; ++l) line(r_, sx - 10 * z + float(l) * 20 * z, top - 20 * z, sx - 12 * z + float(l) * 20 * z + bob, top, {160, 100, 50, 255});
                break;
            case CompanionKind::DeerCat:  // [U-560] slim, long legs, antlers and pointed ears
                fill_ellipse(r_, sx, top - 32 * z, 26 * z, 12 * z, {196, 152, 104, 255}, 18);
                fill_circle(r_, sx + 26 * z, top - 44 * z, 9 * z, {200, 158, 110, 255}, 12);
                line(r_, sx + 24 * z, top - 52 * z, sx + 18 * z, top - 70 * z, {242, 232, 210, 255});
                line(r_, sx + 30 * z, top - 52 * z, sx + 36 * z, top - 70 * z, {242, 232, 210, 255});
                for (int l = 0; l < 4; ++l) fill_rect(r_, sx - 18 * z + float(l) * 11 * z, top - 22 * z, 3 * z, 22 * z, {180, 138, 92, 255});
                break;
            default:  // Dragon: long red body with gold, wings
                fill_ellipse(r_, sx, top, 54 * z, 14 * z, {190, 40, 30, 255}, 22);
                fill_ellipse(r_, sx + 50 * z, top - 6 * z, 15 * z, 11 * z, {200, 50, 35, 255}, 14);
                line(r_, sx - 10 * z, top, sx - 30 * z, top - 40 * z + bob * 3, {230, 180, 60, 255});
                line(r_, sx + 10 * z, top, sx - 4 * z, top - 42 * z + bob * 3, {230, 180, 60, 255});
                break;
        }
        if (!c.carrying) {  // coming: the name over it
            const std::string n = tr(kCompanionNames[std::size_t(k)]);
            text(r_, sx - text_w(n, 0.8f) / 2, top - 50 * z, n, {230, 230, 230}, 0.8f);
        }
    }
}

// [U-365] a dead camp shows its respawn time on the ground where it comes back
void GameView::draw_camp_timers(NetClient& net) {
    for (const auto& c : net.cur.camps) {
        if (c.respawn_s == 0) continue;
        const float wx = float(c.x * kCellUnits + 16), wy = float(c.y * kCellUnits + 16);
        const float sx = view_.sx(wx), sy = view_.sy(wy);
        if (sx < -50 || sy < -50 || sx > view_.sw + 50 || sy > view_.sh + 50) continue;
        const std::string t = std::format("{}:{:02}", c.respawn_s / 60, c.respawn_s % 60);
        text(r_, sx - text_w(t, 1.2f) / 2, sy - 8, t, c.epic ? Rgba{255, 210, 80} : Rgba{220, 220, 220}, 1.2f);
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
        if (t < float(std::min(frame_ms_, 50.0)) / 1000.f && lh.h.amount > 0)  // [U-503] a new hit: a few sparks of its kind
            particles_.burst(lh.h.pad & 2 ? Element::None : base_element(SubElement(lh.h.sub)), SubElement(lh.h.sub), dst->x, dst->y, 18,
                             lh.h.pad & 2 ? Rgba{255, 190, 120, 255} : hex(element_colour(base_element(SubElement(lh.h.sub)))), lh.h.is_auto ? 0.35f : 0.7f);
        if (cam3d_.on) {  // [U-552]
            const WorldPt hp = cam3d_.project(dst->x, dst->y, 0);
            if (!hp.ok) continue;
            view_.cx = dst->x, view_.cy = dst->y, view_.zoom = hp.s * cam_unit_scale_, view_.sw = hp.x * 2, view_.sh = hp.y * 2;
        }
        float dx = view_.sx(dst->x), dy = view_.sy_h(dst->y, 70);
        const auto box = pic_box_.find(dst->u.id);  // [U-633] the picture as drawn: the hit lands on it, the numbers rise from its top
        if (set_.dev_mode) {  // [U-545][U-570] lines and the white dot only in the developer view (its flat circles have no picture)
            if (lh.h.is_auto && src && t < 0.18f) {
                const float sx2 = view_.sx(src->x), sy2 = view_.sy_h(src->y, 50);
                for (int k = -1; k <= 1; ++k) line(r_, sx2 + float(k), sy2, dx + float(k), dy, {255, 255, 255, 220});
                fill_circle(r_, dx, dy, 10.f * (1 - t * 4), {255, 255, 255, 180}, 12);
            }
        } else if (lh.h.amount > 0 && box != pic_box_.end()) {  // a burst on the picture, at the hit height, sized to the unit
            const SDL_FRect& b = box->second;
            const Rgba ec = lh.h.pad & 2 ? Rgba{255, 190, 120, 255} : hex(element_colour(base_element(SubElement(lh.h.sub))));
            draw_hit_impact(b.x + b.w / 2, b.y + b.h * 0.45f, std::clamp(b.w * (lh.h.is_auto ? 0.35f : 0.5f), 8.f, 160.f), ec, t, lh.h.dst * 2654435761u + std::uint32_t(lh.born * 1000));
        }
        if (box != pic_box_.end() && !set_.dev_mode) dx = box->second.x + box->second.w / 2, dy = box->second.y + 20;  // (numbers: above the head)
        const bool mine = lh.h.src == net.my_unit, on_me = lh.h.dst == net.my_unit;
        if (!mine && !on_me && dst->u.kind == std::uint8_t(UnitKind::Minion)) continue;  // keep the screen clean
        // big hits are flashier (bigger, bounce) — NOT crits [U-221]
        const bool big = lh.h.amount * 4 >= dst->u.hp_max / 100 || lh.h.amount >= 300;
        const bool sweet = (lh.h.pad & 1) != 0;
        Rgba c = damage_colour(lh.h);
        if (on_me) c = mixc(c, {255, 60, 60, 255}, 40);
        const std::uint8_t al = std::uint8_t(std::clamp(255.f * (1.f - t / 0.9f), 0.f, 255.f));
        const bool dot = (lh.h.pad & 4) != 0;  // [U-254] damage over time (burn): small, drifts right, no bounce
        const float scale = dot ? (mine || on_me ? 1.4f : 1.1f) : (big ? 3.f : mine || on_me ? 2.f : 1.5f) * (t < 0.08f ? 1.3f : 1.f);
        const float side = dot ? 26.f + 30.f * t : float(int(lh.h.dst + lh.h.amount) % 9 - 4) * 4 * t * 10;
        const bool crit = (lh.h.pad & 8) != 0;  // [U-463] crits: bigger, "!!"
        const std::string s = crit ? std::format("{}!!", lh.h.amount) : sweet ? std::format("{}!", lh.h.amount) : std::format("{}", lh.h.amount);
        if (crit) {
            outlined(r_, dx - text_w(s, scale * 1.3f) / 2 + side, dy - 30 - 60 * t + 40 * t * t, s, with_alpha(c, al), scale * 1.3f);
            continue;
        }
        outlined(r_, dx - text_w(s, scale) / 2 + side, dy - 30 - 60 * t + 40 * t * t, s, with_alpha(c, al), scale);
    }
}

namespace {
float rad_for_core(const net::NetFx& f) { return float(std::max<int>({int(f.radius), f.width / 2, 8})); }
}  // namespace

// ---------------------------------------------------------------- [U-459] the programmable skill look
// Every skill effect is drawn on its EXACT hitbox (fx_shape = the server's shape); SkillDef::vis adds steps on top of
// it: glow (soft edge rings), trail (where it was), particles (sparks inside the hitbox), flash (a ring at the start
// and where it ends) and mark (a ground mark it leaves for mark_ms). 0 everywhere = the default for its shape.
void GameView::draw_fx_look(const net::NetFx& f, const Shape& s, std::uint32_t col, double now_s) {
    const FxKind k = FxKind(f.kind);
    const Rgba c = hex(col);
    const float rad = float(std::max<int>({f.radius, f.width / 2, 8}));
    if (k != FxKind::Steam && k != FxKind::Auto && k != FxKind::TowerShot)  // [U-503] particles of its bending, on the real hitbox
        particles_.trail(base_element(SubElement(f.sub)), SubElement(f.sub), float(f.x), float(f.y), k == FxKind::Bolt || k == FxKind::Boulder ? rad * 0.5f : rad,
                         float(std::min(frame_ms_, 50.0)) / 1000.f, c, 1.f + float(f.vpart) / 10.f);
    if (set_.fx_glow && k != FxKind::Steam) {  // [U-501] every skill lights its surroundings (bloom picks up the bright core)
        const bool small = k == FxKind::Bolt || k == FxKind::Auto || k == FxKind::TowerShot;
        const float gr = rad * (small ? 3.f : k == FxKind::Field ? 1.2f : 1.7f);
        const int ga = std::min(255, (small ? 190 : k == FxKind::Field ? 45 : 110) + f.vglow / 3);
        soft_disc(r_, view_.sx(float(f.x)), view_.sy(float(f.y)), view_.rx(gr), view_.ry(gr), with_alpha(c, std::uint8_t(ga)), true);
    }
    const std::uint8_t trail = f.vtrail ? f.vtrail : k == FxKind::Bolt || k == FxKind::Boulder ? 5 : 0;
    const std::uint8_t flash = f.vflash ? f.vflash : k == FxKind::Burst || k == FxKind::Bolt ? 1 : 0;
    auto [it, fresh] = fx_track_.try_emplace(f.id);
    FxTrack& t = it->second;
    // [U-639] a swing from the caster (line / cone): its flash, sparks and mark lie on its shape, not in a circle around the caster
    const bool swing = from_caster(k, Geo(f.geo)) && f.length > 0;
    if (swing) t.shape = s;
    const float mx = swing ? float(f.x) + float(f.dx) / float(kOne) * float(f.length) * 0.55f : float(f.x);
    const float my = swing ? float(f.y) + float(f.dy) / float(kOne) * float(f.length) * 0.55f : float(f.y);
    const float mr = swing ? std::max(rad, float(f.length) * 0.4f) : rad;
    if (fresh && flash) fx_marks_.push_back({float(f.x), float(f.y), rad * 0.8f, now_s, 0.25, col, true, t.shape});
    if (fresh) particles_.burst(base_element(SubElement(f.sub)), SubElement(f.sub), mx, my, mr, c, 0.6f);  // [U-503]
    if (fresh || std::hypot(float(f.x) - t.x, float(f.y) - t.y) > 6) {  // a new trail point every few units of travel
        std::move_backward(t.hist.begin(), t.hist.end() - 1, t.hist.end());
        t.hist[0] = {float(f.x), float(f.y)};
        t.nh = std::uint8_t(std::min<int>(t.nh + 1, int(t.hist.size())));
    }
    t.x = mx, t.y = my, t.r = mr, t.col = col, t.flash = flash, t.mark_ms = f.vmark_ms, t.seen = now_s, t.sub = f.sub;
    for (int i = 1; i < std::min<int>(t.nh, trail + 1); ++i) {  // the trail: shrinking, fading copies behind it
        const float q = 1.f - float(i) / float(trail + 1);
        ground_fill(r_, view_, t.hist[std::size_t(i)].first, t.hist[std::size_t(i)].second, rad * (0.4f + 0.5f * q), with_alpha(c, std::uint8_t(110 * q)), 14);
    }
    if (f.vglow)
        for (int g = 1; g <= 3; ++g)
            outline_shape(r_, view_, s, with_alpha(mixc(c, {255, 255, 255, 255}, 30), std::uint8_t(f.vglow / (g + 1))), 2.f + float(g * f.vglow) / 60.f);
}

void GameView::draw_fx_marks(double now_s) {
    std::erase_if(fx_marks_, [&](const FxMark& m) { return now_s - m.t0 > m.dur; });
    if (fx_marks_.size() > 400) fx_marks_.erase(fx_marks_.begin(), fx_marks_.end() - 400);
    for (const FxMark& m : fx_marks_) {
        const float q = float((now_s - m.t0) / m.dur);
        const Rgba c = hex(m.col);
        if (m.shape.n > 0) {  // [U-639] the swing's own shape: a flash of it, or its picture / colour fading where it hit
            if (m.flash) {
                fill_shape(r_, view_, m.shape, with_alpha(mixc(c, {255, 255, 255, 255}, 35), std::uint8_t(110 * (1 - q))));
                outline_shape(r_, view_, m.shape, with_alpha(mixc(c, {255, 255, 255, 255}, 45), std::uint8_t(230 * (1 - q))), 2.f);
            } else if (m.pic) {
                fill_shape_picture(r_, view_, m.shape, m.pic, m.dx, m.dy, m.pf, m.pn, {255, 255, 255, std::uint8_t(200 * (1 - q) * (1 - q))});
            } else {
                fill_shape(r_, view_, m.shape, with_alpha(mixc(c, {0, 0, 0, 255}, 55), std::uint8_t(120 * (1 - q))));
            }
            continue;
        }
        if (m.flash) {
            ground_ring(r_, view_, m.x, m.y, m.r * (0.6f + 0.9f * q), with_alpha(mixc(c, {255, 255, 255, 255}, 45), std::uint8_t(230 * (1 - q))), 32);
            ground_fill(r_, view_, m.x, m.y, m.r * (0.5f + 0.5f * q), with_alpha(c, std::uint8_t(90 * (1 - q))), 20);
        } else {
            ground_fill(r_, view_, m.x, m.y, m.r, with_alpha(mixc(c, {0, 0, 0, 255}, 55), std::uint8_t(120 * (1 - q))), 20);
        }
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
        if (t.radius == 0) {  // [U-524] a grapple: an arm of water, a line of ice, a cable
            const SubElement gs = SubElement(t.sub);
            c = gs == SubElement::Ice ? Rgba{190, 240, 255, 255} : gs == SubElement::Metal ? Rgba{180, 186, 200, 255} : hex(element_colour(base_element(gs)));
            const float gx0 = view_.sx(float(t.sx)), gy0 = view_.sy_h(float(t.sy), 40), gx1 = view_.sx(float(t.dx)), gy1 = view_.sy_h(float(t.dy), 30);
            for (int w = -2; w <= 2; ++w) line(r_, gx0 + float(w), gy0, gx1 + float(w), gy1, with_alpha(c, std::uint8_t(w == 0 ? 255 : 150)));
            fill_circle(r_, gx1, gy1, 5 + view_.zoom * 3, c, 10);
            continue;
        }
        ground_ring(r_, view_, float(t.ax), float(t.ay), float(t.radius), with_alpha(c, 200), 64);
        ground_fill(r_, view_, float(t.ax), float(t.ay), float(t.radius) * (1 - q), with_alpha(c, 45), 48);  // fills up until it pulls
        const float x0 = view_.sx(float(t.sx)), y0 = view_.sy_h(float(t.sy), 40), x1 = view_.sx(float(t.dx)), y1 = view_.sy_h(float(t.dy), 40);
        for (int i = 0; i <= 10; ++i) {  // chain links
            const float u = float(i) / 10.f;
            fill_circle(r_, x0 + (x1 - x0) * u, y0 + (y1 - y0) * u, 2.5f + view_.zoom, with_alpha(mixc(c, {40, 40, 40, 255}, i % 2 ? 40 : 0), 230), 6);
        }
        const std::string s = std::format("{:.1f}", std::max(0, t.left_ms) / 1000.0);
        outlined(r_, x1 - text_w(s) / 2, y1 - 30, s, c, 1);
    }
}

// ---------------------------------------------------------------- the whole world
void GameView::draw_world(NetClient& net, double now_s) {
    const Snapshot& cur = net.cur;
    const float z = view_.zoom;
    // map + fog: the visible world rectangle (from the 4 screen corners), clamped to the map
    fill_rect(r_, 0, 0, view_.sw, view_.sh, {12, 30, 70, 255});
    const float wx0 = std::clamp(std::min(view_.wx(0), view_.wx(view_.sw)), 0.f, float(kMapUnits));
    const float wx1 = std::clamp(std::max(view_.wx(0), view_.wx(view_.sw)), 0.f, float(kMapUnits));
    const float wy0 = std::clamp(std::min(view_.wy(0), view_.wy(view_.sh)), 0.f, float(kMapUnits));
    const float wy1 = std::clamp(std::max(view_.wy(0), view_.wy(view_.sh)), 0.f, float(kMapUnits));
    const SDL_FRect src{wx0 / kCellUnits, wy0 / kCellUnits, (wx1 - wx0) / kCellUnits, (wy1 - wy0) / kCellUnits};
    const float dx0 = std::min(view_.sx(wx0), view_.sx(wx1)), dy0 = std::min(view_.sy(wy0), view_.sy(wy1));
    const SDL_FRect d{dx0, dy0, std::abs(view_.sx(wx1) - view_.sx(wx0)), std::abs(view_.sy(wy1) - view_.sy(wy0))};
    auto draw_layer = [&](SDL_Texture* t, float px_per_cell) {
        if (src.w <= 0 || src.h <= 0) return;
        if (!std::isfinite(d.x) || !std::isfinite(d.y) || !std::isfinite(d.w) || !std::isfinite(d.h)) return;  // [U-467]
        const SDL_FRect s{src.x * px_per_cell, src.y * px_per_cell, src.w * px_per_cell, src.h * px_per_cell};
        if (view_.flip) SDL_RenderTextureRotated(r_, t, &s, &d, 180.0, nullptr, SDL_FLIP_NONE);  // [U-174]
        else SDL_RenderTexture(r_, t, &s, &d);
    };
    draw_layer(map_tex_, float(ground_px_));
    if (set_.fx_water && !ground_pass_ && post_.ready() && src.w > 0 && src.h > 0 && mask_tex_) {  // [U-502] animated water + lava
        if (mask_dirty_) SDL_UpdateTexture(mask_tex_, nullptr, mask_px_.data(), kGridSize * 4), mask_dirty_ = false;
        post_.draw_water(mask_tex_, src, d, view_.flip, float(std::fmod(now_s, 3'600.0)), float(kGridSize));
    }
    {  // [U-149][U-617] the shop range around my shop building (the building itself is drawn with the terrain rows)
        const auto [sx, sy] = shop_point(Team(net.my_team));
        ground_fill(r_, view_, float(sx), float(sy), float(kShopRange), {255, 215, 90, 28}, 96);
        ground_ring(r_, view_, float(sx), float(sy), float(kShopRange), {255, 215, 90, 170}, 96);
    }
    for (int i = 2; i < shop_count(); ++i) {  // [U-657] the ring of every secret shop (Dota-like)
        const auto [x, y] = shop_at(i);
        ground_ring(r_, view_, x, y, float(kSecretShopRange), {190, 130, 255, 110}, 64);
    }
    for (const DrawUnit& du : draw_)  // enemy turret ranges, for my safety
        if (set_.dev_mode && du.u.alive && du.u.kind == std::uint8_t(UnitKind::Turret) && du.u.team != net.my_team)  // [U-576] developer view only
            ground_ring(r_, view_, du.x, du.y, 680 + 75, {255, 80, 60, 70}, 64);
    terrain_begin(net);  // [U-389] the terrain rows are drawn between the units (draw_units); cracks with them [U-438]
    if (dir_.clouds) draw_clouds(net);
    draw_fx_marks(now_s);  // [U-459] scorch marks / impact rings of skills that ended
    if (dir_.effects) draw_windups(net, now_s);  // [U-639] swings being cast: where they will land
    // skills [U-131]: fluid body + exact edge
    if (const char* show = SDL_getenv("EM_FX_SHOWCASE")) {  // (a sheet of every element and kind around the camera: to look at the Realistic look without a match)
        (void)show;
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
            const net::NetMix kM[] = {{0, 0, 0, 0, 3, 3, 2, std::uint8_t(MixFx::Firestorm), 0, -1, 0}, {0, 0, 0, 0, 8, 0, 2, std::uint8_t(MixFx::Steam), 0, -1, 0},
                                      {0, 0, 0, 1, 0, 3, 2, 0, 0, std::int8_t(kyren), 0}, {0, 0, 0, 2, 0, 0, 34, 0, 0, -1, 0}};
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
    for (const auto& real : fx_draw_) {
        if (!dir_.effects) break;  // [U-549]
        auto f = real;
        if (!set_.dev_mode && f.vchamp >= 0 && std::size_t(f.vchamp) < champions().size()) {  // [U-538] how big it looks; the developer view shows the real size
            const ChampionDef& cd = champions()[std::size_t(f.vchamp)];
            const SkillDef* const list[] = {&cd.p, &cd.w, &cd.e, &cd.r, &cd.t, &cd.y, &cd.q_own, &cd.f_own, &cd.g_own};
            if (const int look = list[std::min<int>(f.vslot, 8)]->vis.size_pct; look != 100) {
                f.radius = decltype(f.radius)(f.radius * look / 100), f.width = decltype(f.width)(f.width * look / 100), f.length = decltype(f.length)(f.length * look / 100);
                f.inner = decltype(f.inner)(f.inner * look / 100);
            }
        }
        const Shape s = fx_shape_now(FxKind(f.kind), f.x, f.y, f.radius, f.width, f.length, {f.dx, f.dy}, Flow(f.flow), f.seed, f.geo, f.inner);
        const SubElement sub = SubElement(f.sub);
        Rgba col = hex(element_colour(base_element(sub)));
        if (sub == SubElement::Lightning) col = hex(0xfff070);
        if (sub == SubElement::Lava) col = hex(0xff4a10);
        if (sub == SubElement::Ice) col = hex(0xb8f0ff);
        if (sub == SubElement::Steam) col = hex(0xe0e8f0);
        if (sub == SubElement::BlueFire) col = hex(0x40a0ff);
        if (sub == SubElement::Metal) col = hex(0xb8c0c8);
        if (f.combo == std::uint8_t(MixFx::Firestorm)) col = hex(kMixFx[std::size_t(MixFx::Firestorm)].colour);  // [U-640]
        const FxKind k = FxKind(f.kind);
        if (k == FxKind::Steam) continue;
        if (k == FxKind::Dropped && !f.armed) continue;  // [U-614] still in the air: draw_skill_objects shows where and when it lands
        if (k == FxKind::Barrier || k == FxKind::Orb) continue;  // [U-614] their own look (skill_objects.cpp)
        const std::int8_t* corners_pts = nullptr;  // [U-510] Geo::Custom
        int corners_n = 0;
        if (Geo(f.geo) == Geo::Custom)
            for (const net::NetFxPoly& fp : cur.fx_polys)
                if (fp.id == f.id) corners_pts = fp.pts, corners_n = fp.n;
        const HeatLevel* heat = heat_of(f.pad4);  // [U-523] the fire's temperature decides its colour
        if (heat) col = hex(heat->colour);
        else if (fire_family(sub) && sub != SubElement::Lightning && sub != SubElement::BlueFire) col = hex(kHeat[2].colour);  // the basic fire: orange 1000
        if (sub == SubElement::BlueFire && !heat) heat = &kHeat[5];
        else if (fire_family(sub) && sub != SubElement::Lightning && !heat) heat = &kHeat[2];
        if (f.vcol) col = hex(f.vcol);  // [U-459] the skill's own colour
        if (k == FxKind::Burst && !f.armed) {  // telegraph: exact edge only (+ where the sweet spot will be [U-461])
            if (geo_is_poly(Geo(f.geo))) outline_poly(r_, view_, fx_poly(k, f.x, f.y, f.radius, f.width, f.length, {f.dx, f.dy}, Geo(f.geo), corners_pts, corners_n), with_alpha(col, 230), 2);  // [U-510]
            else outline_shape(r_, view_, s, with_alpha(col, 230), 2);
            if (f.spct > 0)
                if (const Shape sw = sweet_shape(k, Geo(f.geo), SweetZone(f.szone), f.ssize, f.x, f.y, f.radius, f.width, f.length, {f.dx, f.dy}, f.sfrom); !sw.empty())
                    outline_shape(r_, view_, sw, {255, 120, 230, 220}, 1.5f);
            continue;
        }
        const std::uint8_t a = f.vfill ? f.vfill : k == FxKind::Field ? 70 : k == FxKind::Tornado ? 90 : k == FxKind::Heal ? 80 : 150;
        draw_fx_look(f, s, std::uint32_t(col.r) << 16 | std::uint32_t(col.g) << 8 | col.b, now_s);  // [U-459] glow / trail / sparks: under the body
        if (f.vpad && k == FxKind::Field && !set_.dev_mode) draw_twist(f, now_s);  // [U-561]
        if (k == FxKind::Burst && f.armed && Team(f.team) == Team::Neutral && sub == SubElement::Lightning) {  // [U-562] lightning from the sky: drawn over the night (below)
            if (!ground_pass_ && sky_bolts_.size() < 32) sky_bolts_.push_back(f);
            continue;
        }
        SDL_Texture* pic = skill_picture(f);  // [U-510][U-639] the skill's own picture wins over every look
        if (set_.fx_skills >= 4 && !set_.dev_mode && !pic && k != FxKind::Auto && k != FxKind::TowerShot && k != FxKind::Lantern && !(k == FxKind::Heal)) {  // [U-556] the Realistic look: its own drawing, the hitbox stays the game's
            if (!ground_pass_) draw_real(from_hand(f, 40.f), col, now_s), fx_raise_ = 0;  // ([U-552] the turning camera draws them standing, later) [U-632] from the hand
            if (f.spct > 0 && set_.show_hitboxes_real)
                outline_shape(r_, view_, s, with_alpha(col, 60), 1.f);
            continue;
        }
        // [U-510] the skill's own picture: always the size of the hitbox, looping, once over its life, or growing with it
        // [U-639] … laid over the EXACT hitbox (the union of its circles), along its direction; a growing one grows from its start point
        const bool pictured = pic != nullptr;
        if (const SkillDef* pd = pictured ? fx_def(f) : nullptr) {
            const SkillDef::Visual& pv = pd->vis;
            const float life = float(f.life) / 255.f;
            const int frame = pv.mode == 1 ? std::min(int(life * float(pv.frames)), pv.frames - 1) : int(now_s * double(pv.fps));
            const float grow = pv.mode == 2 ? life : 1.f;
            const float dl = std::max(1.f, std::hypot(float(f.dx), float(f.dy)));
            const float ddx = float(f.dx) / dl, ddy = float(f.dy) / dl;
            if (geo_is_poly(Geo(f.geo))) {
                const bool line_shape = from_caster(k, Geo(f.geo));
                const float hf = (line_shape ? float(f.length) / 2 : float(f.radius)) * grow;
                const float hs = (f.width > 0 ? float(f.width) / 2 : float(f.radius)) * grow;
                const float off = line_shape ? float(f.length) / 2 : 0.f;
                ground_picture(r_, view_, pic, float(f.x) + ddx * off, float(f.y) + ddy * off, ddx, ddy, hf, hs, frame, pv.frames);
            } else {
                Shape ps = s;
                for (int ci = 0; grow < 1.f && ci < ps.n; ++ci) {
                    Circle& c = ps.c[std::size_t(ci)];
                    c.x = f.x + std::int32_t(float(c.x - f.x) * grow), c.y = f.y + std::int32_t(float(c.y - f.y) * grow), c.r = std::max(1, std::int32_t(float(c.r) * grow));
                }
                fill_shape_picture(r_, view_, ps, pic, ddx, ddy, frame, pv.frames);
            }
            if (auto tr = fx_track_.find(f.id); tr != fx_track_.end()) {  // its mark fades this picture out where it hit
                tr->second.shape = s, tr->second.pic = pic, tr->second.dx = ddx, tr->second.dy = ddy;
                tr->second.pf = std::uint8_t(std::clamp(frame % std::max<int>(1, pv.frames), 0, 255)), tr->second.pn = std::max<std::uint8_t>(1, pv.frames);
            }
        }
        if (geo_is_poly(Geo(f.geo))) {  // [U-510] an exact polygon
            const Poly pl = fx_poly(k, f.x, f.y, f.radius, f.width, f.length, {f.dx, f.dy}, Geo(f.geo), corners_pts, corners_n);
            if (!pictured) fill_poly(r_, view_, pl, with_alpha(col, a));
            outline_poly(r_, view_, pl, mixc(col, {255, 255, 255, 255}, 40), 1.5f);
        } else {
            if (!pictured) fill_shape(r_, view_, s, with_alpha(col, a));
            outline_shape(r_, view_, s, mixc(col, {255, 255, 255, 255}, 40), 1.5f);
        }
        // [U-523] the look of a skill by the setting: a hotter, brighter core inside the same hitbox, a living edge; 0 = flat
        if (set_.fx_skills >= 1 && !pictured && k != FxKind::Auto && k != FxKind::TowerShot) {
            const Rgba core = heat ? hex(heat->core) : mixc(col, {255, 255, 255, 255}, 45);
            const float pulse = 0.5f + 0.5f * float(std::sin(now_s * 7.0 + double(f.seed % 100)));
            Shape inner = s;
            for (int ci = 0; ci < inner.n; ++ci) inner.c[std::size_t(ci)].r = std::max(1, inner.c[std::size_t(ci)].r * (55 + int(pulse * 8)) / 100);
            if (!geo_is_poly(Geo(f.geo)) && Geo(f.geo) != Geo::Ring && Geo(f.geo) != Geo::Arc) fill_shape(r_, view_, inner, with_alpha(core, std::uint8_t(set_.fx_skills >= 3 ? a * 3 / 4 : a / 2)));
            if (set_.fx_skills >= 2) soft_disc(r_, view_.sx(float(f.x)), view_.sy(float(f.y)), view_.rx(rad_for_core(f)), view_.ry(rad_for_core(f)), with_alpha(core, std::uint8_t(heat ? 110 : 60)), true);
        }
        if (f.inner > 0) ground_ring(r_, view_, float(f.x), float(f.y), float(f.inner), {0, 0, 0, 120}, 40);  // [U-462] the hole
        if (f.spct > 0) {  // [U-461] the sweet spot of this skill, on its real hitbox
            const Shape sw = sweet_shape(k, Geo(f.geo), SweetZone(f.szone), f.ssize, f.x, f.y, f.radius, f.width, f.length, {f.dx, f.dy}, f.sfrom);
            if (!sw.empty()) {
                if (!pictured) fill_shape(r_, view_, sw, {255, 80, 220, 70});  // ([U-639] an own picture shows its sweet spot itself: only the edge)
                outline_shape(r_, view_, sw, {255, 120, 230, 220}, 1.5f);
            }
        }
        if (f.feeds) text(r_, view_.sx(float(f.x)) - 12, view_.sy(float(f.y)) - 4, std::format("x{}", f.feeds + 1), {255, 255, 255}, 2);
        if (k == FxKind::Lantern) fill_circle(r_, view_.sx(float(f.x)), view_.sy_h(float(f.y), 140), 10 * z + 3, {255, 220, 120, 255});
        if (view_.hz > 0 && !pictured && (k == FxKind::Bolt || k == FxKind::Auto || k == FxKind::TowerShot || k == FxKind::Boulder)) {  // ([U-639] an own picture is the projectile itself)
            float h = k == FxKind::TowerShot ? 240.f : 40.f;
            if (k == FxKind::Boulder) {  // [U-399] the boulder is pulled out of the ground (0.4 s), with broken earth around
                auto [it, fresh] = fx_born_.try_emplace(f.id, now_s);
                const float up = std::min(1.f, float(now_s - it->second) / 0.4f);
                h = -20.f + 60.f * up;
                if (up < 1.f) ground_fill(r_, view_, float(f.x), float(f.y), float(f.radius) * (1.3f - 0.3f * up), {110, 90, 70, std::uint8_t(160 * (1 - up))}, 18);
            }
            if (k == FxKind::Boulder) {  // [U-406] a lifted stone: shadow on the ground, a lumpy rock above it
                const float rr = std::max(4.f, float(f.radius) * z), bx = view_.sx(float(f.x)), by = view_.sy_h(float(f.y), h);
                ground_fill(r_, view_, float(f.x), float(f.y), float(f.radius) * 0.9f, {0, 0, 0, 80}, 16);
                const Rgba stone = f.sub == std::uint8_t(SubElement::Lava) ? Rgba{120, 60, 40, 255} : f.sub == std::uint8_t(SubElement::Metal) ? Rgba{150, 155, 165, 255}
                                                                                                                                              : Rgba{118, 100, 82, 255};
                fill_circle(r_, bx, by, rr, mixc(stone, {0, 0, 0, 255}, 25), 12);
                fill_circle(r_, bx - rr * 0.35f, by - rr * 0.2f, rr * 0.7f, stone, 10);
                fill_circle(r_, bx + rr * 0.3f, by - rr * 0.35f, rr * 0.5f, mixc(stone, {255, 255, 255, 255}, 18), 9);
                fill_circle(r_, bx - rr * 0.45f, by - rr * 0.5f, rr * 0.22f, mixc(stone, {255, 255, 255, 255}, 40), 6);
            } else {
                const net::NetFx hf = from_hand(f, h);  // [U-632] leaves the hand
                fill_circle(r_, view_.sx(float(hf.x)), view_.sy_h(float(hf.y), h + fx_raise_), std::max(3.f, float(f.radius) * z * 0.7f),
                            with_alpha(mixc(col, {255, 255, 255, 255}, 25), 230), 14);
                fx_raise_ = 0;
            }
        }
    }
    for (auto it = fx_track_.begin(); it != fx_track_.end();)  // [U-459] an effect that vanished: its impact flash + mark
        if (it->second.seen < now_s - 0.001) {
            const FxTrack& t = it->second;
            if (t.flash) fx_marks_.push_back({t.x, t.y, t.r, now_s, 0.3, t.col, true, t.shape});
            particles_.burst(base_element(SubElement(t.sub)), SubElement(t.sub), t.x, t.y, t.r, hex(t.col));  // [U-503] impact
            if (t.mark_ms) fx_marks_.push_back({t.x, t.y, t.r, now_s, t.mark_ms / 1000.0, t.col, false, t.shape, t.pic, t.dx, t.dy, t.pf, t.pn});
            it = fx_track_.erase(it);
        } else {
            ++it;
        }
    draw_tethers(net, now_s);
    draw_skill_objects(net, now_s);  // [U-614]
    draw_ghosts(net);
    draw_companions(net, now_s);  // [U-407] under the riders
    draw_pickups(net, now_s);     // [U-657]
    if (!ground_pass_) draw_units(net, now_s);  // [U-552] (the turning camera stands them up itself)
    if (!ground_pass_) draw_skill_objects_over(net, now_s);  // [U-614] held and falling things
    draw_wall_damage(net);  // [U-288][U-341] falling pieces fly over everything
    particles_.step(float(std::clamp(now_s - particles_t_, 0.0, 0.1)));  // [U-503]
    particles_t_ = now_s;
    if (dir_.particles && !ground_pass_) particles_.draw(r_, view_);
    draw_paths(net);
    draw_pings(net);
    draw_waves(net, now_s);
    if (dir_.effects && !ground_pass_) draw_hits(net, now_s);
    // fog + night on top [U-75][U-108][U-115][U-117]
    update_fog_fade(now_s);  // [U-290]
    if (dir_.fog) draw_layer(fog_tex_, 1.f);
    draw_storms(now_s);  // [U-562] weather: seen through the fog (the strikes themselves only where my team sees)
    if (!cam3d_.on) draw_comet(map_sky(net.start_ms + net.cur.now_ms).real_ms, -1.f, now_s), draw_comet_tint();  // [U-565][U-558]
    for (const net::NetFx& b : sky_bolts_) draw_sky_bolt(b, now_s);  // (it lights up the night)
    sky_bolts_.clear();
    draw_rewards(net, now_s);
    draw_mix_labels(net, now_s);  // [U-640]
    for (const auto& f : cur.falcons)  // my team's falcons [U-235]
        fill_circle(r_, view_.sx(float(f.x)), view_.sy_h(float(f.y), 160), 6, {240, 230, 200, 255}, 8),
            text(r_, view_.sx(float(f.x)) + 8, view_.sy_h(float(f.y), 160) - 4, tr("falcon"), {240, 230, 200});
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
