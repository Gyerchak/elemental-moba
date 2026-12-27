// elemental-moba — game client + server in one binary [U-01][U-04].
//   elemental_moba                         menu (practice, join, host match, host server, settings)
//   elemental_moba --server [--port N] [--tick N] [--snap-div N]   dedicated headless server [U-103]
//                  [--pick-seconds N (default 90, 0 = off)] [--unranked] [--no-matchmaking]           [U-276]
//                  [--version <name>]  own game version from versions/<name>/version.txt                  [U-95]
//   elemental_moba --autotest S --shot f.bmp [--champ i] [--start-min m] [--first-wave s] [--manual]
#include "game/match/maps.hpp"
#include "game/own_games.hpp"
#include "game/versions.hpp"
#include <SDL3/SDL.h>
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
#include <SDL3/SDL_main.h>  // [U-771] SDL starts the game there (Android: libmain.so's SDL_main; iOS: inside the app's own start)
#endif
#include <enet/enet.h>
#undef near  // (Windows headers define these words)
#undef far

#include <csignal>
#include <filesystem>
#include <cstdlib>
#include <cstring>
#include <print>
#include <string>
#include <thread>

#include "client/app.hpp"
#include "net/server.hpp"
#include "net/server_config.hpp"
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
#include "client/locale.hpp"
#endif
#if defined(SDL_PLATFORM_ANDROID)
#include <algorithm>
#include <fstream>
#include <sstream>
#include <vector>
#endif

namespace {
std::stop_source g_stop;
void on_signal(int) { g_stop.request_stop(); }

// The game data (resourcepacks/, lang/, custom_champions/) sits in the game folder. The game may be started
// from anywhere (from build/, by a desktop shortcut…) → find that folder and work from it. A settings.cfg
// left next to the executable by older versions is copied over once.
void go_to_game_folder() {
    namespace fs = std::filesystem;
    std::error_code ec;
    auto is_root = [&](const fs::path& p) { return fs::is_directory(p / "resourcepacks", ec) && fs::is_directory(p / "lang", ec); };
    const fs::path cwd = fs::current_path(ec);
    if (is_root(cwd)) return;
    const char* base = SDL_GetBasePath();
    if (!base) return;
    const fs::path exe = fs::path(base);
    for (fs::path p : {exe, exe.parent_path(), exe.parent_path().parent_path()}) {
        if (!is_root(p)) continue;
        if (!fs::exists(p / "settings.cfg", ec) && fs::exists(cwd / "settings.cfg", ec)) fs::copy_file(cwd / "settings.cfg", p / "settings.cfg", ec);
        fs::current_path(p, ec);
        return;
    }
}

#if defined(SDL_PLATFORM_ANDROID)
// [U-771] Android: the game files come in the APK's assets (install/mobile_data.py). The game reads and writes plain files in
// its folder, so they are copied into the app's own storage (the first start, and again for a new version), which then is
// the game folder. assets/files.txt = the version line, then one file per line; files.done = the list of the copy made.
// (SDL opens a relative path from that storage first, then from the assets: an old copy is removed before the new one.)
bool unpack_game_files() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const char* home = SDL_GetAndroidInternalStoragePath();
    if (!home) return false;
    fs::current_path(home, ec);
    if (ec) return false;
    std::size_t n = 0;
    void* raw = SDL_LoadFile("files.txt", &n);
    if (!raw) return false;
    const std::string want(static_cast<const char*>(raw), n);
    SDL_free(raw);
    std::ifstream done_in("files.done", std::ios::binary);
    const std::string done{std::istreambuf_iterator<char>(done_in), {}};
    done_in.close();
    if (want.empty()) return false;
    if (done == want) return true;
    const auto files = [](const std::string& list) {
        std::vector<std::string> v;
        std::istringstream in(list);
        std::string line;
        std::getline(in, line);  // (the version)
        while (std::getline(in, line))
            if (!line.empty()) v.push_back(line);
        return v;
    };
    const std::vector<std::string> now = files(want);
    if (now.empty()) return false;
    // [U-785] Once copied these are editable, including after a default is retired.
    const auto editable = [](const std::string& f) {
        return (f.starts_with("custom_champions/") && f.ends_with(".champ")) ||
               (f.starts_with("custom_maps/") && f.ends_with(".emap"));
    };
    for (const std::string& f : files(done))  // what the new version no longer has
        if (!editable(f) && std::ranges::find(now, f) == now.end()) {
            fs::remove(f, ec);
            if (ec) return false;
        }
    SDL_Log("copying %zu game files", now.size());
    std::vector<char> buf(1 << 20);
    for (const std::string& f : now) {
        const bool seed = editable(f);
        if (seed) {
            if (fs::exists(f, ec)) continue;
        } else fs::remove(f, ec);
        if (ec) return false;
        const fs::path parent = fs::path(f).parent_path();
        if (!parent.empty()) fs::create_directories(parent, ec);
        if (ec) return false;
        SDL_IOStream* from = SDL_IOFromFile(f.c_str(), "rb");
        if (!from) return SDL_Log("%s: %s", f.c_str(), SDL_GetError()), false;
        // An interrupted first copy must never be mistaken for an existing edit.
        const std::string output = seed ? f + ".installing" : f;
        std::ofstream to(output, std::ios::binary);
        for (std::size_t got; to && (got = SDL_ReadIO(from, buf.data(), buf.size())) > 0;) to.write(buf.data(), std::streamsize(got));
        const bool complete = SDL_GetIOStatus(from) == SDL_IO_STATUS_EOF;
        const bool closed = SDL_CloseIO(from);
        to.close();
        if (!complete || !closed || !to) return SDL_Log("%s: copy failed", f.c_str()), false;
        if (seed) {
            fs::rename(output, f, ec);
            if (ec) return false;
        }
    }
    // A failed or interrupted write must never mark a partial installation as complete.
    std::ofstream marker("files.done.tmp", std::ios::binary);
    marker << want;
    marker.close();
    if (!marker) return false;
    fs::rename("files.done.tmp", "files.done", ec);
    return !ec;
}
#elif defined(SDL_PLATFORM_IOS)
// [U-771] iOS: the game files are inside the app (read only; install/ios/make_ipa.sh). The game folder is the app's Documents
// (the Files app shows it: settings.cfg, replays/) with links to the app's folders of game files, made again at each start (the
// app's path changes with every update); the folders the game also writes into are copied (newer files of an update too).
bool link_game_files() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const char* docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    const char* base = SDL_GetBasePath();
    if (!docs || !base) return false;
    fs::current_path(docs, ec);
    if (ec) return false;
    for (const char* d : {"resourcepacks", "lang", "custom_emotes"}) {
        const fs::path source = fs::path(base) / d;
        if (!fs::is_directory(source, ec)) return false;
        if (fs::is_symlink(d, ec) && !fs::remove(d, ec)) return false;
        fs::create_directory_symlink(source, d, ec);
        if (ec) return false;
    }
    for (const char* d : {"custom_champions", "custom_maps", "versions"}) {
        const auto policy = std::string_view(d) == "versions" ? fs::copy_options::update_existing : fs::copy_options::skip_existing;
        fs::copy(fs::path(base) / d, d, fs::copy_options::recursive | policy, ec);
        if (ec) return false;
    }
    return true;
}
#endif
}  // namespace

