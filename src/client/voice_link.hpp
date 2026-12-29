#pragma once
// [U-553][U-554] The game's side of the voice chat: em_voice runs as its own program (its own processor); this starts it, tells it
// when I talk and who I mute, and hears from it who speaks.
#include <SDL3/SDL.h>

#include <cstdint>
#include <map>
#include <string>

namespace em {

class VoiceLink {
public:
    ~VoiceLink() { stop(); }
    void start(const std::string& host, int port, int my_id, std::uint32_t token, bool convert);
    void stop();
    bool say(const std::string& line);           // a command to em_voice
    void poll(double now_s);                     // reads what it says
    [[nodiscard]] bool running() const { return proc_ != nullptr; }
    [[nodiscard]] bool replacing() const { return replacing_; }
    [[nodiscard]] const std::string& rvc_status() const { return rvc_status_; }
    [[nodiscard]] bool can_start(double now_s) const { return now_s >= retry_at_; }
    [[nodiscard]] const std::string& problem() const { return problem_; }
    std::map<int, std::pair<double, int>> speaking;  // lobby id → (when, channel)
    bool self_talking = false;
    int self_channel = 0;
    std::string last_state;                      // (what was last sent, to send only changes)

private:
    SDL_Process* proc_ = nullptr;
    std::string buf_, problem_, rvc_status_;
    bool replacing_ = false;
    double retry_at_ = 0;
};

}  // namespace em
