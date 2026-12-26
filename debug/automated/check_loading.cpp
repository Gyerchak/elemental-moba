// [U-788] Run via check_loading.py. Separate processes keep the game's roster and the server's roster independent.
#include "client/net_client.hpp"
#include "game/versions.hpp"
#include "net/server_config.hpp"

#include <SDL3/SDL.h>
#include <enet/enet.h>
#include <algorithm>
#include <chrono>
#include <ctime>
#include <format>
#include <filesystem>
#include <fstream>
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
    check(cfg.load_pause_mode == 0 && cfg.pause_mode == 1 && cfg.surrender_pct == 100 && cfg.surrender_enemy_yes == 1,
          "independent vote defaults");
    if (test == "votes") cfg.load_pause_mode = 3;
    check(!cfg.moderation, "moderation default");
    if (test == "votes") {
        cfg.moderation = cfg.record_replays = true;
        cfg.replay_max_count = cfg.replay_max_hours = 1;
        check(net::save_server_cfg(cfg, "en"), "save server options");
        cfg.moderation = false;
        cfg.replay_max_count = cfg.replay_max_hours = cfg.load_pause_mode = 0;
        check(net::load_server_cfg(cfg) && cfg.moderation && cfg.replay_max_count == 1 && cfg.replay_max_hours == 1 &&
              cfg.load_pause_mode == 3, "moderation, retention and vote settings persisted");
        cfg.host_secret = 8000;
        cfg.loopback_only = true;
    }
    if (test == "control") cfg.ruleset = std::uint8_t(RuleSet::DotaLike);
    if (test == "archive") {
        cfg.replay_file = "archived.emr";
        cfg.load_min_s = 0;
    }
    if (test == "ban") {
        cfg.moderation = true;
        const auto directory = std::filesystem::path("server_data/moderation") / std::to_string(port);
        std::filesystem::create_directories(directory);
        const std::string input = std::format("moderation/{}/{}", port, 8001);
        const auto digest = net::sha256({reinterpret_cast<const std::uint8_t*>(input.data()), input.size()});
        std::ofstream(directory / "bans.tsv") << net::to_hex(std::span(digest).first(16)) << '\t' << std::time(nullptr) + 3600 << "\tFixture ban\n";
    }
    if (test == "disabled") {
        cfg.load_pauses = false;
        check(net::save_server_cfg(cfg, "en"), "write server.cfg");
        cfg.load_pauses = true;
        check(net::load_server_cfg(cfg) && !cfg.load_pauses && cfg.pauses, "server.cfg pause switches");
    }
    if (test == "deadline") cfg.pauses = false;
    const auto files = test == "archive" ? decltype(fixture()){} : fixture();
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
        c.spectator = i == 2 && test != "votes" && test != "control";
        check(c.connect("127.0.0.1", port, "Player" + std::to_string(i), 8000 + i, current_version()), "connect");
        if (test == "practice") c.local_roster_prefix = fixture();
        if (reconnect) return;
        wait([&] { return c.state == State::Lobby && !c.lobby.empty(); }, "join");
        if (c.spectator) return;
        c.send_pick(i % 2, i, 0, -1, -1, true, {});
        wait([&] {
            return std::ranges::any_of(c.lobby, [&](const auto& s) { return s.id == c.my_id && s.champ == i && s.ready; });
        }, "pick");
    };
    if (test == "archive") {
        host->spectator = true;
        check(host->connect("127.0.0.1", port, "Viewer", 8000, current_version()), "connect to replay");
        wait([&] { return host->load.got; }, "archived match started");
        check(host->roster.size() >= 3, "archived champions");
        host->send_load(100);
        wait([&] { return host->winner >= 0; }, "replay retained surrender");
        check(host->winner == int(Team::EarthNation), "archived winner");
        return;
    }
    join(*host, 0);
    if (test == "ban") {
        NetClient refused;
        check(refused.connect("127.0.0.1", port, "Renamed", 8001, current_version()), "connect banned");
        wait([&] {
            refused.poll(std::chrono::duration<double>(Clock::now() - start).count());
            return refused.state == State::Rejected;
        }, "ban was not enforced");
        check(refused.reject_reason.contains("Fixture ban") && refused.reject_reason.contains("min left"), "ban reason and expiry");
        return;
    }
    if (test == "release" || test == "votes" || test == "control") {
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
    if (test == "control") {
        guest->send_load(100);
        watcher->send_load(100);
        host->send_load_hold(false);
    } else if (test == "votes") {
        using enum net::Proposal;
        check(host->roster.at(guest->my_unit).reportable && !host->review_match.empty(), "moderation advertised");
        wait([&] { return guest->ballot.type == Load && watcher->ballot.type == Load; }, "loading ballot");
        check(guest->ballot.yes == 1 && guest->ballot.needed == 3 && load.holders.empty(), "all player threshold");
        guest->vote(true);
        guest->vote(true);
        wait([&] { return watcher->ballot.yes == 2; }, "duplicate vote");
        watcher->vote(true);
        wait([&] { return load.holders.contains(me); }, "approved loading hold");
        guest->send_load(100);
        watcher->send_load(100);
        host->send_load_hold(false);
    } else if (guest) {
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
    if (test == "control") {
        wait([&] { return host->controllers.contains(me); }, "control flag");
        const auto ally = watcher->my_unit;
        check(!host->controllers.contains(ally), "connected ally is private");
        watcher.reset();
        wait([&] { return host->controllers.contains(ally); }, "claim disconnected ally");
        check(!guest->controllers.contains(ally), "enemy cannot claim");
        host->select_units({ally, me});
        wait([&] { return host->my_unit == ally && host->selection.size() == 2; }, "group and focus");
        host->send_cmd({.kind = CmdKind::Move, .x = 8000, .y = 8000});
        watcher = std::make_unique<NetClient>();
        join(*watcher, 2, true);
        wait([&] { return watcher->load.got && !host->controllers.contains(ally) && host->my_unit == me; }, "owner returns");
        watcher->send_load(100);
        return;
    }
    if (test == "votes") {
        using enum net::Proposal;
        host->send_chat(net::Chat::All, "/pause");
        host->send_chat(net::Chat::Team, "before the incident");
        host->report(guest->my_unit);
        watcher->report(guest->my_unit);
        guest->report(watcher->my_unit);
        wait([&] { return watcher->ballot.type == Pause; }, "team pause");
        check(guest->ballot.type == None && watcher->ballot.needed == 2 && watcher->ballot.total == 2, "team electorate");
        guest->send_chat(net::Chat::All, "/yes");
        watcher->vote(false);
        wait([&] { return watcher->ballot.type == None; }, "rejected vote");
        check(host->pause.phase == net::PausePhase::Running, "enemy approved our pause");
        host->send_chat(net::Chat::All, "/pause");
        wait([&] { return watcher->ballot.type == Pause; }, "pause retry");
        watcher->vote(true);
        wait([&] { return host->pause.phase == net::PausePhase::Pausing; }, "approved team pause");
        check(host->pause.team_left_ms == 600000, "vote cost match time");
        host->send_chat(net::Chat::All, "/unpause");
        host->send_chat(net::Chat::All, "/ff");
        wait([&] { return watcher->ballot.type == Surrender; }, "team offer");
        check(watcher->ballot.needed == 2 && guest->ballot.type == None, "unanimous threshold");
        watcher->vote(true);
        wait([&] { return guest->ballot.type == Accept; }, "opponent response");
        check(guest->ballot.yes == 0 && guest->ballot.needed == 1 && host->winner < 0, "fresh acceptance ballot");
        guest->vote(true);
        wait([&] { return host->winner >= 0; }, "surrender end of match");
        check(host->winner == guest->my_team, "surrender winner");
        host->report(guest->my_unit, "Postgame detail\ncontinued");
        wait([&] {
            return std::ranges::count_if(host->chat, [](const auto& entry) { return entry.text == "Report saved for server review."; }) >= 2;
        }, "private report receipt");
    }
    if (test == "release" || test == "disabled") {
        host->send_load_hold(true);
        host->send_chat(net::Chat::All, "/pause");
        wait([&] { return host->pause.phase == net::PausePhase::Pausing; }, "in-game pause unavailable");
        check(host->pause.team_left_ms == 600000, "loading consumed in-game pause budget");
    }
}
}  // namespace

int main(int argc, char** argv) try {
    check(argc == 4, "check_loading server|client PORT SCENARIO");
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
