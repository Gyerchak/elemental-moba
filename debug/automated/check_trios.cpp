#include "game/own_games.hpp"
// U-784. Run check_trios server PORT and check_trios client PORT in separate empty working directories.
// The guest's normal NetClient cache stays in its own directory. No display, audio or installed packs.
#include "client/net_client.hpp"
#include "game/match/maps.hpp"
#include "game/match/modes.hpp"
#include "game/versions.hpp"
#include "net/server.hpp"
#include <SDL3/SDL.h>
#include <enet/enet.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace em;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
using State = NetClient::State;

void require(bool ok, const std::string& reason) {
    if (!ok) throw std::runtime_error(reason);
}

void serve(std::uint16_t port) {
    net::ServerConfig cfg;
    cfg.port = port;
    cfg.loopback_only = true;
    cfg.host_secret = 8000;
    cfg.packs = "none";
    cfg.voice_team = cfg.voice_near = cfg.ranked = cfg.record_replays = false;
    std::vector<std::pair<std::string, std::string>> files;
    for (int i = 0; i < 6; ++i) {
        auto id = "Fixture" + std::to_string(i);
        files.emplace_back(id + ".champ", "name = " + id + "\nhp = 725\n");
    }
    auto server = std::make_unique<net::Server>(cfg);
    std::string why;
    if (!server->start(&why, files)) throw std::runtime_error(why);
    require(champions().size() == 6, "fixture roster");
    std::jthread worker([&](std::stop_token stop) { server->run(stop); });
    std::cout << "READY " << port << std::endl;
    bool joined = false;
    for (auto end = Clock::now() + 60s; Clock::now() < end; std::this_thread::sleep_for(10ms)) {
        if (server->players.load()) joined = true;
        else if (joined) return;
    }
    throw std::runtime_error("server timeout");
}

void exercise(std::uint16_t port) {
    std::array<std::unique_ptr<NetClient>, 8> c;
    const auto start = Clock::now();
    bool starting = false;
    auto wait = [&](auto done, const char* reason) {
        for (auto end = Clock::now() + 8s; Clock::now() < end; std::this_thread::sleep_for(3ms)) {
            const double now = std::chrono::duration<double>(Clock::now() - start).count();
            // Only the owner processes MatchStart and launches a grid worker.
            for (int i = 0; i < (starting ? 1 : 8); ++i) if (c[i]) {
                c[i]->poll(now);
                if (i != 6 && (c[i]->state == State::Rejected || c[i]->state == State::Disconnected))
                    throw std::runtime_error("player " + std::to_string(i) + ": " + c[i]->reject_reason);
            }
            if (done()) return;
        }
        throw std::runtime_error(reason);
    };
    auto name = [](int i) { return "Player" + std::to_string(i); };
    auto slot = [&](int i) -> const net::LobbySlot* {
        for (const auto& s : c[0]->lobby) if (s.name == name(i)) return &s;
        return nullptr;
    };
    auto join = [&](int i, bool watch = false) {
        c[i] = std::make_unique<NetClient>();
        c[i]->spectator = watch;
        require(c[i]->connect("127.0.0.1", port, name(i), 8000 + i, current_version()), "connect");
        if (i == 6) return;  // expected refusal
        wait([&] { return c[i]->state == State::Lobby && !c[i]->lobby.empty() && slot(i); }, "join");
        require(slot(i)->plays != watch, "wrong spectator flag");
    };
    auto notice = [&](int i, std::string_view prefix) {
        return std::ranges::any_of(c[i]->chat, [&](const auto& line) {
            return line.channel == net::Chat::System && line.text.starts_with(prefix);
        });
    };
    auto choose = [&](const char* id, int seats) {
        const int pr = mode_preset_index(id);
        require(pr > 0, id);
        auto& host = *c[0];
        const int before = host.lobby_msgs;
        host.send_lobby_config(0, 1, 0, 0, pr);
        wait([&] { return host.lobby_msgs > before && host.preset == pr; }, id);
        require(host.bot_levels.size() == 2 && host.bot_levels[0].size() == std::size_t(seats) &&
                host.bot_levels[1].size() == std::size_t(seats), "seat counts");
    };
    auto pick = [&](int i, int team) {
        c[i]->send_pick(team, i, 0, -1, -1, true, {});
        wait([&] { return slot(i) && slot(i)->champ == i && slot(i)->team == team && slot(i)->ready; }, "pick");
    };
    join(0);
    choose("six_winds_hollow", 6);
    for (int i = 1; i <= 3; ++i) join(i);
    for (int i = 0; i <= 3; ++i) pick(i, 0);
    const int wide = c[0]->preset;
    c[0]->send_lobby_config(0, 1, 0, 0, mode_preset_index("hollow_altars"));
    wait([&] { return notice(0, "3v3: Limit each team"); }, "oversized lobby should be refused");
    require(c[0]->preset == wide && c[0]->bot_levels.at(0).size() == 6, "failed choice changed lobby");
    pick(1, 1);
    for (const char* id : {"hollow_altars_2015", "hollow_altars_classic", "hollow_altars"}) choose(id, 3);
    c[1]->send_pick(0, -1, 0, -1, -1, false, {});
    wait([&] { return notice(1, "3v3: This team already"); }, "overflow switch");
    c[2].reset();
    wait([&] { return !slot(2); }, "drop");
    require(slot(1) && slot(1)->team == 1 && slot(1)->champ == 1 && slot(1)->ready, "refusal mutated pick");
    join(4);
    join(5);
    join(2);
    wait([&] { return notice(2, "3v3: Your previous team"); }, "reconnect notice");
    require(slot(2)->team == 1 && slot(2)->champ == 2, "reconnect team or pick");
    join(6);
    wait([&] { return c[6]->state == State::Rejected; }, "seventh guest joined");
    require(c[6]->reject_reason == "3v3: Both teams are full." && !slot(6), "wrong full-lobby rejection");
    c[6].reset();
    join(7, true);
    require(c[0]->lobby.size() == 7, "spectator admission");
    c[5].reset();
    wait([&] { return !slot(5); }, "vacate one bot seat");
    starting = true;
    c[0]->send_start();
    wait([&] { return c[0]->state == State::Match; }, "start");
    std::array<int, 2> sizes{};
    for (const auto& [id, row] : c[0]->roster) ++sizes.at(row.team);
    require(sizes == std::array{3, 3}, "wrong match size after bot fill");
    std::cout << "PASS 6v6 -> 3v3, switch refusal, reconnect, full lobby, spectator, 3+3 after bot fill\n";
}

