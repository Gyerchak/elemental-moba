// [U-553][U-554] em_voice: the voice chat, a program of its own (also on its own processor), so voice never slows the game.
//   em_voice --server PORT                     started by the game server; reads from the game what it needs (who, which team, where)
//   em_voice --client HOST PORT ID TOKEN       started by the game; reads what I do (talk, mute, volume), says who speaks
// Channels: 0 = near (proximity: louder the closer, both teams), 1 = the team radio (a click and static at the start and the end), 2 = the shared channel.
// What a server allows is its choice (policy). The server passes voices on and keeps nothing. 16 kHz, IMA ADPCM, 40 ms a packet.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <enet/enet.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <iostream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#if defined(__linux__)
#include <sched.h>
#elif defined(_WIN32)
#include <windows.h>
#endif

#include "client/voice.hpp"
#include "apps/rvc_stream.hpp"
#include "apps/voice_effect.hpp"
#include <csignal>

namespace {

constexpr int kRate = 16'000, kFrame = 640;
constexpr std::uint8_t kHello = 1, kVoice = 2, kHeard = 3;

void keep_to(unsigned from_last) {  // a processor near the end: the game keeps the first ones
    const unsigned n = std::max(1u, std::thread::hardware_concurrency());
    if (n < 4) return;
    const unsigned cpu = n - 1 - std::min(from_last, n - 2);
#if defined(__linux__)
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    sched_setaffinity(0, sizeof set, &set);
#elif defined(_WIN32)
    if (cpu < 64) SetProcessAffinityMask(GetCurrentProcess(), DWORD_PTR(1) << cpu);
#endif
}

// the lines the game writes to us, read on their own thread (the main loop never waits for them)
struct Input {
    std::mutex mu;
    std::deque<std::string> lines;
    std::atomic<bool> closed{false};
    std::thread th;
    Input() {
        th = std::thread([this] {
            for (std::string l; std::getline(std::cin, l);) {
                const std::scoped_lock lk(mu);
                lines.push_back(l);
            }
            closed = true;
        });
        th.detach();
    }
    bool pop(std::string& out) {
        const std::scoped_lock lk(mu);
        if (lines.empty()) return false;
        out = std::move(lines.front());
        lines.pop_front();
        return true;
    }
};

// ======================================================================= the server
int run_server(int port) {
    keep_to(0);
    ENetAddress addr{};
    addr.host = ENET_HOST_ANY;
    addr.port = std::uint16_t(port);
    ENetHost* host = enet_host_create(&addr, 64, 2, 0, 0);
    if (!host) {
        std::printf("err cannot listen on UDP %d\n", port);
        std::fflush(stdout);
        return 2;
    }
    struct Who { int team = 0; std::uint32_t token = 0; float x = 0, y = 0; bool alive = true; ENetPeer* peer = nullptr; };
    std::map<int, Who> who;
    bool p_team = true, p_near = true, p_all = false;
    float near_full = 600, near_zero = 2200;
    Input& in = *new Input;  // (kept to the end of the program: its detached reader thread still writes to it after we return)
    std::printf("ok\n");
    std::fflush(stdout);
    while (!in.closed) {
        for (std::string l; in.pop(l);) {
            std::istringstream s(l);
            std::string cmd;
            s >> cmd;
            if (cmd == "policy") {
                int t = 1, n = 1, a = 0;
                s >> t >> n >> a >> near_full >> near_zero;
                p_team = t, p_near = n, p_all = a;
            } else if (cmd == "join") {
                int id = 0, team = 0;
                std::uint32_t token = 0;
                s >> id >> team >> token;
                Who& w = who[id];
                if (w.token != token) w.peer = nullptr;
                w.team = team, w.token = token;
            } else if (cmd == "leave") {
                int id = 0;
                s >> id;
                if (auto it = who.find(id); it != who.end()) {
                    if (it->second.peer) enet_peer_disconnect(it->second.peer, 0);
                    who.erase(it);
                }
            } else if (cmd == "pos") {
                int id = 0, alive = 1;
                float x = 0, y = 0;
                s >> id >> x >> y >> alive;
                if (auto it = who.find(id); it != who.end()) it->second.x = x, it->second.y = y, it->second.alive = alive != 0;
            } else if (cmd == "quit") {
                in.closed = true;
            }
        }
        ENetEvent ev;
        while (enet_host_service(host, &ev, 5) > 0) {
            if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
                const std::uint8_t* d = ev.packet->data;
                const std::size_t n = ev.packet->dataLength;
                if (n >= 6 && d[0] == kHello) {
                    const int id = d[1];
                    std::uint32_t token = 0;
                    std::memcpy(&token, d + 2, 4);
                    if (auto it = who.find(id); it != who.end() && it->second.token == token && token) it->second.peer = ev.peer, ev.peer->data = reinterpret_cast<void*>(std::intptr_t(id + 1));
                } else if (n > 2 && n < 1'200 && d[0] == kVoice && ev.peer->data) {
                    const int id = int(reinterpret_cast<std::intptr_t>(ev.peer->data)) - 1;
                    const auto me = who.find(id);
                    if (me != who.end() && me->second.peer == ev.peer) {
                        int ch = d[1];
                        if (ch > 2) {  // (no such channel: it used to pass every check below and reach everyone, whatever the policy)
                            enet_packet_destroy(ev.packet);
                            continue;
                        }
                        if (ch == 0 && !p_near) ch = p_all ? 2 : 1;  // what the server does not allow goes the allowed way
                        if (ch == 2 && !p_all) ch = p_near ? 0 : 1;
                        // A disabled team channel is private. Never widen its audience.
                        if ((ch == 0 && !p_near) || (ch == 1 && !p_team) || (ch == 2 && !p_all)) {
                            enet_packet_destroy(ev.packet);
                            continue;
                        }
                        for (auto& [oid, o] : who) {
                            if (oid == id || !o.peer) continue;
                            float gain = 1.f, pan = 0.f;
                            if (ch == 1 && o.team != me->second.team) continue;
                            if (ch == 0) {
                                const float dx = me->second.x - o.x, dy = me->second.y - o.y, dist = std::hypot(dx, dy);
                                if (dist >= near_zero || !me->second.alive) continue;
                                gain = dist <= near_full ? 1.f : 1.f - (dist - near_full) / (near_zero - near_full);
                                pan = std::clamp(dx / near_zero, -1.f, 1.f);
                            }
                            std::vector<std::uint8_t> out(n - 2 + 5);
                            out[0] = kHeard, out[1] = std::uint8_t(id), out[2] = std::uint8_t(ch), out[3] = std::uint8_t(std::lround(gain * 255)), out[4] = std::uint8_t(std::int8_t(std::lround(pan * 100)));
                            std::memcpy(out.data() + 5, d + 2, n - 2);
                            enet_peer_send(o.peer, 1, enet_packet_create(out.data(), out.size(), 0));
                        }
                    }
                }
                enet_packet_destroy(ev.packet);
            } else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) {
                for (auto& [oid, o] : who)
                    if (o.peer == ev.peer) o.peer = nullptr;
            }
        }
    }
    enet_host_destroy(host);
    return 0;
}

