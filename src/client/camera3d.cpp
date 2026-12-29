// [U-552] The camera that can turn: a map that turns, behind the champion (like Smite), first person — its input (arrows, the face, the
// mouse look) and where its eye is ([U-667] the 3D renderer makes the same camera from it: world3d.cpp; Cam3D places the 2D cues over it).
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "client/game_view.hpp"

namespace em {

using namespace gfx;

namespace {
constexpr float kPi = 3.14159265f;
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

bool GameView::camera_hides(const NetClient& net, const DrawUnit& d) const {  // ([U-706] the director's eyes: the followed champion's own model)
    return cam_mode() == 3 && !set_.dev_mode && d.u.id == (dir_.cam == 3 && dir_.follow ? dir_.follow : net.my_unit);
}

// ---- arrows (and the face, which holds the same arrows): up = forward as I look now
// [U-704] a way on the screen (x right, y down) → on the ground: with my base directions (the arrows; base_bearing_ turned by the turning
// keys / the head moved sideways), or the screen's own (a hand that points); and back (the way the face's sign shows)
std::pair<float, float> GameView::screen_to_ground(float sx, float sy, bool with_base) const {
    float yaw = with_base ? base_bearing_ : 0.f;
    if (set_.camera_mode >= 1) yaw += cam_yaw_;
    else yaw += view_.flip ? kPi / 2 : -kPi / 2;  // the classic view: up on the screen
    const float fw = -sy, cy = std::cos(yaw), syw = std::sin(yaw);
    return {fw * cy - sx * syw, fw * syw + sx * cy};
}
std::pair<float, float> GameView::ground_to_screen(float gx, float gy) const {
    if (set_.camera_mode >= 1) return {-gx * std::sin(cam_yaw_) + gy * std::cos(cam_yaw_), -(gx * std::cos(cam_yaw_) + gy * std::sin(cam_yaw_))};  // (Cam3D::project)
    const float f = view_.flip ? -1.f : 1.f;
    return {gx * f, gy * f};
}

void GameView::arrow_control(NetClient& net, double now_s, bool up, bool down, bool left, bool right, bool stop_held) {
    const float dt = float(std::min(frame_ms_, 50.0)) / 1000.f;
    const bool turning = (up && down && (left || right)) || (stop_held && (left || right));
    if (turning) {  // up + down + side, or S + side: the look turns
        const float a = float(right ? 1 : -1) * float(set_.turn_speed) * kPi / 180.f * dt;
        if (set_.turn_map && set_.camera_mode >= 1) cam_yaw_ += a;
        else base_bearing_ += a;
        arrow_dir_ = {};
        return;
    }
    if (up && down) {  // both together = S
        if (!stopped_arrows_) net.send_cmd({.kind = CmdKind::Stop});
        stopped_arrows_ = 1, arrow_dir_ = {};
        return;
    }
    const float fw = float(up) - float(down), sd = float(right) - float(left);
    if (fw == 0 && sd == 0) {
        if (!stopped_arrows_) net.send_cmd(walk_release(set_.swing_move == 1));
        stopped_arrows_ = 1, arrow_dir_ = {};
        return;
    }
    if (now_s * 1000 < next_arrow_ms_) return;
    stopped_arrows_ = 0;
    const float n = std::hypot(fw, sd);
    const auto [dx, dy] = screen_to_ground(sd / n, -fw / n, true);
    if (me_unit()) arrow_dir_ = {dx, dy};
    walk_way(net, now_s, dx, dy, next_arrow_ms_);
}

// Use physical keys, including remapped accessibility sticks. Never synthesize a click:
// the server still applies the ordinary speed, collision and attack rules.
void GameView::keyboard_walk(NetClient& net, double now_s, bool enabled) {
    const auto& m = set_.movement;
    const auto held = [&](int i) { return enabled && keys_down_[std::size_t(m.key[std::size_t(i)])]; };
    const int x = int(held(3)) - int(held(1)), y = int(held(2)) - int(held(0));
    if (x != walk_x_ || y != walk_y_) walk_next_ms_ = 0;
    walk_x_ = x, walk_y_ = y;
    if (!x && !y) {
        if (walking_keys_ && !net.spectator && !pad_walking_ && !touch_walking_ && stopped_arrows_) {
            if (m.finish_swing && net.cur.me.innate_kind == std::uint8_t(Innate::MartialPoise))
                net.send_cmd(walk_release(true));
            else if (m.finish_swing && net.cur.me.windup_left_ms > 0) {
                if (const auto* me = me_unit())
                    net.send_cmd({.kind = CmdKind::Move, .item = kMoveStraight | kMoveAfterSwing, .x = int(me->x), .y = int(me->y)});
            } else net.send_cmd({.kind = CmdKind::Stop});
        }
        walking_keys_ = false;
        return;
    }
    if (now_s * 1000 < walk_next_ms_) return;
    const DrawUnit* me = me_unit();
    if (!me || !me->u.alive) return;
    const float sx = float(m.rotate ? x - y : x), sy = float(m.rotate ? x + y : y);
    const float len = std::hypot(sx, sy);
    const auto [dx, dy] = screen_to_ground(sx / len, sy / len, false);
    const float px = view_.sx(me->x), py = view_.sy(me->y);
    const bool offscreen = cam_mode() == 0 && (px < 0 || py < 0 || px > view_.sw || py > view_.sh);
    const float distance = offscreen ? 800.f : 420.f;
    const auto flags = std::int16_t((offscreen ? 0 : kMoveStraight) | (m.finish_swing ? kMoveAfterSwing : 0));
    net.send_cmd({.kind = CmdKind::Move, .item = flags, .x = int(me->x + dx * distance), .y = int(me->y + dy * distance)});
    walking_keys_ = true;
    walk_next_ms_ = now_s * 1000 + (offscreen ? 180 : 90);
}

// [U-704] a way held: straight (kMoveStraight). The server's grid path for a point sent again every 110 ms walked only its first leg
// (0 / 45 / 90°): in the turning cameras up to 22° off the way held, whenever a tree or a bank was near the line. ([U-771] the pad's
// stick and the touch joystick walk the same way, with their own clocks)
bool GameView::walk_way(NetClient& net, double now_s, float gx, float gy, double& next_ms) {
    if (now_s * 1000 < next_ms) return false;
    const DrawUnit* me = me_unit();
    if (!me) return false;
    next_ms = now_s * 1000 + 110;
    net.send_cmd({.kind = CmdKind::Move, .item = move_flags(kMoveStraight), .x = std::int32_t(me->x + gx * 420), .y = std::int32_t(me->y + gy * 420)});
    return true;  // [U-771] only a sent direction needs a Stop
}

// [U-704][U-705] what a hand gesture or a sound does: an action as its key does it, a move / attack-move the way the hand points (the
// cursor when it points nowhere), or a ping at my champion
void GameView::control_do(NetClient& net, std::uint8_t d, bool ctrl, float sx, float sy) {
    if (d < kActions) return on_action(Action(d), ctrl, net);
    const DrawUnit* me = me_unit();
    if (!me || d == kDoNothing) return;
    if (d == kDoAttackThere || d == kDoMoveThere) {
        float tx = view_.wx(ui_ ? ui_->mx : 0), ty = view_.wy(ui_ ? ui_->my : 0);
        if (sx != 0 || sy != 0) {
            const auto [gx, gy] = screen_to_ground(sx, sy, false);
            tx = me->x + gx * 600, ty = me->y + gy * 600;
        }
        if (d == kDoAttackThere) net.send_cmd({.kind = CmdKind::AttackMove, .slot = amove_bits(false), .x = std::int32_t(tx), .y = std::int32_t(ty)});  // ([U-765])
        else net.send_cmd({.kind = CmdKind::Move, .item = move_flags(0), .x = std::int32_t(tx), .y = std::int32_t(ty)});
        click_x_ = tx, click_y_ = ty, click_t_ = last_frame_;
        return;
    }
    const PingKind k = d == kDoPingWay ? PingKind::OnMyWay : d == kDoPingDanger ? PingKind::Danger : PingKind::AssistMe;
    net.send_cmd({.kind = CmdKind::Ping, .slot = std::uint8_t(k), .x = std::int32_t(me->x), .y = std::int32_t(me->y)});
}

// ---- mouse, arrows, the look, the crosshair
void GameView::camera_input(NetClient& net, double now_s, Ui& ui) {
    if (const char* m = SDL_getenv("EM_CAMERA_MODE")) set_.camera_mode = std::atoi(m);  // (to look at it without a person)
    if (static bool once = false; !once) {  // [U-706] (a test: EM_CAM_TUNE=<mode>:<pitch>,<lowest>,<highest>,<yaw>,<dist %>,<closest %>,<farthest %>,
        once = true;                          //  <height %>,<look height>,<fov>,<smoothness>,<shoulder> — one camera's angles for this run, as settings.cfg holds them)
        if (const char* ct = SDL_getenv("EM_CAM_TUNE"); ct && ct[0] >= '0' && ct[0] <= '3' && ct[1] == ':') {
            CamTune& t = set_.cam_tune[std::size_t(ct[0] - '0')];
            std::sscanf(ct + 2, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d", &t.pitch, &t.pitch_lo, &t.pitch_hi, &t.yaw, &t.dist, &t.zoom_near, &t.zoom_far, &t.height, &t.look_h,
                        &t.fov, &t.smooth, &t.shoulder);
            clamp_cam_tune(t, cam_bit(ct[0] - '0', false));
        }
    }
    const bool* ks = SDL_GetKeyboardState(nullptr);
    const bool acting = !menu_open && !wants_text() && !net.spectator && net.state == NetClient::State::Match;
    const bool practice_combo = (net.practice || net.practice_tools) && (SDL_GetModState() & SDL_KMOD_CTRL) && (SDL_GetModState() & SDL_KMOD_SHIFT);
    keyboard_walk(net, now_s, acting && set_.wasd && !practice_combo && !show_shop_ && !pad_walking_ && !touch_walking_);
    if (!acting && !stopped_arrows_ && !net.spectator) arrow_control(net, now_s, false, false, false, false, false);
    voice_keys_.step(set_.voice_keys_on, set_.voice_keys_device, set_.voice_keys_gate, set_.voice_keys_cal);  // [U-705] (nothing opens when it is off)
    for (const VoiceSound snd : voice_keys_.rec.take()) {
        voice_keys_.said = int(snd), voice_keys_.said_at = now_s;
        if (acting) control_do(net, set_.voice_keys_do[std::size_t(snd)], false, 0, 0);
    }
    if (voice_keys_.rec.in_sound()) face_.quiet_mouth(now_s + 0.5);  // [U-705] saying a sound opens the mouth: that is not S
    const FaceTrack::Pads face = face_.step(set_, now_s);  // [U-551] the face holds the same arrows (nothing here when it is off)
    for (const FaceTrack::Press& p : face_.take_presses())  // [U-567] fingers fold = keys; [U-704] gestures; [U-568] bending moves
        if (acting) control_do(net, p.todo, p.ctrl, p.dx, p.dy);
    if (acting && (set_.arrow_move || set_.camera_mode >= 1 || set_.face_on || !stopped_arrows_)) {
        const bool keys = !set_.wasd && (set_.arrow_move || set_.camera_mode >= 1);
        // [U-704] an open mouth = S: the champion stops and the face's arrows wait until it closes. (It went in as "S held", and S + a side
        // TURNS the look: speaking with the head turned walked in circles.)
        const bool fu = face.up && !face.stop, fd = face.down && !face.stop, fl = face.left && !face.stop, fr = face.right && !face.stop;
        arrow_control(net, now_s, fu || (keys && ks[SDL_SCANCODE_UP]), fd || (keys && ks[SDL_SCANCODE_DOWN]), fl || (keys && ks[SDL_SCANCODE_LEFT]),
                      fr || (keys && ks[SDL_SCANCODE_RIGHT]), ks[set_.keys[std::size_t(Action::Stop)]]);
        if (face.stop && !mouth_was_) net.send_cmd({.kind = CmdKind::Stop}), stopped_arrows_ = 1, arrow_dir_ = {};
        mouth_was_ = face.stop;
        if (face.turn != 0) {  // the head moved sideways: the base directions (or the map) turn with it
            const float a = float(face.turn) * float(set_.turn_speed) * kPi / 180.f * float(std::min(frame_ms_, 50.0)) / 1000.f;
            if (set_.turn_map && set_.camera_mode >= 1) cam_yaw_ += a;
            else base_bearing_ += a;
        }
    }
    // [U-704] the face's sign shows where the champion goes on the screen (after the camera's turn)
    const auto [shx, shy] = ground_to_screen(arrow_dir_.first, arrow_dir_.second);
    face_.shown_dx = shx, face_.shown_dy = shy;
    if (set_.face_on)  // [U-704] (a test: EM_FACE_TRACE=<file>: one line a frame — the time, the arrows held, my place, the cameras' turns)
        if (const char* path = SDL_getenv("EM_FACE_TRACE"))
            if (const DrawUnit* me = me_unit())
                if (static std::FILE* f = std::fopen(path, "w"); f)
                    std::fprintf(f, "%.3f %d %d %d %d %d %d %.1f %.1f %d %.4f %.4f %d %.3f %.3f\n", now_s, face.up, face.down, face.left, face.right, face.stop, face.turn, me->x, me->y,
                                 set_.camera_mode, cam_yaw_, base_bearing_, view_.flip ? 1 : 0, shx, shy), std::fflush(f);
    // behind the champion and first person: the mouse looks, the cross in the middle aims. Alt shows the cursor for the panels.
    const bool capture = set_.camera_mode >= 2 && dir_.cam < 0 && !chat_open_ && !wants_menu && !show_shop_ && !(SDL_GetModState() & SDL_KMOD_ALT) && !dir_.open;
    if (capture != cam_captured_) {
        cam_captured_ = capture;
        if (SDL_Window* w = SDL_GetRenderWindow(r_)) SDL_SetWindowRelativeMouseMode(w, capture);
    }
    (void)ui;
}

void GameView::test_turn(float deg) { cam_yaw_ += deg * kPi / 180.f; }

float GameView::glide_k(int smooth) const {  // [U-706] (like the smooth zoom: a time constant of 4 ms per step)
    return smooth <= 0 ? 1.f : 1.f - std::exp(-float(std::min(frame_ms_, 100.0)) / (4.f * float(smooth)));
}

// [U-706] the eye comes from render3d/camera.cpp (one formula: the 2D layers line up with the 3D world); every angle from cam_tune()
void GameView::camera_begin(NetClient& net, const DrawUnit* mine) {
    const bool at_place = SDL_getenv("EM_CAM") != nullptr;  // [U-637] (to look at a place without a person: EM_CAM, and EM_CAM_YAW in degrees)
    const int mode = cam_mode();
    const bool directed = dir_.cam >= 1;  // the director's own camera (an orbit, behind or the eyes of the followed champion)
    const CamTune& t = cam_tune();
    const float deg = kPi / 180.f;
    if (const char* yaw = SDL_getenv("EM_CAM_YAW"); yaw && !cam_yaw_set_) cam_yaw_set_ = true, cam_yaw_ = float(std::atof(yaw)) * kPi / 180.f;
    if (!cam_yaw_set_) cam_yaw_set_ = true, cam_yaw_ = (net.my_team == 1 ? kPi / 2 : -kPi / 2) + float(set_.cam_tune[1].yaw) * deg, cam_yaw_seen_ = set_.cam_tune[1].yaw;  // towards the other base
    if (set_.cam_tune[1].yaw != cam_yaw_seen_) cam_yaw_ += float(set_.cam_tune[1].yaw - cam_yaw_seen_) * deg, cam_yaw_seen_ = set_.cam_tune[1].yaw;  // (moved in Options)
    // where the look starts (behind / first person): again when the mode or its number changes
    if (const int seen = mode * 1000 + t.pitch; !directed && seen != cam_pitch_seen_) cam_pitch_seen_ = seen, cam_pitch_ = float(t.pitch) * deg;
    if (const char* pitch = SDL_getenv("EM_CAM_PITCH")) cam_pitch_ = float(std::atof(pitch)) * kPi / 180.f;  // [U-645] (modes 2 / 3: below 0 looks up)
    float yaw = cam_yaw_, pitch = mode == 1 ? float(t.pitch) * deg : cam_pitch_;  // (the turning camera's angle is set, not looked)
    if (directed) {  // the director: an orbit turns by itself (spin); behind / the eyes look where the followed champion looks
        dir_.spun = std::remainder(dir_.spun + float(dir_.spin) * deg * float(std::min(frame_ms_, 100.0)) / 1000.f, 2 * kPi);
        float look = -kPi / 2;  // (an orbit's 0: looking up the map, like the classic view)
        if (mode >= 2 && mine && (mine->u.fx || mine->u.fy)) {
            const float want = std::atan2(float(mine->u.fy), float(mine->u.fx));
            dir_.yaw_seen += std::remainder(want - dir_.yaw_seen, 2 * kPi) * glide_k(t.smooth);
            look = dir_.yaw_seen;
        }
        yaw = look + dir_.shown.yaw * deg + dir_.spun, pitch = dir_.shown.pitch * deg;
    }
    // [U-677] the turning map, free: it stays put and the screen edges move it — up the screen is (fx, fy), right is (-fy, fx) (Cam3D::project)
    const float fx = std::cos(yaw), fy = std::sin(yaw), ex = float(cam_edge_x_), ey = float(cam_edge_y_);
    if (mode == 1 && directed && !mine && (ex != 0 || ey != 0)) {  // (the director's orbit over a place: the place itself moves)
        view_.cx = classic_view_.cx = std::clamp(view_.cx + (-fy * ex - fx * ey) * cam_edge_pan_, 0.f, float(kMapUnits));
        view_.cy = classic_view_.cy = std::clamp(view_.cy + (fx * ex - fy * ey) * cam_edge_pan_, 0.f, float(kMapUnits));
    }
    // the followed point glides (Follow smoothness; a jump across the map, as a recall or a new follow, comes at once)
    const float tx = mine && !at_place ? mine->x : view_.cx, ty = mine && !at_place ? mine->y : view_.cy;
    if (!cam_glide_set_ || std::hypot(tx - cam_glide_x_, ty - cam_glide_y_) > 2500.f) cam_glide_x_ = tx, cam_glide_y_ = ty, cam_glide_set_ = true;
    else cam_glide_x_ += (tx - cam_glide_x_) * glide_k(t.smooth), cam_glide_y_ += (ty - cam_glide_y_) * glide_k(t.smooth);
    float focus_x = cam_glide_x_, focus_y = cam_glide_y_;  // [U-677] what the camera looks at
    if (mode == 1 && !directed) {  // from high up, the map turns; it follows me while the camera is locked
        if (cam_follow_ || dir_.follow || dir_.seq_play || !cam_free_set_ || at_place) cam_free_x_ = focus_x, cam_free_y_ = focus_y, cam_free_set_ = true;
        else cam_free_x_ += (-fy * ex - fx * ey) * cam_edge_pan_, cam_free_y_ += (fx * ex - fy * ey) * cam_edge_pan_;
        cam_free_x_ = std::clamp(cam_free_x_, 0.f, float(kMapUnits)), cam_free_y_ = std::clamp(cam_free_y_, 0.f, float(kMapUnits));
        focus_x = cam_free_x_, focus_y = cam_free_y_;
    }
    const float body_k = mine ? std::max(0.3f, float(mine->u.model_pct) / 100.f) : 1.f;  // [U-629] my picture's size (champions ×3)
    cam_in_ = {};
    cam_in_.focus = {focus_x, 0, focus_y}, cam_in_.zoom = cam_zoom_, cam_in_.yaw = yaw, cam_in_.pitch = pitch, cam_in_.body = body_k;
    cam_in_.fov_y = (directed ? dir_.shown.fov : float(t.fov)) * deg, cam_in_.turn_pitch = mode == 1 ? pitch : 0.92f;
    cam_in_.pitch_lo = directed ? -1.5f : float(t.pitch_lo) * deg, cam_in_.pitch_hi = directed ? 1.5f : float(t.pitch_hi) * deg;
    cam_in_.dist_k = (directed ? dir_.shown.dist : float(t.dist)) / 100.f, cam_in_.height_k = float(t.height) / 100.f, cam_in_.side = float(t.shoulder), cam_in_.look_h = float(t.look_h);
    const r3d::Camera made = r3d::make_camera(mode == 1 ? r3d::CamMode::Turning : mode == 2 ? r3d::CamMode::Behind : r3d::CamMode::FirstPerson, cam_in_, view_.sw, view_.sh);
    Cam3D& c = cam3d_;
    c.on = true;
    c.cx = view_.sw / 2, c.cy = view_.sh / 2;
    c.f = c.cy / std::tan(cam_in_.fov_y / 2);
    c.yaw = yaw;
    c.pitch = mode == 1 ? cam_in_.turn_pitch : std::clamp(pitch, cam_in_.pitch_lo, cam_in_.pitch_hi);
    c.ex = made.eye.x, c.ey = made.eye.z, c.eh = made.eye.y;
    c.cyw = std::cos(c.yaw), c.syw = std::sin(c.yaw), c.cp = std::cos(c.pitch), c.sp = std::sin(c.pitch);
}

}  // namespace em
