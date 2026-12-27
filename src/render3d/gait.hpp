#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace em::r3d {

// Sample after network interpolation and local prediction. Only displacement
// on consecutive frames counts. Warps and returns from fog start a new sample.
struct Gait {
    float x{}, z{};
    double phase{};
    std::uint64_t frame{};
    int step{};
    bool walking{}, grounded{};

    float sample(float px, float pz, std::uint64_t current, float dt) {
        const float distance = std::hypot(px - x, pz - z);
        const bool continuous = frame && current == frame + 1 && dt > 0 && distance < 18.f + dt * 1800.f;
        x = px;
        z = pz;
        frame = current;
        if (!continuous) walking = grounded = false;
        return continuous ? distance : 0.f;
    }

    // Phase is integrated, so a change of size or stride never retimes past
    // movement. A single clip can contain many strides, or be a floating pose.
    double advance(float travel, float metres, float units_per_m, float duration, float dt) {
        walking = true;
        grounded = metres > 0;
        if (duration < .001f || units_per_m <= 0 || dt <= 0) return 0;
        const double cycles = grounded ? double(travel) / (metres * units_per_m) : double(dt) / duration;
        phase += cycles;
        phase -= std::floor(phase);
        // Footstep cues are taken from the rendered clip rather than the
        // server's fixed 90-unit body cycle. Long loops include repeated steps.
        const int strides = std::clamp(int(std::lround(duration / .8f)), 1, 64);
        step = int(phase * (2 * strides));
        return phase * duration;
    }
};

}  // namespace em::r3d
