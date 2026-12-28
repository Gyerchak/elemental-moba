// [U-95..U-103][U-207][U-214][U-233] App core: window + renderer, the main loop, the screen switch.
// The screens themselves are in client/screens/*.cpp.
#include "game/versions.hpp"
#include "game/packs.hpp"
#include "client/app.hpp"
#include "client/frame_profile.hpp"
#include "client/frame_pacing.hpp"
#include "apps/makers.hpp"
#include "client/tool_shell.hpp"
#include <fstream>
#include <cstdlib>
#include <filesystem>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <format>
#include <random>
#include <ranges>
#include <cstdio>
#include "game/match/map_file.hpp"
#include "game/match/maps.hpp"

#include "client/custom_champions.hpp"
#include "client/locale.hpp"

namespace em {

using namespace gfx;

App::App(AppOptions o) : opt_(std::move(o)) {
    set_.load();  // settings.cfg next to where the game starts [U-99]
    if (const auto& game = games::active(); game.enabled()) {
        set_.version = game.version.id;
        set_.ruleset = game.version.systems;
        if ((set_.resource_pack.empty() || set_.resource_pack == "default") && game.version.packs != "none")
            set_.resource_pack = game.version.packs;
    }
    if (!games::active().enabled() && !opt_.launch.version.empty()) set_.version=opt_.launch.version;
    if (set_.player_secret == 0) {  // [U-592] made once on this computer; kept even when this run does not save other settings
        std::random_device rd;
        while (set_.player_secret == 0) set_.player_secret = (std::uint64_t(rd()) << 32) ^ rd();
        if (!SDL_getenv("EM_NO_SECRET_SAVE")) {
            const bool hold = set_.hold_saves;
            set_.hold_saves = false;
            set_.save();
            set_.hold_saves = hold;
        }
    }
    if (!opt_.name.empty()) set_.name = opt_.name;
    // [U-508] those options really are for this run only: the exit used to save them over the player's own choice
    set_.hold_saves = opt_.autotest_s > 0 || opt_.quality >= 0 || opt_.effects >= 0 || !opt_.lang.empty();
    if (!opt_.lang.empty()) set_.language = opt_.lang;
    if (const char* a = SDL_getenv("EM_ACCOUNT")) {  // [U-103] (a test: "<password>[,register][,forget]" = the account row, for the next join)
        const std::string v = a;
        acct_pass_ = v.substr(0, v.find(',')), acct_register_ = v.find(",register") != std::string::npos, acct_remember_ = v.find(",forget") == std::string::npos;
    }
    if (SDL_getenv("EM_SETTINGS_SAVE")) set_.hold_saves = false;  // [U-103] (a test of what a run keeps: it may write settings.cfg)
    if (SDL_getenv("EM_WASD")) set_.use_wasd(true), set_.hold_saves = true;
    if (SDL_getenv("EM_FACE_REPLAY")) set_.face_on = true, set_.hold_saves = true;  // [U-704] (a test: the face and hands from a recording; never saved)
    if (SDL_getenv("EM_VOICE_KEYS_WAV")) set_.voice_keys_on = true, set_.hold_saves = true;  // [U-705] (a test: a sound file instead of the microphone)
    if (opt_.quality >= 0) set_.render_quality = std::min(opt_.quality, 3);  // [U-502]
    if (opt_.effects >= 0) set_.apply_fx_preset(std::min(opt_.effects, 4));
    load_custom_maps();  // [U-775] resolve when.map before applying the selected version
    if (games::active().enabled()) set_.map = std::max(0, map_index(games::active().version.map));
    if (!apply_version(set_.version).empty()) set_.version = kOfficialVersion;  // [U-95] own version (bad file → official)
    locale_version_ = current_version();
    loc::load(set_.language);  // [U-239] include inherited language overrides
    if (!opt_.practice_file.empty() && std::ranges::find(set_.custom_champions, opt_.practice_file) == set_.custom_champions.end())
        set_.custom_champions.push_back(opt_.practice_file);  // [U-510] the champion maker's test run (saved too, so it stays on)
    practice_with_ = opt_.practice_file;  // [U-707]
    collection_packs_ = default_lobby_packs();
    load_custom_champions(set_.custom_champions);  // [U-210] before any match — AFTER the version (they copy its numbers)
    // [U-214][U-496][U-501] VULKAN ONLY: SDL's GPU renderer locked to the Vulkan driver (it also runs our SPIR-V shaders)
    const SDL_WindowFlags base = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#if !defined(__APPLE__)
    SDL_SetHint(SDL_HINT_GPU_DRIVER, "vulkan");
#endif  // ([U-524] macOS has no Vulkan of its own: SDL's GPU renderer runs on Metal there, without our SPIR-V post effects)
    win_ = SDL_CreateWindow(games::active().enabled() ? games::active().game.name.c_str() : "elemental-moba", opt_.width, opt_.height, base);
    if (win_) ren_ = SDL_CreateRenderer(win_, "gpu");
    if (ren_) {  // (never anything else than Vulkan under it)
        auto* dev = static_cast<SDL_GPUDevice*>(SDL_GetPointerProperty(SDL_GetRendererProperties(ren_), SDL_PROP_RENDERER_GPU_DEVICE_POINTER, nullptr));
#if defined(__APPLE__)
        (void)dev;
#else
        if (!dev || std::string_view(SDL_GetGPUDeviceDriver(dev)) != "vulkan") {
            SDL_DestroyRenderer(ren_);
            ren_ = nullptr;
            SDL_SetError("the GPU driver is not Vulkan");
        }
#endif
    }
    if (!ren_) {  // [U-496] Vulkan ONLY (no fallback renderer): say why and stop
        const std::string why = std::format("Elemental MOBA needs Vulkan (a Vulkan driver for your GPU).\n\nSDL: {}", SDL_GetError());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Elemental MOBA — no Vulkan", why.c_str(), win_);
        SDL_Log("%s", why.c_str());
        std::exit(1);
    }
    renderer_name_ = "Vulkan";
    SDL_SetRenderVSync(ren_, set_.vsync && !SDL_getenv("EM_NO_VSYNC") ? 1 : 0);  // (EM_NO_VSYNC: a test with the display asleep — a v-synced present never returns then)
    SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_BLEND);
    gfx::init_text(ren_);  // [U-250] font text
    SDL_StopTextInput(win_);  // only on while typing: with an IME (Wayland) letters would never reach the game
    res_.init(ren_, set_.resource_pack);
    // Start the full-size menu painting before opening the audio device.
    // The usual texture lookup still performs the upload on this thread.
    res_.load_async(true);
    (void)res_.texture("screens/menu.png");
    if (!set_.phone_layout) (void)res_.texture("screens/stage.png");
    res_.load_async(false);
    set_item_icon_source([this](int i) { const ItemDef& d = kItems[std::size_t(i)]; return res_.item_icon(d.icon.empty() ? d.name : d.icon); });  // [U-257] ([U-656] or the picture of its other version)
    gfx::set_icon_source([this](const std::string& rel) { return res_.file(rel); });  // [U-626] stat icons in text
    audio_.init();
    audio_.set_volumes(set_);
    view_ = std::make_unique<GameView>(ren_, set_, res_, audio_);
    apply_window();
    std::random_device rd;
    secret_ = (std::uint64_t(rd()) << 32 | rd()) | 1;
}

App::~App() {
    set_.save();
    net_.disconnect();
    stop_server();
    view_.reset();
    if (next_game_) {
        reset_custom_champions();
        set_pack_data({});
        set_server_rules({});
        set_mode_preset(0, 0);
        set_match_ruleset(0);
        set_map(0);
    }
    res_.release_images();
    gfx::release_text();
    SDL_DestroyRenderer(ren_);
    SDL_DestroyWindow(win_);
}

// [U-207][U-233] true fullscreen (exclusive), borderless, or a window; the mouse stays inside by default;
// in a fullscreen match the keyboard is grabbed too, so desktop shortcuts don't fire while playing.
void App::apply_window() {
    if (opt_.windowed || set_.window == WindowMode::Windowed) {
        SDL_SetWindowFullscreen(win_, false);
        SDL_SetWindowBordered(win_, true);
    } else if (set_.window == WindowMode::Borderless) {
        SDL_SetWindowFullscreenMode(win_, nullptr);  // desktop-sized, no mode change
        SDL_SetWindowFullscreen(win_, true);
    } else {
        const SDL_DisplayMode* dm = SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(win_));
        if (dm) SDL_SetWindowFullscreenMode(win_, dm);  // exclusive fullscreen
        SDL_SetWindowFullscreen(win_, true);
    }
    const bool in_match = screen_ == Screen::Game || screen_ == Screen::Loading;
    SDL_SetWindowMouseGrab(win_, set_.confine_mouse && !opt_.windowed);
    SDL_SetWindowKeyboardGrab(win_, in_match && set_.window != WindowMode::Windowed && !opt_.windowed);
}

bool App::start_server(net::ServerConfig cfg, std::string* err) {
    stop_server();
    if (games::active().enabled()) cfg.own_game = games::active().game.id;
    if (cfg.practice && !practice_with_.empty() && practice_champ() < 0) {
        if (err) *err = trf("Could not load {}: {}", practice_with_, tr("The champion did not join the roster."));
        practice_with_.clear();
        return false;
    }
    if (cfg.practice) cfg.bot_level = BotLevel(std::clamp(set_.bot_level, 0, int(BotLevel::Count) - 1));  // [U-752] the bots' level chosen last
    cfg.load_pauses = set_.load_pauses;
    cfg.load_pause_mode = set_.load_pause_mode;
    cfg.pause_mode = set_.pause_mode;
    cfg.surrender_pct = set_.surrender_pct;
    cfg.surrender_enemy_yes = set_.surrender_enemy_yes;
    if (!cfg.practice && cfg.replay_file.empty()) {
        cfg.moderation = set_.host_moderation;
        cfg.replay_max_count = set_.replay_max_count;
        cfg.replay_max_hours = set_.replay_max_hours;
    }
    cfg.load_max_s = set_.load_max_s;
    cfg.load_min_s = set_.load_min_s;  // [U-786] practice, hosting and local replays share this server path
    server_ = std::make_unique<net::Server>(cfg);
    if (!server_->start(err, loaded_champion_files())) {
        practice_with_.clear();
        server_.reset();
        net_.reload_own_champions = true;
        return false;
    }
    server_thread_ = std::jthread([s = server_.get()](std::stop_token st) { s->run(st); });
    return true;
}

