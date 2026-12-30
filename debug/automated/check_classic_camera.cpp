// CPU only. Compare the client's HUD, world projection and pick ray on both map sides.
#include "client/classic_camera.hpp"
#include "client/draw.hpp"
#include "render3d/camera.hpp"

#include <cmath>
#include <cstdio>

using namespace em;

static_assert(!classic_flip(0, 1, true) && !classic_flip(1, 0, false));
static_assert(classic_flip(1, 0, true) && classic_flip(1, 1, false) && !classic_flip(1, 2, true));
static_assert(classic_tilt(51, 7) > classic_tilt(51, 6) && classic_tilt(51, 7) < classic_tilt(52, 0));
static_assert(classic_tilt(89, 9) == classic_tilt(89, 0) && classic_tilt(0, -1) == classic_tilt(20, 0));

static bool check(int angle, float zoom, bool flip, float w, float h) {
    const float tilt = classic_tilt(angle / 10, angle % 10);
    if (std::abs(tilt * 180.f / std::numbers::pi_v<float> - float(angle) / 10.f) > .0001f) return false;
    gfx::View v{.cx = 12345, .cy = 8456, .zoom = zoom, .sw = w, .sh = h, .flip = flip,
                .gy = std::sin(tilt), .hz = std::cos(tilt)};
    r3d::CamInput input;
    input.focus = {v.cx, 0, v.cy};
    input.zoom = zoom;
    input.flip = flip;
    input.tilt = std::asin(v.gy);  // draw_world3d uses the ground factor after director overrides
    const auto camera = r3d::make_camera(r3d::CamMode::Classic, input, w, h);
    const auto near = [](float a, float b) { return std::abs(a - b) < .05f; };
    for (float dx : {-250.f, 0.f, 250.f}) {
        for (float dz : {-120.f, 0.f, 120.f}) {
            const float x = v.cx + dx, z = v.cy + dz;
            const float px = v.sx(x), py = v.sy(z);
            const float sign = flip ? -1.f : 1.f;
            if (!near(px, w / 2 + sign * zoom * dx) || !near(py, h / 2 + sign * zoom * dz * v.gy)) return false;
            if (!near(v.wx(px), x) || !near(v.wy(py), z)) return false;
            const auto ray = camera.ray(px, py);
            if (!near(ray.d.y, -v.gy) || !near(ray.d.z, -sign * v.hz)) return false;
            const auto hit = ray.o - ray.d * (ray.o.y / ray.d.y);
            if (!near(hit.x, x) || !near(hit.z, z)) return false;
            const auto body_ray = camera.ray(px, v.sy_h(z, 45.f));
            if (!(r3d::ray_capsule(body_ray, {x, 0, z}, {x, 90, z}, 15.f) >= 0)) return false;
            if (!(r3d::ray_capsule(body_ray, {x + 80, 0, z}, {x + 80, 90, z}, 15.f) < 0)) return false;
            for (float height : {0.f, 90.f}) {
                float sx, sy;
                if (!camera.to_screen({x, height, z}, sx, sy) || !near(sx, px) || !near(sy, v.sy_h(z, height))) return false;
                if (height > 0 && !(sy < py)) return false;
            }
        }
    }
    return true;
}

int main() {
    for (int angle : {200, 510, 511, 517, 889, 890})
        for (float zoom : {.35f, .85f, 1.6f})
            for (bool flip : {false, true})
                for (float w : {1280.f, 2560.f}) {
                    if (!check(angle, zoom, flip, w, w == 1280.f ? 720.f : 1080.f)) {
                        std::fprintf(stderr, "Camera mismatch at %.1f degrees, zoom %.2f, flip %d, width %.0f\n", angle / 10., zoom, int(flip), w);
                        return 1;
                    }
                }
    std::puts("Classic camera projection, height, side and ground picking passed");
}
