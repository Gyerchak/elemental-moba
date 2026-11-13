// [U-552] The camera that can turn: a map that turns, behind the champion (like Smite), first person.
// What lies on the ground (the map, skills' shapes, fog) is drawn by the usual code into a texture around the camera and laid on the ground in perspective;
// units, trees and buildings stand on it as the same pictures, chosen by the side they are seen from. The game itself does not change.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

#include "client/game_view.hpp"
#include "client/locale.hpp"
#include "core/world_clock.hpp"
#include "game/match/layout.hpp"
#include "game/match/maps.hpp"

namespace em {

using namespace gfx;

namespace {
constexpr int kRt = 2048;
constexpr float kTreeModelPx = 110;  // [U-637] a tree taller than this on the screen is drawn as its 3D model, a smaller one as its picture
constexpr float kPi = 3.14159265f;
[[nodiscard]] SDL_FColor fc(Rgba c) { return {float(c.r) / 255.f, float(c.g) / 255.f, float(c.b) / 255.f, float(c.a) / 255.f}; }
}  // namespace

GameView::WorldPt GameView::Cam3D::project(float x, float y, float h) const {
    // world: x, y on the ground, h up. The camera looks along (cos yaw, sin yaw), tilted down by pitch.
    const float dx = x - ex, dy = y - ey, dz = h - eh;
    const float right = -dx * syw + dy * cyw;
    const float fwd = dx * cyw + dy * syw;
    const float depth = fwd * cp - dz * sp, up = fwd * sp + dz * cp;
    if (depth < 12.f) return {};
    const float s = f / depth;
    return {cx + right * s, this->cy - up * s, s, std::clamp(sp + (eh - h) / depth * cp, 0.1f, 1.f), true};
}

int GameView::camera_sprite_dir(float fx, float fy) const {  // the picture of the side I see: facing as seen from the camera
    const float cyw = std::cos(cam3d_.yaw), syw = std::sin(cam3d_.yaw);
    return sprite_dir(-fx * syw + fy * cyw, -(fx * cyw + fy * syw), false);
}

bool GameView::camera_hides(const NetClient& net, const DrawUnit& d) const { return set_.camera_mode == 3 && d.u.id == net.my_unit; }

// [U-637] the classic view lays the night and the fog over everything after it is drawn; here what stands is drawn after the ground,
// so each standing thing takes the colour of the same layer over its cell (unseen: dark blue-grey; night: the moon's light; lights: warm)
Rgba GameView::cell_light(float wx, float wy) const {
    const std::vector<std::uint32_t>& px = fog_shown_px_.size() == fog_px_.size() ? fog_shown_px_ : fog_px_;
    if (!dir_.fog || px.empty()) return {255, 255, 255, 255};
    const int cx = std::clamp(int(wx) / kCellUnits, 0, kGridSize - 1), cy = std::clamp(int(wy) / kCellUnits, 0, kGridSize - 1);
    const std::uint32_t p = px[std::size_t(cy) * kGridSize + std::size_t(cx)];
    const float a = float(p >> 24) / 255.f;
    const auto ch = [&](int shift) { return std::uint8_t(std::lround(255.f * (1 - a) + float((p >> shift) & 255) * a)); };
    return {ch(0), ch(8), ch(16), 255};
}

// ---- arrows (and the face, which holds the same arrows): up = forward as I look now
void GameView::arrow_control(NetClient& net, double now_s, bool up, bool down, bool left, bool right, bool stop_held) {
    const float dt = float(std::min(frame_ms_, 50.0)) / 1000.f;
    const bool turning = (up && down && (left || right)) || (stop_held && (left || right));
    if (turning) {  // up + down + side, or S + side: the look turns
        const float a = float(right ? 1 : -1) * float(set_.turn_speed) * kPi / 180.f * dt;
        if (set_.turn_map && set_.camera_mode >= 1) cam_yaw_ += a;
        else base_bearing_ += a;
        return;
    }
    if (up && down) {  // both together = S
        if (!stopped_arrows_) net.send_cmd({.kind = CmdKind::Stop});
        stopped_arrows_ = 1;
        return;
    }
    const float fw = float(up) - float(down), sd = float(right) - float(left);
    if (fw == 0 && sd == 0) {
        if (!stopped_arrows_) net.send_cmd({.kind = CmdKind::Stop});
        stopped_arrows_ = 1;
        return;
    }
    if (now_s * 1000 < next_arrow_ms_) return;
    next_arrow_ms_ = now_s * 1000 + 110;
    stopped_arrows_ = 0;
    const DrawUnit* me = me_unit();
    if (!me) return;
    float yaw = base_bearing_;
    if (set_.camera_mode >= 1) yaw += cam_yaw_;
    else yaw += view_.flip ? kPi / 2 : -kPi / 2;  // the classic view: up on the screen
    const float n = std::hypot(fw, sd), cy = std::cos(yaw), sy = std::sin(yaw);
    const float dx = (fw * cy - sd * sy) / n, dy = (fw * sy + sd * cy) / n;
    net.send_cmd({.kind = CmdKind::Move, .x = std::int32_t(me->x + dx * 420), .y = std::int32_t(me->y + dy * 420)});
}

// ---- mouse, arrows, the look, the crosshair
void GameView::camera_input(NetClient& net, double now_s, Ui& ui) {
    if (const char* m = SDL_getenv("EM_CAMERA_MODE")) set_.camera_mode = std::atoi(m);  // (to look at it without a person)
    const bool* ks = SDL_GetKeyboardState(nullptr);
    const FaceTrack::Pads face = face_.step(set_, now_s);  // [U-551] the face holds the same arrows (nothing here when it is off)
    for (const FaceTrack::Press& p : face_.take_presses())  // [U-567] fingers fold = keys; [U-568] bending gestures
        if (!chat_open_ && !net.spectator && net.state == NetClient::State::Match) on_action(p.a, p.ctrl, net);
    if (!chat_open_ && !net.spectator && (set_.arrow_move || set_.camera_mode >= 1 || set_.face_on)) {
        const bool keys = set_.arrow_move || set_.camera_mode >= 1;
        arrow_control(net, now_s, face.up || (keys && ks[SDL_SCANCODE_UP]), face.down || (keys && ks[SDL_SCANCODE_DOWN]), face.left || (keys && ks[SDL_SCANCODE_LEFT]),
                      face.right || (keys && ks[SDL_SCANCODE_RIGHT]), face.stop || ks[set_.keys[std::size_t(Action::Stop)]]);
        if (face.stop && !mouth_was_) net.send_cmd({.kind = CmdKind::Stop}), stopped_arrows_ = 1;  // an open mouth = S
        mouth_was_ = face.stop;
        if (face.turn != 0) {  // the head moved sideways: the base directions (or the map) turn with it
            const float a = float(face.turn) * float(set_.turn_speed) * kPi / 180.f * float(std::min(frame_ms_, 50.0)) / 1000.f;
            if (set_.turn_map && set_.camera_mode >= 1) cam_yaw_ += a;
            else base_bearing_ += a;
        }
    }
    // behind the champion and first person: the mouse looks, the cross in the middle aims. Alt shows the cursor for the panels.
    const bool capture = set_.camera_mode >= 2 && !chat_open_ && !wants_menu && !show_shop_ && !(SDL_GetModState() & SDL_KMOD_ALT) && !dir_.open;
    if (capture != cam_captured_) {
        cam_captured_ = capture;
        if (SDL_Window* w = SDL_GetRenderWindow(r_)) SDL_SetWindowRelativeMouseMode(w, capture);
    }
    (void)ui;
}

void GameView::camera_begin(NetClient& net, const DrawUnit* mine) {
    const bool at_place = SDL_getenv("EM_CAM") != nullptr;  // [U-637] (to look at a place without a person: EM_CAM, and EM_CAM_YAW in degrees)
    const float mx = mine && !at_place ? mine->x : view_.cx, my = mine && !at_place ? mine->y : view_.cy;
    if (const char* yaw = SDL_getenv("EM_CAM_YAW")) cam_yaw_set_ = true, cam_yaw_ = float(std::atof(yaw)) * kPi / 180.f;
    if (!cam_yaw_set_) cam_yaw_set_ = true, cam_yaw_ = net.my_team == 1 ? kPi / 2 : -kPi / 2;  // towards the other base
    Cam3D& c = cam3d_;
    c.on = true;
    c.cx = view_.sw / 2, c.cy = view_.sh / 2;
    c.f = view_.sh * 1.05f;
    c.yaw = cam_yaw_;
    const float fx = std::cos(c.yaw), fy = std::sin(c.yaw);
    const float body_k = mine ? std::max(0.3f, float(mine->u.model_pct) / 100.f) : 1.f;  // [U-629] my picture's size (champions ×3)
    if (set_.camera_mode == 1) {  // from high up, the map turns; it follows me
        const float dist = 1500.f / cam_zoom_;
        c.pitch = 0.92f;
        const float tx = mx, ty = my;
        c.ex = tx - fx * dist * std::cos(c.pitch), c.ey = ty - fy * dist * std::cos(c.pitch), c.eh = dist * std::sin(c.pitch);
    } else if (set_.camera_mode == 2) {  // behind the champion, over the shoulder
        c.pitch = std::clamp(cam_pitch_, -0.2f, 1.1f);
        const float k = body_k, dist = 340.f * k / cam_zoom_;  // [U-629] as far back as the champion is big (×3): it must not fill the screen
        c.ex = mx - fx * dist * std::cos(c.pitch) - fy * -46.f * k, c.ey = my - fy * dist * std::cos(c.pitch) + fx * -46.f * k, c.eh = 92.f * k + dist * std::sin(c.pitch);
    } else {  // first person: from the eyes ([U-629] at the height of the model's eyes)
        c.pitch = std::clamp(cam_pitch_, -0.5f, 1.2f);
        c.ex = mx + fx * 6 * body_k, c.ey = my + fy * 6 * body_k, c.eh = 66.f * body_k;
    }
    c.cyw = std::cos(c.yaw), c.syw = std::sin(c.yaw), c.cp = std::cos(c.pitch), c.sp = std::sin(c.pitch);
    // sprites are rendered for a unit size; here the size comes from the distance
    cam_unit_scale_ = 1.f;
}

// [U-637] a 3D model in whichever camera is on: each corner placed, the faces turned away dropped, the rest drawn far → near
// in one call, each face lit by the sheets' sun (from the classic view's left front, so a model and its sheet look alike)
SDL_FRect GameView::draw_mesh(const Mesh3D& m, float x, float y, float fx, float fy, float k, Rgba tint, float fall) {
    const float fl = std::hypot(fx, fy), cs = fl > 0 ? fy / fl : 1.f, sn = fl > 0 ? -fx / fl : 0.f;  // the model's +y turns to (fx, fy)
    const float q = fall * fall * (3 - 2 * fall), lc = std::cos(-0.2443f * q), ls = std::sin(-0.2443f * q), drop = 0.02f * m.top * q;
    const bool persp = cam3d_.on && !ground_pass_, flip = classic_view_.flip;
    if (persp && std::hypot(cam3d_.ex - x, cam3d_.ey - y) < m.reach * k * 0.8f && cam3d_.eh < m.top * k)
        return {};  // the eye inside it (first person against a building): only the insides of its floors would show
    mesh_pts_.resize(m.v.size());
    for (std::size_t i = 0; i < m.v.size(); ++i) {
        const Mesh3D::Vtx& a = m.v[i];
        float my = a.y, mh = a.h;
        if (q > 0) {  // destroyed: it leans back and sinks, like its sheet's death frames
            const float y2 = my * lc + mh * ls;
            mh = std::max((-my * ls + mh * lc) * (1 - 0.78f * q) - drop, 0.f), my = y2;
        }
        const float wx = x + (a.x * cs - my * sn) * k, wy = y + (a.x * sn + my * cs) * k, wh = mh * k;
        if (persp) {
            const WorldPt s = cam3d_.project(wx, wy, wh);
            mesh_pts_[i] = {s.x, s.y, s.ok ? cam3d_.f / s.s : 0.f, wx, wy, wh, s.ok};
        } else {
            mesh_pts_[i] = {view_.sx(wx), view_.sy_h(wy, wh), -(view_.fx(wy) * view_.hz + wh * view_.gy), wx, wy, wh, true};
        }
    }
    const float sun_x = flip ? 0.602f : -0.602f, sun_y = flip ? -0.395f : 0.395f, sun_h = 0.694f;
    const float sw = persp ? cam3d_.cx * 2 : view_.sw, sh = persp ? cam3d_.cy * 2 : view_.sh;
    mesh_order_.clear();
    for (std::size_t i = 0; i < m.t.size(); ++i) {
        const Mesh3D::Tri& t = m.t[i];
        const MeshPt &A = mesh_pts_[std::size_t(t.a)], &B = mesh_pts_[std::size_t(t.b)], &C = mesh_pts_[std::size_t(t.c)];
        if (!A.ok || !B.ok || !C.ok) continue;
        if ((A.x < 0 && B.x < 0 && C.x < 0) || (A.x > sw && B.x > sw && C.x > sw) || (A.y < 0 && B.y < 0 && C.y < 0) || (A.y > sh && B.y > sh && C.y > sh)) continue;
        float nx = t.nx * cs - t.ny * sn, ny = t.nx * sn + t.ny * cs, nh = t.nh;  // its normal, turned with the model
        if (q > 0) {  // (leaning: from the corners; outward = (C − A) × (B − A), a glb's turn)
            const float ux = C.wx - A.wx, uy = C.wy - A.wy, uh = C.wh - A.wh, vx = B.wx - A.wx, vy = B.wy - A.wy, vh = B.wh - A.wh;
            nx = uy * vh - uh * vy, ny = uh * vx - ux * vh, nh = ux * vy - uy * vx;
            const float nl = std::sqrt(nx * nx + ny * ny + nh * nh);
            if (nl <= 0) continue;
            nx /= nl, ny /= nl, nh /= nl;
        }
        const float see = persp ? nx * (cam3d_.ex - A.wx) + ny * (cam3d_.ey - A.wy) + nh * (cam3d_.eh - A.wh) : ny * (flip ? -view_.hz : view_.hz) + nh * view_.gy;
        if (see <= 0) continue;
        const float sun = std::max(0.f, nx * sun_x + ny * sun_y + nh * sun_h);
        mesh_order_.push_back({(A.far + B.far + C.far) / 3 - t.over, int(i), std::clamp(0.6f + 0.42f * sun + 0.06f * nh, 0.f, 1.f)});
    }
    std::ranges::sort(mesh_order_, std::greater{}, &MeshTri::far);
    if (mesh_batch_tex_ != m.tex) flush_meshes();
    mesh_batch_tex_ = m.tex;
    SDL_FRect box{1e9f, 1e9f, -1e9f, -1e9f};
    for (const MeshTri& o : mesh_order_) {
        const Mesh3D::Tri& t = m.t[std::size_t(o.i)];
        const SDL_FColor c{float(t.col.r) * float(tint.r) * o.light / 65025.f, float(t.col.g) * float(tint.g) * o.light / 65025.f,
                           float(t.col.b) * float(tint.b) * o.light / 65025.f, float(t.col.a) * float(tint.a) / 65025.f};
        for (const int vi : {t.a, t.b, t.c}) {
            const MeshPt& p = mesh_pts_[std::size_t(vi)];
            box = {std::min(box.x, p.x), std::min(box.y, p.y), std::max(box.w, p.x), std::max(box.h, p.y)};
            mesh_batch_.push_back({{p.x, p.y}, c, {m.v[std::size_t(vi)].u, m.v[std::size_t(vi)].v}});
        }
    }
    if (!persp) flush_meshes();  // (the classic view draws its rows one by one)
    if (mesh_order_.empty()) return {};
    return {box.x, box.y, box.w - box.x, box.h - box.y};
}

void GameView::flush_meshes() {
    if (mesh_batch_.empty()) return;
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r_, mesh_batch_tex_, mesh_batch_.data(), int(mesh_batch_.size()), nullptr, 0);
    mesh_batch_.clear();
}

