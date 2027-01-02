// [U-771] Touch play (phones; a PC touch screen; docs/MOBILE.md). On when Options → Controls → Touch says so (auto: phones, or a PC once
// a finger touches the match). The left thumb walks with a joystick that appears where it lands (or a tap on the ground walks there);
// the right thumb has the attack button (the nearest enemy, champions first) and the skills around it: a tap casts at once (the nearest
// enemy champion in range, else ahead), a drag from the button aims (the way and the distance of the drag; the exact shape shows), lifting
// casts, back onto the button cancels. A tap anywhere else is a click (the panel's items, HOME, SHOP, SCORE …); a drag scrolls.
// Watching: one finger drags the camera, two pinch to zoom. The aiming and the targets are the gamepad's (pad_input.cpp).
#include <algorithm>
#include <cmath>

#include "client/game_view.hpp"
#include "client/locale.hpp"

#include "game/mechanics/item_actives.hpp"

namespace em {

using namespace gfx;

namespace {
enum TouchRole : int { kFree, kJoy, kSkill, kHeld, kTap, kDrag, kPinch };
// the skill buttons around the attack button: (slot, angle in degrees from the right, counter-clockwise; ring 0 inner / 1 outer).
// Inner: Q W E and the ultimate Y on top; outer: R T and the specials F G
struct SkillSpot {
    int slot;
    float deg;
    int ring;
};
constexpr SkillSpot kSpots[] = {{1, 180, 0}, {2, 150, 0}, {3, 120, 0}, {6, 90, 0}, {4, 172, 1}, {5, 147, 1}, {7, 122, 1}, {8, 97, 1}};
bool test_touch() {
    static const bool on = SDL_getenv("EM_TOUCH") != nullptr;  // (the app's touch test: its fingers are no real device)
    return on;
}
}  // namespace

bool GameView::touch_on() const {
    if (set_.touch_controls != 0 || test_touch()) return set_.touch_controls != 2;
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    return true;
#else
    return touch_seen_;
#endif
}

GameView::TouchLayout GameView::touch_layout() const {
    TouchLayout l;
    const float W = view_.sw, H = view_.sh;
    l.u = std::clamp(H / 9.f, 56.f, 110.f);
    const float right = set_.minimap ? mini_rect().x - 8 : W - 8;                   // (left of the minimap's column)
    const float bottom = (panel_top_ > 0 ? panel_top_ : H - 128) - 22;              // (above the panel and its tabs)
    l.ax = right - 0.8f * l.u - 4, l.ay = bottom - 0.8f * l.u - 4, l.ar = 0.8f * l.u, l.sr = 0.48f * l.u;
    for (std::size_t i = 0; i < std::size(kSpots); ++i) {
        const float a = kSpots[i].deg * 0.0174533f, rr = (kSpots[i].ring ? 3.f : 1.9f) * l.u;
        l.skill[i] = {l.ax + std::cos(a) * rr, l.ay - std::sin(a) * rr};
    }
    l.menu = {8, 8, 1.3f * l.u, 0.55f * l.u};
    return l;
}

GameView::Finger* GameView::finger(SDL_FingerID id) {
    for (Finger& f : fingers_)
        if (f.role != kFree && f.id == id) return &f;
    return nullptr;
}

// where a held skill goes: no drag out yet = at once (the nearest enemy champion in range, else ahead); dragged = that way and distance
std::pair<float, float> GameView::touch_aim(const NetClient& net, const Finger& f) const {
    const TouchLayout l = touch_layout();
    const SDL_FPoint b = l.skill[std::size_t(f.spot)];
    const float dx = f.x - b.x, dy = f.y - b.y, n = std::hypot(dx, dy);
    if (!f.out || n < 0.4f * l.u) return aim_point(net, f.slot, 0, 0, 1, true);
    const auto [gx, gy] = screen_to_ground(dx / n, dy / n, false);
    return aim_point(net, f.slot, gx, gy, std::clamp((n - 0.4f * l.u) * float(set_.movement.aim_speed) / (160.f * l.u), 0.05f, 1.f), false);
}

void GameView::touch_event(const SDL_Event& e, NetClient& net) {
    if (e.type == SDL_EVENT_FINGER_DOWN && (test_touch() || SDL_GetTouchDeviceType(e.tfinger.touchID) == SDL_TOUCH_DEVICE_DIRECT)) touch_seen_ = true;
    if (!touch_on() || !ui_) return;
    const float x = e.tfinger.x, y = e.tfinger.y;  // (render coordinates: the app converted them)
    const TouchLayout l = touch_layout();
    if (e.type == SDL_EVENT_FINGER_DOWN) {
        Finger* f = nullptr;
        for (Finger& g : fingers_)
            if (g.role == kFree) f = &g;
        if (!f) return;
        *f = {.id = e.tfinger.fingerID, .role = kTap, .x0 = x, .y0 = y, .x = x, .y = y};
        if (x >= l.menu.x && x < l.menu.x + l.menu.w && y >= l.menu.y && y < l.menu.y + l.menu.h) return void((wants_menu = true, f->role = kHeld));
        if (net.spectator) {  // a second finger: the two pinch
            for (Finger& g : fingers_)
                if (&g != f && (g.role == kTap || g.role == kDrag)) g.role = f->role = kPinch, pinch_d_ = std::hypot(x - g.x, y - g.y);
            return;
        }
        if (show_shop_ || show_score_ || chat_open_ || wants_text()) return;  // (the panels have the fingers)
        if (std::hypot(x - l.ax, y - l.ay) < l.ar) return void((attack_nearest(net, 0, 0), f->role = kHeld));
        for (std::size_t i = 0; i < std::size(kSpots); ++i) {
            const SkillDef* d = skill_of(net, kSpots[i].slot);
            if (!d || d->kind == SkillKind::None || std::hypot(x - l.skill[i].x, y - l.skill[i].y) > l.sr * 1.1f) continue;
            f->role = kSkill, f->slot = kSpots[i].slot, f->spot = int(i);
            std::apply([&](float wx, float wy) { aim_cursor(wx, wy, false); }, touch_aim(net, *f));
            cast_key(net, f->slot);  // (its checks and hints; a quick cast goes at once)
            if (pending_ != f->slot) f->role = kHeld;  // (cast or refused: nothing to aim)
            else touch_held_ = f->slot;
            return;
        }
        const bool on_panel = x >= panel_x_ && x < panel_x_ + panel_w_ && y >= panel_top_ - 24;
        if (pending_ != int(Slot::P) && set_.touch_move != 1 && x < view_.sw * 0.45f && y > view_.sh * 0.28f && !on_panel) {
            for (const Finger& g : fingers_) if (g.role == kJoy) return void(f->role = kHeld);
            if (set_.touch_move == 2) {
                const float cx = view_.sw * .13f, cy = view_.sh * .66f;
                if (std::hypot(x - cx, y - cy) > 1.65f * l.u) return;
                f->x0 = cx, f->y0 = cy;
            }
            f->role = kJoy;
        }
        return;
    }
    Finger* f = finger(e.tfinger.fingerID);
    if (!f) return;
    const float px = f->x, py = f->y;
    f->x = x, f->y = y;
    if (e.type == SDL_EVENT_FINGER_MOTION) {
        if (f->role == kTap && std::hypot(x - f->x0, y - f->y0) > 0.25f * l.u) f->role = kDrag;
        if (f->role == kSkill && std::hypot(x - l.skill[std::size_t(f->spot)].x, y - l.skill[std::size_t(f->spot)].y) > 0.4f * l.u) f->out = true;
        if (f->role == kDrag && !net.spectator) ui_->mx = x, ui_->my = y, ui_->wheel += (y - py) / 40.f;  // a list under the finger scrolls
        if (f->role == kDrag && net.spectator && cam_mode() == 0)  // the camera follows the finger
            view_.cx -= view_.wx(x) - view_.wx(px), view_.cy -= view_.wy(y) - view_.wy(py);
        if (f->role == kPinch)
            for (const Finger& g : fingers_)
                if (&g != f && g.role == kPinch) {
                    const float d = std::hypot(x - g.x, y - g.y);
                    if (pinch_d_ > 1 && d > 1) zoom_goal_ = std::clamp((zoom_goal_ > 0 ? zoom_goal_ : view_.zoom) * d / pinch_d_, 0.05f, 3.f), zoom_seen_ = view_.zoom;
                    pinch_d_ = d;
                    if (cam_mode() == 0) view_.cx -= (view_.wx(x) - view_.wx(px)) / 2, view_.cy -= (view_.wy(y) - view_.wy(py)) / 2;  // (the middle moved half as far)
                }
        return;
    }
    const bool lifted = e.type == SDL_EVENT_FINGER_UP;  // (else cancelled by the system: nothing happens)
    if (f->role == kTap && lifted) ui_->mx = x, ui_->my = y, ui_->clicked = true, touch_tap_ = true;  // a click there
    if (f->role == kSkill && pending_ == f->slot) {
        const SDL_FPoint b = l.skill[std::size_t(f->spot)];
        if (!lifted || (f->out && std::hypot(x - b.x, y - b.y) < 0.4f * l.u)) {
            if (lifted) hint(tr("cast cancelled"));
        } else {
            std::apply([&](float wx, float wy) { aim_cursor(wx, wy, false); }, touch_aim(net, *f));
            cast_at_cursor(net, f->slot);
        }
        pending_ = -1;
    }
    if (f->role == kSkill) touch_held_ = -1;
    if (f->role == kPinch)
        for (Finger& g : fingers_)
            if (&g != f && g.role == kPinch) g.role = kDrag;  // (the other one goes on dragging)
    f->role = kFree;
}

// [U-771] an item tapped in the panel: on the nearest enemy (champions first) when one is near, at a point ahead of me
void GameView::touch_item(NetClient& net, int slot) {
    const DrawUnit* me = me_unit();
    if (!me || slot < 0 || slot >= kItemSlots || !held_item_visible(net.cur.me.items[slot])) return;
    const auto& d = kItems[std::size_t(net.cur.me.items[slot])];
    if (gear::links_ally(d)) {
        const DrawUnit* picked = nullptr;
        float reach = float(d.prange);
        for (const auto& ally : draw_) {
            if (ally.u.id == net.my_unit || ally.u.team != net.my_team || ally.u.kind != std::uint8_t(UnitKind::Champion)) continue;
            const float distance = std::hypot(ally.x-me->x,ally.y-me->y);
            if (distance <= reach) picked = &ally, reach = distance;
        }
        if (!picked) return hint(tr("No allied champion in range."));
        net.send_cmd({.kind = CmdKind::UseItem, .slot = std::uint8_t(slot), .target = picked->u.id,
                      .x = picked->u.x, .y = picked->u.y});
        return;
    }
    if (gear::nemesis(d) || (d.active == ItemActive::Use && d.use_enemy_range > 0)) {
        const auto* target = nearest_enemy(net, me->x, me->y, gear::nemesis(d) ? float(2*kMapUnits) : float(d.use_enemy_range), 0, 0, true);
        if (!target) return hint(tr("No enemy champion in range."));
        net.send_cmd({.kind = CmdKind::UseItem, .slot = std::uint8_t(slot), .item = cast_flags(-1),
                      .target = target->u.id, .x = target->u.x, .y = target->u.y});
        return;
    }
    const DrawUnit* t = nearest_enemy(net, me->x, me->y, 700.f, 0, 0);
    float fx = float(me->u.fx) / float(kOne), fy = float(me->u.fy) / float(kOne);
    if (std::hypot(fx, fy) < 0.1f) fx = 1, fy = 0;
    net.send_cmd({.kind = CmdKind::UseItem, .slot = std::uint8_t(slot), .item = cast_flags(-1), .target = t ? t->u.id : 0u,
                  .x = std::int32_t(me->x + fx * 250), .y = std::int32_t(me->y + fy * 250)});
}

void GameView::touch_frame(NetClient& net, double now_s, Ui& ui) {
    if (!touch_on()) return;
    if (!touch_cam_set_ && !net.spectator && set_.camera_mode < 2) cam_lock_ = true;  // (no screen edges to push: the camera follows me)
    touch_cam_set_ = true;
    const TouchLayout l = touch_layout();
    const float u = l.u;
    // the menu (top left: a phone has no Esc)
    fill_rect(r_, l.menu.x, l.menu.y, l.menu.w, l.menu.h, {20, 20, 30, 200});
    rect(r_, l.menu.x, l.menu.y, l.menu.w, l.menu.h, {150, 130, 90});
    text(r_, l.menu.x + (l.menu.w - text_w(tr("Menu"), 2)) / 2, l.menu.y + l.menu.h / 2 - 8, tr("Menu"), {240, 230, 210}, 2);
    if (touch_tap_) {  // a tap on the ground: tap to move = the right click there (walk / attack what is there)
        touch_tap_ = false;
        if (set_.touch_move == 1 && !net.spectator && !mouse_on_hud_ && ui.clicked && pending_ < 0 && !attack_move_) ui.clicked = false, ui.rclicked = true;
    }
    if (net.spectator || show_shop_ || show_score_ || !me_unit()) return;
    const Rgba ring{230, 220, 190, 170}, dim{20, 20, 30, 150};
    // the joystick: where the left thumb landed (a faint one where it can)
    bool joy = false;
    for (const Finger& f : fingers_) {
        if (f.role != kJoy) continue;
        joy = true;
        const float dx = f.x - f.x0, dy = f.y - f.y0, n = std::hypot(dx, dy), k = n > 1.1f * u ? 1.1f * u / n : 1.f;
        fill_circle(r_, f.x0, f.y0, 1.1f * u, {20, 20, 30, 110}, 40);
        ring_arc(r_, f.x0, f.y0, 1.1f * u, 1.f, ring, 2);
        fill_circle(r_, f.x0 + dx * k, f.y0 + dy * k, 0.45f * u, {230, 220, 190, 190}, 28);
    }
    if (!joy && set_.touch_move != 1) {
        const float cx = view_.sw * .13f, cy = view_.sh * .66f;
        ring_arc(r_, cx, cy, 1.1f * u, 1.f, set_.touch_move == 2 ? ring : Rgba{230, 220, 190, 60}, 2);
        if (set_.touch_move == 2) fill_circle(r_, cx, cy, .45f * u, {230, 220, 190, 140}, 28);
    }
    // the skills, the attack button
    const auto& me = net.cur.me;
    const double since = now_s - net.cur.arrived;
    for (std::size_t i = 0; i < std::size(kSpots); ++i) {
        const int slot = kSpots[i].slot;
        const SkillDef* d = skill_of(net, slot);
        if (!d || d->kind == SkillKind::None) continue;
        const float cx = l.skill[i].x, cy = l.skill[i].y, sr = l.sr;
        const bool learned = me.rank[slot] > 0, held = touch_held_ == slot;
        fill_circle(r_, cx, cy, sr, held ? Rgba{90, 70, 30, 220} : dim, 28);
        if (SDL_Texture* ic = res_.skill_icon(*d)) {
            const SDL_FRect dst{cx - sr * 0.7f, cy - sr * 0.7f, sr * 1.4f, sr * 1.4f};
            const std::uint8_t c = learned ? 255 : 80;
            SDL_SetTextureColorMod(ic, c, c, c);
            SDL_RenderTexture(r_, ic, nullptr, &dst);
            SDL_SetTextureColorMod(ic, 255, 255, 255);
        }
        ring_arc(r_, cx, cy, sr, 1.f, held ? Rgba{255, 200, 90} : ring, 2);
        const std::int64_t cd = std::max<std::int64_t>(0, me.cd_left_ms[slot] - std::int64_t(since * 1000));
        if (learned && cd > 0) {
            fill_circle(r_, cx, cy, sr * 0.72f, {0, 0, 0, 150}, 24);
            const std::string s = cd < 1'000 ? std::format("{:.1f}", cd / 1000.0) : std::format("{}", (cd + 999) / 1000);
            text(r_, cx - text_w(s, 2) / 2, cy - 8, s, {255, 255, 255}, 2);
        }
        text(r_, cx - text_w(key_of_slot(slot)) / 2, cy + sr - 12, key_of_slot(slot), {255, 230, 150});
    }
    fill_circle(r_, l.ax, l.ay, l.ar, {60, 25, 20, 190}, 40);
    ring_arc(r_, l.ax, l.ay, l.ar, 1.f, {255, 170, 120, 220}, 3);
    text(r_, l.ax - text_w(tr("ATTACK"), 2) / 2, l.ay - 8, tr("ATTACK"), {255, 235, 220}, 2);
    for (const Finger& f : fingers_)  // a skill's finger back on its button: red (lifting cancels)
        if (f.role == kSkill && pending_ == f.slot && f.out && std::hypot(f.x - l.skill[std::size_t(f.spot)].x, f.y - l.skill[std::size_t(f.spot)].y) < 0.4f * u)
            ring_arc(r_, l.skill[std::size_t(f.spot)].x, l.skill[std::size_t(f.spot)].y, l.sr + 4, 1.f, {255, 80, 70}, 4);
}

// [U-771] before the world is drawn: the joystick walks; a held skill's cursor goes where it is aimed (its shape shows there)
void GameView::touch_update(NetClient& net, double now_s) {
    if (!touch_on() || net.spectator || menu_open) return;
    if (wants_text()) {
        if (touch_walking_) net.send_cmd({.kind = CmdKind::Stop});
        touch_walking_ = false;
        touch_next_ms_ = 0;
        return;
    }
    bool moving = false;
    const TouchLayout l = touch_layout();
    for (const Finger& f : fingers_) {
        if (f.role == kJoy) {
            const float dx = f.x - f.x0, dy = f.y - f.y0, n = std::hypot(dx, dy);
            if (n <= float(set_.movement.touch_dead) * .011f * l.u) continue;
            const auto [gx, gy] = screen_to_ground(dx / n, dy / n, false);
            stick_dir_ = {gx, gy};
            moving = true;
            if (walk_way(net, now_s, gx, gy, touch_next_ms_)) touch_walking_ = true, pad_walking_ = false;
        }
        if (f.role == kSkill && pending_ == f.slot && !(f.out && std::hypot(f.x - l.skill[std::size_t(f.spot)].x, f.y - l.skill[std::size_t(f.spot)].y) < 0.4f * l.u))
            std::apply([&](float wx, float wy) { aim_cursor(wx, wy, false); }, touch_aim(net, f));
    }
    if (!moving && touch_walking_) {  // [U-771] lifted, cancelled, or back in the centre
        net.send_cmd(walk_release(set_.swing_move == 1));
        touch_walking_ = false;
        touch_next_ms_ = 0;
    }
}

}  // namespace em
