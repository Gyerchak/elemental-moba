#pragma once
// [U-667][U-637] Real cameras for the one 3D world: every camera mode looks at the SAME models, only from another place.
//   Classic    — the fixed tilted view of today's game: orthographic, 51.7° above the ground (ground squash 0.78, heights 0.62),
//                `zoom` pixels per unit, north up (flip: the Earth side sees the map turned 180°)
//   Turning    — mode 1: from high up, the map turns (yaw), follows the champion
//   Behind     — mode 2: over the shoulder (like Smite)
//   FirstPerson— mode 3: from the eyes
//   Free       — the director / spectator: any place, any direction
// The numbers are the ones camera3d.cpp uses today, so the switch keeps the same framing.
#include "render3d/math3d.hpp"

namespace em::r3d {

enum class CamMode : int { Classic, Turning, Behind, FirstPerson, Free };

struct Ray {
    Vec3 o, d;  // origin, unit direction
};

struct Camera {
    Mat4 view, proj, view_proj, inv_view_proj;
    Vec3 eye;
    bool ortho = false;
    float w = 1, h = 1;  // pixels
    // the ray through a pixel (picking: what the cursor / the cross points at)
    [[nodiscard]] Ray ray(float px, float py) const;
    // where a world point lands on the screen (pixels); false = behind the eye
    bool to_screen(Vec3 p, float& sx, float& sy) const;
};

struct CamInput {
    Vec3 focus;            // what the camera follows (units: x, ground height, the game's y)
    float zoom = 0.85f;    // classic: pixels per unit; the others: the player's zoom (1 = normal)
    bool flip = false;     // classic: the map turned 180°
    float yaw = 0;         // turning / behind / first person / free: the look's direction on the ground (radians, 0 = east, π/2 = south)
    float pitch = 0.6f;    // behind / first person / free: down from level (radians; below 0 looks up)
    float body = 1;        // the followed model's size (×3 for champions: the camera stays as far as the body is big)
    Vec3 eye;              // free: where the eye is
    float fov_y = 0.89f;   // perspective cameras (radians; 0.89 = the turning view's 51°)
    float tilt = 0;        // [U-667] classic: how far it looks down (radians; 0 = the classic 51.7°; the director tilts it)
    // [U-706] the player's (Options) or the director's numbers; these defaults are the cameras as they were before
    float turn_pitch = 0.92f;            // turning: how far it looks down (radians)
    float pitch_lo = -0.2f, pitch_hi = 1.1f;  // behind / first person: the look's limits (radians)
    float dist_k = 1, height_k = 1;      // × the usual distance (turning, behind) and height (behind: the shoulder, first person: the eyes)
    float side = -46;                    // behind: the eye this far right of the champion (units × body; below 0 = left of it)
    float look_h = 0;                    // turning: the point looked at, units above the focus
};

[[nodiscard]] Camera make_camera(CamMode mode, const CamInput& in, float w, float h);

// distance along the ray to a standing body (a capsule from a to b, radius r); < 0 = missed
[[nodiscard]] float ray_capsule(const Ray& r, Vec3 a, Vec3 b, float radius);

}  // namespace em::r3d
