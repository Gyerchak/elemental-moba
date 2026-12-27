// [U-790] Synthetic steady clock. No SDL, sleep or display needed.
#include "client/frame_pacing.hpp"
#include "game/attack_pose.hpp"
#include "render3d/gait.hpp"
#include <cstdio>
#include <stdexcept>

// Exercise the exact server encoding and renderer sampling at compile time too.
static_assert([] {
    using namespace em;
    AttackMotion motion;
    if (!AttackFrame{}.legacy() || motion.snapshot(0, 0).legacy()) return false;
    for (int windup : {30, 150, 200, 300, 1500}) {
        const auto start = windup * 100;
        motion.begin(start);
        const auto frame = motion.snapshot(start, start + windup);
        const auto half = frame.sample(float(windup) * .0005f);
        if (!half.active() || half.phase < .209f || half.phase > .211f) return false;
        if (frame.sample(0, half).phase != half.phase) return false;  // jitter
        const auto middle = motion.snapshot(start + windup / 2, start + windup).sample(0);
        if (frame.sample(0, middle).phase != 0) return false;  // a restart with no intervening packet
        if (frame.sample(2).phase != kStrikeAt) return false;  // missed packet
        if (motion.snapshot(start + 1, 0).sample(0, half).active()) return false;  // cancel
        const auto now = start + windup;
        motion.release(now, now + 160, true);
        motion.release(now, now + 160, false);  // extra projectile
        const auto hit = motion.snapshot(now, 0).sample(.008f, half);
        if (!hit.crit || hit.alternate != half.alternate || hit.phase != kStrikeAt) return false;
        const auto tail = motion.snapshot(now + 80, 0).sample(0, hit);
        if (tail.phase < .70f || tail.phase > .72f) return false;
        if (motion.snapshot(now + 160, 0).sample(0, tail).active()) return false;
        motion.begin(now + 160);
        const auto next = motion.snapshot(now + 160, now + 220).sample(0, tail);
        if (next.crit || next.alternate == hit.alternate || next.phase != 0) return false;
    }
    return true;
}(), "autoattack windup, cancel, release, follow-through and alternation");

int main() {
    using namespace std::chrono;
    using namespace em;
    const auto check = [](bool ok, const char* message) {
        if (!ok) throw std::runtime_error(message);
    };
    for (const int hz : {30, 60, 144, 240}) {
        r3d::Gait gait;
        const float dt = 1.f / float(hz);
        check(gait.sample(5000, 0, 1, dt) == 0, "spawn does not walk from the origin");
        for (int n = 1; n <= hz; ++n) {
            const float d = gait.sample(5000 + 300.f * float(n) * dt, 0, 1 + n, dt);
            gait.advance(d, 20.f, 100.f, 7.2f, dt);
        }
        check(std::abs(gait.phase - .15) < .0001, "long clip follows distance at every frame rate");
        const double before = gait.phase;
        gait.advance(0, 2.f, 50.f, .9f, dt);
        check(gait.phase == before, "size and clip changes do not rewind");
        check(gait.sample(2000, 0, hz + 2, dt) == 0, "do not animate a teleport");
        check(gait.sample(2010, 0, hz + 8, dt) == 0, "no catch-up after returning from fog");
        gait.advance(0, 0, 100, 1.f, .1f);
        check(!gait.grounded && gait.phase > before, "airborne motion uses time without footsteps");
    }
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