// Optional standalone check. Use a fresh, empty directory, as for the other fixtures.
void fixed_queue(std::uint16_t port) {
    require(std::filesystem::is_empty(std::filesystem::current_path()), "Choose an empty test directory");
    games::Version spec;
    spec.map = "ember_pit";
    spec.preset = "ember_pit_8";
    spec.packs = "none";
    spec.systems = 1;
    std::string id;
    require(games::create("Queue fixture", spec, id).empty() && games::activate(id).empty(), "queue fixture");
    net::ServerConfig cfg;
    cfg.own_game = id;
    cfg.version = games::active().version.id;
    cfg.port = port;
    cfg.queue_mode = cfg.loopback_only = true;
    cfg.voice_team = cfg.voice_near = cfg.voice_all = cfg.ranked = cfg.record_replays = false;
    {
        auto server = std::make_unique<net::Server>(cfg);
        std::string why;
        if (!server->start(&why, {})) throw std::runtime_error(why);
        require(cur_map().id == spec.map && mode_preset() == mode_preset_index(spec.preset), "initial map and preset");
        require(mode_team_count() == 8 && mode_rules()[MK::TeamSize] == 2, "queue needs eight teams before the first join");
    }
    require(games::activate({}).empty(), "restore test directory");
    std::cout << "PASS initial queue preset and team sizes\n";
}

int main(int argc, char** argv) try {
    require(argc == 3, "check_trios server|client|queue PORT");
    const int port = std::stoi(argv[2]);
    require(port > 0 && port < 65536 && SDL_Init(0) && enet_initialize() == 0, "port or init");
    if (std::string_view(argv[1]) == "server") serve(std::uint16_t(port));
    else if (std::string_view(argv[1]) == "client") exercise(std::uint16_t(port));
    else if (std::string_view(argv[1]) == "queue") fixed_queue(std::uint16_t(port));
    else throw std::runtime_error("unknown role");
    enet_deinitialize();
    SDL_Quit();
} catch (const std::exception& e) {
    std::cerr << "FAIL " << e.what() << '\n';
    return 1;
}