// [U-611][U-637] a map rock or iceberg: its hash, half width and height (world units) from its cell — one size for every camera
GameView::RockSize GameView::rock_size(int x, int y, bool berg) {
    const std::uint32_t h = std::uint32_t(x) * 73'856'093u ^ std::uint32_t(y) * 19'349'663u;
    return berg ? RockSize{h, 24 + float(h / 7 % 8), 90 + float(h % 60)} : RockSize{h, 23 + float(h / 7 % 7), 46 + float(h % 30)};
}

// the same lump in every camera (its shape from the cell, like the classic view's facets were)
void GameView::draw_rock(int x, int y, bool berg, Rgba tint) {
    const RockSize r = rock_size(x, y, berg);
    if (berg) build_lump(lump_, r.hash >> 4, r.radius, r.height, 0.12f, {172, 216, 240, 235}, {232, 247, 255, 240});
    else build_lump(lump_, r.hash >> 4, r.radius, r.height, 0.f, {138, 131, 121, 255}, r.hash % 3 == 0 ? Rgba{92, 114, 66, 255} : Rgba{162, 155, 143, 255});  // (moss on every 3rd)
    draw_mesh(lump_, float(x * kCellUnits + 16), float(y * kCellUnits + 16), 0, 1, 1, tint);
}

