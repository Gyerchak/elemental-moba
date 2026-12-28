#pragma once
// [U-95..U-103][U-207] The game application: window (Vulkan renderer [U-214]), main loop, and the screens
// from MENU.txt. Every screen is one member function in its own file under client/screens/.
#include <SDL3/SDL.h>

#include <cstdint>
#include <future>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "client/audio.hpp"
#include "client/cursor.hpp"
#include "client/game_view.hpp"
#include "client/custom_champions.hpp"
#include "client/item_browser.hpp"
#include "client/orbit_view.hpp"  // [U-743]
#include "client/face_track.hpp"
#include "client/net_client.hpp"
#include "client/resources.hpp"
#include "net/server.hpp"
#include "game/own_games.hpp"
#include "game/creator_sets.hpp"
#include <optional>

namespace em {

struct AppOptions {
    games::Launch launch;
    // automated run (used to test without a human): practice, auto pick, screenshot, quit
    int autotest_s = 0;
    std::string shot;          // BMP path
    int champ = 0;
    std::int64_t start_ms = 0; // sky clock offset for the practice server
    bool autoplay = true;      // my champion is driven by a bot in autotest
    std::int64_t first_wave_ms = 65'000;
    int width = 1600, height = 900;
    std::string join_host;     // autotest against a running server (dedicated) instead of a local one
    std::uint16_t join_port = 7777;
    int wait_players = 1;      // autotest: start when this many players are in the lobby
    std::string name;          // nickname override
    bool starter = true;       // autotest: this client presses Start
    bool windowed = false;     // force a window (tests / two screens)
    int quality = -1, effects = -1;  // [U-502] --quality / --effects: this run only
    std::string lang;                 // [U-508] --lang: this run only
    std::string replay;               // [X-19] --replay <file>: play it
    bool spectate = false;            // [X-20] --spectate: the --join only watches
    std::string practice_name;  // [U-779] --practice-champion <name>
    std::string practice_preset;  // [U-791] optional mode for a local practice shortcut
    std::string practice_map;         // [U-518] --practice-map <id>: straight into practice on this map
    std::string practice_file;        // [U-510] --practice-with <file.champ>: straight into practice with this own champion
    int shots = 1;             // [U-446] autotest: this many screenshots, one per frame
    bool shot_select = false;  // autotest: screenshot of champion select (loadout open) instead of the match, then quit
};

// [U-755] minutes:seconds of a time in seconds (the loading clock, the graphs' time axis)
[[nodiscard]] std::string mm_ss(double seconds);

class App {
public:
    explicit App(AppOptions o);
    ~App();
    int run();
    const std::optional<games::Launch>& next_game() const { return next_game_; }

private:
    enum class Screen {
        Menu, Options, Multiplayer, ServerEdit, HostMatch, HostServer, ServerRunning,
        ChampSelect, Loading, Game, PostGame,
        Items, Setups, ChampionInfo, CustomChampions, CustomMaps, OwnGames, GameCreators, Interactions, Replays,
        ServerReplays,  // [U-771]
    };
    // ---- app.cpp
    void frame(double now_s);
    void apply_window();
    bool start_server(net::ServerConfig cfg, std::string* err);
    void stop_server();
    void connect_local(std::uint16_t port);
    void connect_to(const std::string& address);  // host:port
    void start_replay(const std::string& file);   // [X-19]
    void replays_screen();  // [U-587] the match history
    struct HistoryEntry {    // [U-587] one match: its replay and / or its record
        std::string stem;
        bool replay = false, record = false;
        net::MatchHistory h;
        std::string error;
    };
    std::vector<HistoryEntry> history_;
    bool history_loaded_ = false, history_view_ = false;  // history_view_: the post-game screen shows a match of the history
    void show_history_details(const HistoryEntry& e);
    void close_history_details();
    int post_page_ = 0;
    bool watch_next_ = false, replay_starting_ = false;
    std::string last_replay_;  // [U-549]
    std::string version_offer_, last_address_;  // [U-374]
    std::string menu_version_, menu_version_id_;  // [U-375] current menu visit only
    float replays_scroll_ = 0;
    float options_scroll_ = 0, options_max_ = 0;
    float setup_scroll_ = 0, setup_max_ = 0;  // [fin-ui] a tall setup tab scrolls
    float info_text_scroll_ = 0, info_text_max_ = 0;  // [fin-ui] the champion page's text scrolls  // [U-592] a tall Options page scrolls
    void go(Screen s);
    // ---- screens/menu.cpp
    void menu();
    void own_games();
    void game_creators();
    void open_creators(bool guide);
    void refresh_sets();
    std::vector<creator::Set> creator_sets_;
    bool creator_guide_ = false;
    int creator_page_ = 0;
    void open_games(games::Route route = games::Route::Menu);
    void open_build(const games::Launch& launch);
    void refresh_games(std::string_view game, std::string_view version = {});
    std::optional<games::Launch> next_game_;
    std::vector<games::Game> games_;
    games::Game standard_game_;
    bool games_modified_ = false, creator_patch_ = false;
    std::string locale_version_;
    games::Route games_route_ = games::Route::Menu;
    int games_index_ = -1, games_version_ = 0, games_form_ = 0;
    float games_scroll_ = 0;
    std::string games_name_, games_note_;
    games::Version games_edit_;
    void home_dialog(float width, float height);
    void home_versions();
    int home_group_ = 0;
    float version_scroll_ = 0;
    std::vector<games::Version> home_versions_;
    bool choosing_version_ = false;

