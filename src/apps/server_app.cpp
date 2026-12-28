#include "client/votes.hpp"
// [U-511] em_server: only the server, without the game and without joining as a player.
//   em_server                 a small window with every server setting (they are kept in server.cfg)
//   em_server --nogui         no window at all, for a machine without a screen; uses server.cfg, these options override it:
//                             --port N  --map NAME  --version NAME  --tick N  --unranked  --language CODE
// The champion maker's output (custom_champions/*.champ) is sent to every player who joins.
#include <enet/enet.h>
#undef near  // (Windows headers define these words)
#undef far

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <format>
#include <print>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

#include "client/locale.hpp"
#include "client/tool_shell.hpp"
#include "game/match/maps.hpp"
#include "game/versions.hpp"
#include "game/own_games.hpp"
#include "game/world.hpp"
#include "net/server.hpp"
#include "net/server_config.hpp"

using namespace em;
using namespace em::gfx;

namespace {
bool select_game(net::ServerConfig& c, std::string& error) {
    const auto revision = c.version == kOfficialVersion ? std::string{} : c.version;
    error = games::activate(c.own_game, revision);
    if (!error.empty()) return false;
    if (!c.own_game.empty()) c.version = games::active().version.id;
    return true;
}

void save_choices(const net::ServerConfig& c, const std::string& language) {
    net::save_server_cfg(c, language, (games::home() / net::kServerCfgFile).string());
}

std::stop_source g_stop;
void on_signal(int) { g_stop.request_stop(); }

int run_console(net::ServerConfig cfg) {
    std::string why;
    if (!select_game(cfg, why)) return std::println(stderr, "{}", why), 1;
    net::Server s(cfg);
    std::string err;
    if (!s.start(&err)) {
        std::println(stderr, "{}", err);
        return 1;
    }
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    std::println("{}", trf("Elemental MOBA server on UDP {} at {} Hz (Ctrl+C stops it)", cfg.port, cfg.tick_hz));
    std::jthread status([&](std::stop_token st) {
        std::uint64_t said = 0;  // [U-737] the chat lines printed so far (system messages as server.cfg chat_system says)
        for (int beat = 1; !st.stop_requested() && !g_stop.stop_requested(); ++beat) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            for (const net::Server::LogLine& l : s.chat_since(said))
                if (l.channel != net::Chat::System) std::println("{}: {}", l.from, l.text);
                else if (cfg.chat_system) std::println("{}: {}", tr_server(l.from), tr_server(l.text));
            if (beat % 10 == 0)
                std::println("{}", trf("players {}  {}  time {} s  tick load {:.1f}%", s.players.load(), s.in_match ? tr("in a match") : tr("lobby"),
                                       s.match_ms.load() / 1000, s.tick_load.load() * 100));
        }
    });
    s.run(g_stop.get_token());
    return 0;
}

struct Panel {
    net::ServerConfig cfg;
    std::string language;
    std::string load_min_s, load_max_s;
    std::string port_s, tick_s, snap_s, wave_s, pick_s, queue_s, start_s, accept_s;
    std::unique_ptr<net::Server> server;
    std::jthread thread;
    std::string status;
    float scroll = 0, settings_h = 0;  // ([U-737] how tall the settings were last frame: how far they scroll)
    std::vector<games::Version> versions;
    std::vector<games::Game> installed;
    std::vector<games::Version> standard;
    void set_game(std::string id, std::string version = {}) {
        cfg.own_game = std::move(id);
        const auto it = std::ranges::find(installed, cfg.own_game, &games::Game::id);
        versions = standard;
        if (it != installed.end()) {
            versions=it->versions;
            if (version.empty() || version == kOfficialVersion) version = it->default_version;
        }
        cfg.version = version.empty() ? std::string(kOfficialVersion) : version;
    }
    LogBox chat;  // [U-737] the lobby chat as this server passes it on