// [U-652] the shop: a 3D model (walls, awning, roof, sign, banner) in every camera, its front to the classic camera; the name over it
void GameView::draw_shop(int team, Rgba tint) {
    Mesh3D& m = shop_mesh_[std::size_t(team & 1)];
    const Rgba banner = team_colour(team);
    if (m.t.empty() || std::memcmp(&banner, &shop_banner_[std::size_t(team & 1)], sizeof banner) != 0) build_shop(m, banner), shop_banner_[std::size_t(team & 1)] = banner;
    const auto [sx, sy] = shop_point(Team(team));
    const float s = structure_scale();  // ([U-629] as big as the buildings)
    const bool persp = cam3d_.on && !ground_pass_;
    if (!persp) fill_ellipse(r_, view_.sx(float(sx)), view_.sy(float(sy)), 118 * s * view_.zoom, 34 * s * view_.zoom * view_.gy, {0, 0, 0, 70}, 20);  // shadow
    draw_mesh(m, float(sx), float(sy), 0, building_turn(), s, tint);
    const WorldPt t = persp ? cam3d_.project(float(sx), float(sy), 150 * s) : WorldPt{view_.sx(float(sx)), view_.sy_h(float(sy), 150 * s), view_.zoom, 1, true};
    flush_meshes();
    if (t.ok && t.s * s >= 0.2f) text(r_, std::round(t.x - text_w(tr("SHOP")) / 2), std::round(t.y), tr("SHOP"), {255, 230, 140});
}

