#pragma once
#include "client/rvc_catalog.hpp"
#include "apps/voice_effect.hpp"
#include <SDL3/SDL.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>

namespace em::rvc {
// The converter holds back one network frame at the edge of each window.
// Unused samples are zeros local to the converter, never extra network audio.
struct Window {
    static constexpr int frames = 3;
    int first, count;
    static constexpr Window output(int captured, bool held) {
        return {held ? 0 : 1, (held ? 1 : 0) + (captured < frames ? captured : frames-1)};
    }
};
static_assert([] {
    for (int n=1; n<=90; ++n) {
        int sent = 0;
        for (int i=0; i<=n; i+=Window::frames) {
            const auto v = Window::output(n-i < 3 ? n-i : 3,i>0);
            if (v.first+v.count > 3) return false;
            sent+=v.count;
        }
        if (sent!=n) return false;
    }
    return true;
}());

// Owned only by em_voice --rvc-client. No neural runtime is linked to the
// game, the voice relay or the receiver. Only completed output has a channel.
class Stream {
public:
    static constexpr int frame = 640;
    using Frame = std::array<std::int16_t,frame>;
    Stream() = default;
    ~Stream() { close(); }
    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;
    void configure(Selection request);
    void tick(double now, bool active);
    bool ready() const { return state_ == State::Ready; }
    bool can_detect() const { return selected_.slot>=0 && state_!=State::Failed; }
    void push(const std::int16_t* pcm, int channel, double now);
    void finish(double now);
    void cancel();
    void close();
    bool pop(Frame& data, int& channel, double now);

private:
    static constexpr int samples = Window::frames*frame;
    static constexpr int bytes = 8+2*samples;
    using Packet = std::array<unsigned char,bytes>;
    struct Job {
        Packet data{};
        Window window{};
        int channel{};
        double queued{};
    };
    struct Played { Frame pcm; int channel; double queued; };
    enum class State { Idle, Loading, Ready, Failed };
    Selection selected_{Selection::unassigned};
    VoiceEffect post_;
    State state_ = State::Idle;
    SDL_Process* child_ = nullptr;
    Job partial_{}, current_{};
    std::deque<Job> work_;
    std::deque<Played> converted_;
    Packet response_{};
    std::size_t written_ = 0, received_ = 0;
    int fill_ = 0, route_ = -1;
    std::uint32_t generation_ = 1, sequence_ = 0, current_generation_ = 0;
    bool held_ = false, in_flight_ = false;
    double deadline_ = 0, last_use_ = 0, due_ = 0;
    std::string status_;
    void start(double now);
    void status(std::string_view text);
    void fail(std::string_view reason);
    void submit(double now);
    void pump(double now);
};
} // namespace em::rvc