    void start_practice(bool watch, bool tutorial = false, std::string_view preset = {}, int map = -1);
    void tutorial_lobby(float w, float h);  // [U-753]
    int lesson_page_ = -1, lesson_first_ = 0;
    // ---- [U-771] screens/phone.cpp: the phone layout (Settings::phone_layout) — home, the saved servers, direct connect / add / edit
    void phone_menu();
    void phone_servers();
    void phone_edit();
    bool big_button(float x, float y, float w, float h, std::string_view label, bool active = false, bool enabled = true);  // (big letters)
    float phone_scroll_ = 0;
    float finger_x_ = 0, finger_y_ = 0;  // where a finger (SDL's mouse from it) went down in a menu; dragged: it scrolls, no click
    bool finger_drag_ = false;
    // ---- screens/options.cpp
    void options(bool in_game);
    // ---- screens/multiplayer.cpp
    void multiplayer();
    void server_edit();
    void open_server_edit(int index);              // add (-1) / edit (index) a saved server, direct connect (-2)
    void save_edited_server(bool remove = false);  // … into the list (or out of it), back to the list
    void poll_servers(bool again);                 // the saved servers' status, pinged in the background
    [[nodiscard]] std::string server_status(const ServerInfo& in) const;
    void host(bool dedicated);
    void server_running();
    // [U-771] a server's stored matches: the list (date, map, mode, the teams' champions, length, winner), one downloaded and played
    void server_replays();
    void open_server_replays(const std::string& address, const std::string& password);  // (back_ = the screen to go back to)
    std::string sreplays_addr_, sreplays_pass_, sreplay_stem_;
    std::future<ServerReplays> sreplays_job_;
    ServerReplays sreplays_;
    std::future<std::pair<std::string, std::string>> sreplay_fetch_;  // the replay's path, else why not
    float sreplays_scroll_ = 0;
    // ---- screens/champ_select.cpp
    void champ_select();
    // [U-698][U-700] the lobby's Game loadout tab (screens/game_setup.cpp): ready combinations, the five steps, the priority, the values
    void game_setup_page(float x, float y, float w, float h, bool i_own);
    int lobby_tab_ = 0;            // 0 champion select, 1 game loadout
    bool lobby_tab_auto_ = true;   // a new lobby: the owner starts on the game loadout
    std::string loadout_name_;     // the name to save the current one as
    std::string loadout_desc_;     // [U-718] and the description the list shows under the mouse
    float lobby_setup_scroll_ = 0;
    bool show_sources_ = false;    // the list shows where each file comes from (instead of the active values)
    // [U-717] its layout: on a small page its parts as tabs (0 the ready combinations, 1 the steps, 2 the active values, 3 the files);
    // the combinations' list and the steps scroll in their own boxes
    int setup_section_ = 0;
    float setup_list_scroll_ = 0, setup_steps_scroll_ = 0, setup_steps_h_ = 0;
    void apply_champion_defaults(int champ);  // [U-178] last setup / Q / F / G of that champion
    void send_pick();
    void pick_champion(int champ);
    void use_setup(int setup);  // [U-636]
    void new_lobby();           // [U-636]
    void left_server();         // [final-net2] refused / cut off: why goes to stderr; an autotest ends (exit code 1)
    void send_skin();
    // [U-636] (a test, EM_PICK_CYCLE): quick pick changes in champion select, the time of every frame
    void pick_cycle_test();
    struct PickFrame {
        double net, draw, present;
        std::string doing;
    };
    std::vector<PickFrame> pick_frames_;
    std::string pick_doing_;
    int pick_cycle_n_ = 0, pick_cycle_next_ = -1, pick_sends_ = 0;
    int pick_frames_saved_ = 0;  // [U-665] (EM_PICK_FRAMES)
    double pick_frame_at_ = 0;
    double pick_cycle_end_ = -1;
    double pick_sent_at_ = -100;  // [U-636] when my last pick went to the server
    int rerolls_used_ = 0;        // [U-690] (sec-smite) random champions: my rerolls this champion select
    bool pick_clicked_ = false;
    // [U-668] (a test, EM_PICK_SWEEP): the mouse in small steps over champion select, a few frames at each place; the picture of
    // every frame there must be the same as the first one (else something moves with the mouse: a shaking layout)
    bool pick_sweep();        // sets the mouse for this frame; false when there is no sweep (any more)
    void pick_sweep_check();  // after the frame: its picture compared
    struct PickSweep {
        std::vector<SDL_FPoint> at;  // the places of one sweep
        std::string states;          // c = the loadout overlay closed, 0…4 = open on that tab
        std::size_t state = 0, pos = 0;
        int frame = -30, frames = 2;  // (frame < 0: waiting for the screen to settle after a state change)
        SDL_FRect stage{};            // (left out while the overlay is closed: its champion moves)
        std::vector<std::uint8_t> first;
        int here = 0, shaking = 0, worst = 0;  // pixels changed: the most at this place / places where it changed / the most of all
        int stage_last = -2, stage_swaps = 0;  // how often the stage's champion changed
        SDL_Rect here_box{}, worst_box{};
        std::vector<std::string> lines;
        bool started = false, done = false;
    } sweep_;
    // [U-647] the stage: who stands in my place (my pick, or the champion hovered in the grid), which animation plays once
    int stage_champ_ = -1, stage_hover_ = -1;
    double stage_hover_at_ = 0, stage_anim_at_ = -10;
    std::string stage_anim_;
    int preview_take_ = -1, voiced_pick_ = -1, voiced_ban_ = -1;
    std::string preview_skin_;
    bool stage_mouse_on_ = false;
    std::array<double, 3> frame_parts_ms_{};  // [U-636] the last frame: network, drawing, present (ms)
    float pick_scroll_ = 0;
    float own_team_scroll_ = 0, other_teams_scroll_ = 0;  // [U-752] long rosters and multi-team modes
    float grid_scroll_ = 0;  // [U-596] the champion grid scrolls on its own (it never runs under the pick panel)
    float pick_panel_h_ = 250;  // [U-596] how tall the pick panel's content was (last frame): the grid gets the rest
    double autotest_select_t_ = -1;
    int filter_avatar_ = 0;        // champion select: 0 any, 1 Avatars, 2 Dark Avatars [U-07]
    std::vector<CustomChampionFile> custom_scan_;  // [U-353] the own-champion files, read once a second
    double custom_scan_t_ = -10;        // champion select: scroll of the picks panel
    bool show_loadout_ = false;    // champion select: the loadout editor is folded until opened
    void draw_chat_box(float x, float y, float w, float h, net::Chat channel);
    // ---- screens/postgame.cpp
    bool loading_limits(float x, float& y, float width);
    void loading(double now_s);
    // [U-786] A selected portrait is local to this loading screen. Resolve its id anew each frame.
    std::uint32_t loading_player_ = 0;
    float loading_aspect_ = 640.f / 935.f;
    float loading_scroll_ = 0;
    int loading_part_ = -1;
    void loading_card(const RosterEntry& e, SDL_FRect card, float footer, bool interactive);
    void loading_details(const RosterEntry& e, SDL_FRect area);
    void postgame();
    void post_graphs(float x, float y, float w, float h);  // [U-371] [U-755] screens/postgame_graphs.cpp: the picker, the chart or bars, the legend
    // ---- screens/collection.cpp
    void items_screen();
    void setups_screen();
    void setup_editor(float x, float y, float w, float h, SavedSetup& s);  // [U-318][U-319][U-323][U-324] tabs + summary
    int setup_tab_ = 0, mastery_tree_ = 0, build_sel_ = -1;
    int rune_group_ = 0, rune_replace_ = 0;
    int aspect_champ_ = -1;            // [U-680] [fin-aspects] the champion of the setup editor's Aspects tab (champion select: mine)
    std::string aspect_note_;          // [U-680] [fin-aspects] … and its last note (a swap, "already 2 picked")
    bool build_adding_ = false;
    void champion_info();
    void custom_champions();
    void custom_maps();
    std::string edit_map_;
    float custom_maps_scroll_ = 0;
    void interactions();  // [U-397]
    int queue_map_ = 0, queue_rules_ = 0;  // [U-423] my queue choice
    bool features_open_ = false;           // [U-478] the lobby's feature list is shown
    bool blocks_open_ = false;             // [U-695] the lobby's list of the mode preset's blocks is shown
    float info_scroll_ = 0;
    std::string setup_champ_search_;  // [U-432]
    SavedSetup match_setup_;           // [U-432] champion select: the loadout being tweaked for this match only
    int shots_taken_ = 0;  // [U-446]                 // [U-424] the champion list in Menu → Champions
    float interactions_scroll_ = 0;
    int interactions_tab_ = 0;  // [U-640] 0 combined abilities (the help page), 1 every rule
    // ---- screens/friends.cpp [fin-net]: [U-103] accounts on registration servers, [U-182] friends per server
    void account_fields(float x, float y);              // the account password (stars), Register, Remember (one row, 840 wide)
    void prepare_account(const std::string& server);    // what the next join says about my account ("host:port")
    void update_friends();                              // every frame: after joining my list goes to the server; answers are kept
    void friends_panel(float x, float y, float w, float h);  // champion select: online friends, requests, add / remove, chat
    float server_friends(float x, float y, float w, const std::string& server, const ServerInfo& in);  // the server list (returns the height)
    [[nodiscard]] std::string server_key() const;       // "host:port" of the server I am on
    [[nodiscard]] static bool account_reason(std::string_view why);  // a refusal about the account (back to Multiplayer, not the menu)
    std::string acct_pass_;                             // [U-103] typed, held only in memory, never saved
    bool acct_register_ = false, acct_remember_ = true;
    bool acct_used_key_ = false;                        // the last join logged in with a remembered key
    int welcome_seen_ = 0;
    bool friends_open_ = false;
    std::string friend_add_, friend_msg_, friend_sel_;
    // ---- screens/dev_share.cpp [U-735]: shared development data through the server (the lobby's panel)
    void dev_share_done();                                    // every frame in the lobby: a finished job's champions are switched on
    void dev_share_panel(float x, float y, float w, float h);  // send / download missing / full sync (behind a warning), the result
    bool dev_open_ = false, dev_confirm_ = false;
    int dev_seen_ = 0;                                        // the last finished job taken in (NetClient::DevStatus::seq)
    // ---- shared
    void ingame_menu();  // Esc in a match: live options, leave [U-207]
    void back_key(bool typing);  // Esc (and the gamepad's B / Start): a text field lets go, the in-game menu closes, a screen goes back
    // ---- [U-771] gamepads in the menus (app.cpp): the focus moves between buttons, A clicks, B goes back; a chord bound in Options
    void pad_menu(const SDL_Event& e);
    void pad_menu_frame();          // the left stick moves the focus (repeating), the right one scrolls
    void pad_focus_to(int dx, int dy);
    void pad_test();                // (a test: EM_PAD — a virtual gamepad pressed and pushed at set times)
    void touch_test();              // (a test: EM_TOUCH — fingers down, moved and lifted at set times)
    [[nodiscard]] std::vector<std::string> due_test_steps(std::string_view script, std::size_t& done) const;
    bool touch_layer_ = false;      // the match's touch layer has the fingers (SDL's mouse from a finger is off)
    SDL_JoystickID pad_menu_id_ = 0;
    double pad_nav_at_ = 0;
    int pad_bind_wait_ = -1;        // Options → Controls → Gamepad: waiting for a button for this action
    int controls_tab_ = 0;          // … the Controls page shows: 0 the keys, 1 the gamepad's buttons, 2 touch
    // [U-771] the size of the UI and the match (Settings::ui_scale): the renderer's logical size = the pixels / it (not in a maker)
    [[nodiscard]] float ui_scale() const;
    void apply_ui_scale();
    int logical_w_ = 0, logical_h_ = 0;

