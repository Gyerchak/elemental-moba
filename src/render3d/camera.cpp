// [U-667] See camera.hpp.
#include "render3d/camera.hpp"

namespace em::r3d {

namespace {
constexpr float kClassicPitch = 51.7f * 3.14159265f / 180.f;  // (the classic view's: ground squash 0.78, height factor 0.62)
constexpr float kNear = 4.f;                                 // units (10 cm)

Camera finish(Mat4 view, Mat4 proj, Vec3 eye, bool ortho, float w, float h) {
    Camera c;
    c.view = view, c.proj = proj, c.view_proj = proj * view, c.inv_view_proj = inverse(c.view_proj);
    c.eye = eye, c.ortho = ortho, c.w = w, c.h = h;
    return c;
}
// the eye looking along `yaw` on the ground, `pitch` down
Vec3 look_dir(float yaw, float pitch) { return {std::cos(yaw) * std::cos(pitch), -std::sin(pitch), std::sin(yaw) * std::cos(pitch)}; }
}  // namespace

Camera make_camera(CamMode mode, const CamInput& in, float w, float h) {
    const float aspect = w / std::max(h, 1.f);
    const Vec3 up{0, 1, 0};
    switch (mode) {
        case CamMode::Classic: {  // far away and orthographic: what the classic view draws, now as real geometry
            const float back = 8000.f, s = in.flip ? -1.f : 1.f, p = in.tilt > 0 ? std::min(in.tilt, 1.5707f) : kClassicPitch;
            const Vec3 eye = in.focus + Vec3{0, std::sin(p) * back, s * std::cos(p) * back};
            return finish(look_at(eye, in.focus, up), ortho_rz(w / in.zoom, h / in.zoom, 10.f, back * 2.f), eye, true, w, h);
        }
        case CamMode::Turning: {  // camera3d.cpp mode 1: 1500 units away / zoom, 0.92 rad above the ground ([U-706] or as set)
            const float dist = 1500.f * in.dist_k / in.zoom, p = in.turn_pitch;
            const Vec3 at = in.focus + Vec3{0, in.look_h, 0};
            const Vec3 eye = at - Vec3{std::cos(in.yaw), 0, std::sin(in.yaw)} * (dist * std::cos(p)) + Vec3{0, dist * std::sin(p), 0};
            return finish(look_at(eye, at, up), perspective_rz(in.fov_y, aspect, kNear), eye, false, w, h);
        }
        case CamMode::Behind: {  // mode 2: behind and a little to the left (the champion right of the cross), as far back as the body is big
            const float k = in.body, p = std::clamp(in.pitch, in.pitch_lo, in.pitch_hi), dist = 340.f * k * in.dist_k / in.zoom, side = in.side * k;
            const float fx = std::cos(in.yaw), fz = std::sin(in.yaw);
            const Vec3 eye = in.focus + Vec3{-fx * dist * std::cos(p) - fz * side, 92.f * k * in.height_k + dist * std::sin(p), -fz * dist * std::cos(p) + fx * side};
            return finish(look_at(eye, eye + look_dir(in.yaw, p), up), perspective_rz(in.fov_y, aspect, kNear), eye, false, w, h);
        }
        case CamMode::FirstPerson: {  // mode 3: the model's eyes
            const float k = in.body, p = std::clamp(in.pitch, in.pitch_lo, in.pitch_hi);
            const Vec3 eye = in.focus + Vec3{std::cos(in.yaw) * 6 * k, 66.f * k * in.height_k, std::sin(in.yaw) * 6 * k};
            return finish(look_at(eye, eye + look_dir(in.yaw, p), up), perspective_rz(in.fov_y, aspect, kNear), eye, false, w, h);
        }
        case CamMode::Free: break;
    }
    return finish(look_at(in.eye, in.eye + look_dir(in.yaw, std::clamp(in.pitch, -1.5f, 1.5f)), up), perspective_rz(in.fov_y, aspect, kNear), in.eye, false, w, h);
}

Ray Camera::ray(float px, float py) const {
    const float nx = px / w * 2 - 1, ny = 1 - py / h * 2;
    const auto at = [&](float z) {
        const Vec4 p = transform(inv_view_proj, {nx, ny, z, 1});
        return Vec3{p.x / p.w, p.y / p.w, p.z / p.w};
    };
    const Vec3 a = at(1.f), b = at(0.5f);  // (reversed depth: 1 = the near plane)
    return {a, normalize(b - a)};
}

bool Camera::to_screen(Vec3 p, float& sx, float& sy) const {
    const Vec4 c = transform(view_proj, {p.x, p.y, p.z, 1});
    if (c.w <= 1e-6f) return false;
    sx = (c.x / c.w * 0.5f + 0.5f) * w, sy = (0.5f - c.y / c.w * 0.5f) * h;
    return true;
}

float ray_capsule(const Ray& r, Vec3 a, Vec3 b, float radius) {
    // Pick the first visible surface. Closest approach to the infinite
    // axis can be far beyond an end cap, especially in the overhead view.
    // Use double precision for the discriminant at orthographic distances.
    const auto product = [](Vec3 u, Vec3 v) {
        return double(u.x) * v.x + double(u.y) * v.y + double(u.z) * v.z;
    };
    const Vec3 axis = b - a, offset = r.o - a;
    const double length2 = product(axis, axis), dir2 = product(r.d, r.d);
    if (radius < 0 || dir2 == 0) return -1;
    const double along = product(offset, axis), slope = product(r.d, axis);
    const double r2 = double(radius) * radius;
    const auto entry = [](double aa, double half_b, double cc) {
        const double disc = half_b * half_b - aa * cc;
        if (aa <= 0 || disc < 0) return -1.;
        return (-half_b - std::sqrt(disc)) / aa;
    };
    if (length2 > 0) {
        const double aa = dir2 - slope * slope / length2;
        const double half_b = product(offset, r.d) - along * slope / length2;
        const double cc = product(offset, offset) - along * along / length2 - r2;
        if (cc <= 0 && along >= 0 && along <= length2) return 0;
        const double t = entry(aa, half_b, cc);
        const double at = along + t * slope;
        if (t >= 0 && at >= 0 && at <= length2) return float(t);
    }
    const auto cap = [&](Vec3 center) {
        const Vec3 delta = r.o - center;
        const double cc = product(delta, delta) - r2;
        return cc <= 0 ? 0. : entry(dir2, product(delta, r.d), cc);
    };
    const double first = cap(a), last = cap(b);
    return float(first < 0 ? last : last < 0 ? first : std::min(first, last));
}

}  // namespace em::r3d
