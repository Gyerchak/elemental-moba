#include "apps/rvc_stream.hpp"
#include "client/rvc_paths.hpp"
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstring>

namespace em::rvc {
namespace {
void put32(unsigned char* dst, std::uint32_t word) {
    for (unsigned i=0; i<4; ++i) dst[i] = static_cast<unsigned char>(word >> (8*i));
}
bool stopped(SDL_IOStream* io) {
    const auto rc = SDL_GetIOStatus(io);
    return rc != SDL_IO_STATUS_NOT_READY && rc != SDL_IO_STATUS_READY;
}
}
void Stream::status(std::string_view value) {
    if (value==status_) return;
    status_ = value;
    std::printf("rvc %s\n",status_.c_str());
    std::fflush(stdout);
}
void Stream::cancel() {
    // Let an already-started exchange finish, then reject its generation.
    // Truncating a partially written packet would desynchronize the stream.
    ++generation_;
    post_.reset();
    work_.clear();
    converted_.clear();
    partial_ = {};
    route_ = -1;
    fill_ = 0;
    held_ = false;
    due_ = 0;
}
void Stream::close() {
    cancel();
    if (child_) {
        if (!SDL_WaitProcess(child_,false,nullptr)) {
            SDL_KillProcess(child_,true);
            SDL_WaitProcess(child_,true,nullptr);
        }
        SDL_DestroyProcess(child_);
        child_ = nullptr;
    }
    state_ = State::Idle;
    current_ = {};
    response_.fill(0);
    in_flight_ = false;
    written_ = received_ = 0;
}
void Stream::fail(std::string_view reason) {
    close();
    state_ = State::Failed;
    status(reason);
}
void Stream::configure(Selection request) {
    if (request==selected_ && !status_.empty() && state_!=State::Idle) return;
    close();
    selected_ = request;
    if (request.slot==Selection::unassigned) fail("unassigned");
    else if (request.slot==Selection::missing) fail("missing");
    else if (request.slot<0 || request.slot>Selection::last || request.pitch < -24 || request.pitch > 24) fail("unavailable");
    else status("idle");
}
void Stream::start(double now) {
    const Runtime rt = Runtime::locate();
    if (!rt.available()) return fail("unavailable");
    const auto python = rt.python.string(), worker = rt.worker.string(), root = (selected_.starter() ? starter_root() : rt.root).string();
    const auto slot = std::to_string(selected_.physical_slot()), pitch = std::to_string(selected_.pitch);
    const auto runtime = rt.applio.string();
    const auto code = (regular(rt.root/"voice_changer/RVC/inferencer/rvc_models/infer_pack/models.py")
                       ? rt.root : managed_root()/"server").string();
    const char* args[] = {python.c_str(),"-I","-u",worker.c_str(),"--root",root.c_str(),
                          "--slot",slot.c_str(),"--pitch",pitch.c_str(),"--applio",runtime.c_str(),"--code",code.c_str(),nullptr};
    const auto props = SDL_CreateProperties();
    if (!props) return fail("unavailable");
    const bool options =
        SDL_SetPointerProperty(props,SDL_PROP_PROCESS_CREATE_ARGS_POINTER,const_cast<char**>(args)) &&
        SDL_SetNumberProperty(props,SDL_PROP_PROCESS_CREATE_STDIN_NUMBER,SDL_PROCESS_STDIO_APP) &&
        SDL_SetNumberProperty(props,SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER,SDL_PROCESS_STDIO_APP) &&
        SDL_SetNumberProperty(props,SDL_PROP_PROCESS_CREATE_STDERR_NUMBER,SDL_PROCESS_STDIO_NULL);
    if (options) child_ = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!child_ || !SDL_GetProcessInput(child_) || !SDL_GetProcessOutput(child_)) return fail("unavailable");
    deadline_ = now+60;
    state_ = State::Loading;
    status("loading");
}
void Stream::tick(double now, bool active) {
    if (selected_.slot<0) return;
    if (active) last_use_ = now;
    if (state_==State::Idle && active) start(now);
    if (!child_) return;
    if (now-last_use_>60) {
        close();
        status("idle");
        return;
    }
    if (state_==State::Loading) {
        auto* output = SDL_GetProcessOutput(child_);
        if (!output) return fail("stopped");
        // RVC1 or ERR! followed by a fixed four-byte category. Never forward
        // arbitrary stderr or a model-controlled string to the game.
        const std::size_t need = received_<4 ? 4 : 8;
        const auto n = SDL_ReadIO(output,response_.data()+received_,need-received_);
        received_+=n;
        if (received_>=4 && !std::memcmp(response_.data(),"RVC1",4)) {
            state_=State::Ready;
            received_=0;
            status("ready");
        } else if (received_==8) {
            const std::string_view code(reinterpret_cast<char*>(response_.data()+4),4);
            return fail(code=="CUDA" ? "gpu" : code=="DEPS" ? "dependencies" :
                        code=="SLOT" || code=="FILE" ? "missing" : code=="VRAM" ? "memory" : "load");
        } else if (!n && stopped(output)) return fail("stopped");
        if (now>deadline_) return fail("timeout");
        return;
    }
    if (SDL_WaitProcess(child_,false,nullptr)) return fail("stopped");
    pump(now);
}
void Stream::submit(double now) {
    const auto window = Window::output(fill_,held_);
    if (!window.count) return;
    if (work_.size() >= 3) return fail("slow");
    partial_.window=window;
    partial_.channel=route_;
    partial_.queued=now;
    put32(partial_.data.data(),generation_);
    put32(partial_.data.data()+4,++sequence_);
    work_.push_back(std::move(partial_));
    partial_={};
    held_=fill_==Window::frames;
    fill_=0;
}
void Stream::push(const std::int16_t* pcm, int channel, double now) {
    if (!ready()) return;
    if (channel!=route_) {
        cancel();
        route_=channel;
    }
    auto* out=partial_.data.data()+8+fill_*frame*2;
    for (int i=0;i<frame;++i) {
        const auto sample=std::uint16_t(pcm[i]);
        out[2*i]=static_cast<unsigned char>(sample);
        out[2*i+1]=static_cast<unsigned char>(sample>>8);
    }
    if (++fill_==Window::frames) submit(now);
}
void Stream::finish(double now) {
    if (!ready() || route_<0) return;
    submit(now); // Zero padding flushes the 40 ms lookahead once on release.
    route_=-1;
    held_=false;
}
void Stream::pump(double now) {
    if (!in_flight_) {
        if (work_.empty()) return;
        current_=std::move(work_.front());
        work_.pop_front();
        current_generation_=generation_;
        in_flight_=true;
        written_=received_=0;
        deadline_=now+1;
    }
    if (now>deadline_) return fail("timeout");
    // Exactly one request in flight. One request fits a 4 KiB pipe, and
    // stdout is drained incrementally, independent of the receive mixer.
    if (written_<bytes) {
        auto* in = SDL_GetProcessInput(child_);
        if (!in) return fail("stopped");
        const auto n = SDL_WriteIO(in,current_.data.data()+written_,bytes-written_);
        if (!n && stopped(in)) return fail("stopped");
        written_+=n;
        if (written_<bytes) return;
        if (!SDL_FlushIO(in)) return fail("stopped");
    }
    auto* out = SDL_GetProcessOutput(child_);
    if (!out) return fail("stopped");
    const auto n = SDL_ReadIO(out,response_.data()+received_,bytes-received_);
    if (!n && stopped(out)) return fail("stopped");
    received_+=n;
    if (received_<bytes) return;
    in_flight_=false;
    if (std::memcmp(current_.data.data(),response_.data(),8)) return fail("invalid");
    if (generation_!=current_generation_) return;
    if (now-current_.queued>0.6 || converted_.size()+std::size_t(current_.window.count)>9) return fail("slow");
    if (!std::memcmp(current_.data.data()+8,response_.data()+8,bytes-8) &&
        std::any_of(response_.begin()+8,response_.end(),[](unsigned char value){return value!=0;})) return fail("invalid");
    // The first complete input block yields two frames because the
    // worker holds one for overlap. Wait one frame before starting playback.
    if (!due_ && current_.window.first && current_.window.count==2) due_=now+.040;
    for (int i=0;i<current_.window.count;++i) {
        const unsigned char* src=response_.data()+8+(i+current_.window.first)*frame*2;
        Played result{{},current_.channel,current_.queued};
        for (int j=0;j<frame;++j) {
            const auto bits=std::uint16_t(unsigned(src[j*2]) | (unsigned(src[j*2+1])<<8));
            result.pcm[std::size_t(j)] = std::bit_cast<std::int16_t>(bits);
        }
        converted_.push_back(result);
    }
    current_={};
}
bool Stream::pop(Frame& frame_out, int& channel, double now) {
    if (!ready() || converted_.empty() || now<due_) return false;
    const auto& next=converted_.front();
    if (now-next.queued>0.6) {
        fail("slow");
        return false;
    }
    channel=next.channel;
    // The starter checkpoint has no pitch input. Apply manual pitch (or
    // the automatic kit colour) to converted samples, never to the raw mic.
    if (selected_.starter() && (selected_.pitch || selected_.seed))
        post_.process(next.pcm.data(),frame_out.data(),selected_.preset,selected_.pitch,selected_.seed,!selected_.seed);
    else frame_out=next.pcm;
    converted_.pop_front();
    // Recover small scheduling delays without bursting the queued packets.
    due_=std::max(now+.030,due_+.040);
    return true;
}
} // namespace em::rvc
