// [U-552] The camera that can turn: a map that turns, behind the champion (like Smite), first person — its input (arrows, the face, the
// mouse look) and where its eye is ([U-667] the 3D renderer makes the same camera from it: world3d.cpp; Cam3D places the 2D cues over it).
#include <algorithm>
#include <cmath>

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

bool GameView::camera_hides(const NetClient& net, const DrawUnit& d) const { return set_.camera_mode == 3 && d.u.id == net.my_unit; }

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

void GameView::test_turn(float deg) { cam_yaw_ += deg * kPi / 180.f; }

void GameView::camera_begin(NetClient& net, const DrawUnit* mine) {
    const bool at_place = SDL_getenv("EM_CAM") != nullptr;  // [U-637] (to look at a place without a person: EM_CAM, and EM_CAM_YAW in degrees)
    const float mx = mine && !at_place ? mine->x : view_.cx, my = mine && !at_place ? mine->y : view_.cy;
    if (const char* yaw = SDL_getenv("EM_CAM_YAW"); yaw && !cam_yaw_set_) cam_yaw_set_ = true, cam_yaw_ = float(std::atof(yaw)) * kPi / 180.f;
    if (const char* pitch = SDL_getenv("EM_CAM_PITCH")) cam_pitch_ = float(std::atof(pitch)) * kPi / 180.f;  // [U-645] (modes 2 / 3: below 0 looks up)
    if (!cam_yaw_set_) cam_yaw_set_ = true, cam_yaw_ = net.my_team == 1 ? kPi / 2 : -kPi / 2;  // towards the other base
    Cam3D& c = cam3d_;
    c.on = true;
    c.cx = view_.sw / 2, c.cy = view_.sh / 2;
    c.f = view_.sh * 1.05f;
    c.yaw = cam_yaw_;
    const float fx = std::cos(c.yaw), fy = std::sin(c.yaw);
    const float body_k = mine ? std::max(0.3f, float(mine->u.model_pct) / 100.f) : 1.f;  // [U-629] my picture's size (champions ×3)
    float focus_x = mx, focus_y = my;  // [U-677] what the camera looks at
    if (set_.camera_mode == 1) {  // from high up, the map turns; it follows me while the camera is locked
        const float dist = 1500.f / cam_zoom_;
        c.pitch = 0.92f;
        // [U-677] it followed me always, so the camera lock seemed stuck on: free, it stays put and the screen edges move it — up the
        // screen is (fx, fy), right is (-fy, fx) (Cam3D::project)
        if (cam_follow_ || !cam_free_set_ || at_place) cam_free_x_ = mx, cam_free_y_ = my, cam_free_set_ = true;
        else if (cam_edge_x_ || cam_edge_y_) {
            cam_free_x_ += (-fy * float(cam_edge_x_) - fx * float(cam_edge_y_)) * cam_edge_pan_;
            cam_free_y_ += (fx * float(cam_edge_x_) - fy * float(cam_edge_y_)) * cam_edge_pan_;
        }
        cam_free_x_ = std::clamp(cam_free_x_, 0.f, float(kMapUnits)), cam_free_y_ = std::clamp(cam_free_y_, 0.f, float(kMapUnits));
        const float tx = cam_free_x_, ty = cam_free_y_;
        focus_x = tx, focus_y = ty;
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
    // [U-667] the same camera for the 3D world (render3d/camera.cpp makes the same eye from these: the 2D layers line up with it)
    cam_in_ = {};
    cam_in_.focus = {focus_x, 0, focus_y}, cam_in_.zoom = cam_zoom_, cam_in_.yaw = c.yaw, cam_in_.pitch = c.pitch, cam_in_.body = body_k;
    cam_in_.fov_y = 2 * std::atan(c.cy / c.f);
}

}  // namespace em
