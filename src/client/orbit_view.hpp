#pragma once
// [U-733][U-743] A model shown in a box that the mouse turns: a drag sideways turns it to any side, a drag up / down tilts the view
// within limits, the wheel zooms, and preset buttons glide to set orientations. What is drawn follows the goal smoothly. Used by the
// champion maker's preview and the collection's champion screen (the director's 3D cameras glide the same way: client/director.cpp).
#include <algorithm>
#include <cmath>

#include "client/draw.hpp"

namespace em {

struct OrbitView {
    // where the model faces on the ground (radians: 0 = east, pi/2 = south, towards the viewer), how far the camera looks down
    // (radians: pi/2 = from straight above) and the zoom; the *_goal ones are where they glide
    float yaw = 1.5707963f, pitch = 0.8f, zoom = 1;
    float yaw_goal = 1.5707963f, pitch_goal = 0.8f, zoom_goal = 1;
    float pitch_lo = 0.05f, pitch_hi = 1.5707963f, zoom_lo = 0.15f, zoom_hi = 4.f;
    float turn_per_px = 0.012f;  // radians a pixel of drag
    bool dragging = false;
    float last_x = 0, last_y = 0;

    // one that starts facing `face` with the camera looking `look_down`, never lower than `lowest`
    [[nodiscard]] static OrbitView at(float face, float look_down, float lowest) {
        OrbitView o;
        o.yaw = o.yaw_goal = face, o.pitch = o.pitch_goal = look_down, o.pitch_lo = lowest;
        return o;
    }
    // the mouse: a press over the box starts a drag (the click is taken); sideways turns the model (its front follows the mouse), down
    // looks more from above; the wheel over the box zooms (zooms = false: the caller zooms). Returns true while dragging.
    bool input(gfx::Ui& ui, bool over, bool zooms = true) {
        if (over && ui.clicked) dragging = true, last_x = ui.mx, last_y = ui.my, ui.clicked = false;
        if (dragging && ui.down) {
            yaw_goal -= (ui.mx - last_x) * turn_per_px;
            pitch_goal = std::clamp(pitch_goal + (ui.my - last_y) * turn_per_px, pitch_lo, pitch_hi);
            last_x = ui.mx, last_y = ui.my;
        }
        if (!ui.down) dragging = false;
        if (zooms && over && ui.wheel != 0) zoom_goal = std::clamp(zoom_goal * std::pow(1.12f, ui.wheel), zoom_lo, zoom_hi);
        return dragging;
    }
    // glide to this orientation (the short way round)
    void preset(float face, float look_down) {
        yaw_goal = yaw + std::remainder(face - yaw, 6.2831853f);
        pitch_goal = std::clamp(look_down, pitch_lo, pitch_hi);
    }
    // what is drawn follows the goal (a time constant of about 70 ms: a drag feels direct, a preset glides)
    void step(double dt) {
        const float k = 1.f - std::exp(-float(std::clamp(dt, 0.0, 0.1)) * 14.f);
        yaw += (yaw_goal - yaw) * k, pitch += (pitch_goal - pitch) * k, zoom += (zoom_goal - zoom) * k;
    }
    // the nearest of n preset directions (0 = east, then by 2 pi / n towards the south)
    [[nodiscard]] int nearest(int n) const {
        const float s = 6.2831853f / float(n);
        return (int(std::lround(yaw_goal / s)) % n + n) % n;
    }
};

}  // namespace em