void App::stop_server() {
    if (server_thread_.joinable()) {
        server_thread_.request_stop();
        server_thread_.join();
    }
    const bool archive = server_ && server_->archived_match();
    server_.reset();
    if (archive) {
        set_pack_data({});
        load_custom_maps();
        (void)apply_version(set_.version);
        load_custom_champions(set_.custom_champions);
    }
    if (lesson_page_ >= 0) {  // [U-753] restore the normal map after the local world stops
        lesson_page_ = -1;
        set_map(set_.map);
    }
}

// [U-707] the champion of the maker's test file (−1: none, or it did not load)
int App::practice_champ() const {
    if (practice_with_.empty()) return -1;
    const auto& own = loaded_champion_files();
    for (std::size_t i = 0; i < own.size() && i < champions().size(); ++i)
        if (own[i].first == practice_with_) return int(i);
    return -1;
}

void App::connect_local(std::uint16_t port) {
    net_.spectator = replay_starting_ || watch_next_;  // [X-19] a replay / [U-584] only watching (the bots of a practice, my hosted match)
    if (view_ && !replay_starting_) view_->replay_total_ms = 0;  // (a live match: no replay time line)
    replay_starting_ = watch_next_ = false;
    set_.connected_to.clear();
    net_.connect("127.0.0.1", port, set_.name, secret_, server_ && server_->archived_match() ? current_version() : set_.version, set_.skins_wanted());
    ready_ = false;
    pick_champ_ = opt_.autotest_s ? opt_.champ : -1;
    new_lobby();
    if (server_ && server_->uses_local_roster()) {
        net_.local_roster_prefix = server_->archived_match() ? server_->archived_roster() : loaded_champion_files();
        // [U-782] Wait for the player's lobby slot before actually sending
        // the pick. The first server update can clear a preview-only index.
        if (const int pc = practice_champ(); pc >= 0 && !net_.spectator)
            pending_practice_name_ = champions()[std::size_t(pc)].name;
    }
    practice_with_.clear();
    go(Screen::ChampSelect);
}

// [X-19] a replay runs on its own small server here; I am its viewer
void App::start_replay(const std::string& file) {
    last_replay_ = file;
    net::ServerConfig c;
    c.version = set_.version;
    c.port = std::uint16_t(7790 + std::random_device{}() % 200);
    c.loopback_only = true;
    c.replay_file = file;
    c.host_secret = secret_;  // [U-782] reuse enabled private champions when replaying a local match
    c.ranked = false;
    c.record_replays = false;
    std::string err;
    if (!start_server(c, &err)) {
        status_ = tr(err);
        return;
    }
    net_.spectator = true;
    replay_starting_ = true;
    if (view_) {
        view_->replay_total_ms = server_->replay_total_ms();
        view_->read_report_markers(file);
    }
    connect_local(c.port);
}

