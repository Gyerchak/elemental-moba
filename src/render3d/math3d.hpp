#pragma once
// [U-667] Small 3D maths for the one 3D renderer (docs/RENDER3D.md): vectors, quaternions, 4 × 4 matrices.
// Matrices are column-major (m[column * 4 + row]) like GLSL; the clip space is SDL_gpu's: y up, depth 0 … 1, and the renderer
// uses REVERSED depth (near = 1, far = 0, compare "greater"): one float depth buffer is exact from the eyes to the far side of the map.
// World space of the renderer = game units: x east, y UP, z = the game's y (south). Models are in metres (glTF, Y up); their
// placement matrix scales them to units.
#include <algorithm>
#include <cmath>

namespace em::r3d {

struct Vec3 {
    float x = 0, y = 0, z = 0;
    friend constexpr Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend constexpr Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend constexpr Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
    friend constexpr Vec3 operator*(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
};
[[nodiscard]] constexpr float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
[[nodiscard]] constexpr Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
[[nodiscard]] inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
[[nodiscard]] inline Vec3 normalize(Vec3 a) {
    const float l = length(a);
    return l > 1e-12f ? a * (1.f / l) : Vec3{0, 1, 0};
}
[[nodiscard]] constexpr Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }

struct Vec4 {
    float x = 0, y = 0, z = 0, w = 0;
};

// a rotation (x, y, z = axis · sin(a/2), w = cos(a/2)), glTF's order
struct Quat {
    float x = 0, y = 0, z = 0, w = 1;
};
[[nodiscard]] inline Quat normalize(Quat q) {
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return l > 1e-12f ? Quat{q.x / l, q.y / l, q.z / l, q.w / l} : Quat{};
}
[[nodiscard]] inline Quat mul(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
[[nodiscard]] inline Quat axis_angle(Vec3 axis, float a) {
    const Vec3 n = normalize(axis);
    const float s = std::sin(a / 2);
    return {n.x * s, n.y * s, n.z * s, std::cos(a / 2)};
}
// the shorter way between two rotations; t = 0 … 1 (an exact slerp: a fast turn between two far keys keeps its speed)
[[nodiscard]] inline Quat slerp(Quat a, Quat b, float t) {
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (d < 0) b = {-b.x, -b.y, -b.z, -b.w}, d = -d;
    if (d > 0.9995f)  // almost the same: a normalised straight mix is exact enough
        return normalize(Quat{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t});
    const float th = std::acos(std::clamp(d, -1.f, 1.f)), s = std::sin(th);
    const float ka = std::sin((1 - t) * th) / s, kb = std::sin(t * th) / s;
    return {a.x * ka + b.x * kb, a.y * ka + b.y * kb, a.z * ka + b.z * kb, a.w * ka + b.w * kb};
}

struct Mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    [[nodiscard]] float& at(int row, int col) { return m[col * 4 + row]; }
    [[nodiscard]] float at(int row, int col) const { return m[col * 4 + row]; }
};
[[nodiscard]] inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int c = 0; c < 4; ++c)
        for (int rr = 0; rr < 4; ++rr)
            r.m[c * 4 + rr] = a.m[rr] * b.m[c * 4] + a.m[4 + rr] * b.m[c * 4 + 1] + a.m[8 + rr] * b.m[c * 4 + 2] + a.m[12 + rr] * b.m[c * 4 + 3];
    return r;
}
[[nodiscard]] inline Vec3 transform_point(const Mat4& a, Vec3 p) {
    return {a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12], a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13],
            a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14]};
}
[[nodiscard]] inline Vec3 transform_dir(const Mat4& a, Vec3 p) {
    return {a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z, a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z, a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z};
}
[[nodiscard]] inline Vec4 transform(const Mat4& a, Vec4 p) {
    return {a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12] * p.w, a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13] * p.w,
            a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14] * p.w, a.m[3] * p.x + a.m[7] * p.y + a.m[11] * p.z + a.m[15] * p.w};
}
// translation · rotation · scale (glTF's node order)
[[nodiscard]] inline Mat4 trs(Vec3 t, Quat q, Vec3 s) {
    const float x = q.x, y = q.y, z = q.z, w = q.w;
    Mat4 r;
    r.m[0] = (1 - 2 * (y * y + z * z)) * s.x, r.m[1] = 2 * (x * y + z * w) * s.x, r.m[2] = 2 * (x * z - y * w) * s.x, r.m[3] = 0;
    r.m[4] = 2 * (x * y - z * w) * s.y, r.m[5] = (1 - 2 * (x * x + z * z)) * s.y, r.m[6] = 2 * (y * z + x * w) * s.y, r.m[7] = 0;
    r.m[8] = 2 * (x * z + y * w) * s.z, r.m[9] = 2 * (y * z - x * w) * s.z, r.m[10] = (1 - 2 * (x * x + y * y)) * s.z, r.m[11] = 0;
    r.m[12] = t.x, r.m[13] = t.y, r.m[14] = t.z, r.m[15] = 1;
    return r;
}
// a model standing at (x, h, z) (units), turned `yaw` radians about up (0 = its front, glTF +Z, looks along +z = the game's south),
// `scale` units per model metre
[[nodiscard]] inline Mat4 place(Vec3 at, float yaw, float scale) { return trs(at, axis_angle({0, 1, 0}, yaw), {scale, scale, scale}); }
// the yaw that turns a model's front (+Z) to the game direction (fx, fy) on the ground
[[nodiscard]] inline float yaw_to(float fx, float fy) { return std::atan2(fx, fy); }
[[nodiscard]] Mat4 inverse(const Mat4& a);  // general 4 × 4 (math3d.cpp)
// right-handed view: the eye looks along -z of view space
[[nodiscard]] Mat4 look_at(Vec3 eye, Vec3 target, Vec3 up);
// reversed-depth projections: perspective with no far plane (fov_y radians), and orthographic (w × h units, near … far)
[[nodiscard]] Mat4 perspective_rz(float fov_y, float aspect, float near_z);
[[nodiscard]] Mat4 ortho_rz(float w, float h, float near_z, float far_z);

// a plane a·x + b·y + c·z + d ≥ 0 inside; the view's six planes (frustum culling of chunks and models)
struct Frustum {
    Vec4 p[6];
    [[nodiscard]] bool sphere(Vec3 c, float r) const {
        for (const Vec4& q : p)
            if (q.x * c.x + q.y * c.y + q.z * c.z + q.w < -r) return false;
        return true;
    }
    [[nodiscard]] bool box(Vec3 lo, Vec3 hi) const {
        for (const Vec4& q : p)
            if (q.x * (q.x > 0 ? hi.x : lo.x) + q.y * (q.y > 0 ? hi.y : lo.y) + q.z * (q.z > 0 ? hi.z : lo.z) + q.w < 0) return false;
        return true;
    }
};
[[nodiscard]] Frustum frustum_of(const Mat4& view_proj);

}  // namespace em::r3d
