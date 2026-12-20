#pragma once
// [U-778] Optional local frame capture. No file activity while playing.
// All timings are wall milliseconds. "finish" includes present, frame cap and
// any requested screenshot. The capture holds at most 120,000 frames.
#include <SDL3/SDL.h>
#include <array>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace em {
class FrameProfile {
    using Clock = std::chrono::steady_clock;
    struct Sample {
        double seconds;
        int screen;
        float frame, input, network, draw, finish;
        unsigned snaps;
    };
    static constexpr std::size_t limit = 120'000;
    std::vector<Sample> samples_;
    std::string path_;
    Clock::time_point last_{};

  public:
    FrameProfile() {
        if (const char *path = SDL_getenv("EM_PERF_FILE"); path && *path) {
            path_ = path;
            samples_.reserve(limit);
            last_ = Clock::now();
        }
    }

    void push(int screen, double time, unsigned snaps, Clock::time_point poll, Clock::time_point end, const std::array<double, 3> &ms) {
        if (path_.empty() || samples_.size() == limit)
            return;
        const auto elapsed = [this](auto t) { return std::chrono::duration<float, std::milli>(t - last_).count(); };
        samples_.push_back({time, screen, elapsed(end), elapsed(poll), float(ms[0]), float(ms[1]), float(ms[2]), snaps});
        last_ = end;
    }

    void save() const {
        if (path_.empty())
            return;
        if (auto *file = std::fopen(path_.c_str(), "w")) {
            std::fputs("seconds,screen,frame_ms,input_ms,network_ms,draw_ms,finish_ms,snapshots\n", file);
            for (const Sample &s : samples_)
                std::fprintf(file, "%.6f,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%u\n", s.seconds, s.screen, s.frame, s.input, s.network, s.draw, s.finish, s.snaps);
            if (std::fclose(file))
                SDL_Log("Could not finish writing the frame profile");
        } else
            SDL_Log("Could not open EM_PERF_FILE");
    }
};
} // namespace em