void App::connect_to(const std::string& address_in) {
    // [U-422] an invite link "em-join://host:port" works like a plain address
    const std::string address = address_in.starts_with("em-join://") ? address_in.substr(10) : address_in;
    const auto c = address.rfind(':');
    const std::string host = c == std::string::npos ? address : address.substr(0, c);
    const int port = c == std::string::npos ? net::kDefaultPort : std::atoi(address.c_str() + c + 1);
    last_address_ = address_in;  // [U-374]
    net_.spectator = watch_next_ || opt_.spectate;  // [X-20]
    watch_next_ = false;
    if (view_) view_->replay_total_ms = 0;  // [U-584] a live match
    set_.connected_to = address;  // [fin-ui][U-98] the server's own skin mode
    prepare_account(std::format("{}:{}", host, std::clamp(port, 1, 65'535)));  // [U-103] my account there (registration servers)
    net_.connect(host, std::uint16_t(std::clamp(port, 1, 65'535)), set_.name, set_.player_secret, set_.version, set_.skins_wanted());  // [U-592] (was 0: anyone with my nickname was me)
    pick_champ_ = -1;
    ready_ = false;
    new_lobby();
    go(Screen::ChampSelect);
}

// [U-636] champion select starts clean: the last lobby's ban choice (it stayed marked, the Ban button ready), the open loadout overlay
// and the scroll positions stayed
void App::new_lobby() {
    pending_practice_name_.clear();
    search_.clear();
    filter_role_ = filter_element_ = -1;
    filter_avatar_ = 0;
    filter_non_mage_ = filter_fav_ = false;
    ban_pick_ = -1, show_loadout_ = false, grid_scroll_ = pick_scroll_ = 0, stage_hover_ = stage_champ_ = -1;
    lobby_tab_ = 0, lobby_tab_auto_ = true, lobby_setup_scroll_ = 0;  // [U-698]
}

// [fin-ui] (a test: EM_SCREEN_TOUR=<prefix> with EM_NO_VSYNC=1 and `--autotest 0`-less menu start: goes through the menu, Options (every page,
//  each scrolled to its end too), Multiplayer, the champion list (a bender, an Avatar, a non-bender with its stance tabs), the history, the
//  help (both tabs), the setups (every tab), own champions and the item list; a picture of each as <prefix>_<n>_<name>.bmp, then quits.
//  It changes nothing that is saved.)
void App::screen_tour() {
    struct Step { std::string name; std::function<void()> set; bool scroll_end = false; };
    static std::vector<Step> steps;
    static int idx = -1, wait = 40;
    static const char* prefix = SDL_getenv("EM_SCREEN_TOUR");
    if (steps.empty()) {
        int non_bender = 0, avatar = 0;
        for (int i = 0; i < int(champions().size()); ++i) {
            const ChampionDef& c = champions()[std::size_t(i)];
            if (c.element == Element::None && !c.avatar && !non_bender) non_bender = i;
            if (c.avatar && !avatar) avatar = i;
        }
        steps.push_back({"menu", [this] { go(Screen::Menu); }});
        for (int p = 0; p < 10; ++p) {
            steps.push_back({std::format("options{}", p), [this, p] { back_ = Screen::Menu, go(Screen::Options), options_page_ = p, options_scroll_ = 0; }});
            steps.push_back({std::format("options{}_end", p), [this, p] { options_page_ = p; }, true});
        }
        steps.push_back({"multiplayer", [this] { back_ = Screen::Menu, go(Screen::Multiplayer), selected_server_ = 0; }});
        steps.push_back({"champ0", [this] { back_ = Screen::Menu, go(Screen::ChampionInfo), info_champ_ = 0, info_tab_ = 0; }});
        steps.push_back({"champ_avatar", [this, avatar] { info_champ_ = avatar, info_tab_ = 0; }});
        for (int t = 0; t < 5; ++t) steps.push_back({std::format("champ_none_tab{}", t), [this, non_bender, t] { info_champ_ = non_bender, info_tab_ = t; }});
        steps.push_back({"history", [this] { back_ = Screen::Menu, history_loaded_ = false, go(Screen::Replays); }});
        for (int t = 0; t < 2; ++t) {
            steps.push_back({std::format("help{}", t), [this, t] { back_ = Screen::Menu, go(Screen::Interactions), interactions_tab_ = t, interactions_scroll_ = 0; }});
            steps.push_back({std::format("help{}_end", t), [this, t] { interactions_tab_ = t, interactions_scroll_ = 1e6f; }});
        }
        for (int t = 0; t < 6; ++t)
            steps.push_back({std::format("setups{}", t), [this, t] {
                if (set_.setups.empty()) {  // (only in memory: a tour holds its saves)
                    Loadout lo;
                    lo.keystone = 0, lo.tree = 0, lo.nodes = {0, 1, 0}, lo.runes = {0, 1, 2}, lo.classic[0] = {3, 3, 3, 0, 0}, lo.quints = {0, 2, -1};
                    set_.setups.push_back({"Test", lo});
                }
                back_ = Screen::Menu, go(Screen::Setups), setup_tab_ = t, setup_selected_ = 0;
            }});
        steps.push_back({"own_champions", [this] { back_ = Screen::Menu, go(Screen::CustomChampions); }});
        steps.push_back({"own_maps", [this] { back_ = Screen::Menu, go(Screen::CustomMaps); }});
        steps.push_back({"items", [this] { back_ = Screen::Menu, go(Screen::Items); }});
    }
    if (!prefix || --wait > 0) return;
    if (idx >= 0) {
        if (SDL_Surface* s = SDL_RenderReadPixels(ren_, nullptr)) {
            SDL_SaveBMP(s, std::format("{}_{:02}_{}.bmp", prefix, idx, steps[std::size_t(idx)].name).c_str());
            SDL_DestroySurface(s);
        }
    }
    if (++idx >= int(steps.size())) {
        quit_ = true;
        return;
    }
    steps[std::size_t(idx)].set();
    if (steps[std::size_t(idx)].scroll_end) options_scroll_ = 1e6f;
    wait = 14;
}

void App::go(Screen s) {
    const auto previous = screen_;
    if (s == Screen::Loading) loading_player_ = 0, loading_part_ = -1, loading_scroll_ = 0;
    // [U-787] Hosting and replay lists borrow back_. Restore the parent
    // when returning from either, including Direct connect on phone home.
    if (s == Screen::Multiplayer) back_ = Screen::Menu;
    if (s == Screen::ServerEdit) {
        if (previous != Screen::ServerReplays) server_edit_origin_ = previous;
        back_ = server_edit_origin_;
    }
    if (s == Screen::CustomChampions) custom_scan_t_ = -10;
    if (s == Screen::CustomMaps && !server_ && (net_.state == NetClient::State::Idle || net_.state == NetClient::State::Disconnected)) {
        load_custom_maps();
        custom_maps_scroll_ = 0;
    }
    reset_all_armed_ = 0;
    if (s == Screen::Menu) menu_version_.clear(), choosing_version_ = false;  // [U-744] refresh after switching or editing a version
    if (s != Screen::ChampSelect) pending_practice_name_.clear();
    if (s == Screen::ChampionInfo) info_query_.clear(), info_scroll_ = 0;
    screen_ = s;
    ui_.focus = -1;
    bind_wait_ = pad_bind_wait_ = -1;
    apply_window();
    // music: menu / match [U-197]
    if (s == Screen::ChampSelect && previous != s) {
        voiced_pick_ = voiced_ban_ = preview_take_ = -1;
        if (const auto* selection = res_.music("champ_select")) audio_.play_music(selection);
    }
    if (s == Screen::Game) {
        audio_.play_music(res_.music("match"));
        if (games::active().enabled() && previous == Screen::Loading) audio_.play(res_.sound("world/intro"), SoundCat::Voice);
    }
    else if (s != Screen::PostGame && s != Screen::Loading &&
             (previous == Screen::PostGame || previous == Screen::Game || s == Screen::Menu))
        audio_.play_music(res_.music("menu"));
    if (s != Screen::Game) audio_.ambience(nullptr);
}

int App::run() {
    using clock = std::chrono::steady_clock;
    const auto t0 = clock::now();
    audio_.play_music(res_.music("menu"));
    if (opt_.launch.game == "@library") open_games();
    else if (!opt_.replay.empty()) start_replay(opt_.replay);  // [X-19]
    else if (opt_.autotest_s > 0 && SDL_getenv("EM_TUTORIAL")) start_practice(false, true);  // [U-753] guided lobby / lane screenshots
    else if (opt_.autotest_s > 0 && !opt_.join_host.empty()) {  // automated client against a running server
        connect_to(std::format("{}:{}", opt_.join_host, opt_.join_port));
    } else if (opt_.autotest_s > 0) {  // automated practice run [U-100]
        net::ServerConfig c;
        c.version = set_.version;  // [U-95]
        c.port = std::uint16_t(7790 + std::random_device{}() % 200);
        c.practice = true;
        c.loopback_only = true;
        c.host_secret = secret_;
        c.start_ms = opt_.start_ms;
        c.first_wave_ms = opt_.first_wave_ms;
        c.players_are_bots = opt_.autoplay;
        if (!opt_.practice_map.empty() && map_index(opt_.practice_map) >= 0) c.map = map_index(opt_.practice_map);  // [U-518] (tests)
        if (const char* rs = std::getenv("EM_RULESET")) c.ruleset = std::uint8_t(std::atoi(rs));      // [U-657] (tests: 2 = Dota-like)
        c.features = default_features(c.map, c.ruleset);                                              // [U-695]
        if (const char* fe = std::getenv("EM_FEATURES")) c.features = std::uint16_t(std::atoi(fe));    // [U-657] (tests: Feature bits)
        if (const char* pr = std::getenv("EM_PRESET"); pr && mode_preset_index(pr) > 0) {  // [U-699] (tests: a mode preset by id, on its map)
            c.preset = std::uint8_t(mode_preset_index(pr));
            if (const int pm = map_index(mode_presets()[c.preset].map); pm >= 0 && opt_.practice_map.empty()) c.map = pm;
        }
        if (const char* pk = std::getenv("EM_PACKS")) c.packs = pk;                                    // [U-698] (tests: the lobby's packs)
        std::string err;
        if (!start_server(c, &err)) {
            SDL_Log("server: %s", err.c_str());
            return 1;
        }
        watch_next_ = opt_.spectate;  // [U-584] --spectate: only watch the bots
        connect_local(c.port);
    }
    if (opt_.launch.route != games::Route::Menu && !opt_.autotest_s && opt_.replay.empty()) open_build(opt_.launch);
    else if (!opt_.practice_preset.empty() && opt_.autotest_s == 0 && opt_.replay.empty()) {
        if (mode_preset_index(opt_.practice_preset) <= 0) return SDL_Log("Unknown practice preset"), 1;
        start_practice(false, false, opt_.practice_preset);
    } else if ((!opt_.practice_file.empty() || !opt_.practice_map.empty() || !opt_.practice_name.empty()) && opt_.autotest_s == 0 && opt_.replay.empty()) {  // [U-510][U-518] straight into practice
        net::ServerConfig c;
        c.version = set_.version;
        c.port = std::uint16_t(7790 + std::random_device{}() % 200);
        c.practice = true;
        c.ruleset = std::uint8_t(set_.ruleset);
        c.map = !opt_.practice_map.empty() && map_index(opt_.practice_map) >= 0 ? map_index(opt_.practice_map) : std::clamp(set_.map, 0, int(maps().size()) - 1);
        c.features = default_features(c.map, c.ruleset);  // ([U-695])
        c.loopback_only = true;
        c.host_secret = secret_;
        std::string err;
        if (start_server(c, &err)) connect_local(c.port);
        else status_ = err;
    }
    if (server_ && !net_.spectator && opt_.replay.empty() && !opt_.practice_name.empty()) pending_practice_name_ = opt_.practice_name;
    if (const char* m = SDL_getenv("EM_OPEN_MAKER")) open_maker_ = std::atoi(m);  // (to check a maker inside the window without a person; with EM_TOOL_SHOT)
    FrameProfile frame_profile;
    FramePacer pacer;
    const bool uncapped_test = SDL_getenv("EM_NO_VSYNC") != nullptr;
    auto frame_start = clock::now();
    double refresh = 0;
    bool menu_was = false, focus_lost = false;
    while (!quit_) {
        apply_ui_scale();  // [U-771]
        if (open_maker_) run_maker();  // [U-529]
        ui_.clicked = ui_.rclicked = ui_.backspace = ui_.enter = false;
        ui_.wheel = 0;
        ui_.last_targets.swap(ui_.targets), ui_.targets.clear();  // [U-771] (where the gamepad's focus can go: last frame's buttons)
        if (SDL_getenv("EM_PAD")) pad_test();
        if (SDL_getenv("EM_TOUCH")) touch_test();
        {  // [U-771] the touch layer reads the fingers in a match: SDL's own mouse from the first finger is off there
            const bool layer = screen_ == Screen::Game && !ingame_menu_ && view_ && view_->touch_on();
            if (layer != touch_layer_) touch_layer_ = layer, SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, layer ? "0" : "1");
        }
        ui_.typed.clear();
        ui_.copy = false;
        if (ingame_menu_ != menu_was) ui_.focus = -1, menu_was = ingame_menu_;  // [U-745] (a field of the in-game menu keeps no keys in the match)
        // [U-654] (a test without a person: EM_KEYS="<s>:<key>[@x,y];…" presses each key that many seconds into the match, the
        // mouse moved to x,y (window pixels) first; key = an SDL key name after "Ctrl+" / "Shift+" if wanted, or "click" / "rclick")
        if (const char* keys = SDL_getenv("EM_KEYS"); keys && screen_ == Screen::Game && match_start_s_ >= 0) {
            static std::size_t pressed = 0;
            std::size_t i = 0;
            for (const auto part : std::views::split(std::string_view(keys), ';')) {
                if (i++ < pressed) continue;
                float at = 0, kx = -1, ky = -1;
                char name[32] = {};
                if (std::sscanf(std::string(part.begin(), part.end()).c_str(), "%f:%31[^@]@%f,%f", &at, name, &kx, &ky) < 2 || now_s_ - match_start_s_ < at) break;
                ++pressed;
                SDL_Event ev{};
                if (kx >= 0) {
                    ev.type = SDL_EVENT_MOUSE_MOTION, ev.motion.windowID = SDL_GetWindowID(win_), ev.motion.x = kx, ev.motion.y = ky;
                    SDL_PushEvent(&ev);
                }
                std::string_view k = name;
                if (k.starts_with("text:")) {  // [U-745] (typed letters, as a keyboard's text: "text:boots")
                    ui_.typed += k.substr(5);
                    continue;
                }
                // [U-333] "hold:<key or click>" only presses it, "release:<…>" only lets it go, "move" only moves the mouse; Ctrl+ / Shift+
                // in front: that key really goes down before it and up after it (key events, like a keyboard; no faked modifier state)
                const bool only_down = k.starts_with("hold:"), only_up = k.starts_with("release:");
                k.remove_prefix(only_down ? 5 : only_up ? 8 : 0);
                SDL_Keymod mod = SDL_KMOD_NONE;
                std::vector<SDL_Scancode> mods;
                for (bool more = true; more;) {
                    more = k.starts_with("Ctrl+") || k.starts_with("Shift+");
                    if (k.starts_with("Ctrl+")) k.remove_prefix(5), mod |= SDL_KMOD_LCTRL, mods.push_back(SDL_SCANCODE_LCTRL);
                    if (k.starts_with("Shift+")) k.remove_prefix(6), mod |= SDL_KMOD_LSHIFT, mods.push_back(SDL_SCANCODE_LSHIFT);
                }
                const auto key_event = [&](SDL_Scancode sc, bool down, SDL_Keymod m) {
                    SDL_Event kv{};
                    kv.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP, kv.key.windowID = SDL_GetWindowID(win_);
                    kv.key.scancode = sc, kv.key.key = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false), kv.key.down = down, kv.key.mod = m;
                    SDL_PushEvent(&kv);
                };
                for (const SDL_Scancode m : mods) key_event(m, true, mod);
                for (const bool down : {true, false}) {
                    if (k == "move" || (down && only_up) || (!down && only_down)) continue;
                    ev = {};
                    if (k == "click" || k == "rclick") {
                        ev.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP, ev.button.windowID = SDL_GetWindowID(win_);
                        ev.button.button = k == "click" ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT, ev.button.down = down, ev.button.x = ui_.mx, ev.button.y = ui_.my;
                        if (kx >= 0) ev.button.x = kx, ev.button.y = ky;
                        SDL_PushEvent(&ev);
                    } else {
                        key_event(SDL_GetScancodeFromName(std::string(k).c_str()), down, mod);
                    }
                }
                for (const SDL_Scancode m : mods) key_event(m, false, SDL_KMOD_NONE);
            }
        }
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED || e.type == SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED ||
                e.type == SDL_EVENT_WINDOW_RESTORED || e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN || e.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN)
                refresh = 0;
            if (ren_) SDL_ConvertEventToRenderCoordinates(ren_, &e);  // [U-389] mouse in render pixels (HiDPI / scaled screens)
#if defined(SDL_PLATFORM_ANDROID)
            if ((e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) && e.key.scancode == SDL_SCANCODE_AC_BACK)  // [U-771]
                e.key.scancode = SDL_SCANCODE_ESCAPE, e.key.key = SDLK_ESCAPE;  // the phone's Back button = Esc
#endif
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
            if (e.type == SDL_EVENT_WILL_ENTER_BACKGROUND) set_.save();  // [U-771] a phone may end a game in the background unasked
#endif
            // [U-771] Releases while another window or the OS owns input may never reach the match.
            if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST || e.type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
                focus_lost = true;
                if (view_ && screen_ == Screen::Game) view_->release_controls(&net_);
            }
            if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED || e.type == SDL_EVENT_DID_ENTER_FOREGROUND) focus_lost = false;
            if (focus_lost && ((e.type >= SDL_EVENT_GAMEPAD_AXIS_MOTION && e.type <= SDL_EVENT_GAMEPAD_BUTTON_UP) ||
                               (e.type >= SDL_EVENT_FINGER_DOWN && e.type <= SDL_EVENT_FINGER_CANCELED))) continue;
            const bool game_input = screen_ == Screen::Game && !ingame_menu_;
            // [U-745] a text field of the match has the keys (the shop's search; it was dead: every key went to the game, letters cast
            // skills): they type into it, nothing else
            const bool ui_typing = game_input && ui_.focus >= 0 && (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_TEXT_INPUT);
            if (e.type == SDL_EVENT_GAMEPAD_ADDED) SDL_OpenGamepad(e.gdevice.which);  // [U-771] (SDL tells of the ones there at the start too)
            if ((e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP || e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) && (!game_input || pad_bind_wait_ >= 0)) {
                pad_menu(e);
                continue;
            }
            if (view_ && (e.type == SDL_EVENT_KEY_UP || (e.type == SDL_EVENT_KEY_DOWN && game_input && !ui_typing && !view_->wants_text())))
                view_->note_key(e.key.scancode, e.key.down);
            if (view_ && e.type == SDL_EVENT_WINDOW_FOCUS_LOST) view_->note_key(SDL_SCANCODE_UNKNOWN, false);
            if (e.type == SDL_EVENT_MOUSE_WHEEL) ui_.wheel += e.wheel.y;  // scroll lists [U-250]
            if (e.type == SDL_EVENT_QUIT) quit_ = true;
            // [U-771] a finger (SDL's mouse from it, which = SDL_TOUCH_MOUSEID): dragged it scrolls the list under it, it clicks only when
            // lifted where it went down (a drag that began on a button does not press it)
            const bool finger = (e.type == SDL_EVENT_MOUSE_MOTION && e.motion.which == SDL_TOUCH_MOUSEID) ||
                                ((e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) && e.button.which == SDL_TOUCH_MOUSEID);
            if (e.type == SDL_EVENT_MOUSE_MOTION) {
                if (std::abs(e.motion.x - ui_.mx) + std::abs(e.motion.y - ui_.my) > 3) ui_.pad_ring = false;  // [U-771] (not the pad's own warp)
                ui_.mx = e.motion.x;
                ui_.my = e.motion.y;
                if (finger && ui_.down && (finger_drag_ || std::hypot(e.motion.x - finger_x_, e.motion.y - finger_y_) > 12)) finger_drag_ = true, ui_.wheel += e.motion.yrel / 40.f;
            }
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                ui_.mx = e.button.x;
                ui_.my = e.button.y;
                if (e.button.button == SDL_BUTTON_LEFT) ui_.clicked = !finger, ui_.down = true;
                if (finger) finger_x_ = e.button.x, finger_y_ = e.button.y, finger_drag_ = false;
                if (e.button.button == SDL_BUTTON_RIGHT) ui_.rclicked = true;
                if (e.button.button == SDL_BUTTON_LEFT || e.button.button == SDL_BUTTON_RIGHT) cursors_.click(e.button.x, e.button.y, now_s_);  // [U-727]
            }
            if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) {
                ui_.down = false;
                if (finger && !finger_drag_) ui_.mx = e.button.x, ui_.my = e.button.y, ui_.clicked = true;
            }
            if (e.type == SDL_EVENT_KEY_DOWN) {  // diagnostics: does the keyboard reach the game at all?
                ++key_count_;
                last_key_ = std::format("{} (scancode {})", SDL_GetKeyName(e.key.key), int(e.key.scancode));
            }
            if (bind_wait_ >= 0 && e.type == SDL_EVENT_KEY_DOWN) {  // Controls page: new key [U-165]
                set_.bind_key(bind_wait_, e.key.scancode);
                bind_wait_ = -1;
                set_.save();
                continue;
            }
            if (game_input && !ui_typing) {
                view_->handle_event(e, net_);
                continue;
            }
            if (e.type == SDL_EVENT_KEY_DOWN && screen_ != Screen::Game && ui_.focus < 0 && !e.key.repeat) {
                if (e.key.key == SDLK_UP) pad_focus_to(0, -1);
                if (e.key.key == SDLK_DOWN) pad_focus_to(0, 1);
                if (e.key.key == SDLK_LEFT) pad_focus_to(-1, 0);
                if (e.key.key == SDLK_RIGHT) pad_focus_to(1, 0);
                if (e.key.key == SDLK_TAB && screen_ == Screen::Menu && version_offer_.empty() && !choosing_version_ && !set_.phone_layout)
                    home_group_ = (home_group_ + (e.key.mod & SDL_KMOD_SHIFT ? 2 : 1)) % 3;
                if ((e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER) && ui_.pad_ring) {
                    ui_.clicked = true;
                    continue;
                }
            }
            if (e.type == SDL_EVENT_TEXT_INPUT) ui_.typed += e.text.text;
            if (e.type == SDL_EVENT_KEY_DOWN && (e.key.mod & SDL_KMOD_CTRL) && SDL_TextInputActive(win_)) {  // [U-506] copy / paste in text fields
                if (e.key.key == SDLK_C) ui_.copy = true;
                if (e.key.key == SDLK_V)
                    if (char* clip = SDL_GetClipboardText()) {
                        for (const char* c = clip; *c; ++c)
                            if (*c != '\n' && *c != '\r') ui_.typed += *c;
                        SDL_free(clip);
                    }
            }
            if (e.type == SDL_EVENT_KEY_DOWN) {
                if (e.key.key == SDLK_BACKSPACE) ui_.backspace = true;
                if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER) ui_.enter = true;
                if (e.key.key == SDLK_ESCAPE) back_key(ui_typing || ui_.focus >= 0);
            }
        }
        if (screen_ != Screen::Game || ingame_menu_) pad_menu_frame();  // [U-771]
        // [U-665] (a test: EM_FRAME_DT=<s> = simulated frame times: from the first of the --shots on, the clock moves exactly this much
        // per frame (1/240 = a 240 Hz screen) and the network is not read: the client plays on the snapshots it has, as between packets)
        static const double sim_dt = SDL_getenv("EM_FRAME_DT") ? std::atof(SDL_getenv("EM_FRAME_DT")) : 0.0;
        const bool sim_frames = sim_dt > 0 && shots_taken_ > 0;
        now_s_ = sim_frames ? now_s_ + sim_dt : std::chrono::duration<double>(clock::now() - t0).count();
        // text input only while a text field / the chat is focused
        const bool want_text = screen_ == Screen::Game && !ingame_menu_ ? view_->wants_text() : ui_.focus >= 0;
        if (want_text != SDL_TextInputActive(win_)) {
            if (want_text) SDL_StartTextInput(win_);
            else SDL_StopTextInput(win_);
        }
        // [U-469] watchdog: a frame over 200 ms is written to logs/slow_frames.txt (network / drawing / present)
        const unsigned snap_count = net_.good_snapshots;
        const auto w0 = clock::now();
        if (!sim_frames) net_.poll(now_s_);
        // Team-change refusals are direct replies to a lobby action. Keep the
        // feedback visible even when the general system chat is muted.
        if (screen_ == Screen::ChampSelect) {
            for (auto line = net_.chat.rbegin(); line != net_.chat.rend() && line->born == now_s_; ++line) {
                if (line->channel == net::Chat::System && line->text.starts_with("3v3: ")) {
                    status_ = tr_server(line->text);
                    break;
                }
            }
        }
        const auto w1 = clock::now();
        const bool nav_press = ui_.clicked && (screen_ != Screen::Game || ingame_menu_);
        const Screen from = screen_;
        const auto group = home_group_;
        const auto version_open = choosing_version_;
        const auto tab = options_page_;
        const bool picked = ready_;
        frame(now_s_);
        // Only a consumed press makes a sound. Dragging, hover and network
        // changes do not retrigger navigation cues.
        if (nav_press && !ui_.clicked && screen_ != Screen::Loading && !quit_) {
            const bool back = from != screen_ && screen_ == Screen::Menu;
            const bool page = screen_ != from || home_group_ != group || version_open != choosing_version_ || tab != options_page_;
            const bool locked = screen_ == Screen::ChampSelect && ready_ && !picked;
            audio_.play(res_.sound(locked ? "ui/lock" : back ? "ui/back" : page ? "ui/page" : "ui/click"), SoundCat::Ui, .48f);
        }
        // [U-727] the mouse cursor: its look (in a match: what a click there would do), the clicks' sparks over everything
        cursors_.show(res_, win_, screen_ == Screen::Game && view_ && !ingame_menu_ ? view_->cursor_look(net_) : CursorLook::Normal, !set_.system_cursor);
        cursors_.draw(ren_, res_, now_s_);
        if (static const bool sheet = SDL_getenv("EM_CURSOR_SHEET") != nullptr; sheet) cursors_.draw_sheet(ren_, res_);  // (a test: every look)
        const auto w2 = clock::now();
        // [U-626] (a test: EM_POSTGAME=<page 0..2> with --autotest --shot: made-up final statistics, then the picture of the post-game screen)
        const char* post_test = SDL_getenv("EM_POSTGAME");
        if (post_test && opt_.autotest_s > 0 && screen_ == Screen::Game && match_start_s_ >= 0 && now_s_ - match_start_s_ >= opt_.autotest_s && net_.final_stats.empty()) {
            int n = 0;
            for (const auto& [id, e] : net_.roster) {
                net::FinalRow f{};
                f.unit = id, f.team = e.team, f.champ = e.champ, f.keystone = e.loadout.keystone, f.q = e.q, f.f = e.f, f.g = e.g, f.loadout = e.loadout;
                f.level = std::uint16_t(9 + n % 5), f.kills = std::uint16_t(n % 7), f.deaths = std::uint16_t(n % 4), f.assists = std::uint16_t(n % 9), f.cs = std::uint16_t(80 + n * 13);
                f.gold = 6'000 + n * 700, f.dmg_champs = 9'000 + n * 1'100, f.dmg_taken = 8'000 + n * 900, f.healing = n * 400, f.shielding = n * 250;
                f.dealt_pre = f.dmg_champs * 3 / 2, f.taken_pre = f.dmg_taken * 3 / 2, f.lp_after = -1;
                for (auto& it : f.items) it = -1;
                net_.final_stats.push_back(f), ++n;
            }
            net_.winner = net_.my_team;
            post_view_ = std::atoi(post_test);
        }
        if (post_test && screen_ == Screen::PostGame && ++menu_frames_ == 20) {
            if (SDL_Surface* s = SDL_RenderReadPixels(ren_, nullptr)) {
                SDL_SaveBMP(s, opt_.shot.c_str());
                SDL_DestroySurface(s);
            }
            quit_ = true;
        }
        if (view_ && screen_ == Screen::Game && !opt_.shot.empty())  // [final-look] EM_SHOT_ON_AUTO: <shot>_auto<frames after the spawn>.bmp
            if (const int af = view_->auto_shot(); af >= 0)
                if (SDL_Surface* s = SDL_RenderReadPixels(ren_, nullptr)) {
                    SDL_SaveBMP(s, std::format("{}_auto{}.bmp", opt_.shot.substr(0, opt_.shot.rfind('.')), af).c_str());
                    SDL_DestroySurface(s);
                    if (af == 3) quit_ = true;
                }
        // [U-753] Capture either lobby after the whole roster has been drawn.
        if (opt_.autotest_s > 0 && opt_.shot_select && screen_ == Screen::ChampSelect && net_.state == NetClient::State::Lobby) {
            if (autotest_select_t_ < 0) autotest_select_t_ = now_s_;
            if (now_s_ - autotest_select_t_ > 1.5 && !opt_.shot.empty())
                if (SDL_Surface* s = SDL_RenderReadPixels(ren_, nullptr)) {
                    SDL_SaveBMP(s, opt_.shot.c_str());
                    SDL_DestroySurface(s);
                    quit_ = true;
                }
        }
        // autotest: screenshot + quit
        // ([cmp-lol] EM_SHOT_GAME_S=<s>: the picture when the match clock reaches s instead (with the server's EM_SKIP_MIN the real time is no guide))
        static const char* shot_game_s = SDL_getenv("EM_SHOT_GAME_S");
        // ([U-709] EM_SHOT_EVERY=<s>: the --shots pictures this many seconds apart, e.g. one after each skill of an EM_CAST list)
        static const double shot_every = SDL_getenv("EM_SHOT_EVERY") ? std::atof(SDL_getenv("EM_SHOT_EVERY")) : 0.0;
        bool shot_time = shot_game_s ? net_.cur.now_ms >= std::int64_t(std::atof(shot_game_s) * 1000)
                                           : now_s_ - match_start_s_ >= opt_.autotest_s + shot_every * shots_taken_;
        // ([tune-3v3] EM_SHOT_BOSS=1: instead when an epic monster in sight is below 95 % health: a boss fight, whenever it comes)
        if (static const bool shot_boss = SDL_getenv("EM_SHOT_BOSS") != nullptr; shot_boss)
            shot_time = std::ranges::any_of(net_.cur.units, [](const net::NetUnit& n) { return UnitKind(n.kind) == UnitKind::Boss && n.hp > 0 && n.hp < n.hp_max * 95 / 100; });
        if (!post_test && opt_.autotest_s > 0 && screen_ == Screen::Game && match_start_s_ >= 0 && shot_time && !shot_done_) {
            // [U-446] --shots N: N frames in a row (shot_00.bmp …) → frame-to-frame glitches (flicker, jumps) can be compared
            if (!opt_.shot.empty())
                if (SDL_Surface* s = SDL_RenderReadPixels(ren_, nullptr)) {
                    std::string f = opt_.shot;
                    if (opt_.shots > 1) f = std::format("{}_{:02}.bmp", f.substr(0, f.rfind('.')), shots_taken_);
                    SDL_SaveBMP(s, f.c_str());
                    SDL_DestroySurface(s);
                }
            if (const char* step = SDL_getenv("EM_CAM_YAW_STEP"); step && view_) view_->test_turn(float(std::atof(step)));  // [U-663] (a turn-around in one run)
            if (++shots_taken_ >= std::max(1, opt_.shots)) shot_done_ = true, quit_ = !SDL_getenv("EM_PLAY_TO_END");
        }
        // [final-net2] an autotest whose match ended first (a short match: EM_MATCH_END_S on the server) waited on the post-game screen until a
        // timeout killed it: now a picture of that screen (<shot>_post.bmp), then it quits. (EM_PLAY_TO_END=1, a test: the picture at
        // --autotest s does not quit, the bot plays on to the end of the match)
        // ([U-755] EM_POST_KINDS=<n,n,…>: instead one picture of each graph kind, <shot>_post_<n>.bmp, every 30 frames; EM_POST_VIEW=<0..3>: the tab, EM_POST_TEAMS=1: whole teams)
        if (!post_test && (opt_.autotest_s > 0 || SDL_getenv("EM_HISTORY_DETAILS")) && screen_ == Screen::PostGame) {  // (EM_HISTORY_DETAILS: a record's screen)
            static const std::vector<int> kinds = [] {
                std::vector<int> v;
                for (const char* p = SDL_getenv("EM_POST_KINDS"); p && *p;) {
                    v.push_back(std::atoi(p));
                    p = std::strchr(p, ',');
                    if (p) ++p;
                }
                return v;
            }();
            if (const char* pv = SDL_getenv("EM_POST_VIEW"); pv && menu_frames_ == 0) post_view_ = std::atoi(pv);
            if (SDL_getenv("EM_POST_TEAMS") && menu_frames_ == 0) graph_teams_ = true;  // (whole teams instead of each player)
            const int n = ++menu_frames_;
            const std::size_t step = std::size_t((n - 1) / 30);
            if (step < kinds.size()) graph_kind_ = kinds[step];
            if (n % 30 == 0) {
                if (!opt_.shot.empty())
                    if (SDL_Surface* s = SDL_RenderReadPixels(ren_, nullptr)) {
                        const std::string base = opt_.shot.substr(0, opt_.shot.rfind('.'));
                        SDL_SaveBMP(s, (kinds.empty() ? std::format("{}_post.bmp", base) : std::format("{}_post_{}.bmp", base, kinds[step])).c_str());
                        SDL_DestroySurface(s);
                    }
                if (step + 1 >= std::max<std::size_t>(1, kinds.size())) quit_ = true;
            }
        }
        if (view_ && screen_ == Screen::Game) view_->record_frame(now_s_);  // [U-549]
        if (const char* page = SDL_getenv("EM_GAME_CREATORS"); page && screen_ == Screen::Menu && menu_frames_ == 0) open_creators(std::string_view(page) == "guide");
        if (const char* page = SDL_getenv("EM_HOME_GROUP"); page && screen_ == Screen::Menu && menu_frames_ == 0) {
            home_group_ = std::clamp(std::atoi(page), 0, 2);
            if (*page == 'v') home_versions();
        }
        if (const char* pg = SDL_getenv("EM_OPTIONS_PAGE"); pg && screen_ == Screen::Menu && menu_frames_ == 0)  // (a picture of one Options page)
            screen_ = Screen::Options, options_page_ = std::atoi(pg), controls_tab_ = std::strchr(pg, 'p') ? 1 : std::strchr(pg, 't') ? 2 : 0;  // [U-771] ("4p": Controls → Gamepad, "4t": Touch)
        if (const char* ic = SDL_getenv("EM_INFO_CHAMP"); ic && screen_ == Screen::Menu && menu_frames_ == 0)  // [fin-ui] (a test: the champion list on champion <n>, tab EM_INFO_TAB)
            screen_ = Screen::ChampionInfo, info_champ_ = std::clamp(std::atoi(ic), 0, std::max(0, int(champions().size()) - 1)), info_tab_ = SDL_getenv("EM_INFO_TAB") ? std::atoi(SDL_getenv("EM_INFO_TAB")) : 0;
        if (const char* sc = SDL_getenv("EM_OPTIONS_SCROLL"); sc && screen_ == Screen::Options) options_scroll_ = float(std::atof(sc));  // [fin-ui] (a test: the page scrolled down)
        if (const char* st = SDL_getenv("EM_SETUP_TAB"); st && screen_ == Screen::Menu && menu_frames_ == 0) {  // [U-626] (a picture of a setup editor tab)
            if (set_.setups.empty()) {  // (only in memory: a picture run holds its saves)
                Loadout lo;
                lo.keystone = 0, lo.tree = 0, lo.nodes = {0, 1, 0}, lo.runes = {0, 1, 2}, lo.classic[0] = {3, 3, 3, 0, 0}, lo.quints = {0, 2, -1};
                set_.setups.push_back({"Test", lo});
            }
            back_ = Screen::Menu, go(Screen::Setups), setup_tab_ = std::atoi(st), setup_selected_ = 0;
        }
        if (SDL_getenv("EM_HISTORY") && screen_ == Screen::Menu && menu_frames_ == 0)  // [U-592] (a picture of the match history)
            back_ = Screen::Menu, history_loaded_ = false, go(Screen::Replays);
        if (SDL_getenv("EM_MULTIPLAYER") && screen_ == Screen::Menu && menu_frames_ == 0) go(Screen::Multiplayer), selected_server_ = 0;  // [U-103][U-182] (a picture of it)
        if (const char* sr = SDL_getenv("EM_SERVER_REPLAYS"); sr && screen_ == Screen::Menu && menu_frames_ == 0)  // [U-771] (a test: "host:port" — its stored matches;
            back_ = Screen::Menu, open_server_replays(sr, SDL_getenv("EM_SERVER_PASS") ? SDL_getenv("EM_SERVER_PASS") : "");  //  EM_SERVER_WATCH=<n>: then the n-th one plays)
        if (SDL_getenv("EM_FRIENDS_OPEN") && screen_ == Screen::ChampSelect) friends_open_ = true;  // [U-182] (a picture of the friends panel)
        if (const char* d = SDL_getenv("EM_DEV_SHARE_OPEN"); d && screen_ == Screen::ChampSelect && net_.dev_share && !dev_open_)  // [U-735] (a picture of the
            dev_open_ = true, dev_confirm_ = d[0] == '2', net_.dev_list();                                                     //  Shared data panel; 2: its warning)
        if (screen_ == Screen::ChampSelect) pick_sweep_check();  // [U-668] (EM_PICK_SWEEP)
        // [U-665] (with the EM_PICK_CYCLE test: EM_PICK_FRAMES=<prefix> saves a picture every 40 ms from the first pick on,
        // <prefix>_<n>.bmp, at most 400: what the stage shows while a model is on the way)
        if (const char* pf = SDL_getenv("EM_PICK_FRAMES"); pf && screen_ == Screen::ChampSelect && pick_cycle_n_ >= 1 && pick_frames_saved_ < 400 && now_s_ >= pick_frame_at_)
            if (SDL_Surface* s = (SDL_FlushRenderer(ren_), SDL_RenderReadPixels(ren_, nullptr))) {
                SDL_SaveBMP(s, std::format("{}_{:03}.bmp", pf, pick_frames_saved_++).c_str());
                SDL_DestroySurface(s);
                pick_frame_at_ = now_s_ + 0.04;
            }
        if (pick_cycle_n_ == -1 && !quit_) {  // [U-636] (the EM_PICK_CYCLE test is over: EM_PICK_SHOT = a picture of champion select, then quit)
            if (const char* shot = SDL_getenv("EM_PICK_SHOT"))
                if (SDL_Surface* s = (SDL_FlushRenderer(ren_), SDL_RenderReadPixels(ren_, nullptr))) {  // (without the flush: one line only)
                    SDL_SaveBMP(s, shot);
                    SDL_DestroySurface(s);
                }
            quit_ = true;
        }
        if (const char* it = SDL_getenv("EM_INTERACTIONS"); it && screen_ == Screen::Menu && menu_frames_ == 0)  // [U-640] (a picture of the help page: tab, scroll)
            back_ = Screen::Menu, go(Screen::Interactions), interactions_tab_ = std::atoi(it),
            interactions_scroll_ = SDL_getenv("EM_INTERACTIONS_SCROLL") ? float(std::atof(SDL_getenv("EM_INTERACTIONS_SCROLL"))) : 0.f;
        if (SDL_getenv("EM_SCREEN_TOUR") && !quit_) screen_tour();  // [fin-ui]
        // (a picture of the menu, then quit; EM_MENU_SHOT_AT=<s>: not before then, for live things such as the face [U-635])
        if (const char* shot = SDL_getenv("EM_MENU_SHOT"); shot && (screen_ == Screen::Menu || screen_ == Screen::Options || screen_ == Screen::ChampionInfo || screen_ == Screen::CustomChampions || screen_ == Screen::CustomMaps || screen_ == Screen::OwnGames || screen_ == Screen::GameCreators || screen_ == Screen::Setups || screen_ == Screen::Replays || screen_ == Screen::Interactions || screen_ == Screen::Multiplayer || screen_ == Screen::ChampSelect || screen_ == Screen::ServerReplays || screen_ == Screen::ServerEdit) && ++menu_frames_ >= 20 &&
            now_s_ >= (SDL_getenv("EM_MENU_SHOT_AT") ? std::atof(SDL_getenv("EM_MENU_SHOT_AT")) : 0.0) && !quit_) {
            SDL_FlushRenderer(ren_);  // [U-769] (without it the picture was one line only, as EM_PICK_SHOT's)
            if (SDL_Surface* s = SDL_RenderReadPixels(ren_, nullptr)) {
                SDL_SaveBMP(s, shot);
                SDL_DestroySurface(s);
            }
            quit_ = true;
        }
        SDL_RenderPresent(ren_);
        gfx::end_frame_text(screen_ == Screen::Menu || screen_ == Screen::ChampSelect || screen_ == Screen::Loading);
        // [U-790] Count any wait inside present toward this frame. Sleep before the next input poll.
        const bool automatic = set_.stable_frames && !uncapped_test && !set_.fps_limit;
        if (automatic && !refresh) {
            const auto* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(win_));
            refresh = mode ? display_hz(mode->refresh_rate_numerator, mode->refresh_rate_denominator, mode->refresh_rate) : 60.0;
        }
        const auto period = frame_period(set_.fps_limit, automatic, refresh);
        if (period.count()) {
            const auto delay = pacer.wait(frame_start, clock::now(), period);
            if (delay.count() > 0) SDL_DelayPrecise(std::uint64_t(delay.count()));
        } else pacer = {};
        auto ms = [](auto d) { return std::chrono::duration<double, std::milli>(d).count(); };
        const auto w3 = clock::now();
        frame_start = w3;
        frame_parts_ms_ = {ms(w1 - w0), ms(w2 - w1), ms(w3 - w2)};  // [U-636]
        frame_profile.push(int(screen_), now_s_, net_.good_snapshots >= snap_count ? net_.good_snapshots - snap_count : net_.good_snapshots, w0, w3, frame_parts_ms_);
        // [U-721] the loading screen too, every second (its frames must stay short while the match loads behind it)
        if ((screen_ == Screen::Game || screen_ == Screen::Loading) && SDL_getenv("EM_FRAME_STATS")) {  // [U-637] (a test: the mean and the worst whole frame of every 5 s, to stderr;
            static double sum = 0, worst = 0, from = now_s_;                // cpu = the processor time of the whole game per frame, all threads)
            static std::clock_t cpu0 = std::clock();
            static int n = 0;
            static Screen sample_screen = screen_;
            if (sample_screen != screen_) {
                // Do not attribute loading samples or an inter-match break to the next game.
                sample_screen = screen_;
                n = 0;
                from = now_s_;
                sum = worst = 0;
                cpu0 = std::clock();
            }
            const double whole = ms(w3 - w0);
            sum += whole, worst = std::max(worst, whole), ++n;
            if (now_s_ - from >= (screen_ == Screen::Loading ? 1 : 5)) {
                const std::clock_t cpu = std::clock();
                const r3d::Renderer* r3 = view_ ? view_->renderer3d() : nullptr;  // [fin-world] [U-683] the last frame's 3D work
                std::fprintf(stderr, "%sframes %d  mean %.2f ms  worst %.2f ms  cpu %.2f ms  units %zu  triangles %.2f M  instances %d  draws %d\n", screen_ == Screen::Loading ? "loading: " : "", n, sum / n, worst,
                             double(cpu - cpu0) * 1000.0 / CLOCKS_PER_SEC / n, net_.cur.units.size(), r3 ? double(r3->stats().triangles) / 1e6 : 0.0,
                             r3 ? r3->stats().instances : 0, r3 ? r3->stats().draws : 0);
                sum = worst = 0, n = 0, from = now_s_, cpu0 = cpu;
            }
        }
        if (w3 - w0 > std::chrono::milliseconds(200)) {
            std::error_code ec;
            std::filesystem::create_directories("logs", ec);
            if (std::ofstream lg("logs/slow_frames.txt", std::ios::app); lg)
                lg << std::format("{:.1f} s  screen {}  network {:.0f} ms  frame {:.0f} ms  present {:.0f} ms  fx {}  units {}\n", now_s_, int(screen_),
                                  ms(w1 - w0), ms(w2 - w1), ms(w3 - w2), net_.cur.fx.size(), net_.cur.units.size());
        }
    }
    frame_profile.save();
    return exit_code_;
}

