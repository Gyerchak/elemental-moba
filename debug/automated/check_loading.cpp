// [U-788] Run via check_loading.py. Separate processes keep the game's roster and the server's roster independent.
#include "client/net_client.hpp"
#include "game/versions.hpp"
#include "net/server_config.hpp"

#include <SDL3/SDL.h>
#include <enet/enet.h>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
using namespace em;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
using State = NetClient::State;
using Phase = net::LoadPhase;

void check(bool ok, const std::string& reason) {
    if (!ok) throw std::runtime_error(reason);
}

auto fixture() {
    std::vector<std::pair<std::string, std::string>> files;
    for (int i = 0; i < 10; ++i) {
        const auto id = "Fixture" + std::to_string(i);
        files.emplace_back(id + ".champ", "name = " + id + "\nhp = 725\n");
    }
    return files;
}

void serve(std::uint16_t port, const std::string& test) {
    net::ServerConfig cfg;
    check(cfg.load_pauses, "loading breaks should default to on");
    cfg.port = port;
    cfg.loopback_only = true;
    cfg.host_secret = 8000;
    cfg.packs = "none";
    cfg.voice_team = cfg.voice_near = cfg.ranked = cfg.record_replays = false;
    cfg.practice = test == "practice";
    cfg.load_min_s = cfg.practice ? 2 : 0;
    cfg.load_max_s = test == "deadline" || test == "late" ? 3 : 12;
    if (test == "disabled") {
        cfg.load_pauses = false;
        check(net::save_server_cfg(cfg, "en"), "write server.cfg");
        cfg.load_pauses = true;
        check(net::load_server_cfg(cfg) && !cfg.load_pauses && cfg.pauses, "server.cfg pause switches");
    }
    if (test == "deadline") cfg.pauses = false;
    const auto files = fixture();
    auto server = std::make_unique<net::Server>(cfg);
    std::string why;
    if (!server->start(&why, files)) throw std::runtime_error(why);
    std::jthread worker([&](std::stop_token stop) { server->run(stop); });
    std::cout << "READY " << port << std::endl;
    bool joined = false;
    for (auto end = Clock::now() + 45s; Clock::now() < end; std::this_thread::sleep_for(5ms)) {
        if (server->players.load()) joined = true;
        else if (joined) return;
    }
    throw std::runtime_error("server timeout");
}

