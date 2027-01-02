#pragma once
// [U-667][U-665][U-597] Skeletal animation, sampled at RENDER time: every frame each joint's rotation / position is read from the
// clip at the exact time (interpolated between its keys), so an animation moves at the full frame rate (240 Hz on a 240 Hz screen)
// and never shows two poses at once. A blend happens only when the animation CHANGES (walk → attack: a short cross-fade);
// the same animation restarting (attack → attack) starts again without any blend.
#include <span>
#include <vector>

#include "render3d/model.hpp"

namespace em::r3d {

// what one unit plays now (kept by its owner; times in seconds of any steady clock)
struct AnimState {
    int clip = -1;
    double start = 0;      // when it started
    float speed = 1;       // 2 = twice as fast (an attack fitted to the attack speed)
    bool loop = true;
    int from = -1;         // the animation it cross-fades from (-1 = none)
    double from_start = 0;
    float from_speed = 1;
    bool from_loop = true;
    double fade_start = 0;
    float fade = 0;        // seconds of the cross-fade
    // start `c` (a different clip: cross-fade over `fade` s; the same clip: only a restart when `restart`)
    void play(int c, double now, bool looped = true, float spd = 1, float fade_s = 0.15f, bool restart = false);
};

// the joints' matrices for the GPU (one 3 × 4 matrix each, rows) = pose · inverse bind, in the model's space
struct JointRows {
    float r[3][4];
};

// the clip's time at `now` (looped or held at the end)
[[nodiscard]] float clip_time(const Clip& c, double start, double now, float speed, bool loop);
// a model's skinning matrices for this state at `now` (out.size() == joints)
void evaluate(const ModelData& m, const AnimState& st, double now, std::span<JointRows> out);

// Additive tracks store local offsets from the underlying pose. A thrown
// attachment can remain detached across a change of gait or a cross-fade.
struct PoseLayer {
    int detached = -1;
    int additive = -1;
    float time = 0, weight = 1;
};
void evaluate(const ModelData& m, const AnimState& st, double now, std::span<JointRows> out, PoseLayer layer);

// [U-675] metres of ground one cycle of a walk / run clip covers (the feet's slide while they stand), 0 = cannot tell
[[nodiscard]] float clip_stride(const ModelData& m, int clip);

}  // namespace em::r3d