// [final-net2] Refused by the server or cut off: the reason only showed on the menu screen, so a test's log stayed empty. An autotest has
// nobody to read it or to click: it waited on the menu until a timeout killed it (the second of two clients that came after the match had
// started: "match already running"). Now the reason goes to stderr too, and an autotest ends with exit code 1.
void App::left_server() {
    SDL_Log("%s", status_.c_str());
    if (opt_.autotest_s > 0) quit_ = true, exit_code_ = 1;
}

// [U-529] a maker inside this window; when it is left, what it saved counts at once
void App::run_maker() {
    const int which = open_maker_;
    open_maker_ = 0;
    if (server_) {  // [U-529] a server runs in this program and uses the same tables: the maker gets its own window
        constexpr const char* kProgram[] = {"em_champion_maker", "em_map_maker", "em_item_maker", "em_loadout_maker", "em_unit_maker"};
        std::string err;
        if (!tool::open_program(kProgram[std::clamp(which - 1, 0, 4)], &err)) status_ = err;
        return;
    }
    tool::ToolExit ex;
    switch (which) {
        case 1: ex = makers::champion_embedded(win_, ren_); break;
        case 2:
            ex = makers::map_embedded(win_, ren_, edit_map_);
            edit_map_.clear();
            break;
        case 3: ex = makers::item_embedded(win_, ren_); break;
        case 5: ex = makers::unit_embedded(win_, ren_); break;
        default: ex = makers::loadout_embedded(win_, ren_); break;
    }
    ui_.down = false, ui_.clicked = false, ui_.drag = -1, ui_.focus = -1;
    SDL_StopTextInput(win_);
    if (ex.quit) quit_ = true;
    if (!ex.use_version.empty()) set_.version = ex.use_version, set_.save();
    if (server_) return;  // (a running server keeps what it started with)
    if (screen_ == Screen::GameCreators) refresh_sets();
    load_custom_maps();  // [U-775] resolve when.map before applying the selected version
    if (!apply_version(set_.version).empty()) set_.version = kOfficialVersion;
    practice_with_ = ex.practice_file;  // [U-707]
    if (!ex.practice_file.empty() && std::ranges::find(set_.custom_champions, ex.practice_file) == set_.custom_champions.end()) {
        set_.custom_champions.push_back(ex.practice_file);
        set_.save();
    }
    reset_custom_champions();
    collection_packs_ = default_lobby_packs();
    load_custom_champions(set_.custom_champions);
    if (!ex.practice_file.empty() || !ex.practice_map.empty()) {  // "Test in practice": straight into it
        net::ServerConfig c;
        c.version = set_.version;
        c.port = std::uint16_t(7790 + std::random_device{}() % 200);
        c.practice = true;
        c.ruleset = std::uint8_t(set_.ruleset);
        c.map = !ex.practice_map.empty() && map_index(ex.practice_map) >= 0 ? map_index(ex.practice_map) : std::clamp(set_.map, 0, int(maps().size()) - 1);
        c.features = default_features(c.map, c.ruleset);  // ([U-695])
        c.loopback_only = true;
        c.host_secret = secret_;
        std::string err;
        if (start_server(c, &err)) connect_local(c.port);
        else status_ = err;
    }
}

