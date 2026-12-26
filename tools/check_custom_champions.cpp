// [U-782] Run with a fresh output directory. All content and connections are local.
#include "client/custom_champions.hpp"
#include "client/net_client.hpp"
#include "game/champions/custom.hpp"
#include "game/content.hpp"
#include "net/server.hpp"

#include <enet/enet.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
using namespace em;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

void check(bool ok, const std::string& reason) {
    if (!ok) throw std::runtime_error(reason);
}

void fixture(const fs::path& path, const char* text) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path);
    out << text;
    out.close();
    check(bool(out), "could not write " + path.string());
}

void check_inheritance() {
    // A guest has not installed either of these files. The definitions
    // are validated together before the previous roster is replaced.
    reset_custom_champions();
    auto base = std::make_unique<ChampionDef>();
    auto copy = std::make_unique<ChampionDef>();
    check(parse_champion_text("name = Mentor\nhp = 725\n", *base).empty(), "parse donor");
    const std::string text = "base = Mentor\nname = Apprentice\n";
    check(!parse_champion_text(text, *copy).empty(), "missing base should fail");
    check(parse_champion_text(text, *copy, {base.get(), 1}).empty() && copy->hp == 72500 &&
          copy->name == "Apprentice" && copy->based_on == "Mentor", "base from same roster");
}

void check_dedicated(bool allow) {
    reset_custom_champions();
    net::ServerConfig cfg;
    cfg.loopback_only = cfg.practice = true;
    cfg.allow_custom_champions = allow;
    cfg.packs = "fixture";
    cfg.record_replays = false;
    cfg.port = 0;
    auto server = std::make_unique<net::Server>(cfg);
    std::string error;
    if (!server->start(&error)) throw std::runtime_error(error);
    check(champions().size() == (allow ? 2 : 1) && champions().back().name == "Extra", "dedicated policy");
    if (allow) check(champions()[0].name == "Maker", "dedicated exposed a private file");
}

void exercise(bool practice, bool guest = false) {
    reset_custom_champions();
    check(load_custom_champions({"local.champ", "copy.champ", "maker.champ"}) == 3, "offline roster");
    const auto& files = loaded_champion_files();
    check(files.size() == 3 && files[0].first == "local.champ" && files[1].first == "copy.champ" &&
          files[2].first == "maker.champ", "enabled file order");

    net::ServerConfig cfg;
    cfg.loopback_only = true;
    cfg.practice = practice;
    cfg.host_secret = 42;
    cfg.voice_team = cfg.voice_near = cfg.ranked = cfg.record_replays = false;
    cfg.port = std::uint16_t(30000 + std::random_device{}() % 25000);
    auto server = std::make_unique<net::Server>(cfg);
    std::string error;
    if (!server->start(&error, files)) throw std::runtime_error(error);
    const int maker = practice ? 2 : 0;
    auto verify = [&](int extra) {
        const auto roster = champions();
        check(int(roster.size()) == maker + 1 + extra, "wrong roster size");
        if (practice) check(roster[0].name == "Local" && roster[1].name == "Student", "private champion or derivative missing");
        check(roster[maker].name == "Maker" && roster[maker].hp == 61200, "wrong maker definition");
        if (extra) check(roster.back().name == "Extra", "wrong pack suffix");
    };
    verify(0);
    std::jthread worker([&](std::stop_token stop) { server->run(stop); });
    if (practice) {
        auto other = std::make_unique<NetClient>();
        check(other->connect("127.0.0.1", cfg.port, "Other", cfg.host_secret + 1, cfg.version), "connect second client");
        const auto start = std::chrono::steady_clock::now();
        while (std::chrono::steady_clock::now() - start < 5s && other->state == NetClient::State::Connecting) {
            other->poll(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
            std::this_thread::sleep_for(2ms);
        }
        check(other->state == NetClient::State::Rejected && other->custom_from_server < 0, "another client entered practice");
    }
    auto client = std::make_unique<NetClient>();
    check(client->connect("127.0.0.1", cfg.port, "Tester", guest ? 43 : cfg.host_secret, cfg.version), "connect");
    check(client->local_roster_prefix.empty(), "unexpected initial prefix");
    if (practice) client->local_roster_prefix = files;
    const auto start = std::chrono::steady_clock::now();
    auto wait = [&](auto done, const char* reason) {
        const auto deadline = std::chrono::steady_clock::now() + 5s;
        do {
            client->poll(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
            check(client->state != NetClient::State::Rejected, "rejected " + client->reject_reason);
            if (done()) return;
            std::this_thread::sleep_for(2ms);
        } while (std::chrono::steady_clock::now() < deadline);
        throw std::runtime_error(reason);
    };
    wait([&] { return client->state == NetClient::State::Lobby && !client->lobby.empty(); }, "joining lobby");
    check(client->is_host == !guest && client->custom_from_server == maker + 1, "wrong role or duplicated wire prefix");
    verify(0);
    auto pick = [&](int id) {
        client->send_pick(0, id, default_q(id), 0, 1, true, {});
        wait([&] {
            return std::ranges::any_of(client->lobby, [&](const auto& s) { return s.id == client->my_id && s.champ == id && s.ready; });
        }, "server did not acknowledge pick");
    };
    if (practice) {
        pick(0);
        client->send_lobby_setup(0, 0, 0, -1, -1, -1, "", "fixture", "", "");
        wait([&] { return client->lobby_packs == "fixture" && client->custom_from_server == 4; }, "pack change");
        verify(1);
    }
    pick(maker);
    check(!fs::exists("custom_champions/_server/local.champ"), "cached private champion");
    check(!fs::exists("custom_champions/_server/copy.champ"), "cached dependent of private champion");
    if (guest) check(fs::exists("custom_champions/_server/maker.champ") && !fs::exists("custom_champions/_server/aaa.champ"), "guest files");
    client->disconnect();
    check(client->local_roster_prefix.empty(), "retained private prefix");
}
}  // namespace

int main(int argc, char** argv) try {
    check(argc == 2, "usage: check_custom_champions NEW_DIRECTORY");
    check(fs::create_directories(argv[1]), "choose a new output directory");
    fs::current_path(argv[1]);
    fixture("custom_champions/local.champ", "name = Local\n");
    fixture("custom_champions/copy.champ", "base = Local\nname = Student\n");
    fixture("custom_champions/aaa.champ", "name = Maker\nhp = 999\n");
    fixture("custom_makers/champions/maker.champ", "name = Maker\nhp = 612\n");
    fixture("resourcepacks/fixture/champions_data/extra.champ", "name = Extra\n");
    check(net::dev_keep_private("local.champ"), "mark private");
    const auto share = net::dev_own_files();
    check(std::ranges::none_of(share, [](const auto& f) { return f.name == "local.champ"; }) &&
          std::ranges::any_of(share, [](const auto& f) { return f.name == "maker.champ"; }), "development share");
    check(SDL_Init(0) && enet_initialize() == 0, "SDL or ENet init");
    check_inheritance();
    check_dedicated(true);
    check_dedicated(false);
    exercise(true);
    exercise(false);
    exercise(false, true);
    enet_deinitialize();
    SDL_Quit();
    std::cout << "Custom champion checks passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "Custom champion check failed: " << e.what() << '\n';
    return 1;
}
