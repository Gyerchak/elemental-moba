// [U-771] Gamepad play (SDL gamepads, any platform; docs/MOBILE.md). The left stick walks (a point ahead of the champion, straight), the
// right stick aims (the skill's way and distance; a targeted skill takes the nearest enemy in the aim cone), the buttons are the actions of
// Options → Controls → Gamepad: a skill's button held = its exact shape shows where it goes, released = cast, LB meanwhile = cancel;
// LB held + a skill's button = level it up. The cursor follows the aim, so every order that reads the cursor (items, the shop's building,
// a ping) works the same — in the classic camera; in the turning / behind / first-person cameras the right stick turns the camera and the
// skills go where it looks (the cross, the cursor). Watching: the left stick moves the camera, the right one zooms, A / X / Y / B follow / vision / panels / reset.
// No aim help beyond "the nearest enemy in the aim cone". The touch controls (touch_input.cpp) use the same aiming and targets.
#include <algorithm>
#include <cmath>
#include <tuple>

#include "client/game_view.hpp"
#include "client/innate_controls.hpp"
#include "client/locale.hpp"

namespace em {

using namespace gfx;

namespace {
constexpr float kConeCos = 0.866f;  // the aim cone: 30° to either side
float axis(SDL_Gamepad* g, SDL_GamepadAxis a) { return g ? float(SDL_GetGamepadAxis(g, a)) / 32767.f : 0.f; }
void dead_zone(float& x, float& y, float dead) {
    const float n = std::hypot(x, y);
    if (n <= dead) return void(x = y = 0);
    const float k = std::min(1.f, (n - dead) / (1 - dead)) / n;
    x *= k, y *= k;
}
}  // namespace

const GameView::DrawUnit* GameView::nearest_enemy(const NetClient& net, float x, float y, float reach, float dx, float dy, bool champs) const {
    const DrawUnit* best = nullptr;
    float best_d = 0, best_score = 0;
    bool best_champ = false;
    const float dn = std::hypot(dx, dy);
    for (const DrawUnit& d : draw_) {
        if (!innate_controls::pickable(d.u) || d.u.hp <= 0 || d.u.team == net.my_team || d.u.id == net.my_unit) continue;
        const bool champ = d.u.kind == std::uint8_t(UnitKind::Champion);
        const float ex = d.x - x, ey = d.y - y, dist = std::hypot(ex, ey);
        if ((champs && !champ) || dist > reach || (dn > 0 && dist > 60 && (ex * dx + ey * dy) / (dist * dn) < kConeCos)) continue;
        const float score = set_.movement.priority == 1 ? float(d.u.hp) : set_.movement.priority == 2 ? float(d.u.hp) / float(std::max(1, d.u.hp_max)) : dist;
        if (!best || (champ && !best_champ) || (champ == best_champ && (score < best_score || (score == best_score && dist < best_d))))
            best = &d, best_d = dist, best_score = score, best_champ = champ;
    }
    return best;
}

const GameView::DrawUnit* GameView::locked_target() const {
    if (!lock_) return nullptr;
    for (const DrawUnit& d : draw_)
        if (d.u.id == lock_ && innate_controls::pickable(d.u) && d.u.hp > 0) return &d;
    return nullptr;
}

std::pair<float, float> GameView::aim_point(const NetClient& net, int slot, float dx, float dy, float push, bool any_way) const {
    const DrawUnit* me = me_unit();
    if (!me) return {view_.cx, view_.cy};
    const float range = slot >= 0 && slot < kSkillSlots && net.cur.me.s_range[slot] > 0 ? float(net.cur.me.s_range[slot]) : 450.f;
    const bool aimed = dx != 0 || dy != 0;
    if (!aimed) {  // no aim: the way the champion faces is the cone (a phone's tap: everywhere around)
        dx = float(me->u.fx) / float(kOne), dy = float(me->u.fy) / float(kOne), push = 1;
        if (std::hypot(dx, dy) < 0.1f) dx = 1, dy = 0;
    }
    const float cx = aimed || !any_way ? dx : 0, cy = aimed || !any_way ? dy : 0;
    const SkillDef* d = skill_of(net, slot);
    if (!aimed && set_.movement.dash_move && d && d->kind == SkillKind::Dash && stick_dir_ != std::pair{0.f, 0.f})
        return {me->x + range * stick_dir_.first, me->y + range * stick_dir_.second};
    const DrawUnit* t = locked_target();
    if (t && std::hypot(t->x - me->x, t->y - me->y) > range + 150.f) t = nullptr;
    if (!t) t = nearest_enemy(net, me->x, me->y, range + 100.f, cx, cy, !(d && d->targeted));  // (skill shots go for champions only)
    if (t && (d && d->targeted ? true : !aimed)) return {t->x, t->y};
    return {me->x + dx * range * std::max(push, 0.15f), me->y + dy * range * std::max(push, 0.15f)};
}

void GameView::aim_cursor(float wx, float wy, bool system) {
    if (!ui_) return;
    const float sx = std::clamp(view_.sx(wx), 0.f, view_.sw - 1), sy = std::clamp(view_.sy(wy), 0.f, view_.sh - 1);
    ui_->mx = sx, ui_->my = sy;
    if (std::abs(sx - pad_cx_) < 1 && std::abs(sy - pad_cy_) < 1) return;
    pad_cx_ = sx, pad_cy_ = sy;
    if (SDL_Window* w = SDL_GetRenderWindow(r_); w && system && !cam_captured_) {  // the system's pointer too (window points: the UI may be scaled)
        float px = sx, py = sy;
        SDL_RenderCoordinatesToWindow(r_, sx, sy, &px, &py);
        SDL_WarpMouseInWindow(w, px, py);
    }
}

void GameView::attack_nearest(NetClient& net, float dx, float dy) {
    const DrawUnit* me = me_unit();
    if (!me || net.spectator) return;
    const float reach = float(std::max(net.cur.me.attack_range, 125)) + 350.f;  // (a little beyond the range: the champion walks in)
    const DrawUnit* t = locked_target();
    if (t && std::hypot(t->x - me->x, t->y - me->y) > reach * 1.5f) t = nullptr;
    if (!t && (dx != 0 || dy != 0)) t = nearest_enemy(net, me->x, me->y, reach, dx, dy);
    if (!t) t = nearest_enemy(net, me->x, me->y, reach, 0, 0);
    if (!t) return hint(tr("no enemy in reach"));
    net.send_cmd({.kind = CmdKind::Attack, .target = t->u.id});
    click_x_ = t->x, click_y_ = t->y, click_t_ = last_frame_;
}

void GameView::toggle_lock(NetClient& net, float dx, float dy) {
    if (lock_) {
        lock_ = 0;
        return hint(tr("target lock off"));
    }
    const DrawUnit* me = me_unit();
    const DrawUnit* t = me ? nearest_enemy(net, me->x, me->y, 1'600.f, dx, dy, true) : nullptr;
    if (!t && me) t = nearest_enemy(net, me->x, me->y, 1'600.f, 0, 0, true);
    if (!t) return hint(tr("no enemy champion near"));
    lock_ = selected_ = t->u.id;  // (its panel shows, like a click on it)
    if (innate_controls::enemy_mimic(t->u, net.my_team, net.spectator)) return hint(tr("target lock"));
    hint(trf("target lock: {}", unit_label(net, lock_)));
}

// [U-771] Don't cancel a click-to-move order or cast something when its button is lost.
void GameView::release_controls(NetClient* net) {
    if (net && !net->spectator && (walking_keys_ || !stopped_arrows_)) net->send_cmd({.kind = CmdKind::Stop});
    walking_keys_ = false;
    stopped_arrows_ = 1;
    walk_x_ = walk_y_ = 0;
    walk_next_ms_ = attack_next_s_ = 0;
    stick_dir_ = arrow_dir_ = {};
    keys_down_.fill(false);
    release_pad(net);
    if (net && !net->spectator && touch_walking_) net->send_cmd({.kind = CmdKind::Stop});
    if (pending_ == touch_held_) pending_ = -1;
    touch_held_ = -1;
    touch_walking_ = touch_tap_ = false;
    pinch_d_ = 0;
    touch_next_ms_ = 0;
    fingers_ = {};
}

void GameView::release_pad(NetClient* net) {
    if (net && !net->spectator && pad_walking_) net->send_cmd({.kind = CmdKind::Stop});
    if (pending_ == pad_held_) pending_ = -1;
    if (pad_score_btn_ >= 0) show_score_ = false;
    pad_score_btn_ = pad_held_ = pad_held_btn_ = -1;
    pad_id_ = 0;
    pad_active_ = pad_lb_ = pad_walking_ = false;
    pad_trig_ = {};
    pad_dx_ = pad_dy_ = pad_push_ = 0;
    pad_next_ms_ = 0;
}

void GameView::pad_event(const SDL_Event& e, NetClient& net) {
    if (!set_.pad_on) return;
    int b = -1;
    bool down = false;
    if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && e.gaxis.axis <= SDL_GAMEPAD_AXIS_RIGHTY) {
        // [U-771] A stick may be the first input. pad_frame checks the round dead zone before acting.
        if (!pad_id_ || std::abs(int(e.gaxis.value)) > set_.movement.pad_dead * 32767 / 100) pad_id_ = e.gaxis.which;
        return;
    }
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        b = e.gbutton.button, down = e.gbutton.down, pad_id_ = e.gbutton.which;
    } else if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
        const int i = e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;  // a trigger is a button at half its way (a little back: let go)
        const bool now = e.gaxis.value > (pad_trig_[std::size_t(i)] ? 12'000 : 16'000);
        if (now == pad_trig_[std::size_t(i)]) return;
        pad_trig_[std::size_t(i)] = now, b = i ? kPadRT : kPadLT, down = now, pad_id_ = e.gaxis.which;
    } else {
        return;
    }
    pad_active_ = true;
    if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) {
        if (down && pad_held_ >= 0) pending_ = -1, pad_held_ = pad_held_btn_ = -1, hint(tr("cast cancelled"));  // LB while aiming = cancel
        return void(pad_lb_ = down);
    }
    if (!down) {
        if (b == pad_held_btn_) {  // released: the skill goes where it is aimed now
            if (pending_ == pad_held_) {
                if (cam_mode() == 0) std::apply([&](float wx, float wy) { aim_cursor(wx, wy); }, aim_point(net, pad_held_, pad_dx_, pad_dy_, pad_push_, false));
                cast_at_cursor(net, pad_held_);
                pending_ = -1;
            }
            pad_held_ = pad_held_btn_ = -1;
        }
        if (pad_score_btn_ == b) show_score_ = false, pad_score_btn_ = -1;
        return;
    }
    if (b == SDL_GAMEPAD_BUTTON_START) {  // the game menu (or first: close the shop / the scoreboard)
        if (show_shop_ || show_score_) show_shop_ = show_score_ = false;
        else wants_menu = true;
        return;
    }
    if (wants_text()) return;
    if (net.spectator) {  // watching: a fixed set (the playing buttons have nothing to do)
        const bool replay = replay_total_ms > 0;
        if (b == SDL_GAMEPAD_BUTTON_SOUTH) watch_follow_next();
        else if (b == SDL_GAMEPAD_BUTTON_WEST) net.cycle_vision();
        else if (b == SDL_GAMEPAD_BUTTON_NORTH) watch_panels(!dir_.hud);
        else if (b == SDL_GAMEPAD_BUTTON_EAST) director_reset();
        else if (b == SDL_GAMEPAD_BUTTON_BACK) show_score_ = !show_score_;
        else if (replay && b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)
            replay_before_pause_ = net.replay_speed ? net.replay_speed : replay_before_pause_, net.replay_speed = net.replay_speed ? 0 : std::max(25, replay_before_pause_), net.send_spectate();
        else if (replay && (b == kPadLT || b == kPadRT))
            net.replay_speed = b == kPadRT ? std::min(800, std::max(25, net.replay_speed) * 2) : std::max(25, net.replay_speed / 2), net.send_spectate();
        else if (replay && (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT || b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT))
            dir_.target_ms = std::max(0.0, double(net.cur.now_ms) + (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT ? -10'000.0 : 10'000.0));
        return;
    }
    const std::uint8_t chord = std::uint8_t(b | (pad_lb_ ? kPadWithLB : 0));
    int act = -1;
    bool level = false;
    for (int i = 0; i < kActions && act < 0; ++i)
        if (set_.pad[std::size_t(i)] == chord) act = i;
    for (int i = 0; i <= int(Action::G) && act < 0 && pad_lb_; ++i)  // LB + a skill's own button: level it up
        if (set_.pad[std::size_t(i)] == b) act = i, level = true;
    if (act < 0) return;
    const Action a = Action(act);
    if (a <= Action::G && !level) {  // held: aimed with the right stick (its shape shows); released = cast
        const int slot = act + 1;
        if (cam_mode() == 0) std::apply([&](float wx, float wy) { aim_cursor(wx, wy); }, aim_point(net, slot, pad_dx_, pad_dy_, pad_push_, false));
        pad_held_ = slot, pad_held_btn_ = b;
        cast_key(net, slot);  // (its checks and hints; a self cast / quick cast goes at once)
        return;
    }
    if (a == Action::AttackNearest) return attack_nearest(net, pad_dx_, pad_dy_);
    if (a == Action::TargetLock) return toggle_lock(net, pad_dx_, pad_dy_);
    if (a == Action::Score) {
        pad_score_btn_ = b;
        show_score_ = true;
        return;
    }
    on_action(a, level, net);
}