void App::frame(double now_s) {
    if (locale_version_ != current_version()) {
        locale_version_ = current_version();
        loc::load(set_.language);
    }
    if (net_.reload_own_champions) {  // [U-415] back from a server that brought its own champions: mine again
        net_.reload_own_champions = false;
        reset_custom_champions();
        collection_packs_ = default_lobby_packs();
        load_custom_champions(set_.custom_champions);
    }
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    if (screen_ != Screen::Game) {
        fill_rect(ren_, 0, 0, float(w), float(h), {14, 16, 26, 255});
        // [U-257] the menu picture behind every menu screen (dimmed so the buttons stay readable)
        if (SDL_Texture* bg = res_.texture("screens/menu.png"); bg && screen_ != Screen::Loading) {
            float tw = 0, th = 0;
            SDL_GetTextureSize(bg, &tw, &th);
            const float sc = std::max(float(w) / tw, float(h) / th);
            const SDL_FRect d{(float(w) - tw * sc) / 2, (float(h) - th * sc) / 2, tw * sc, th * sc};
            const bool home = screen_ == Screen::Menu;
            if (home) SDL_SetTextureColorMod(bg, 255, 255, 255);
            else SDL_SetTextureColorMod(bg, 60, 76, 86);
            SDL_RenderTexture(ren_, bg, nullptr, &d);
            SDL_SetTextureColorMod(bg, 255, 255, 255);
            if (!home) fill_rect(ren_, 0, 0, float(w), float(h), {9, 18, 27, 128});
        }
    }
    // ---- connection state → screens
    if (net_.state == NetClient::State::Match && (screen_ == Screen::ChampSelect || screen_ == Screen::PostGame) && net_.winner < 0) {
        // [U-636] the setup of champion select (its build / levelling / auto-buy, maybe tweaked there) plays this match: when a saved one
        // was picked or the copy was changed ("None" untouched = no auto-buy / auto-levelling, as before)
        const SavedSetup blank;
        const bool touched = !match_setup_.build.empty() || match_setup_.auto_buy || match_setup_.level_mode != blank.level_mode ||
                             match_setup_.level_prio != blank.level_prio || match_setup_.level_exact != blank.level_exact;
        view_->match_setup = match_setup_;
        view_->match_setup_champ = pick_setup_ >= 0 || touched ? pick_champ_ : -1;
        go(Screen::Loading);
        view_->reset();  // [U-721] (before the loading screen: it reads this match's models, sounds and map)
        loading_since_ = now_s;
        load_sent_pct_ = -1;
    }
    // [U-199][U-721] the one loading screen stays until the server starts the match (every player loaded) and all of mine is here
    if (screen_ == Screen::Loading && net_.load.phase == net::LoadPhase::Started && view_->preloaded() && net_.have_snapshot) {
        go(Screen::Game);
        match_start_s_ = now_s;
        over_since_ = -1;
        SDL_Log("loading screen: %.1f s", now_s - loading_since_);
    }
    if (screen_ == Screen::Loading && net_.load.phase == net::LoadPhase::Disbanded) {  // [U-721] not everyone loaded in time: champion select again
        std::string names;
        for (const std::string& n : net_.load.late) names += (names.empty() ? "" : ", ") + n;
        status_ = trf("Not everyone loaded in time ({}): the game was disbanded", names);
        SDL_Log("%s", status_.c_str());
        ready_ = false, ban_pick_ = -1, autotest_started_ = false;
        go(Screen::ChampSelect);
        if (opt_.autotest_s > 0) quit_ = true;  // (a test: nothing more to see)
    }
    if (screen_ == Screen::Game && net_.winner >= 0 && !net_.final_stats.empty()) {
        // the result banner shows in the game view for a moment, then the statistics [U-179]
        if (over_since_ < 0) over_since_ = now_s;
        if (now_s - over_since_ > 3) {
            ingame_menu_ = false;
            history_view_ = false;  // [U-587] this match's own post-game screen
            if (lesson_page_ >= 0) {  // [U-753] a solo lesson has no post-match lobby
                status_ = net_.winner == net_.my_team ? tr("Tutorial complete!") : tr("Your shrine fell. Try the tutorial again.");
                net_.disconnect();
                stop_server();
                go(Screen::Menu);
            } else go(Screen::PostGame);
        }
    }
    update_friends();  // [U-182][U-103]
    if (net_.state == NetClient::State::Rejected && screen_ != Screen::Menu && screen_ != Screen::Multiplayer && account_reason(net_.reject_reason)) {
        // [U-103] the account: back to Multiplayer, where the password row is (a remembered key that no longer works is forgotten)
        if (acct_used_key_ && net_.reject_reason == "wrong account password")
            std::erase_if(set_.logins, [&](const SavedLogin& l) { return l.server == server_key() && l.name == set_.name; }), set_.save();
        status_ = std::format("{}: {}", tr("rejected"), tr_server(net_.reject_reason));
        acct_used_key_ = false;
        stop_server();
        go(Screen::Multiplayer);
        left_server();
    }
    if (net_.state == NetClient::State::Rejected && screen_ != Screen::Menu && screen_ != Screen::Multiplayer) {
        // [U-95] auto-fallback: the server runs another version we also have → switch and retry
        // [U-525] the same CONTENT counts (the id), whatever my copy is called
        std::string same;
        for (const std::string& v : list_versions())
            if (!net_.server_version_id.empty() && version_id(v) == net_.server_version_id) same = v;
        if (!games::active().enabled() && !same.empty() && same != set_.version && !net_.reject_reason.starts_with("protocol mismatch") && apply_version(same).empty()) {
            set_.version = same;
            set_.save();
            status_ = std::format("{} {} — {}", tr("switched to the server's version"), same, tr("join again"));
            stop_server();
            go(Screen::Menu);
            left_server();
        } else {
            status_ = std::format("{}: {}", tr("rejected"), tr_server(net_.reject_reason));
            // [U-374] a server with a version I do not have (or the same name with other files): offer to download it
            if (!games::active().enabled() && net_.reject_reason.starts_with("server runs version") && net_.server_version != kOfficialVersion) version_offer_ = net_.server_version;
            stop_server();
            go(Screen::Menu);
            left_server();
        }
    }
    if (screen_ == Screen::ChampSelect && !net_.lobby_version_id.empty() && net_.lobby_version_id != net_.asked_version_id) {
        // [U-698] the lobby's version (step 1; the owner may switch it): my copy with the same content, else download it (then rejoin)
        net_.asked_version_id = net_.lobby_version_id;
        std::string same = version_id(current_version()) == net_.lobby_version_id ? current_version() : std::string();
        for (const std::string& v : same.empty() ? list_versions() : std::vector<std::string>{})
            if (version_id(v) == net_.lobby_version_id) same = v;
        if (same.empty()) {
            status_ = trf("Downloading the lobby's version {}…", net_.lobby_version);
            net_.request_version();
        } else if (same != current_version() && apply_version(same).empty()) {
            status_ = trf("Version: {}", same);
        }
        if (!same.empty() && same != set_.version) set_.version = same, set_.save();
    }
    // An empty pack selection on a connected server is intentional.
    const bool online = net_.state == NetClient::State::Lobby || net_.state == NetClient::State::Match;
    res_.set_lobby_packs(online ? net_.lobby_packs : collection_packs_);
    if (!net_.downloaded_version.empty()) {  // [U-374] downloaded: use it and join
        const std::string got = net_.downloaded_version;
        net_.downloaded_version.clear();
        net_.disconnect();
        if (const std::string e = apply_version(got); e.empty()) {
            set_.version = got;
            set_.save();
            connect_to(last_address_);
        } else {
            status_ = e;
            go(Screen::Menu);
        }
    }
    if (net_.state == NetClient::State::Disconnected && screen_ != Screen::Menu && screen_ != Screen::ServerRunning) {
        status_ = tr("disconnected");
        stop_server();
        go(Screen::Menu);
        left_server();
    }
    if (screen_ != Screen::Options || options_page_ != 8) face_preview_.stop();  // [U-635] it held the camera after Options closed (the match's own could not open it)
    if (screen_ != Screen::Options || options_page_ != 9) voice_preview_.stop(), voice_cal_step_ = -1;  // [U-705] (the microphone too)
    switch (screen_) {
        case Screen::Menu: set_.phone_layout ? phone_menu() : menu(); break;  // ([U-771] the phone layout)
        case Screen::Options: options(false); break;
        case Screen::Multiplayer: set_.phone_layout ? phone_servers() : multiplayer(); break;
        case Screen::ServerEdit: set_.phone_layout ? phone_edit() : server_edit(); break;
        case Screen::HostMatch: host(false); break;
        case Screen::HostServer: host(true); break;
        case Screen::ServerRunning: server_running(); break;
        case Screen::ChampSelect: champ_select(); break;
        case Screen::Loading: loading(now_s); break;
        case Screen::PostGame: postgame(); break;
        case Screen::Items: items_screen(); break;
        case Screen::Setups: setups_screen(); break;
        case Screen::ChampionInfo: champion_info(); break;
        case Screen::CustomChampions: custom_champions(); break;
        case Screen::CustomMaps: custom_maps(); break;
        case Screen::OwnGames: own_games(); break;
        case Screen::GameCreators: game_creators(); break;
        case Screen::Interactions: interactions(); break;
        case Screen::Replays: replays_screen(); break;
        case Screen::ServerReplays: server_replays(); break;  // [U-771]
        case Screen::Game: {
            view_->menu_open = ingame_menu_;  // [U-771]
            // GameView keeps the UI pointer for input between frames. Keep it pointing at the live object.
            if (ingame_menu_) {
                gfx::Ui saved = ui_;
                ui_.clicked = ui_.rclicked = false;
                view_->frame(net_, now_s, ui_);
                ui_ = std::move(saved);
            } else view_->frame(net_, now_s, ui_);
            if (view_->wants_menu) {
                view_->wants_menu = false;
                ingame_menu_ = true;
            }
            if (SDL_getenv("EM_INGAME_MENU")) ingame_menu_ = true;  // (a test: the menu over a running match)
            if (ingame_menu_ && !view_->menu_open) view_->release_controls(&net_);
            if (ingame_menu_) ingame_menu();
            if (set_.dev_mode) text(ren_, 8, 80, std::format("keys: {}  last: {}  renderer: {}", key_count_, last_key_, renderer_name_), {150, 255, 150});
            if (view_->replay_restart) {  // [U-549] going back: from the beginning, then it runs fast to the moment
                view_->replay_restart = false;
                net_.disconnect();
                start_replay(last_replay_);
                break;
            }
            if (view_->leave) {
                net_.disconnect();
                stop_server();
                go(Screen::Menu);
                status_.clear();
            }
            break;
        }
    }
}

