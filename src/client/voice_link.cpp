// [U-553][U-554] See voice_link.hpp.
#include "client/voice_link.hpp"

#include <cstdio>
#include <filesystem>

namespace em {

void VoiceLink::start(const std::string& host, int port, int my_id, std::uint32_t token) {
    stop();
    const char* base = SDL_GetBasePath();
    std::filesystem::path p = std::filesystem::path(base ? base : "") / "em_voice";
#if defined(_WIN32)
    p += ".exe";
#endif
    std::error_code ec;
    if (!std::filesystem::exists(p, ec)) {
        problem_ = "em_voice is not here: no voice chat";
        return;
    }
    const std::string path = p.string(), port_s = std::to_string(port), id_s = std::to_string(my_id), token_s = std::to_string(token);
    const char* args[] = {path.c_str(), "--client", host.c_str(), port_s.c_str(), id_s.c_str(), token_s.c_str(), nullptr};
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, const_cast<char**>(args));
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
    proc_ = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    problem_ = proc_ ? "" : SDL_GetError();
    last_state.clear();
}

void VoiceLink::stop() {
    if (!proc_) return;
    say("quit");
    SDL_KillProcess(proc_, true);           // (forced: em_voice --client has SDL's signal handler, a SIGTERM only queues an event —
    SDL_WaitProcess(proc_, true, nullptr);  //  waiting after it hung the game on exit) … then reaped: no em_voice zombie per match
    SDL_DestroyProcess(proc_);
    proc_ = nullptr;
    speaking.clear();
    self_talking = false;
}

void VoiceLink::say(const std::string& line) {
    if (!proc_) return;
    if (SDL_IOStream* io = SDL_GetProcessInput(proc_)) {
        const std::string s = line + "\n";
        SDL_WriteIO(io, s.data(), s.size());
        SDL_FlushIO(io);
    }
}

void VoiceLink::poll(double now_s) {
    if (!proc_) return;
    if (SDL_IOStream* io = SDL_GetProcessOutput(proc_)) {
        char tmp[512];
        for (std::size_t n; (n = SDL_ReadIO(io, tmp, sizeof tmp)) > 0;) buf_.append(tmp, n);
    }
    int code = 0;
    if (SDL_WaitProcess(proc_, false, &code)) {
        SDL_DestroyProcess(proc_);
        proc_ = nullptr;
        if (problem_.empty()) problem_ = "the voice chat stopped";
        return;
    }
    for (std::size_t nl; (nl = buf_.find('\n')) != std::string::npos; buf_.erase(0, nl + 1)) {
        const std::string l = buf_.substr(0, nl);
        int a = 0, b = 0;
        if (std::sscanf(l.c_str(), "speak %d %d", &a, &b) == 2) speaking[a] = {now_s, b};
        else if (std::sscanf(l.c_str(), "self %d %d", &a, &b) == 2) self_talking = a != 0, self_channel = b;
        else if (l.starts_with("err ")) problem_ = l.substr(4);
        else if (l == "ok") problem_.clear();
    }
}

}  // namespace em