    void load_text() {
        load_min_s = std::to_string(cfg.load_min_s);
        load_max_s = std::to_string(cfg.load_max_s);
        port_s = std::to_string(cfg.port), tick_s = std::to_string(cfg.tick_hz), snap_s = std::to_string(cfg.snap_div);
        wave_s = std::to_string(cfg.first_wave_ms / 1000), pick_s = std::to_string(cfg.pick_seconds), queue_s = std::to_string(cfg.queue_min);
        start_s = std::to_string(cfg.start_ms / 60'000);
        accept_s = std::to_string(cfg.accept_seconds);  // [U-623]
    }
    void apply_text() {
        cfg.load_max_s = std::max(1, net::loading_seconds(load_max_s, cfg.load_max_s));
        cfg.load_min_s = std::min(net::loading_seconds(load_min_s, cfg.load_min_s), cfg.load_max_s);
        load_min_s = std::to_string(cfg.load_min_s);
        load_max_s = std::to_string(cfg.load_max_s);
        cfg.port = std::uint16_t(std::clamp(std::atoi(port_s.c_str()), 1024, 65'535));
        cfg.tick_hz = std::uint32_t(std::clamp(std::atoi(tick_s.c_str()), 16, 256));
        cfg.snap_div = std::clamp(std::atoi(snap_s.c_str()), 1, 16);
        cfg.first_wave_ms = std::int64_t(std::clamp(std::atoi(wave_s.c_str()), 0, 600)) * 1000;
        cfg.pick_seconds = std::clamp(std::atoi(pick_s.c_str()), 0, 600);
        cfg.queue_min = std::clamp(std::atoi(queue_s.c_str()), 1, 10);
        cfg.start_ms = std::int64_t(std::clamp(std::atoi(start_s.c_str()), 0, 600)) * 60'000;
        cfg.accept_seconds = std::clamp(std::atoi(accept_s.c_str()), 5, 60);  // [U-623]
    }
    void stop() {
        if (thread.joinable()) {
            thread.request_stop();
            thread.join();
        }
        server.reset();
    }
    void start() {
        apply_text();
        save_choices(cfg, language);
        stop();
        if (!select_game(cfg, status)) return;
        server = std::make_unique<net::Server>(cfg);
        std::string err;
        if (!server->start(&err)) {
            status = err;
            server.reset();
            return;
        }
        status = tr("Server running");
        thread = std::jthread([this](std::stop_token st) { server->run(st); });
    }
};

// [U-737] the lobby chat the server passes on (lobby, all and team lines; whispers stay private), its system messages shown or muted
// (shown by default here; kept in server.cfg)
void draw_chat(SDL_Renderer* r, Ui& ui, Panel& p, float x, float y, float w, float h) {
    text(r, x, y + 3, tr("Lobby chat"), {255, 220, 140}, 2);
    if (button(r, ui, x + w - 240, y, 240, 22, p.cfg.chat_system ? tr("System messages: shown") : tr("System messages: muted"), p.cfg.chat_system)) {
        p.cfg.chat_system = !p.cfg.chat_system, p.chat.scroll = 0;
        p.apply_text();
        save_choices(p.cfg, p.language);
    }
    y += 28, h -= 28;
    fill_rect(r, x, y, w, h, {10, 10, 16, 220});
    rect(r, x, y, w, h, {80, 80, 100});
    if (!p.server) {
        text(r, x + 8, y + 8, tr("The chat shows here while the server runs."), {150, 150, 170});
        return;
    }
    const std::uint64_t key = p.server->chat_lines.load() ^ (std::uint64_t(p.cfg.chat_system) << 63) ^ std::hash<std::string>{}(p.language) ^
                              std::uint64_t(reinterpret_cast<std::uintptr_t>(p.server.get()));
    if (p.chat.stale(key, w - 14)) {
        std::vector<LogBox::Line> lines;
        for (const net::Server::LogLine& l : p.server->chat_log()) {
            if (l.channel == net::Chat::System && !p.cfg.chat_system) continue;
            switch (l.channel) {
                case net::Chat::System: lines.emplace_back(std::format("{}: {}", tr_server(l.from), tr_server(l.text)), Rgba{255, 220, 120}); break;
                case net::Chat::Team: lines.emplace_back(trf("(team {}) {}: {}", l.team + 1, l.from, l.text), Rgba{140, 200, 255}); break;
                case net::Chat::All: lines.emplace_back(trf("(all) {}: {}", l.from, l.text), Rgba{255, 255, 255}); break;
                default: lines.emplace_back(std::format("{}: {}", l.from, l.text), Rgba{220, 230, 255}); break;
            }
        }
        p.chat.set(key, w - 14, lines);
    }
    p.chat.draw(r, ui, x + 2, y + 2, w - 4, h - 4);
}

void draw_panel(tool::Window& win, Panel& p) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    const float W = win.w, H = win.h;
    const float x = 24, colw = std::min(W - 48, 900.f);
    float y = 16;
    text(r, x, y, tr("Elemental MOBA server"), {255, 200, 120}, 3);
    if (button(r, ui, W - 150, 14, 126, 28, std::format("{}: {}", tr("Language"), p.language))) {
        p.language = tool::next_language(p.language);
        loc::load(p.language);
        p.apply_text();
        save_choices(p.cfg, p.language);
    }
    if (button(r, ui, W - 340, 14, 180, 28, tr("Champion maker"))) {
        std::string err;
        if (!tool::open_program("em_champion_maker", &err)) p.status = err;
    }
    y += 40;
    // ---- running or not, always on top
    const bool on = p.server != nullptr;
    fill_rect(r, x, y, colw, 100, {30, 34, 46, 255});
    rect(r, x, y, colw, 78, on ? Rgba{120, 220, 130, 255} : Rgba{110, 110, 140, 255});
    if (on) {
        text(r, x + 12, y + 10, std::format("{} {}   {} {}   {}", tr("port"), p.server->port(), tr("players"), p.server->players.load(),
                                            p.server->in_match ? tr("in a match") : tr("lobby")), {160, 240, 170}, 2);
        text(r, x + 12, y + 34, std::format("{} {} s   {} {:.0f}%", tr("match time"), p.server->match_ms.load() / 1000, tr("tick load"),
                                            p.server->tick_load.load() * 100), {200, 200, 200});
    } else {
        text(r, x + 12, y + 12, tr("The server is stopped"), {230, 200, 170}, 2);
    }
    const std::string addr = std::format("{}:{}", tool::lan_address(), p.port_s);
    text(r, x + 12, y + 56, std::format("{}: {}", tr("Your LAN address"), addr), {230, 225, 170});
    if (button(r, ui, x + 420, y + 50, 70, 22, tr("Copy"))) {
        SDL_SetClipboardText(addr.c_str());
        p.status = std::format("{} {}", tr("copied:"), addr);
    }
    if (!p.cfg.public_ip.empty()) {  // [U-537]
        const std::string pub = std::format("{}:{}", p.cfg.public_ip, p.port_s);
        text(r, x + 12, y + 76, std::format("{}: {}", tr("Your public address"), pub), {230, 225, 170});
        if (button(r, ui, x + 420, y + 72, 70, 22, tr("Copy") + " ")) {
            SDL_SetClipboardText(pub.c_str());
            p.status = std::format("{} {}", tr("copied:"), pub);
        }
    }
    if (button(r, ui, x + colw - 200, y + 10, 188, 56, on ? tr("Stop server") : tr("Start server"), on)) {
        if (on) p.stop(), p.status.clear();
        else p.start();
    }
    y += 88;
    if (!p.status.empty()) text(r, x, y, fit_text(p.status, colw), {255, 170, 130}), y += 16;
    // ---- [U-737] the lobby chat at the bottom (first: the wheel over it scrolls the chat, not the settings)
    const float chat_h = std::clamp(H * 0.3f, 150.f, 320.f), bottom = H - chat_h - 12;
    draw_chat(r, ui, p, x, bottom + 6, colw, chat_h);
    // ---- settings (they count from the next start)
    const float top = y;
    const SDL_Rect clip{0, int(top), int(W), int(bottom - top)};
    SDL_SetRenderClipRect(r, &clip);
    const bool over = hover(ui, 0, top, W, bottom - top);
    if (over) p.scroll -= ui.wheel * 36;
    p.scroll = std::clamp(p.scroll, 0.f, std::max(0.f, p.settings_h - (bottom - top)));
    const bool saved_click = ui.clicked;  // (rows scrolled out of view take no clicks: under them is the chat)
    if (!over) ui.clicked = false;
    y += 14 - p.scroll;
    auto head = [&](std::string_view t) {
        text(r, x, y + 4, t, {255, 220, 140}, 2);
        y += 28;
    };
    auto toggle = [&](std::string_view label, bool& v) {
        if (button(r, ui, x, y, colw, 24, std::format("{}: {}", label, v ? tr("ON") : tr("OFF")), v)) v = !v;
        y += 28;
    };
    auto choice = [&](std::string_view label, std::string_view value, auto&& next) {
        if (button(r, ui, x, y, colw, 24, std::format("{}: {}", label, value))) next();
        y += 28;
    };
    head(tr("Identity"));
    y += 12;
    text_field(r, ui, 1, x, y, 420, p.cfg.name, tr("Name in the server list"));
    text_field(r, ui, 2, x + 440, y, 120, p.port_s, tr("UDP port"));
    y += 42;
    text_field(r, ui, 11, x, y, 240, p.cfg.bind_ip, tr("Listen on (empty = all)"));  // [U-537]
    text_field(r, ui, 12, x + 260, y, 200, p.cfg.public_ip, tr("Public address"));
    if (button(r, ui, x + 470, y, 200, 28, tr("Find my public IP"))) {
        std::string why;
        if (const std::string ip = tool::public_address(&why); !ip.empty()) p.cfg.public_ip = ip;
        else p.status = tr(why);
    }
    y += 42;
    text_field(r, ui, 3, x, y, colw, p.cfg.motd, tr("Message of the day"));
    y += 42;
    text_field(r, ui, 10, x, y, 420, p.cfg.password, tr("Password (empty = anyone can join)"));
    y += 38;
    head(tr("Game"));
    {
        const auto it = std::ranges::find(p.installed, p.cfg.own_game, &games::Game::id);
        const auto name = it == p.installed.end() ? (p.cfg.own_game.empty() ? std::string("Elemental MOBA") : p.cfg.own_game) : it->name;
        choice(tr("OwnGames"), name, [&] {
            const auto next = it == p.installed.end() ? p.installed.begin() : std::next(it);
            p.set_game(next == p.installed.end() ? "" : next->id);
        });
    }
    {
        const auto vit=std::ranges::find(p.versions,p.cfg.version,&games::Version::id);
        const auto next=[&](bool season) {
            if (p.versions.empty()) return;
            const auto i=games::step_version(p.versions,std::size_t(vit-p.versions.begin()),1,season);
            p.cfg.version=p.versions[i].id;
        };
        choice(tr("Season"),vit==p.versions.end() ? "" : vit->season,[&]{ next(true); });
        choice(tr("Game version"),vit==p.versions.end() ? p.cfg.version : loc::version_label(*vit),[&]{ next(false); });
    }
    const int nm = int(maps().size());
    choice(tr("Map"), maps()[std::size_t(std::clamp(p.cfg.map, 0, nm - 1))].name, [&] { p.cfg.map = (std::clamp(p.cfg.map, 0, nm - 1) + 1) % nm; });
    choice(tr("Mode"), tr(kGameModeNames[std::min<int>(p.cfg.mode, int(std::size(kGameModeNames)) - 1)]), [&] { p.cfg.mode = std::uint8_t((p.cfg.mode + 1) % std::size(kGameModeNames)); });
    choice(tr("Systems"), tr(kRuleSetNames[std::min<int>(p.cfg.ruleset, int(RuleSet::Count) - 1)]), [&] { p.cfg.ruleset = std::uint8_t((p.cfg.ruleset + 1) % int(RuleSet::Count)); });
    toggle(tr("Soft level cap after 30"), p.cfg.soft_cap);
    toggle(tr("Practice rules (cheats on, bots fill the teams)"), p.cfg.practice);
    toggle(tr("Practice tools for every player (cheats, sizes, developer view)"), p.cfg.practice_tools);  // [U-571]
    head(tr("Match features (off by default)"));
    for (int i = 0; i < kFeatureCount; ++i) {
        bool f = (p.cfg.features >> i) & 1;
        const bool before = f;
        toggle(tr(kFeatureNames[i]), f);
        if (f != before) p.cfg.features = std::uint16_t(p.cfg.features ^ (1u << i));
    }
    head(tr("Players"));
    choice(tr("Bot difficulty"), tr(kBotLevelNames[int(p.cfg.bot_level)]), [&] {
        p.cfg.bot_level = BotLevel((int(p.cfg.bot_level) + 1) % int(BotLevel::Count));
    });  // [U-752]
    toggle(tr("Ban phase (draft)"), p.cfg.bans);
    toggle(tr("Voice: the team radio"), p.cfg.voice_team);  // [U-553]
    toggle(tr("Voice: near (louder the closer, both teams)"), p.cfg.voice_near);
    toggle(tr("Voice: one shared channel for everyone"), p.cfg.voice_all);
    toggle(tr("Ranked: MMR + LP after every match"), p.cfg.ranked);
    toggle(tr("Skill-based matchmaking (balanced teams)"), p.cfg.matchmaking);
    toggle(tr("Matchmaking queue: players queue for map + mode, random teams"), p.cfg.queue_mode);
    toggle(tr("Queue: everyone accepts a found match in time (like League)"), p.cfg.match_accept);  // [U-623]
    toggle(tr("Pick time over with a champion not picked: end the champion select (off: the time stops at 0, they can still pick)"), p.cfg.pick_timeout_ends);
    toggle(tr("Allow duplicate nicknames"), p.cfg.allow_duplicate_names);
    toggle(tr("Unique nicknames with registration + login"), p.cfg.registration);
    toggle(tr("Force server-only textures"), p.cfg.force_server_textures);
    toggle(tr("Own champions: their files are sent to everyone who joins"), p.cfg.allow_custom_champions);
    toggle(tr("Players' own emotes are passed on (separate from skins)"), p.cfg.allow_own_emotes);
    toggle(tr("Shared development data: players send their makers' files here and download them (lobby only)"), p.cfg.dev_share);  // [U-735]
    toggle(tr("Last-hit marker: players may see which minion their next autoattack kills"), p.cfg.last_hit_marker);  // [U-765]
    toggle(tr("People may join to watch"), p.cfg.allow_spectators);
    toggle(tr("Allow players to pause the start"), p.cfg.load_pauses);
    toggle(tr("Allow match pauses"), p.cfg.pauses);
    toggle(tr("Allow surrender"), p.cfg.surrender);
    vote_options(r, ui, x, y, 580, p.cfg.load_pause_mode, p.cfg.pause_mode, p.cfg.surrender_pct, p.cfg.surrender_enemy_yes);
    toggle(tr("Save a replay of every match (replays folder)"), p.cfg.record_replays);
    toggle(tr("Reports, match chat log and manual bans"), p.cfg.moderation);
    slider(r, ui, 9123, x, y, 580, p.cfg.replay_max_count, 0, 500, tr("Replay limit (0 unlimited)"), 0, 1000000);
    y += 30;
    slider(r, ui, 9124, x, y, 580, p.cfg.replay_max_hours, 0, 720, tr("Replay lifetime in hours (0 unlimited)"), 0, 876000);
    y += 30;
    toggle(tr("Anyone may list the stored matches and download one to watch (also phones)"), p.cfg.share_replays);  // [U-771]
    text(r, x, y + 6, tr("Allowed systems:"), {200, 200, 210});
    {
        float px = x + 170;
        for (std::uint8_t b : {net::kLinux, net::kWindows, net::kMacOS}) {
            const bool sel = p.cfg.allowed_platforms & b;
            if (button(r, ui, px, y, 120, 24, net::platform_name(b), sel)) p.cfg.allowed_platforms ^= b;
            px += 126;
        }
    }
    y += 34;
    head(tr("Numbers"));
    y += 12;
    text_field(r, ui, 4, x, y, 130, p.tick_s, tr("Tick rate (Hz)"));
    text_field(r, ui, 5, x + 150, y, 130, p.snap_s, tr("Snapshot every N ticks"));
    text_field(r, ui, 6, x + 300, y, 130, p.wave_s, tr("First wave (s)"));
    text_field(r, ui, 7, x + 450, y, 130, p.pick_s, tr("Pick timer (s, 0 = off)"));
    text_field(r, ui, 8, x + 600, y, 130, p.queue_s, tr("Queue: players"));
    y += 44;
    text_field(r, ui, 9, x, y, 130, p.start_s, tr("Sky starts at (min)"));
    text_field(r, ui, 13, x + 150, y, 130, p.accept_s, tr("Time to accept (s)"));  // [U-623]
    text_field(r, ui, 14, x + 300, y, 200, p.load_min_s, tr("Minimum loading time (s)"));
    text_field(r, ui, 15, x + 520, y, 200, p.load_max_s, tr("Loading timeout (s)"));
    y += 42;
    text(r, x, y, tr("Settings count from the next start. They are kept in server.cfg (also used by elemental_moba --server)."), {150, 150, 170});
    p.settings_h = y + 24 + p.scroll - top;  // [U-737]
    if (!over) ui.clicked = saved_click;
    SDL_SetRenderClipRect(r, nullptr);
    if (ui.enter) ui.focus = -1;
}

}  // namespace

int main(int argc, char** argv) {
    tool::go_to_game_folder();
    if (enet_initialize() != 0) {
        std::println(stderr, "enet init failed");
        return 1;
    }
    std::atexit(enet_deinitialize);
    net::ServerConfig cfg;
    cfg.pick_seconds = 90;  // a server without a host: the lobby timer is on
    std::string language = tool::language_of_game();
    net::load_server_cfg(cfg, &language);
    bool console = false;
    std::string game, revision;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&] { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--nogui") console = true;
        else if (a == "--port") cfg.port = std::uint16_t(std::atoi(next().c_str()));
        else if (a == "--bind") cfg.bind_ip = next();      // [U-537]
        else if (a == "--public") cfg.public_ip = next();
        else if (a == "--map") cfg.map = std::max(0, map_index(next()));
        else if (a == "--version") revision = next();
        else if (a == "--game" || a == "--own-game") game = next();
        else if (a == "--tick") cfg.tick_hz = std::uint32_t(std::atoi(next().c_str()));
        else if (a == "--unranked") cfg.ranked = false;
        else if (a == "--language") language = next();
        else {
            std::println("unknown option {}", a);
            return 2;
        }
    }
    if (!game.empty()) cfg.own_game = game, cfg.version = kOfficialVersion;
    if (!revision.empty()) cfg.version = revision;
    loc::load(language);
    if (console) return run_console(cfg);
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::println(stderr, "SDL_Init: {}", SDL_GetError());
        return 1;
    }
    int rc = 0;
    {
        tool::Window win;
        if (!win.open("Elemental MOBA server", 960, 780)) rc = 1;
        else {
            Panel p;
            p.cfg = cfg, p.language = language;
            p.installed = games::list();
            p.standard = games::catalog("versions",true);
            p.set_game(cfg.own_game, cfg.version);
            p.load_text();
            while (win.begin()) {
                draw_panel(win, p);
                win.end();
            }
            p.stop();
            p.apply_text();
            save_choices(p.cfg, p.language);
        }
    }
    SDL_Quit();
    return rc;
}