void App::back_key(bool typing) {
    if (typing) ui_.focus = -1;  // [U-745] (the field lets go; the next Esc closes the shop)
    else if (screen_ == Screen::OwnGames && games_form_) games_form_ = 0;
    else if (screen_ == Screen::OwnGames) {
        const auto previous = back_;
        back_ = Screen::Menu;
        go(previous);
    }
    else if (screen_ == Screen::Menu && choosing_version_) choosing_version_ = false;
    else if (screen_ == Screen::Menu && !version_offer_.empty()) version_offer_.clear();
    else if (screen_ == Screen::Menu) home_group_ = 0;
    else if (screen_ == Screen::Loading) loading_player_ = 0;
    else if (ingame_menu_) ingame_menu_ = false;  // back into the match
    else if (screen_ == Screen::PostGame) {
        if (history_view_) close_history_details();
        // Live results have dedicated Continue and Leave actions.
    } else if (screen_ != Screen::ChampSelect && screen_ != Screen::Game && screen_ != Screen::Loading) go(back_);
}

// [U-771] the UI's size: Options (Window → UI size), else by the screen — a phone: its pixel density, but never less than 720 points
// high (the screens are laid out for 1280 × 720 and more); the PC: 100 % (as before)
float App::ui_scale() const {
    if (set_.ui_scale > 0) return float(set_.ui_scale) / 100.f;
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    int pw = 0, ph = 0;
    SDL_GetRenderOutputSize(ren_, &pw, &ph);
    return std::clamp(std::min(SDL_GetWindowDisplayScale(win_), float(std::min(pw, ph)) / 720.f), 1.f, 4.f);
#else
    return 1.f;
#endif
}

