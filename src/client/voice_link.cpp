// [U-553][U-554] See voice_link.hpp.
#include "client/voice_link.hpp"

#include <cstdio>
#include <filesystem>

namespace em {

void VoiceLink::start(const std::string& host, int port, int my_id, std::uint32_t token, bool convert) {
    stop();
    replacing_ = convert;
    rvc_status_.clear();
    buf_.clear();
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
    const char* args[] = {path.c_str(), convert ? "--rvc-client" : "--client", host.c_str(), port_s.c_str(), id_s.c_str(), token_s.c_str(), nullptr};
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
    // Give the converter a chance to release its private worker and GPU.
    if (replacing_) {
        for (int i=0; i<20; ++i) {
            if (SDL_WaitProcess(proc_,false,nullptr)) break;
            SDL_Delay(2);
        }
    }
    if (!SDL_WaitProcess(proc_,false,nullptr)) {
        SDL_KillProcess(proc_,true);
        SDL_WaitProcess(proc_,true,nullptr);
    }
    SDL_DestroyProcess(proc_);
    proc_ = nullptr;
    speaking.clear();
    self_talking = false;
    buf_.clear();
    rvc_status_.clear();
}

bool VoiceLink::say(const std::string& line) {
    if (!proc_) return false;
    auto* io = SDL_GetProcessInput(proc_);
    const std::string message = line + "\n";
    return io && SDL_WriteIO(io,message.data(),message.size())==message.size() && SDL_FlushIO(io);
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
        retry_at_ = now_s + 3;
        self_talking = false;
        speaking.clear();
        if (problem_.empty()) problem_ = replacing_ ? "RVC voice helper unavailable. Mic muted." : "the voice chat stopped";
        return;
    }
    for (std::size_t nl; (nl = buf_.find('\n')) != std::string::npos; buf_.erase(0, nl + 1)) {
        const std::string l = buf_.substr(0, nl);
        int a = 0, b = 0;
        if (std::sscanf(l.c_str(), "speak %d %d", &a, &b) == 2) speaking[a] = {now_s, b};
        else if (std::sscanf(l.c_str(), "self %d %d", &a, &b) == 2) self_talking = a != 0, self_channel = b;
        else if (replacing_ && l.starts_with("rvc ")) {
            const auto code = l.substr(4);
            if (code=="native") rvc_status_="Voice effect";
            else if (code=="ready") rvc_status_="RVC ready";
            else if (code=="idle") rvc_status_="RVC starts when you speak";
            else if (code=="loading") rvc_status_="Loading RVC on this PC. Mic muted.";
            else if (code=="missing") rvc_status_="RVC model or files missing. Mic muted.";
            else if (code=="unassigned") rvc_status_="No voice assigned to this champion. Mic muted.";
            else if (code=="gpu" || code=="memory") rvc_status_="RVC needs an available CUDA GPU. Mic muted.";
            else if (code=="slow" || code=="timeout") rvc_status_="RVC is too slow. Mic muted. Refresh in Voice.";
            else if (code=="dependencies" || code=="unavailable") rvc_status_="RVC tools unavailable. Mic muted.";
            else rvc_status_="RVC conversion failed. Mic muted. Refresh in Voice.";
        }
        else if (l.starts_with("err ")) problem_ = l.substr(4);
        else if (l == "ok") problem_.clear();
    }
}

}  // namespace em