// ======================================================================= the client
std::vector<std::int16_t> chirp(bool start) {  // the radio: a click with a short static, at the start rising, at the end falling
    std::vector<std::int16_t> s;
    const int n = int(kRate * (start ? 0.16 : 0.22));
    std::uint32_t r = 12345;
    double ph = 0;
    for (int i = 0; i < n; ++i) {
        const double t = double(i) / kRate, q = double(i) / n;
        const double f = start ? 1400 + 900 * std::min(1.0, q * 3) : 1900 - 500 * q;
        ph += 2 * 3.14159265 * f / kRate;
        r = r * 1664525u + 1013904223u;
        const double noise = (double(r >> 9) / double(1u << 23) - 0.5) * 2;
        const double tone_part = (start ? q < 0.45 : q < 0.4) ? std::sin(ph) * 0.45 : 0.0;
        const double static_part = noise * (start ? (q > 0.4 ? 0.35 * (1 - q) : 0.08) : (q > 0.35 ? 0.5 * (1 - q) : 0.05));
        s.push_back(std::int16_t(std::clamp((tone_part + static_part) * 9'000.0 * std::min(1.0, t * 300), -32'000.0, 32'000.0)));
    }
    return s;
}

int run_client(const std::string& host_name, int port, int my_id, std::uint32_t token, bool tone, bool replace) {
    // GPU workers need their own CPU threads during model loading.
    if (!replace) keep_to(2);
#ifdef SIGPIPE
    if (replace) std::signal(SIGPIPE,SIG_IGN);
#endif
    if (!SDL_Init(SDL_INIT_AUDIO)) {
        std::printf("err %s\n", SDL_GetError());
        std::fflush(stdout);
        return 3;
    }
    ENetHost* host = enet_host_create(nullptr, 1, 2, 0, 0);
    ENetAddress addr{};
    enet_address_set_host(&addr, host_name.c_str());
    addr.port = std::uint16_t(port);
    ENetPeer* peer = host ? enet_host_connect(host, &addr, 2, 0) : nullptr;
    if (!peer) {
        std::printf("err cannot reach the voice server\n");
        std::fflush(stdout);
        return 4;
    }
    const SDL_AudioSpec mono{SDL_AUDIO_S16, 1, kRate}, stereo{SDL_AUDIO_S16, 2, kRate};
    SDL_AudioDeviceID out = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    SDL_AudioStream* mic = nullptr;
    struct Speaker { SDL_AudioStream* s = nullptr; double last = -10, said = -10; bool radio_open = false; };
    std::map<int, Speaker> speakers;
    std::map<int, float> vol;  // per player
    std::map<int, bool> muted;
    float master = 1.f;
    bool deaf = false, beeps = true, talking = false, sent_self = false;
    int mode = 1, channel = 0, want_ch = 0;
    static_assert(kFrame == em::rvc::Stream::frame);
    double voice_until = 0, self_until = 0;
    int capture_channel = -1, sent_channel = -1;
    std::vector<std::int16_t> pending;
    em::rvc::Stream converter;
    em::rvc::VoiceEffect effect;
    bool effect_live = false, configured = false;
    em::rvc::Selection selected{em::rvc::Selection::unassigned};
    const auto close_mic = [&] {
        if (mic) SDL_DestroyAudioStream(mic);
        mic=nullptr;
        effect.reset();
        effect_live=false;
        pending.clear();
        voice_until=0;
        capture_channel=-1;
    };
    Input& in = *new Input;  // (kept to the end of the program: its detached reader thread still writes to it after we return)
    bool connected = false;
    const auto now = [] { return double(SDL_GetTicks()) / 1000.0; };
    const auto stream_of = [&](int id) -> SDL_AudioStream* {
        auto& sp = speakers[id];
        if (!sp.s && out) {
            sp.s = SDL_CreateAudioStream(&stereo, nullptr);
            if (sp.s && !SDL_BindAudioStream(out, sp.s)) SDL_DestroyAudioStream(sp.s), sp.s = nullptr;
        }
        return sp.s;
    };
    const auto put = [&](int id, const std::vector<std::int16_t>& pcm, float gain, float pan) {
        SDL_AudioStream* s = stream_of(id);
        if (!s) return;
        std::vector<std::int16_t> st(pcm.size() * 2);
        const float l = gain * std::min(1.f, 1.f - pan), r = gain * std::min(1.f, 1.f + pan);
        for (std::size_t i = 0; i < pcm.size(); ++i) st[2 * i] = std::int16_t(std::clamp(float(pcm[i]) * l, -32'000.f, 32'000.f)), st[2 * i + 1] = std::int16_t(std::clamp(float(pcm[i]) * r, -32'000.f, 32'000.f));
        SDL_PutAudioStreamData(s, st.data(), int(st.size() * sizeof(std::int16_t)));
    };
    while (!in.closed) {
        for (std::string l; in.pop(l);) {
            std::istringstream s(l);
            std::string cmd;
            s >> cmd;
            if (cmd=="capture") {
                int next=0, push=0, route=0;
                em::rvc::Selection request;
                if (!(s>>next>>push>>route>>request.slot>>request.pitch>>request.revision>>request.preset>>request.seed) ||
                    next<0 || next>2 || route<0 || route>2 || (push!=0 && push!=1) ||
                    request.enabled()!=replace || request.pitch < -24 || request.pitch > 24 ||
                    request.preset<0 || request.preset>3) {
                    close_mic();
                    converter.cancel();
                    mode=0;
                    talking=false;
                    continue;
                }
                if (next!=mode || (replace && selected!=request) ||
                    ((push || next==2) && route!=want_ch)) {
                    close_mic();
                    converter.cancel();
                    self_until=0;
                }
                mode=next;
                talking=push!=0;
                want_ch=route;
                if (replace && (!configured || selected!=request)) {
                    configured=true;
                    if (request.native()) {
                        converter.close();
                        std::printf("rvc native\n");
                        std::fflush(stdout);
                    } else converter.configure(request);
                    selected=request;
                }
            } else if (cmd=="talk" && !replace) { // existing standalone test and older game clients
                int t=0;
                s>>t>>want_ch;
                talking=t!=0;
            } else if (cmd=="mode" && !replace) s>>mode;
            else if (cmd == "vol") {
                int id = 0, pct = 100;
                s >> id >> pct;
                vol[id] = float(pct) / 100.f;
            } else if (cmd == "mute") {
                int id = 0, m = 0;
                s >> id >> m;
                muted[id] = m != 0;
            } else if (cmd == "master") {
                int pct = 100;
                s >> pct;
                master = float(pct) / 100.f;
            } else if (cmd == "deaf") {
                int d = 0;
                s >> d;
                deaf = d != 0;
            } else if (cmd == "beeps") {
                int b = 1;
                s >> b;
                beeps = b != 0;
            } else if (cmd == "quit") {  // (the game says it; only the server side understood it)
                in.closed = true;
            }
        }
        if (in.closed) break;
        SDL_PumpEvents();
        if (SDL_HasEvent(SDL_EVENT_QUIT)) break;  // SIGTERM / SIGINT (SDL turns them into this; they used to be ignored)
        // Filtered sessions have no direct path from capture to the encoder.
        const bool neural = replace && !selected.native();
        const bool armed = connected && !tone && mode != 0 && (talking || mode == 2);
        const int chosen = want_ch;
        // An open mic can detect speech locally without occupying the GPU.
        if (neural) converter.tick(now(),armed && (talking || now()<voice_until));
        const bool capture = armed && (!neural || converter.ready() || (mode==2 && converter.can_detect()));
        if (mic && (!capture || capture_channel != chosen)) {
            if (neural && (!connected || mode == 0 || (armed && capture_channel != chosen))) converter.cancel();
            if (neural && !armed && connected && mode != 0 && !pending.empty()) {
                pending.resize(kFrame,0);
                converter.push(pending.data(),capture_channel,now());
            }
            close_mic();
        }
        if (capture && !mic) {
            mic = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_RECORDING, &mono, nullptr, nullptr);
            if (!mic || !SDL_ResumeAudioStreamDevice(mic)) {
                std::printf("err no microphone: %s\n",SDL_GetError());
                std::fflush(stdout);
                close_mic();
                mode=0;
                converter.cancel();
            } else capture_channel=chosen;
        }
        bool sending = false;
        const auto transmit = [&](const std::int16_t* data, int route) {
            if (!connected || route<0 || route>2) return;
            const std::string enc = em::Voice::encode(data,kFrame);
            std::vector<std::uint8_t> pk(2+enc.size());
            pk[0]=kVoice;
            pk[1]=std::uint8_t(route);
            std::memcpy(pk.data()+2,enc.data(),enc.size());
            if (auto* packet=enet_packet_create(pk.data(),pk.size(),0)) {
                if (enet_peer_send(peer,1,packet)<0) enet_packet_destroy(packet);
                else {
                    sending=true;
                    channel=route;
                    self_until=now()+(replace ? .155 : .075);
                }
            }
        };
        if (tone && !replace && talking && connected) {
            static double ph = 0, next = 0;
            if (now() >= next) {
                next = now() + 0.04;
                em::rvc::Stream::Frame f;
                for (auto& v : f) v = std::int16_t(std::sin(ph += 2 * 3.14159265 * 440 / kRate) * 8000);
                transmit(f.data(),want_ch);
            }
        }
        bool speech = false;
        if (mic) {
            std::int16_t buf[kFrame];
            // Do not play catch-up after a stall. Drop obsolete microphone
            // data rather than queueing seconds of uncancellable speech.
            if (SDL_GetAudioStreamAvailable(mic)>int(12*sizeof buf)) {
                SDL_ClearAudioStream(mic);
                pending.clear();
                if (neural) converter.cancel();
                effect.reset();
                effect_live=false;
            }
            for (int got; (got=SDL_GetAudioStreamData(mic,buf,sizeof buf))>0;)
                pending.insert(pending.end(),buf,buf+got/2);
            while (int(pending.size())>=kFrame) {
                double sum=0;
                for (int i=0;i<kFrame;++i) sum+=double(pending[std::size_t(i)])*pending[std::size_t(i)];
                if (mode==2 && std::sqrt(sum/kFrame)>700) voice_until=now()+.4;
                speech=talking || (mode==2 && now()<voice_until);
                if (speech) {
                    if (neural) converter.push(pending.data(),chosen,now());
                    else if (replace) {
                        em::rvc::Stream::Frame filtered{};
                        effect.process(pending.data(),filtered.data(),selected.preset,selected.pitch,selected.seed);
                        effect_live=true;
                        transmit(filtered.data(),chosen);
                    } else transmit(pending.data(),chosen);
                }
                pending.erase(pending.begin(),pending.begin()+kFrame);
            }
            speech=talking || (mode==2 && now()<voice_until);
        }
        if (effect_live && !speech) {
            effect.reset();
            effect_live=false;
        }
        if (neural && connected && mode!=0) {
            if (!speech) converter.finish(now());
            em::rvc::Stream::Frame converted;
            int route=0;
            if (converter.pop(converted,route,now())) transmit(converted.data(),route);
        }
        sending = sending || (connected && mode!=0 && now()<self_until);
        if (sending != sent_self || (sending && channel!=sent_channel)) {
            if (beeps && out && (sent_channel==1 || channel==1)) put(255, chirp(sending && channel==1),0.6f*master,0.f);
            sent_channel=sending ? channel : -1;
            std::printf("self %d %d\n", sending ? 1 : 0, channel);
            std::fflush(stdout);
            sent_self = sending;
        }
        // ---- the others
        ENetEvent ev;
        while (enet_host_service(host, &ev, 2) > 0) {
            if (ev.type == ENET_EVENT_TYPE_CONNECT) {
                std::uint8_t hello[6] = {kHello, std::uint8_t(my_id)};
                std::memcpy(hello + 2, &token, 4);
                enet_peer_send(peer, 0, enet_packet_create(hello, 6, ENET_PACKET_FLAG_RELIABLE));
                connected = true;
                std::printf("ok\n");
                std::fflush(stdout);
            } else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
                const std::uint8_t* d = ev.packet->data;
                const std::size_t n = ev.packet->dataLength;
                if (n > 5 && d[0] == kHeard) {
                    const int id = d[1], ch = d[2];
                    const float gain = float(d[3]) / 255.f, pan = float(std::int8_t(d[4])) / 100.f;
                    Speaker& sp = speakers[id];
                    const double t = now();
                    if (!deaf && !muted[id]) {
                        if (beeps && ch == 1 && (!sp.radio_open || t - sp.last > 0.35)) put(id, chirp(true), 0.6f * master, 0.f), sp.radio_open = true;
                        const float v = vol.contains(id) ? vol[id] : 1.f;
                        put(id, em::Voice::decode(std::string(reinterpret_cast<const char*>(d + 5), n - 5)), gain * v * master, pan);
                    }
                    sp.last = t;
                    if (t - sp.said > 0.25) {
                        std::printf("speak %d %d\n", id, ch);
                        std::fflush(stdout);
                        sp.said = t;
                    }
                }
                enet_packet_destroy(ev.packet);
            } else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) {
                connected = false;
                in.closed = true; // VoiceLink can now reconnect with fresh authentication.
                std::printf("err the voice server closed\n");
                std::fflush(stdout);
            }
        }
        for (auto& [id, sp] : speakers)  // a radio that went quiet: its closing click
            if (id != 255 && sp.radio_open && now() - sp.last > 0.3) {
                if (beeps && !deaf && !muted[id]) put(id, chirp(false), 0.6f * master, 0.f);
                sp.radio_open = false;
            }
    }
    close_mic();
    converter.close();
    for (auto& [id, sp] : speakers)
        if (sp.s) SDL_DestroyAudioStream(sp.s);
    if (out) SDL_CloseAudioDevice(out);
    enet_host_destroy(host);
    SDL_Quit();
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (enet_initialize() != 0) return 1;
    const std::string mode = argc > 1 ? argv[1] : "";
    int rc = 1;
    if (mode == "--server" && argc > 2) rc = run_server(std::atoi(argv[2]));
    // A distinct mode prevents an old helper from ignoring an unknown
    // conversion option and sending unprocessed microphone audio instead.
    else if ((mode == "--client" || mode == "--rvc-client") && argc > 5) rc = run_client(argv[2], std::atoi(argv[3]), std::atoi(argv[4]), std::uint32_t(std::strtoul(argv[5], nullptr, 10)), argc > 6 && std::string(argv[6]) == "--tone", mode == "--rvc-client");
    else std::printf("err use: em_voice --server PORT | --client HOST PORT ID TOKEN | --rvc-client HOST PORT ID TOKEN\n");
    enet_deinitialize();
    std::fflush(stdout);
    std::_Exit(rc);  // (not exit(): it locks stdin to flush it, while the reader thread sits in a read holding that lock → hung forever)
}