void App::apply_ui_scale() {  // (not in a maker: its pictures go through its own render targets at the output's size)
    int pw = 0, ph = 0;
    SDL_GetRenderOutputSize(ren_, &pw, &ph);
    if (pw <= 0 || ph <= 0) return;
    // The same logical viewport drives SDL drawing and input. Preserve the user's
    // preferred zoom, fitting wide, multi-column screens only while they are open.
    const bool compact = screen_ == Screen::Menu || screen_ == Screen::Game || screen_ == Screen::Loading ||
                         screen_ == Screen::PostGame ||
                         (set_.phone_layout && (screen_ == Screen::Multiplayer || screen_ == Screen::ServerEdit));
    const bool options = screen_ == Screen::Options || (ingame_menu_ && screen_ == Screen::Game);
    const int min_w = options ? 680 : compact ? 640 : 1060;
    const int min_h = options ? 400 : compact ? 360 : 646;
    const float fit = std::min(float(pw) / float(min_w), float(ph) / float(min_h));
    const float s = open_maker_ ? 1.f : std::min(ui_scale(), fit);
    const int lw = s > 1.001f || s < 0.999f ? int(std::lround(float(pw) / s)) : 0, lh = lw ? int(std::lround(float(ph) / s)) : 0;
    if (lw == logical_w_ && lh == logical_h_) return;
    logical_w_ = lw, logical_h_ = lh;
    SDL_SetRenderLogicalPresentation(ren_, lw, lh, lw ? SDL_LOGICAL_PRESENTATION_STRETCH : SDL_LOGICAL_PRESENTATION_DISABLED);
}