int main(int argc, char** argv) {
#if defined(SDL_PLATFORM_ANDROID)
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");  // [U-771] Android Back = Esc
    const bool ready = unpack_game_files();
#elif defined(SDL_PLATFORM_IOS)
    const bool ready = link_game_files();
#endif
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    if (!ready) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Elemental MOBA", em::loc::tr("The game files could not be copied (is the phone's storage full?)").c_str(), nullptr);
        return 1;
    }
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");  // [U-771] the game is wide
#endif
    go_to_game_folder();
    if (enet_initialize() != 0) {
        std::println(stderr, "enet init failed");
        return 1;
    }
    std::atexit(enet_deinitialize);
    em::net::ServerConfig scfg;
    em::AppOptions opt;
    for (int i = 1; i < argc; ++i)  // [U-511] the server app's settings count here too; options below override them
        if (std::string_view(argv[i]) == "--server") em::net::load_server_cfg(scfg);
    bool dedicated = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&] { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--server") dedicated = true, scfg.pick_seconds = std::filesystem::exists(em::net::kServerCfgFile) ? scfg.pick_seconds : 90;  // [U-276] dedicated: lobby timer on
        else if (a == "--pick-seconds") scfg.pick_seconds = std::atoi(next().c_str());
        else if (a == "--map") scfg.map = std::max(0, em::map_index(next()));        // [U-420] e.g. --map twisted_grove
        else if (a == "--queue") scfg.queue_mode = true;                              // [U-423] matchmaking queue
        else if (a == "--queue-min") scfg.queue_min = std::max(1, std::atoi(next().c_str()));
        else if (a == "--unranked") scfg.ranked = false;            // [U-276] no MMR / LP
        else if (a == "--version") scfg.version = opt.launch.version = next();
        else if (a == "--game" || a == "--own-game") scfg.own_game = opt.launch.game = next();
        else if (a == "--own-games") opt.launch.route = em::games::Route::Menu, opt.launch.game = "@library";
        else if (a == "--play-game") opt.launch.route = em::games::Route::Practice;
        else if (a == "--no-matchmaking") scfg.matchmaking = false;
        else if (a == "--port") scfg.port = std::uint16_t(std::atoi(next().c_str()));
        else if (a == "--tick") scfg.tick_hz = std::uint32_t(std::atoi(next().c_str()));
        else if (a == "--snap-div") scfg.snap_div = std::atoi(next().c_str());
        else if (a == "--practice") scfg.practice = true;
        else if (a == "--autotest") opt.autotest_s = std::atoi(next().c_str());
        else if (a == "--shot") opt.shot = next();
        else if (a == "--lang") opt.lang = next();  // [U-508] this run only
        else if (a == "--replay") opt.replay = next();                 // [X-19]
        else if (a == "--spectate") opt.spectate = true;               // [X-20]
        else if (a == "--practice-preset") opt.practice_preset = next();
        else if (a == "--practice-map") opt.practice_map = next();     // [U-518] the map maker's test button
        else if (a == "--practice-champion") opt.practice_name = next();
        else if (a == "--practice-with") opt.practice_file = next();  // [U-510] the champion maker's test button
        else if (a == "--quality") opt.quality = std::atoi(next().c_str());  // [U-502] this run only: 0 … 3
        else if (a == "--effects") opt.effects = std::atoi(next().c_str());  // this run only: 0 none … 3 high
        else if (a == "--shots") opt.shots = std::max(1, std::atoi(next().c_str()));  // [U-446]
        else if (a == "--champ") opt.champ = std::atoi(next().c_str());
        else if (a == "--start-min") opt.start_ms = std::int64_t(std::atof(next().c_str()) * 60'000);
        else if (a == "--first-wave") opt.first_wave_ms = std::int64_t(std::atof(next().c_str()) * 1'000);
        else if (a == "--manual") opt.autoplay = false;
        else if (a == "--shot-select") opt.shot_select = true;  // autotest: picture of champion select
        else if (a == "--join") {
            const std::string hp = next();
            const auto c = hp.find(':');
            opt.join_host = hp.substr(0, c);
            if (c != std::string::npos) opt.join_port = std::uint16_t(std::atoi(hp.c_str() + c + 1));
        } else if (a == "--wait") opt.wait_players = std::atoi(next().c_str());
        else if (a == "--name") opt.name = next();
        else if (a == "--no-start") opt.starter = false;
        else if (a == "--windowed") opt.windowed = true;  // [U-207] e.g. for two screens
        else if (a == "--size") {
            opt.width = std::atoi(next().c_str());
            opt.height = std::atoi(next().c_str());
        } else {
            std::println("unknown option {}", a);
            return 2;
        }
    }
    if (dedicated) {  // [U-103] headless
        if (!scfg.own_game.empty()) {
            const auto v = opt.launch.game.empty() && scfg.version != em::kOfficialVersion ? scfg.version : opt.launch.version;
            if (const auto why = em::games::activate(scfg.own_game, v); !why.empty()) {
                std::println(stderr, "{}", why);
                return 2;
            }
            scfg.version = em::games::active().version.id;
        }
        em::net::Server s(scfg);
        std::string err;
        if (!s.start(&err)) {
            std::println(stderr, "{}", err);
            return 1;
        }
        std::signal(SIGINT, on_signal);
        std::signal(SIGTERM, on_signal);
        std::println("elemental-moba server {} on UDP {} at {} Hz (Ctrl+C to stop)", em::net::kVersion, scfg.port, scfg.tick_hz);
        std::jthread status([&](std::stop_token st) {
            std::uint64_t said = 0;  // [U-737] the lobby chat as it comes (system messages as server.cfg chat_system says)
            for (int beat = 1; !st.stop_requested() && !g_stop.stop_requested(); ++beat) {
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                for (const em::net::Server::LogLine& l : s.chat_since(said))
                    if (l.channel != em::net::Chat::System || scfg.chat_system) std::println("{}: {}", l.from, l.text);
                if (beat % 10 == 0)
                    std::println("players {}  {}  time {} s  tick load {:.1f}%", s.players.load(), s.in_match ? "in match" : "lobby",
                                 s.match_ms.load() / 1000, s.tick_load.load() * 100);
            }
        });
        s.run(g_stop.get_token());
        return 0;
    }
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {  // [U-771] (gamepads: play and the menus)
        std::println(stderr, "SDL_Init: {}", SDL_GetError());
        return 1;
    }
    int rc = 0;
    for (;;) {
        const auto id = opt.launch.game == "@library" ? std::string{} : opt.launch.game;
        if (const auto why = em::games::activate(id, opt.launch.version); !why.empty()) {
            std::println(stderr, "{}", why);
            rc = 2;
            break;
        }
        if (em::games::active().enabled()) opt.launch.version = em::games::active().version.id;
        em::App app(opt);
        rc = app.run();
        if (!app.next_game()) break;
        opt.launch = *app.next_game();
        opt.practice_preset.clear();
        opt.practice_file.clear();
        opt.practice_map.clear();
        opt.practice_name.clear();
        opt.replay.clear();
    }
    SDL_Quit();
    return rc;
}