void exercise(std::uint16_t port, const std::string& test) {
    auto host = std::make_unique<NetClient>();
    std::unique_ptr<NetClient> guest, watcher;
    const auto start = Clock::now();
    auto wait = [&](auto done, const char* reason) {
        for (auto end = Clock::now() + 8s; Clock::now() < end; std::this_thread::sleep_for(4ms)) {
            const double now = std::chrono::duration<double>(Clock::now() - start).count();
            for (auto* c : {host.get(), guest.get(), watcher.get()}) {
                if (!c) continue;
                c->poll(now);
                check(c->state != State::Rejected && c->state != State::Disconnected, "connection: " + c->reject_reason);
            }
            if (done()) return;
        }
        throw std::runtime_error(reason);
    };
    auto join = [&](NetClient& c, int i, bool reconnect = false) {
        c.spectator = i == 2;
        check(c.connect("127.0.0.1", port, "Player" + std::to_string(i), 8000 + i, current_version()), "connect");
        if (test == "practice") c.local_roster_prefix = fixture();
        if (reconnect) return;
        wait([&] { return c.state == State::Lobby && !c.lobby.empty(); }, "join");
        if (c.spectator) return;
        c.send_pick(i, i, 0, -1, -1, true, {});
        wait([&] {
            return std::ranges::any_of(c.lobby, [&](const auto& s) { return s.id == c.my_id && s.champ == i && s.ready; });
        }, "pick");
    };
    join(*host, 0);
    if (test == "release") {
        guest = std::make_unique<NetClient>();
        join(*guest, 1);
        watcher = std::make_unique<NetClient>();
        join(*watcher, 2);
    }
    host->send_start();
    auto& load = host->load;
    wait([&] { return load.got && (!guest || (guest->load.got && watcher->load.got)); }, "loading");
    const auto began = Clock::now();
    check(load.phase == Phase::Loading && load.can_hold == (test != "disabled"), "initial load state");
    const auto me = host->my_unit;
    host->send_load_hold(true);
    host->send_load(test == "late" ? 99 : 100);
    if (guest) {
        check(!watcher->load.can_hold && guest->load.can_hold, "eligibility");
        watcher->send_load_hold(true);
        guest->send_load_hold(true);
        guest->send_load(100);
        const auto other = guest->my_unit;
        wait([&] {
            return load.holders.contains(me) && load.holders.contains(other) && load.of(me) == 100 &&
                   load.of(other) == 100 && watcher->load.holders == load.holders;
        }, "two independent breaks");
        check(load.holders.size() == 2 && load.phase == Phase::Loading, "spectator held the start");
        host->send_load_hold(false);
        wait([&] { return load.holders.size() == 1 && load.holders.contains(other); }, "one hold remains");
        guest.reset();
        wait([&] { return load.holders.empty() && load.of(other) == 0; }, "disconnect must clear hold and progress");
        guest = std::make_unique<NetClient>();
        join(*guest, 1, true);
        wait([&] { return guest->load.got; }, "reconnect");
        check(guest->my_unit == other && guest->load.holders.empty() && guest->load.phase == Phase::Loading, "stale hold");
        guest->send_load_hold(true);
        guest->send_load(100);
        wait([&] { return load.holders.contains(other) && load.of(other) == 100; }, "reconnected hold");
        guest->send_load_hold(false);
    } else if (test != "disabled") {
        wait([&] { return load.holders.contains(me) && load.of(me) == (test == "late" ? 99 : 100); }, "progress during hold");
        if (test == "practice") {
            check(load.min_s == 2 && load.since_s < 2, "practice minimum");
            host->send_load_hold(false);
            wait([&] { return load.holders.empty(); }, "practice release");
            check(load.phase == Phase::Loading, "release bypassed minimum");
        } else {
            wait([&] { return load.since_s >= 1; }, "loading clock");
            check(load.phase == Phase::Loading && load.max_s == 3, "held start");
            host->send_load_hold(true);  // repeated request cannot move the deadline
        }
    }
    wait([&] { return load.phase != Phase::Loading; }, "start or timeout");
    check(!load.can_hold && load.holders.empty(), "hold leaked");
    if (test == "deadline" || test == "late")
        check(load.since_s == 3 && Clock::now() - began < 3800ms, "deadline moved");
    if (test == "late") {
        check(load.phase == Phase::Disbanded && host->state == State::Lobby &&
              load.late == std::vector<std::string>{"Player0"}, "unready player forced into match");
        return;
    }
    check(load.phase == Phase::Started && load.since_s >= load.min_s, "match start");
    if (test == "release" || test == "disabled") {
        host->send_load_hold(true);
        host->send_chat(net::Chat::All, "/pause");
        wait([&] { return host->pause.phase == net::PausePhase::Pausing; }, "in-game pause unavailable");
        check(host->pause.team_left_ms == 600000, "loading consumed in-game pause budget");
    }
}
}  // namespace

int main(int argc, char** argv) try {
    check(argc == 4, "check_loading server|client PORT release|deadline|late|disabled|practice");
    const int port = std::stoi(argv[2]);
    check(port > 0 && port < 65536 && SDL_Init(0) && enet_initialize() == 0, "port or init");
    if (std::string_view(argv[1]) == "server") serve(std::uint16_t(port), argv[3]);
    else if (std::string_view(argv[1]) == "client") {
        exercise(std::uint16_t(port), argv[3]);
        std::cout << "PASS loading " << argv[3] << '\n';
    } else throw std::runtime_error("unknown role");
    enet_deinitialize();
    SDL_Quit();
} catch (const std::exception& e) {
    std::cerr << "loading: " << e.what() << '\n';
    return 1;
}