// [U-771] (a test without a person: EM_PAD="<s>:<what>;…" — an SDL virtual gamepad (real gamepad events through the whole game) does
//  <what> that many seconds after the start, or with "g<s>" after the match started: "down:<button>" / "up:<button>" (SDL's names: a, b,
//  x, y, dpup, leftshoulder, start …), "<axis>=<-1…1>" (leftx, lefty, rightx, righty, lefttrigger, righttrigger))
void App::pad_test() {
    static SDL_Joystick* joy = nullptr;
    static std::size_t done = 0;
    if (!joy) {
        SDL_VirtualJoystickDesc d;
        SDL_INIT_INTERFACE(&d);
        d.type = SDL_JOYSTICK_TYPE_GAMEPAD, d.naxes = SDL_GAMEPAD_AXIS_COUNT, d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT, d.name = "EM_PAD test gamepad";
        d.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1, d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
        if (const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d)) joy = SDL_OpenJoystick(id);
        if (!joy) return void(SDL_Log("EM_PAD: no virtual gamepad: %s", SDL_GetError()));
    }
    for (const std::string& what : due_test_steps(SDL_getenv("EM_PAD"), done)) {
        SDL_Log("EM_PAD %.2f s: %s", now_s_, what.c_str());
        if (const auto eq = what.find('='); eq != std::string::npos) {
            const SDL_GamepadAxis ax = SDL_GetGamepadAxisFromString(what.substr(0, eq).c_str());
            SDL_SetJoystickVirtualAxis(joy, ax, std::int16_t(std::clamp(std::atof(what.c_str() + eq + 1), -1.0, 1.0) * 32767));
        } else if (what.starts_with("down:") || what.starts_with("up:")) {
            SDL_SetJoystickVirtualButton(joy, SDL_GetGamepadButtonFromString(what.substr(what.find(':') + 1).c_str()), what.starts_with("down:"));
        }
    }
}

// [U-771] the steps of a test script "<s>:<what>;…" ("g<s>": that long after the match started) due now, each once
std::vector<std::string> App::due_test_steps(std::string_view script, std::size_t& done) const {
    std::vector<std::string> out;
    std::size_t i = 0;
    for (const auto part : std::views::split(script, ';')) {
        if (i++ < done) continue;
        std::string p(part.begin(), part.end());
        const bool in_match = !p.empty() && p[0] == 'g';
        if (in_match) p.erase(0, 1);
        const double at = std::atof(p.c_str());
        if (in_match ? match_start_s_ < 0 || screen_ != Screen::Game || now_s_ - match_start_s_ < at : now_s_ < at) break;
        ++done;
        out.push_back(p.substr(std::min(p.size(), p.find(':') + 1)));
    }
    return out;
}

// [U-771] (a test without a person: EM_TOUCH="<s>:<what>;…" like EM_PAD — finger events through the whole game: "down:<finger>:<x>,<y>",
//  "move:…", "up:…" with x, y = 0 … 1 of the window)
void App::touch_test() {
    static std::size_t done = 0;
    static float last_x = 0, last_y = 0;  // (the test's mouse from the first finger)
    for (const std::string& what : due_test_steps(SDL_getenv("EM_TOUCH"), done)) {
        SDL_Log("EM_TOUCH %.2f s: %s", now_s_, what.c_str());
        char kind[8] = {};
        int id = 0;
        float x = 0, y = 0;
        if (std::sscanf(what.c_str(), "%7[a-z]:%d:%f,%f", kind, &id, &x, &y) != 4) continue;
        const std::string_view k = kind;
        SDL_Event e{};
        e.type = k == "down" ? SDL_EVENT_FINGER_DOWN : k == "up" ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_MOTION;
        e.tfinger.touchID = 1, e.tfinger.fingerID = SDL_FingerID(id + 1), e.tfinger.x = x, e.tfinger.y = y, e.tfinger.windowID = SDL_GetWindowID(win_);
        SDL_PushEvent(&e);
        if (touch_layer_ || id != 0) continue;  // (the menus: the first finger as SDL makes a mouse of it — window points)
        int ww = 0, wh = 0;
        SDL_GetWindowSize(win_, &ww, &wh);
        SDL_Event m{};
        m.type = SDL_EVENT_MOUSE_MOTION, m.motion.windowID = SDL_GetWindowID(win_), m.motion.which = SDL_TOUCH_MOUSEID;
        m.motion.x = x * float(ww), m.motion.y = y * float(wh), m.motion.xrel = m.motion.x - last_x, m.motion.yrel = m.motion.y - last_y;
        last_x = m.motion.x, last_y = m.motion.y;
        SDL_PushEvent(&m);
        if (k == "move") continue;
        m = {};
        m.type = k == "down" ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP, m.button.windowID = SDL_GetWindowID(win_), m.button.which = SDL_TOUCH_MOUSEID;
        m.button.button = SDL_BUTTON_LEFT, m.button.down = k == "down", m.button.clicks = 1, m.button.x = last_x, m.button.y = last_y;
        SDL_PushEvent(&m);
    }
}

void App::pad_focus_to(int dx, int dy) {
    if (!gfx::pad_focus(ui_, dx, dy)) return void(ui_.wheel -= float(dy) * 2);  // (nothing more that way: a list under it scrolls on)
    float wx = ui_.mx, wy = ui_.my;  // the system's pointer there too (window points)
    SDL_RenderCoordinatesToWindow(ren_, ui_.mx, ui_.my, &wx, &wy);
    SDL_WarpMouseInWindow(win_, wx, wy);
}

void App::pad_menu(const SDL_Event& e) {
    if (!set_.pad_on) return;
    int b = -1;
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) b = e.gbutton.button, pad_menu_id_ = e.gbutton.which;
    else if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && pad_bind_wait_ >= 0 && e.gaxis.value > 16'000 &&
             (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER))
        b = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? kPadLT : kPadRT;  // (a trigger can be bound too)
    if (b < 0) return;
    if (pad_bind_wait_ >= 0) {  // Options → Controls → Gamepad: this button (LB held: on the LB layer); Start keeps the old one
        if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) return;
        if (b != SDL_GAMEPAD_BUTTON_START) {
            SDL_Gamepad* g = SDL_GetGamepadFromID(e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ? e.gbutton.which : e.gaxis.which);
            const bool lb = g && SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
            set_.pad[std::size_t(pad_bind_wait_)] = std::uint8_t(b | (lb ? kPadWithLB : 0));
            set_.save();
        }
        pad_bind_wait_ = -1;
        return;
    }
    switch (b) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: pad_focus_to(0, -1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: pad_focus_to(0, 1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: pad_focus_to(-1, 0); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: pad_focus_to(1, 0); break;
        case SDL_GAMEPAD_BUTTON_SOUTH: ui_.clicked = true, cursors_.click(ui_.mx, ui_.my, now_s_); break;
        case SDL_GAMEPAD_BUTTON_EAST:
        case SDL_GAMEPAD_BUTTON_START: back_key(ui_.focus >= 0); break;
        default: break;
    }
}

void App::pad_menu_frame() {
    SDL_Gamepad* g = set_.pad_on && pad_menu_id_ ? SDL_GetGamepadFromID(pad_menu_id_) : nullptr;
    if (!g) return;
    const float lx = float(SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX)) / 32767.f, ly = float(SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY)) / 32767.f;
    const float ry = float(SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHTY)) / 32767.f;
    if (std::abs(ry) > 0.25f) ui_.wheel -= ry * 0.3f;  // (a whole push: about 15 wheel notches a second)
    if (std::max(std::abs(lx), std::abs(ly)) < 0.6f) return void(pad_nav_at_ = 0);
    if (now_s_ < pad_nav_at_) return;
    pad_nav_at_ = now_s_ + (pad_nav_at_ == 0 ? 0.35 : 0.15);  // (held: it repeats)
    if (std::abs(lx) > std::abs(ly)) pad_focus_to(lx > 0 ? 1 : -1, 0);
    else pad_focus_to(0, ly > 0 ? 1 : -1);
}

// [U-207] Esc in a match: the game keeps running; live options; leave only on purpose
void App::ingame_menu() {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    fill_rect(ren_, 0, 0, float(w), float(h), {0, 0, 0, 140});
    const bool side = w >= 936 && h >= 532;
    const float left = float(w)/2 - (side ? 416 : 320), right = float(w)-left;
    fill_rect(ren_, left-16, 4, right-left+32, float(h)-8, hex(0x0b1b26, 252));
    display_text(ren_, left, 12, tr("Game menu"), right-left-244, hex(0xf6e2ba), 32);
    if (button(ren_, ui_, right-220, 12, 220, 34, tr("Resume (Esc)"), true)) ingame_menu_ = false;
    options(true);
    if (button(ren_, ui_, left, float(h)-48, 200, 36, tr("Leave the match"))) {
        ingame_menu_ = false;
        net_.disconnect();
        stop_server();
        go(Screen::Menu);
    }
}

}  // namespace em
