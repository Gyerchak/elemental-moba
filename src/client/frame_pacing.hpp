#pragma once

// [U-790] Presentation only. Never change simulation, network or input clocks.
#include <algorithm>
#include <chrono>

namespace em {

inline double display_hz(int numerator, int denominator, double approximate) {
    const auto valid = [](double hz) { return hz >= 10 && hz <= 1000; };
    if (denominator > 0) {
        const double precise = double(numerator) / denominator;
        if (valid(precise)) return precise;
    }
    return valid(approximate) ? approximate : 60.0;
}

inline std::chrono::nanoseconds frame_period(int limit, bool automatic, double refresh) {
    const double hz = limit > 0 ? double(limit) : (automatic ? refresh : 0.0);
    return hz > 0 ? std::chrono::round<std::chrono::nanoseconds>(std::chrono::duration<double>(1.0 / hz))
                  : std::chrono::nanoseconds::zero();
}

class FramePacer {
    using Time = std::chrono::steady_clock::time_point;
    Time deadline_{};
    std::chrono::nanoseconds previous_{};

  public:
    // Called after present. Keep the absolute phase across small wake-up errors,
    // but abandon missed deadlines (including oversleep) instead of catching up.
    std::chrono::nanoseconds wait(Time start, Time now, std::chrono::nanoseconds period) {
        using namespace std::chrono;
        const auto tolerance = std::min(period / 16, nanoseconds(500'000));
        if (period != previous_ || start > deadline_ + tolerance) deadline_ = start;
        previous_ = period;
        deadline_ += period;
        if (now >= deadline_) {
            if (now - deadline_ > tolerance) deadline_ = now;
            return nanoseconds::zero();
        }
        return duration_cast<nanoseconds>(deadline_ - now);
    }
};
} // namespace em