void GameView::uprights_until(NetClient& net, float scale) {  // what stands on the map: far ones first, the units between them
    const SpriteSheet* tree = sprites_.get("tree");
    const Mesh3D* tree_mesh = meshes_.get("tree");  // [U-637] near trees are the model; far ones its picture (the same tree, fewer faces)
    for (; upright_next_ < uprights_.size() && uprights_[upright_next_].s < scale; ++upright_next_) {
        const Upright& u = uprights_[upright_next_];
        const WorldPt p = cam3d_.project(u.x, u.y, 0);
        if (!p.ok) continue;
        const int cx = u.i % kGridSize, cy = u.i / kGridSize;
        const Rgba light = cell_light(u.x, u.y);  // [U-637] the night / fog over it, as the classic view lays it
        switch (u.kind) {
            case UpKind::Shop: draw_shop(u.i, light); break;  // [U-617][U-652]
            case UpKind::Tree: {  // the same shade per tree as the classic view
                const Rgba shade = mixc({255, 255, 255, 255}, {200, 230, 190, 255}, (cx * 13 + cy) % 40);
                if (tree_mesh && tree_mesh->top * u.size * p.s > kTreeModelPx) draw_mesh(*tree_mesh, u.x, u.y, 0, building_turn(), u.size, mulc(shade, light));
                else if (tree) flush_meshes(), Sprites::draw(r_, *tree, "idle", 0, 0, p.x, p.y, p.s * u.size, mulc(shade, light), false);
                break;
            }
            case UpKind::Bush: {  // [U-634] long grass, the same blades as in the classic view
                bool behind = false;  // a blade behind the eye (first person): the tuft is not drawn
                grass_tuft(cx, cy, p.s, [&](float dx, float dy, float h) {
                    const WorldPt q = cam3d_.project(u.x + dx, u.y + dy, h);
                    behind = behind || !q.ok;
                    return SDL_FPoint{q.x, q.y};
                });
                if (!behind && !grass_i_.empty()) {  // its blades join the models' batch (no picture), in the light over it
                    if (mesh_batch_tex_) flush_meshes(), mesh_batch_tex_ = nullptr;
                    for (const int k : grass_i_) {
                        SDL_Vertex v = grass_v_[std::size_t(k)];
                        v.color.r *= float(light.r) / 255.f, v.color.g *= float(light.g) / 255.f, v.color.b *= float(light.b) / 255.f;
                        mesh_batch_.push_back(v);
                    }
                }
                grass_v_.clear(), grass_i_.clear();
                break;
            }
            case UpKind::Decor: {  // [U-637] the map's building as its model, turned as the classic view shows it (else its picture)
                const auto& decor = cur_map().decor;
                const float turn = building_turn();
                if (std::size_t(u.i) >= decor.size()) break;
                const std::string id(decor[std::size_t(u.i)].second);
                if (const Mesh3D* dm = meshes_.get(id)) draw_mesh(*dm, u.x, u.y, turn, turn, 1, light);
                else if (const SpriteSheet* sh = sprites_.get(id)) flush_meshes(), Sprites::draw(r_, *sh, "idle", 0, camera_sprite_dir(turn, turn), p.x, p.y, p.s, light, false);
                break;
            }
            case UpKind::Rock: case UpKind::Berg: draw_rock(cx, cy, u.kind == UpKind::Berg, light); break;
            case UpKind::WallCell: {  // [U-637] a wall raised by a skill: the block of the classic view
                const WallLook w = wall_look(net.seen.at(cx, cy).wall(), 0, false);
                build_block(lump_, 16, 16, w.h, w.side, w.top);
                draw_mesh(lump_, u.x, u.y, 0, 1, 1, light);
                break;
            }
            case UpKind::Segment: {  // [U-443] a wall segment: a turned block, the classic view's height and colours
                if (std::size_t(u.i) >= net.cur.segs.size()) break;
                const net::NetWallSeg& s = net.cur.segs[std::size_t(u.i)];
                const WallLook w = wall_look(Wall(s.kind), s.level, true);
                build_block(lump_, float(s.len) / 2, float(s.thick) / 2, w.h, w.side, w.top);
                draw_mesh(lump_, u.x, u.y, -float(s.dy), float(s.dx), 1, light);  // (the block's length along the segment)
                break;
            }
        }
    }
    flush_meshes();  // (a unit is drawn next)
}