void GameView::pad_frame(NetClient& net, double now_s) {
    SDL_Gamepad* g = set_.pad_on && pad_id_ ? SDL_GetGamepadFromID(pad_id_) : nullptr;
    if (!g) {
        if (pad_id_) release_pad(&net);
        return;
    }
    float lx = axis(g, SDL_GAMEPAD_AXIS_LEFTX), ly = axis(g, SDL_GAMEPAD_AXIS_LEFTY), rx = axis(g, SDL_GAMEPAD_AXIS_RIGHTX), ry = axis(g, SDL_GAMEPAD_AXIS_RIGHTY);
    const float dead = float(set_.movement.pad_dead) * .01f;
    dead_zone(lx, ly, dead), dead_zone(rx, ry, dead);
    if (lx != 0 || ly != 0 || rx != 0 || ry != 0) pad_active_ = true;
    if ((!pad_active_ && !pad_walking_) || menu_open) return;
    if (!pad_cam_set_ && !net.spectator && set_.camera_mode < 2) cam_lock_ = true;  // (a pad has no screen edges: the camera follows me)
    pad_cam_set_ = true;
    const float dt = float(std::min(frame_ms_, 50.0)) / 1000.f, sg = view_.flip ? -1.f : 1.f;
    const auto pan = [&](float x, float y) {  // the free camera, in screen directions (the classic camera; the turning one: its edges)
        if (cam_mode() == 1) return void((cam_edge_x_ = x < -0.5f ? -1 : x > 0.5f ? 1 : 0, cam_edge_y_ = y < -0.5f ? -1 : y > 0.5f ? 1 : 0));
        const float speed = 1400.f * dt / std::max(0.2f, view_.zoom * 1.6f);
        view_.cx = std::clamp(view_.cx + x * speed * sg, 0.f, float(kMapUnits)), view_.cy = std::clamp(view_.cy + y * speed * sg / view_.gy, 0.f, float(kMapUnits));
    };
    if (net.spectator) {  // watching: the left stick moves the camera, the right one zooms
        if (lx != 0 || ly != 0) pan(lx, ly);
        if (ry != 0) zoom_goal_ = std::clamp((zoom_goal_ > 0 ? zoom_goal_ : view_.zoom) * std::pow(1.12f, -ry * dt * 12.f), 0.05f, 3.f), zoom_seen_ = view_.zoom;
        return;
    }
    if ((lx != 0 || ly != 0) && !wants_text()) {  // walking: the stick's way on the screen
        if (set_.movement.eight_way) {
            constexpr float step = 0.7853981634f;
            const float a = (std::round(std::atan2(ly, lx) / step) + (set_.movement.rotate ? 1.f : 0.f)) * step;
            lx = std::cos(a), ly = std::sin(a);
        }
        const float n = std::hypot(lx, ly);
        const auto [gx, gy] = screen_to_ground(lx / n, ly / n, false);
        stick_dir_ = {gx, gy};
        if (walk_way(net, now_s, gx, gy, pad_next_ms_)) pad_walking_ = true, touch_walking_ = false;
    } else if (pad_walking_) {
        net.send_cmd(walk_release(set_.swing_move == 1));
        pad_walking_ = false;
        pad_next_ms_ = 0;
        if (!pad_active_) return;
    }
    pad_push_ = std::min(1.f, std::hypot(rx, ry));
    if (cam_mode() >= 1) {  // the turning cameras: the right stick turns the look (up / down behind and first person); no aim cursor
        cam_yaw_ += rx * float(set_.turn_speed) * 0.0174533f * dt;
        if (cam_mode() >= 2) {
            const CamTune& t = cam_tune();
            cam_pitch_ = std::clamp(cam_pitch_ + ry * 1.2f * dt, float(t.pitch_lo) * 0.0174533f, float(t.pitch_hi) * 0.0174533f);
        }
        pad_dx_ = pad_dy_ = pad_push_ = 0;
        return;
    }
    if (pad_push_ > 0) std::tie(pad_dx_, pad_dy_) = screen_to_ground(rx / pad_push_, ry / pad_push_, false);
    else pad_dx_ = pad_dy_ = 0;
    pad_push_ = std::min(1.f, pad_push_ * float(set_.movement.aim_speed) * .01f);
    if (!cam_lock_ && pad_held_ < 0 && pad_push_ > 0) pan(rx, ry), pad_dx_ = pad_dy_ = pad_push_ = 0;  // a free camera: the right stick moves it
    const DrawUnit* me = me_unit();
    if (!me) return;
    // the cursor: where the held skill goes, else the way the right stick points, else on me
    const auto [wx, wy] = pad_held_ >= 0 ? aim_point(net, pad_held_, pad_dx_, pad_dy_, pad_push_, false)
                                         : std::pair{me->x + pad_dx_ * 300.f * pad_push_, me->y + pad_dy_ * 300.f * pad_push_};
    aim_cursor(wx, wy);
}

}  // namespace em
