// [U-790] Synthetic steady clock. No SDL, sleep or display needed.
#include "client/frame_pacing.hpp"
#include <cstdio>
#include <stdexcept>

int main() {
    using namespace std::chrono;
    using namespace em;
    const auto check = [](bool ok, const char* message) {
        if (!ok) throw std::runtime_error(message);
    };
    check(frame_period(0, true, display_hz(60000, 1001, 60)) == 16'683'333ns, "fractional refresh");
    check(frame_period(0, true, display_hz(0, 0, 240)) == 4'166'667ns, "fast display");
    check(display_hz(60, 0, 0) == 60, "unknown refresh");
    check(frame_period(0, false, 144) == 0ns, "unlimited");
    check(frame_period(30, true, 144) == 33'333'333ns, "low manual limit");
    check(frame_period(200, true, 60) == 5ms && frame_period(200, false, 60) == 5ms, "high manual limit");

    FramePacer p;
    auto t = steady_clock::time_point{};
    check(p.wait(t, t + 3ms, 10ms) == 7ms, "first frame");
    t += 10ms;
    check(p.wait(t, t + 10ms, 10ms) == 0ms, "blocking present");
    t += 10ms;
    check(p.wait(t, t + 37ms, 10ms) == 0ms, "missed frames");
    t += 37ms;
    check(p.wait(t, t + 1ms, 10ms) == 9ms, "no catch-up");
    t += 30ms;
    check(p.wait(t, t + 2ms, 10ms) == 8ms, "oversleep");
    t += 10ms + 100us;
    check(p.wait(t, t + 2ms, 10ms) == 7900us, "no accumulated drift");
    t += 9900us;
    check(p.wait(t, t + 1ms, 5ms) == 4ms, "faster display");
    t += 5ms;
    check(p.wait(t, t + 3ms, 20ms) == 17ms, "lower cap");
    std::puts("Frame pacing OK");
}