void GameView::draw_3d(NetClient& net, double now_s, Ui& ui) {
    Cam3D& c = cam3d_;
    const View keep = view_;
    const float cyw = std::cos(c.yaw), syw = std::sin(c.yaw), cp = std::cos(c.pitch), sp = std::sin(c.pitch);
    // ---- what the player aims at: the cross in the middle, or the cursor on the map that turns
    const bool cross = set_.camera_mode >= 2;
    float sx = cross ? c.cx : ui.mx, sy = cross ? c.cy : ui.my;
    if (cross && set_.aim_eyes(set_.camera_mode) && face_.ok()) sx += face_.gaze_x * c.cx * 0.8f, sy += face_.gaze_y * c.cy * 0.8f;  // [U-555] where my eyes literally look
    const float rx = (sx - c.cx) / c.f, ry = (c.cy - sy) / c.f;
    const float dirx = cyw * cp + rx * -syw + ry * cyw * sp, diry = syw * cp + rx * cyw + ry * syw * sp, dirz = -sp + ry * cp;
    const float t = dirz < -0.02f ? std::min(3200.f, c.eh / -dirz) : 3200.f;
    aim_x_ = std::clamp(c.ex + dirx * t, 0.f, float(kMapUnits)), aim_y_ = std::clamp(c.ey + diry * t, 0.f, float(kMapUnits));
    // ---- 1. the ground, around where I look, in a texture
    const float span = set_.camera_mode == 1 ? 5200.f : 3600.f;
    const float gcx = c.ex + cyw * span * 0.42f, gcy = c.ey + syw * span * 0.42f;
    if (!ground_rt_) {
        ground_rt_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, kRt, kRt);
        if (ground_rt_) SDL_SetTextureScaleMode(ground_rt_, SDL_SCALEMODE_LINEAR);
    }
    SDL_Texture* screen = SDL_GetRenderTarget(r_);
    if (ground_rt_) {
        SDL_SetRenderTarget(r_, ground_rt_);
        view_.flip = false, view_.gy = 1.f, view_.hz = 0.f, view_.zoom = float(kRt) / span, view_.sw = view_.sh = float(kRt), view_.cx = gcx, view_.cy = gcy;
        const float keep_mx = ui.mx, keep_my = ui.my;
        ui.mx = view_.sx(aim_x_), ui.my = view_.sy(aim_y_);  // (range circles and skill shapes follow the aim, lying on the ground)
        ground_pass_ = true;
        draw_world(net, now_s);
        draw_indicator(net);
        ground_pass_ = false;
        ui.mx = keep_mx, ui.my = keep_my;
        SDL_SetRenderTarget(r_, screen);
    }
    view_ = keep;
    // ---- 2. sky and the far land
    const SkyState sky = map_sky(net.start_ms + net.cur.now_ms);
    const Rgba top = sky.is_day ? Rgba{88, 150, 220, 255} : Rgba{10, 14, 36, 255}, low = sky.is_day ? Rgba{205, 225, 240, 255} : Rgba{34, 42, 74, 255};
    const float horizon = std::clamp(c.cy - std::tan(c.pitch) * c.f, -c.cy, view_.sh * 2);
    {
        const SDL_FColor a = fc(top), b = fc(low);
        const SDL_Vertex v[4] = {{{0, 0}, a, {}}, {{view_.sw, 0}, a, {}}, {{view_.sw, std::max(1.f, horizon)}, b, {}}, {{0, std::max(1.f, horizon)}, b, {}}};
        static constexpr int idx[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(r_, nullptr, v, 4, idx, 6);
        fill_rect(r_, 0, std::max(0.f, horizon), view_.sw, view_.sh, {14, 40, 84, 255});
    }
    draw_comet(sky.real_ms, std::max(0.f, horizon), now_s);  // [U-565] in the sky, one direction of the world
    const auto mesh = [&](SDL_Texture* tex, float x0, float y0, float size, float u0, float v0, float uvs, int n, bool fade) {
        if (!tex) return;
        std::vector<SDL_Vertex> vs(std::size_t((n + 1) * (n + 1)));
        std::vector<char> ok(vs.size());
        for (int j = 0; j <= n; ++j)
            for (int i = 0; i <= n; ++i) {
                const float fi = float(i) / float(n), fj = float(j) / float(n);
                const WorldPt p = c.project(x0 + fi * size, y0 + fj * size, 0);
                const std::size_t k = std::size_t(j) * std::size_t(n + 1) + std::size_t(i);
                ok[k] = p.ok;
                float a = 1.f;
                if (fade) a = std::clamp(std::min({fi, fj, 1 - fi, 1 - fj}) * 12.f, 0.f, 1.f);  // melts into the far land
                vs[k] = {{p.x, p.y}, {1, 1, 1, a}, {u0 + fi * uvs, v0 + fj * uvs}};
            }
        std::vector<int> idx;
        idx.reserve(std::size_t(n * n * 6));
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i) {
                const int a = j * (n + 1) + i, b = a + 1, d = a + n + 1, e = d + 1;
                if (ok[std::size_t(a)] && ok[std::size_t(b)] && ok[std::size_t(d)] && ok[std::size_t(e)]) idx.insert(idx.end(), {a, b, e, a, e, d});
            }
        if (!idx.empty()) SDL_RenderGeometry(r_, tex, vs.data(), int(vs.size()), idx.data(), int(idx.size()));
    };
    mesh(map_tex_, 0, 0, float(kMapUnits), 0, 0, 1, 96, false);
    if (dir_.fog) mesh(fog_tex_, 0, 0, float(kMapUnits), 0, 0, 1, 96, false);
    mesh(ground_rt_, gcx - span / 2, gcy - span / 2, span, 0, 0, 1, 72, true);
    // ---- 3. what stands: trees, bushes, rocks, icebergs, walls, buildings of the map (far first), the units between them;
    // [U-637] the same things the classic view stands up (draw_terrain_row), in the same order of checks
    uprights_.clear(), upright_next_ = 0;
    const int rc = int((set_.camera_mode == 1 ? 3000.f : 2300.f) / kCellUnits);
    const int ccx = int(gcx) / kCellUnits, ccy = int(gcy) / kCellUnits;
    for (int y = std::max(0, ccy - rc); y <= std::min(kGridSize - 1, ccy + rc); ++y)
        for (int x = std::max(0, ccx - rc); x <= std::min(kGridSize - 1, ccx + rc); ++x) {
            const Cell cell = net.seen.at(x, y);
            UpKind k;
            float size = 1;
            if (set_.tree_models && cell.tree() == Tree::Alive && (x * 7 + y * 13) % 3 == 0) k = UpKind::Tree, size = 0.5f + float((x * 31 + y * 17) % 5) * 0.04f;
            else if (set_.tree_models && cell.bush() == Bush::Alive) k = UpKind::Bush;  // [U-634] grass on every bush cell
            else if (cell.wall() != Wall::None && seg_cells_.contains(std::uint32_t(y) * kGridSize + std::uint32_t(x))) continue;  // (in its segment)
            else if (cell.walk() == Walk::Blocked && cell.surface() == Surface::Stone && cell.elevation() >= 1) k = UpKind::Rock;
            else if (cell.wall() == Wall::Ice && cell.walk() == Walk::Blocked && cell.surface() == Surface::Glacier) k = UpKind::Berg;
            else if (cell.wall() != Wall::None) k = UpKind::WallCell;
            else continue;
            const float wx = float(x * kCellUnits + 16), wy = float(y * kCellUnits + 16);
            const WorldPt p = c.project(wx, wy, 0);
            const float half = 75.f * p.s;  // [U-630] half the widest tree picture on the screen: a tree beside the camera is wider than any fixed margin
            if (!p.ok || p.x < -300 - half || p.x > view_.sw + 300 + half) continue;
            uprights_.push_back({p.s, k, wx, wy, size, y * kGridSize + x});
        }
    for (int team = 0; team < 2; ++team) {  // [U-617] the shops
        const auto [sx, sy] = shop_point(Team(team));
        if (const WorldPt p = c.project(float(sx), float(sy), 0); p.ok) uprights_.push_back({p.s, UpKind::Shop, float(sx), float(sy), 1.f, team});
    }
    int di = 0;
    for (const auto& [at, model] : cur_map().decor) {
        for (const CellPt pt : {at, mirror(at)}) {
            const float wx = float(pt.first * kCellUnits + 16), wy = float(pt.second * kCellUnits + 16);
            if (const WorldPt p = c.project(wx, wy, 0); p.ok) uprights_.push_back({p.s, UpKind::Decor, wx, wy, 1.f, di});
        }
        ++di;
    }
    for (std::size_t i = 0; i < net.cur.segs.size(); ++i)  // [U-443] the walls raised by skills, in segments
        if (const WorldPt p = c.project(float(net.cur.segs[i].x), float(net.cur.segs[i].y), 0); p.ok)
            uprights_.push_back({p.s, UpKind::Segment, float(net.cur.segs[i].x), float(net.cur.segs[i].y), 1.f, int(i)});
    std::ranges::sort(uprights_, {}, &Upright::s);
    draw_units(net, now_s);
    view_ = keep;
    // ---- 4. what flies: skills in the Realistic look, thrown things, sparks if they are on
    if (dir_.effects) {
        for (const auto& real : fx_draw_) {
            const FxKind k = FxKind(real.kind);
            const net::NetFx f = from_hand(real, k == FxKind::TowerShot ? 240.f : 40.f);  // [U-632]
            if (k == FxKind::Steam || k == FxKind::Lantern || k == FxKind::Barrier || k == FxKind::Orb) continue;  // ([U-614] a barrier: skill_objects.cpp)
            const Rgba col = f.vcol ? hex(f.vcol) : hex(element_colour(base_element(SubElement(f.sub))));
            if (k == FxKind::Burst && f.armed && Team(f.team) == Team::Neutral && SubElement(f.sub) == SubElement::Lightning) {  // [U-562] lightning from the sky
                draw_sky_bolt(f, now_s);
                continue;
            }
            if (set_.fx_skills >= 4 && k != FxKind::Auto && k != FxKind::TowerShot && k != FxKind::Heal) draw_real(f, col, now_s);
            else if (k == FxKind::Bolt || k == FxKind::Auto || k == FxKind::TowerShot || k == FxKind::Boulder) real_puff(float(f.x), float(f.y), k == FxKind::TowerShot ? 240.f : 40.f, std::max(10.f, float(f.radius) * 0.8f), with_alpha(mixc(col, {255, 255, 255, 255}, 30), 235), true);
            fx_raise_ = 0;
        }
        draw_hits(net, now_s);
        view_ = keep;
    }
    if (dir_.particles)
        for (const Particle& q : particles_.all()) {
            const float life = std::clamp(q.life / q.max, 0.f, 1.f);
            real_puff(q.x, q.y, q.h, q.size, with_alpha(q.c, std::uint8_t(float(q.c.a) * life)), q.add);
        }
    draw_comet_tint();  // [U-558]
    // ---- 5. the cross, and a flat view for everything after this: the panels, and the orders go to what I aim at
    if (cross) {
        const Rgba w{255, 255, 255, 220};
        fill_rect(r_, sx - 12, sy - 1, 8, 2, w), fill_rect(r_, sx + 4, sy - 1, 8, 2, w), fill_rect(r_, sx - 1, sy - 12, 2, 8, w), fill_rect(r_, sx - 1, sy + 4, 2, 8, w);
    }
    view_.flip = false, view_.gy = 1, view_.hz = 0, view_.zoom = 0.85f;
    view_.cx = aim_x_ - (ui.mx - view_.sw / 2) / view_.zoom, view_.cy = aim_y_ - (ui.my - view_.sh / 2) / view_.zoom;
}

}  // namespace em
