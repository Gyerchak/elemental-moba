#pragma once
#include <algorithm>
#include <cstdint>

namespace em {

// The authored strike in tools/art/art_model_blender.py (STRIKE).
inline constexpr float kStrikeAt = 0.42f;

struct AttackPose {
    float phase = 0;      // normalized clip time
    float rate = 0;       // clip cycles per simulation second
    bool alternate = false, crit = false, released = false;
    std::uint8_t step = 0;  // quantized snapshot progress before render interpolation
    [[nodiscard]] constexpr bool active() const { return rate > 0 && phase < 1; }
};

// Two former padding bytes in NetUnit. No timer means idle, (0,0) means an older server.
// Phase holds release, lead arm and six bits of progress. Windups use 10 ms units.
// The shorter follow-through uses 4 ms units and its high bit records the crit roll.
struct AttackFrame {
    std::uint8_t phase = 0, span = 0;
    [[nodiscard]] constexpr bool legacy() const { return !phase && !span; }

    [[nodiscard]] constexpr AttackPose sample(float elapsed_s, AttackPose previous = {}) const {
        const bool released = phase & 128, alternate = phase & 64;
        const int units = released ? (span & 127) : span;
        if (!units) return {};
        const float duration = float(units) * (released ? .004f : .010f);
        const std::uint8_t step = phase & 63;
        const float progress = float(step) / 63.f;
        // An earlier server step on the same arm means a restart even if the
        // snapshot that cancelled the first windup never arrived.
        const bool continuing = previous.rate > 0 && previous.alternate == alternate && previous.released == released && step >= previous.step;
        // Show contact on the first frame of a new release. For a late join
        // or a seek into an older attack, go directly to the current pose.
        const bool contact = released && !continuing && progress * duration < .05f;
        const float t = contact ? 0.f : std::clamp(progress + elapsed_s / duration, 0.f, 1.f);
        // Hold at contact until a release or cancellation arrives. Never predict another attack.
        float pose = released ? kStrikeAt + t * (1 - kStrikeAt) : t * kStrikeAt;
        if (continuing) pose = std::max(pose, previous.phase);  // no rewind on late packets
        return {pose, (released ? 1 - kStrikeAt : kStrikeAt) / duration, alternate, released && bool(span & 128), released, step};
    }
};

// Visual state only. The simulation owns the deadline (including cancellation) and
// rolls crit at release. Changing stats or auto modes after that cannot retime this clip.
struct AttackMotion {
    std::int64_t start_ms = 0, release_ms = -1;
    int tail_ms = 0;
    bool alternate = false, crit = false;

    constexpr void begin(std::int64_t now) {
        start_ms = now;
        tail_ms = 0;
    }
    constexpr void release(std::int64_t now, std::int64_t ready, bool critical) {
        if (now == release_ms) return;  // simultaneous turret shots share a swing
        alternate = !alternate;
        crit = critical;
        release_ms = now;
        tail_ms = int(std::clamp<std::int64_t>(ready - now, 4, 508));
    }
    [[nodiscard]] constexpr AttackFrame snapshot(std::int64_t now, std::int64_t end) const {
        const auto progress = [](std::int64_t elapsed, std::int64_t length) {
            return int(std::clamp<std::int64_t>((elapsed * 63 + length / 2) / length, 0, 63));
        };
        if (end > now && end > start_ms) {
            const auto duration = end - start_ms;
            return {std::uint8_t((alternate ? 0 : 64) | progress(now - start_ms, duration)),
                    std::uint8_t(std::clamp<std::int64_t>((duration + 5) / 10, 1, 255))};
        }
        const auto age = now - release_ms;
        if (age >= 0 && age < tail_ms)
            return {std::uint8_t(128 | (alternate ? 64 : 0) | progress(age, tail_ms)),
                    std::uint8_t((crit ? 128 : 0) | ((tail_ms + 2) / 4))};
        return {1, 0};
    }
};

}  // namespace em