    AppOptions opt_;
    SDL_Window* win_ = nullptr;
    SDL_Renderer* ren_ = nullptr;
    std::string renderer_name_;
    Settings set_;
    gfx::Ui ui_;
    NetClient net_;
    Resources res_;
    std::string collection_packs_;  // [U-776] same source as the offline roster
    bool confirm_server_delete_ = false;
    bool valid_server_address();
    Audio audio_;
    std::unique_ptr<GameView> view_;
    std::unique_ptr<net::Server> server_;
    std::jthread server_thread_;
    std::uint64_t secret_ = 0;
    Screen screen_ = Screen::Menu, back_ = Screen::Menu;
    std::string status_;
    double now_s_ = 0;
    // ---- menu fields
    std::string port_ = "7777", tick_ = "128", host_name_ = "My elemental-moba game", host_motd_ = "Have fun!";
    bool force_tex_ = false, dup_names_ = false, registration_ = false, soft_cap_ = false, bans_ = false;
    bool own_emotes_ = true;  // [U-414] host option: pass players' own emotes on
    bool dev_share_ = false;  // [U-735] host option: players share their makers' files through this server (lobby only)
    bool last_hit_ = false;   // [U-765] host option: the last-hit marker may be shown
    bool queue_mode_ = false; // [U-423] dedicated server option
    bool ranked_ = true, matchmaking_ = true, pick_timer_ = true;  // [U-276]
    bool match_accept_ = true, pick_ends_ = true;  // [U-623] dedicated server options
    bool host_watch_ = false;                       // [U-584] Host a match: I only watch
    bool voice_team_ = true, voice_near_ = true, voice_all_ = false;  // [U-553]
    bool practice_tools_ = false;  // [U-571]
    std::uint8_t platforms_ = net::kAllPlatforms;
    std::string direct_addr_ = "127.0.0.1:7777", edit_name_, edit_addr_, edit_pass_, host_pass_;  // [U-374]
    // [U-371] post-game
    int graph_kind_ = 0;
    bool graph_teams_ = false;  // [U-585] the graphs: one line per team (sums) instead of one per player
    int post_view_ = 0;         // [U-587] 0 statistics, 1 the damage record (also Alt held), 2 loadouts and the keystones' effects
    std::string post_chat_;
    std::uint32_t report_target_ = 0;
    std::string report_text_;
    Screen server_edit_origin_ = Screen::Multiplayer;
    int edit_index_ = -1, selected_server_ = -1;
    std::vector<std::future<ServerInfo>> pings_;
    std::vector<ServerInfo> infos_;
    // ---- champion select
    int pick_team_ = 0, pick_champ_ = -1, pick_q_ = -1, pick_f_ = -1, pick_g_ = -1, pick_setup_ = -1;
    bool pick_q_locked_ = false;
    std::string practice_with_;  // [U-707] the champion maker's "Test in practice": its file (that champion is picked in the lobby)
    std::string pending_practice_name_;  // resolve once, against the new lobby roster
    [[nodiscard]] int practice_champ() const;
    int pick_pos_ = 255, pick_pos2_ = 255;  // [sec-roles] [U-687] my League position choices (first, second; 5 = Fill)
    Loadout pick_loadout_;
    std::string search_;
    int filter_role_ = -1, filter_element_ = -1;
    int filter_edition_ = 0;
    bool filter_fav_ = false, filter_non_mage_ = false;
    int ban_pick_ = -1;
    std::string chat_text_;
    net::Chat chat_channel_ = net::Chat::Team;
    gfx::LogBox chat_log_;  // [U-737] the lobby chat's lines: wrapped, clipped, scrolled
    Cursors cursors_;       // [U-727] our mouse cursor (the Equalist glove) and its click sparks
    bool ready_ = false;
    // ---- collection
    int build_selected_ = -1, setup_selected_ = 0;
    int info_champ_ = 0;
    std::string info_query_;
    std::string skin_nick_edit_;  // [fin-ui][U-98]
    int info_tab_ = 0;  // [U-325] 0 = kit, 1..4 = the magic stance of an element (non-benders)
    OrbitView info_orbit_ = OrbitView::at(1.5707963f, 0.2f, 0.05f);  // [U-743] the champion page's 3D model: drag turns it, the wheel zooms
    double info_orbit_t_ = 0;
    ItemBrowser shop_;
    // ---- state
    double match_start_s_ = -1, loading_since_ = -1, over_since_ = -1;
    int load_sent_pct_ = -1;    // [U-721] my loading progress the server has (−1: none sent yet) …
    double load_sent_at_ = 0;   // … sent then
    bool load_shot_done_ = false;  // [U-721] (a test: EM_LOADING_SHOT taken)
    bool quit_ = false, shot_done_ = false, ingame_menu_ = false;
    int exit_code_ = 0;  // [final-net2] run()'s result: 1 = an autotest that could not play (refused, cut off)
    int menu_frames_ = 0;
    void screen_tour();  // [fin-ui] (EM_SCREEN_TOUR: every menu screen, page and tab in one run)
    int open_maker_ = 0;                // [U-529] 1 champion, 2 map, 3 item, 4 loadout, 5 unit: opens inside this window
    void run_maker();
    int options_page_ = 0;
    int cam_tune_page_ = -1;  // [U-706] Options → Camera: whose angles are shown (−1 = the camera in use)
    int reset_all_armed_ = 0;  // [U-571]
    FaceTrack face_preview_;  // [U-551] the face, seen in Options before a match
    std::vector<std::string> cameras_;  // [U-635] the cameras' names for Options (listed when the page opens, and by "Refresh")
    bool cameras_listed_ = false;
    SoundKeys voice_preview_;         // [U-705] voice control, heard in Options before a match
    std::vector<std::string> mics_;   // [U-705] the microphones' names (listed when the page opens, and by "Refresh")
    bool mics_listed_ = false;
    int voice_cal_step_ = -1;         // [U-705] calibration: the sound the player says now (−1 = none)
    int bind_wait_ = -1;             // Controls page: waiting for a key for this action
    std::string last_key_ = "none";  // keyboard diagnostics
    int key_count_ = 0;
    bool autotest_picked_ = false, autotest_started_ = false;
    double autotest_full_t_ = -1;  // [final-net2] when the lobby had --wait players (Start waits for their picks)
    double autotest_queue_t_ = -10;  // (EM_AUTO_QUEUE / EM_AUTO_ACCEPT: the last answer sent)
};

}  // namespace em
