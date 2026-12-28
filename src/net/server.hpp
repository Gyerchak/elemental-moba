#pragma once
#include <SDL3/SDL.h>
// [X-01][U-102][U-103][U-211] Authoritative match server over enet. Runs the World at a fixed tick
// (default 128 Hz) and sends only numbers and results; the client draws everything.
// Used three ways: practice (loopback + bots [U-100]), host match (host plays too), dedicated server.
//
//   server.cpp        port, sending, the fixed-tick loop, disconnects
//   server_lobby.cpp  hello, lobby, draft + bans, chat channels, skins, server-list ping
//   server_match.cpp  match start, snapshots, terrain diffs, final statistics, back to the lobby
#include "net/ranking.hpp"
#include "net/loading.hpp"
#include "net/accounts.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

#include "game/world.hpp"
#include "net/dev_share.hpp"  // [U-735]
#include "net/protocol.hpp"
#include "net/skin_token.hpp"

struct _ENetHost;
struct _ENetPeer;

namespace em::net {

// [U-667] one effect as the snapshot sends it (server_match.cpp; also em_view3d's effect records)
[[nodiscard]] NetFx net_fx(const World& W, const Effect& e);

struct ServerConfig {
    // ---- identity (server list [U-212])
    std::string name = "elemental-moba server";
    std::string motd = "Welcome!";
    std::string password;                 // [U-374] empty = none
    bool voice_team = true, voice_near = true, voice_all = false;  // [U-553] what voice this server allows: the team radio, near (proximity), one shared channel
    int voice_port = 0;                   // [U-553] UDP; 0 = the game port + 1
    std::string bind_ip;                  // [U-537] the address it listens on (empty = all network cards of this PC)
    std::string public_ip;                // [U-537] the address others use from outside (only shown and copied: it belongs to the router)
    bool allow_spectators = true;         // [X-20] players may join to watch
    bool record_replays = true;           // [X-19] replays/<date>_<map>.emr (small: commands only)
    bool moderation = false;
    int replay_max_count = 0, replay_max_hours = 0;
    // [U-771] any client may list this server's stored matches and download one to watch (Multiplayer → Server replays, the phone);
    // a match whose files are bigger than share_replays_kb is listed but not sent
    bool share_replays = true;
    int share_replays_kb = 4'096;
    std::string replay_file;              // [X-19] this server plays that replay to whoever joins
    std::string version = std::string(kVersion);  // [U-95] the game version this server runs (official or versions/<name>)
    std::string own_game;  // installed game ID, separate from the version within it
    std::uint16_t port = kDefaultPort;
    // ---- simulation
    std::uint32_t tick_hz = 128;          // [U-102][U-103] default 128 Hz
    int snap_div = 2;                     // snapshot every N ticks [X-93]
    bool soft_cap = false;                // [X-45]
    std::int64_t start_ms = 0;            // sky clock offset
    std::int64_t first_wave_ms = 65'000;
    // ---- who may play
    bool practice = false;                // [U-100] cheats on, bots fill
    bool practice_tools = false;          // [U-571] any game: every player has the practice tools (cheats, sizes, developer view)
    bool loopback_only = false;
    std::uint64_t host_secret = 0;        // the hosting client proves it is the host
    bool allow_duplicate_names = false;   // [U-102]
    bool registration = false;            // [U-103] unique nicknames: every player registers a nickname with a password, then logs in (accounts.hpp)
    std::uint8_t allowed_platforms = kAllPlatforms;  // [U-213] default: every system
    // ---- draft [U-181]
    bool bans = false;                    // ban phase: OFF in the draft modes for now
    int pick_seconds = 0;                 // [U-276] lobby timer (0 = off: the host starts). When it ends: everybody picked →
                                          // the match starts; somebody did not → the lobby is disbanded (they are sent away)
    // ---- ranking [U-276]
    bool ranked = true;                   // MMR + LP after every match (not in practice)
    bool matchmaking = true;              // balance the teams by MMR when the match starts
    // ---- content
    bool force_server_textures = false;   // [U-102]
    bool allow_custom_champions = true;   // [U-210][U-277] own champions; their files are sent to every player who joins
    bool players_are_bots = false;        // test / autoplay: bots drive the human slots too
    std::uint16_t features = 0;           // [U-478] switched-on Feature bits (the map's default; the lobby owner changes them)
    // [U-698][U-700] the entering-game pipeline (match/pipeline.hpp): the lobby's resource packs (in order, the first wins: players who
    // have them use them after their own), the server's own rule lines (level Rules: "rule.crit_damage 200; allow.denies 0; hud.stats …"),
    // whether the lobby owner may switch the game version (the server must have it; players without it download it), the game loadout
    // the lobby picked last (only shown)
    std::string packs, rules, game_loadout;
    std::string parts;  // [U-742] the lobby owner's setup parts ("turret league_s9; fountain dota_7.42": match/setup_parts.hpp)
    bool lobby_versions = true;
    std::uint8_t preset = 0;              // [U-691] [sec-modes] the mode preset (mode_presets()) and the blocks the owner switched
    std::uint64_t blocks = 0;
    std::uint8_t ruleset = 0;             // [U-416][U-454] RuleSet: 0 all systems, 1 only LoL-like, 2 only Dota-like, 3 Smite-like [U-614]
    std::uint8_t mode = 0;                // [U-454] GameMode: 0 Classic, 1 Blind Pick, 2 All Random
    int map = 0;                          // [U-420] index in maps(); the lobby owner may change it before the match
    bool queue_mode = false;              // [U-423] matchmaking: players queue for a map + mode, the server makes random teams
    int queue_min = 2;                    // [U-423] players in the same queue that start a match (bots fill the teams)
    bool match_accept = true;             // [U-623] queue: everyone accepts a found match within accept_seconds (like League)
    int accept_seconds = 12;
    bool pick_timeout_ends = true;        // [U-623] the pick time ran out and somebody did not pick: the champion select ends
                                          //         (off: the time stays at 0, they can still pick; the match starts when all did)
    bool allow_own_emotes = true;         // [U-414] players' own emotes are sent to everyone (separate from skins)
    // [U-721] the loading screen: the match starts when every player has loaded, not before load_min_s; somebody not loaded by
    // load_max_s disbands the game (everyone back in the lobby). (Tests: EM_LOAD_MIN_S / EM_LOAD_MAX_S.)
    bool load_pauses = true;  // [U-788] players can delay the start up to the original loading deadline
    int load_min_s = kLoadMinS, load_max_s = kLoadMaxS;
    // [U-722] the pause, Dota-like (/pause, /unpause in the chat): every player once per pause_cooldown_s of match time, a team's
    // pauses at most pause_team_s in all (0 = no limit); practice: no limits, no countdowns
    bool pauses = true;
    int load_pause_mode = 0, pause_mode = 1; // 0 individual, 1 team majority, 2 majority of all, 3 everyone
    bool surrender = true;
    int surrender_pct = 100, surrender_enemy_yes = 1, vote_seconds = 25;
    int pause_cooldown_s = 300, pause_team_s = 600;
    bool chat_system = true;  // [U-737] the server's own chat view (em_server, the console) shows the system messages (the game client: hidden by default)
    // [U-735] sharing development data (off by default): players send their makers' files to the collection (server_data/shared_dev/)
    // and download them, in the lobby while no match runs. Limits: per file, per upload (one press of Send), the whole collection
    bool dev_share = false;
    int dev_share_file_kb = 16'000, dev_share_upload_mb = 64, dev_share_total_mb = 1'024;
    // [U-765] the last-hit marker (a mark on a minion / monster my next autoattack kills): off by default; while off nobody sees it
    // (a practice game of my own on this PC: the player's setting alone decides)
    bool last_hit_marker = false;
    // [U-752] the level every bot starts with (server.cfg bot_level: a name — intro, beginner, intermediate, expert, master — or 0 … 4);
    // the lobby owner then picks one per bot
    BotLevel bot_level = kDefaultBotLevel;
};

// [U-587] one match of the match history (replays/<date>_<map>.emh, written by the server that ran it), read back for the list + details
struct MatchHistory {
    std::string version, map_id, server;
    std::uint8_t mode = 0, ruleset = 0, practice = 0, winner = 255;
    std::int64_t ms = 0;                 // how long it lasted
    std::vector<FinalRow> rows;
    std::vector<std::string> names;      // the players' names, in the order of rows
    std::vector<NetTimeline> timeline;
};
// false: not readable here (another build of the game, a damaged file) — why in *error
bool read_match_history(const std::string& path, MatchHistory& out, std::string* error = nullptr);

class Server {
public:
    explicit Server(ServerConfig cfg);
    ~Server();
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    using ChampionFiles = std::span<const std::pair<std::string, std::string>>;
    bool start(std::string* error = nullptr, ChampionFiles enabled = {});  // binds the port
    // [U-782] Practice and replay viewers in this process share the offline
    // roster. A dedicated server can also have practice enabled.
    [[nodiscard]] bool uses_local_roster() const {
        return cfg_.loopback_only && cfg_.host_secret != 0 && cfg_.allow_custom_champions &&
               (cfg_.practice || !cfg_.replay_file.empty());
    }
    void run(std::stop_token stop);            // blocking loop
    [[nodiscard]] std::uint16_t port() const { return cfg_.port; }
    [[nodiscard]] bool archived_match() const { return replaying_ && replay_.archived; }
    [[nodiscard]] const auto& archived_roster() const { return custom_files_; }
    [[nodiscard]] std::int64_t replay_total_ms() const { return replay_total_ms_; }  // [U-549]

    // status for the host / dedicated-server screen
    std::atomic<int> players{0};
    std::atomic<bool> in_match{false};
    std::atomic<std::int64_t> match_ms{0};
    std::atomic<double> tick_load{0};  // fraction of the tick budget used
    std::atomic<int> tick_cs{0};       // [U-330] the server's own work per tick, average of the last second, in 0.01 ms (sent in snapshots)
    // [U-737] the server's own view of its chat (em_server's window, the console): the last lines it passed on, newest last (whispers
    // stay private: not kept); chat_lines counts every line kept so far (a view asks for the lines again only when it grew)
    struct LogLine {
        Chat channel = Chat::Lobby;
        std::uint8_t team = 0;  // a team line: whose
        std::string from, text;
    };
    [[nodiscard]] std::vector<LogLine> chat_log() const;
    [[nodiscard]] std::vector<LogLine> chat_since(std::uint64_t& seen) const;  // the lines after `seen` of them (a console prints them); seen = all now
    std::atomic<std::uint64_t> chat_lines{0};
    struct ReplayChampion {
        std::uint8_t team = 0, bot = 0;
        std::int32_t champ = 0, q = -1, f = -1, g = -1, slot_id = -1;
        std::string name;
        Loadout loadout;
        std::uint8_t position = 255;  // [sec-roles] [U-687] its League position (255 none)
        BotLevel level = kDefaultBotLevel;  // [U-752] its bot's level (a player's: the level of the bot that takes over when it leaves)
        std::string champion;         // [U-769] the champion's name, read from a replay file (start_replay_match finds its index by it)
        std::string skin_key;
        std::uint32_t playback_unit = 0;
    };
    struct ReplayEvent {
        std::uint64_t tick = 0;
        std::uint8_t type = 0;  // 0 command, 1 a bot takes over, 2 the player is back, 3 checksum
        std::uint32_t unit = 0;
        Cmd cmd{};
        std::uint64_t value = 0;
    };

private:
    // [U-103] what a player said in its Hello, kept while its login is checked (registration servers)
    struct Hello {
        std::string name;
        std::uint64_t secret = 0;
        std::uint8_t platform = 0;
        bool allow_skins = true, watching = false;
        AccountMode account = AccountMode::None;
        Bytes16 cnonce{}, snonce{}, salt{};
        std::uint32_t iterations = 0;
        std::int64_t asked_ms = -1;  // when the login question went out (−1 = no login running)
    };
    struct Player {
        _ENetPeer* peer = nullptr;
        LobbySlot slot;
        std::int64_t swap_ms = 0;  // [sec-roles] [U-687] when slot.swap_ask was asked (it waits lol::kSwapAskMs)
        std::uint8_t redraws = 0;  // [sec-modes] redraws left in a random-with-bench champion select
        std::uint32_t unit = 0;
        std::int64_t waves_sent_ms = -1;
        std::int64_t hits_sent_ms = -1;
        std::int64_t rewards_sent_ms = -1;
        std::int64_t mixes_sent_ms = -1;  // [U-640]
        std::int64_t fail_sent_ms = -1;
        struct SentUnits { std::uint64_t tick = 0; std::vector<NetUnit> units; std::vector<NetScore> scores; NetMe me{};  // [U-572] what was sent (units sorted by id)
                                 std::array<std::vector<std::uint8_t>, kSnapParts> parts; };  // ([U-748] the slow parts as their bytes)
        std::array<SentUnits, kSnapBases> sent{};
        std::uint64_t acked = 0;  // the last snapshot the client got whole
        bool connected = false;
        bool joined = false;        // said Hello (a server-list ping never does)
        bool spectator = false;     // [X-20] only watches
        std::uint8_t spec_team = 0; // … whose vision it sees
        bool allow_skins = true;    // [U-98] wants other players' skins
        std::uint64_t secret = 0;   // [U-276] identifies the player for the ranking
        std::uint32_t voice_token = 0;  // [U-553] what the voice server checks
        std::vector<std::uint8_t> skin;  // [U-200] BMP bytes
        std::string skin_kit, skin_key;
        void clear_skin() {
            skin.clear();
            skin_kit.clear();
            skin_key.clear();
            slot.has_skin = false;
        }
        void check_skin(int champ) {
            if (skin_kit != skin_kit_name(champ)) clear_skin();
        }
        std::array<std::pair<std::vector<std::uint8_t>, std::vector<std::uint8_t>>, 4> emotes;  // [U-414] PNG + WAV
        Hello hello;                       // [U-103]
        std::vector<std::string> friends;  // [U-182] the friend list its client keeps for this server …
        std::vector<std::string> asked;    // … the friend requests it sent that wait for an answer
        std::vector<std::pair<std::string, std::uint8_t>> friends_sent;  // … and the online friends it was told last
        std::uint8_t rerolls = 0;          // [U-690] (sec-smite) random champions (rule random_god): rerolls used this champion select
        std::uint8_t load_pct = 0;         // [U-721] how much of the match its client has loaded (100 = ready to play)
        bool load_hold = false;           // [U-788] independent of asset progress and in-game pauses
        std::vector<std::uint32_t> selection;
        std::map<std::uint32_t, std::uint32_t> controllers;
        std::int64_t control_sent = -1;
        bool load_back = false;            // [U-721] came back into a running match: its bot plays on until it has loaded
        std::int64_t pause_again_ms = 0;   // [U-722] the match time from which it may pause again
        std::int64_t replays_asked_ms = -10'000;  // [U-771] its last ReplayList / ReplayGet (one a second)
        bool unpause_vote = false;         // [U-722] it asked to unpause this pause
        struct DevUpload {                 // [U-735] its upload of development files now (Begin … End)
            bool open = false;
            std::uint64_t bytes = 0;
            std::uint16_t stored = 0, refused = 0;
        } dev_up;
        // a new match (or a new connection): whole snapshots again, and every "sent until" mark from 0 (the match clock
        // starts again: the marks of the last match hid the hits, waves, rewards, notices and lights of the next one)
        void new_match() {
            acked = 0, sent = {};
            waves_sent_ms = hits_sent_ms = rewards_sent_ms = mixes_sent_ms = fail_sent_ms = -1;
            load_hold = false;
            selection.clear(), controllers.clear(), control_sent = -1;
            load_pct = 0;  // [U-721] (a new connection loads the match again)
        }
    };
    // server.cpp
    void send(_ENetPeer* p, const Writer& w, bool reliable);
    void broadcast(const Writer& w, bool reliable);
    void drop(int pid);
    // [U-277] own champions: (file name, text) in roster order; loaded at start, sent to every joining player
    std::vector<std::pair<std::string, std::string>> custom_files_;
    std::size_t own_files_ = 0;  // [U-719] how many of custom_files_ are own champions (the rest: the champions the lobby's packs carry)
    // [roster16] own / pack champion files that did not join ("Champion <name> did not join: <why>", logged once), the own ones first
    // (own_refused_ of them): the lobby is told when its packs change, a joining player gets them all
    std::vector<std::string> refused_;
    std::size_t own_refused_ = 0;
    void send_custom_maps(Player& p);  // [U-518]
    // [X-19][X-20] server_replay.cpp
    struct ReplayData {
        MatchConfig config{};
        std::uint32_t rng = 1;
        std::vector<ReplayChampion> champions;
        std::vector<ReplayEvent> events;
        bool archived = false;
        std::string numbers, map, rules, parts;
        std::vector<std::pair<std::string,std::string>> roster;
    } replay_;
    bool replaying_ = false, replay_saved_ = false, replay_off_ = false;
    std::size_t replay_next_ = 0;
    int replay_speed_pct_ = 100;  // 0 = paused
    std::int64_t replay_total_ms_ = 0;  // [U-549]
    [[nodiscard]] std::uint64_t world_checksum() const;
    void replay_note_champion(const ReplayChampion& c);
    void replay_note(std::uint8_t type, std::uint32_t unit, const Cmd& c = {}, std::uint64_t value = 0);
    void save_replay();
    void capture_replay();
    // Independent position/health track. Its wire schema never contains C++ object layouts.
    Writer track_;
    std::int64_t track_at_ = 0;
    std::map<std::uint32_t, std::array<int, 3>> track_last_;
    void prune_replays();
    std::int64_t next_prune_ = 0;
    struct Participant { std::string id, name; int reports = 0; };
    std::map<std::uint32_t, Participant> participants_;
    std::int64_t last_match_ms_ = 0;
    std::filesystem::path review_dir() const;
    std::string player_key(std::uint64_t secret) const;
    std::string banned(std::uint64_t secret) const;
    bool audit(std::string_view kind, const Participant& by, std::string_view text, std::uint32_t target = 0);
    void begin_review();
    void on_report(Player& p, Reader& r);
    std::uint32_t control_source(const Player& p, std::uint32_t id) const;
    void update_control(Player& p, bool force = false);
    void on_selection(Player& p, Reader& r);
    void issue_order(Player& p, const Cmd& cmd);
    std::string match_stem_;                 // [U-587] <date>_<map> of this match: its replay (.emr) and its history record (.emh)
    [[nodiscard]] const std::string& match_stem();
    void save_history(const std::vector<FinalRow>& rows);
    void put_timeline(Writer& w) const;  // [U-755] the graphs' points (the Timeline message and the history file)
    void send_match_files();
    bool load_replay(std::string* error);
    // [U-771] a replay file's match: its settings, champions and commands (also its build's protocol, version and map); false = not readable
    static bool read_replay(std::span<const std::uint8_t> data, ReplayData& out, std::uint16_t& proto, std::string& version, std::string& map_id,
                            std::string* error, bool summary_only = false);
    // [U-771] the stored matches for any client (ReplayList / ReplayGet): cache the entries of the newest matches
    struct StoredMatch {
        std::uintmax_t bytes = 0;
        std::filesystem::file_time_type replay_time{}, history_time{};
        std::vector<std::uint8_t> entry;
    };
    std::map<std::string, StoredMatch> stored_;
    [[nodiscard]] bool replay_share_ok(Player& p, Reader& r);  // the switch, the password, one ask a second (else the refusal is sent)
    void on_replay_list(Player& p, Reader& r);
    void on_replay_get(Player& p, Reader& r);
    void start_replay_match();
    void replay_step();
    void load_custom_champions(ChampionFiles enabled);
    void pack_champions(bool register_now);  // [U-719]
    void lobby_pack_champions();             // [U-719] (server_lobby.cpp)
    void send_custom_champions(Player& p);
    // server_lobby.cpp
    void receive(int pid, Reader& r);
    void on_hello(int pid, Reader& r);
    void on_pick(Player& p, Reader& r);
    void on_ban(Player& p, Reader& r);
    void on_chat(Player& p, Reader& r);
    void on_skin(Player& p, Reader& r);
    void on_status_query(Player& p, Reader& q);  // ([U-182] q: the friends asked about)
    void send_lobby();
    // [U-784] Only the Hollow Altars trios have a strict cap. The same map also hosts a six-a-side event.
    static constexpr int kHollowSeats = 3;
    [[nodiscard]] static bool hollow_trios(std::uint8_t preset);
    [[nodiscard]] std::array<int, 2> hollow_counts() const;
    [[nodiscard]] bool hollow_fits(std::uint8_t preset, const Player* notify);
    [[nodiscard]] int queue_capacity(int map) const;
    // [U-691] [sec-modes] champion select of the mode (pick.mode): random champions with a team bench and redraws
    std::array<std::vector<ChampId>, kMaxTeams> bench_;  // one per team (the slot's team index; [roster16] was int8)
    // [U-752] each team's bots' levels: seat k = the k-th bot that fills the team (kept for the lobby's life: every match uses them)
    std::array<std::array<BotLevel, kMaxBotSeats>, kMaxTeams> bot_levels_{};
    void on_bot_levels(Player& p, Reader& r);
    [[nodiscard]] bool on_any_bench(ChampId c) const;    // some team's bench holds it
    void deal_bench();
    [[nodiscard]] int pick_mode() const;
    // [U-103] joining after the checks (and the login on a registration server); a refusal says why and closes the connection
    void reject(Player& p, std::string_view why);
    void join(int pid, Hello h);  // (a copy: a reconnect clears the Player that held it)
    void start_login(int pid, Hello h);
    void on_login(int pid, Reader& r);
    void check_logins();  // a login question nobody answers in 20 s closes the connection
    Accounts accounts_;
    struct LoginTries { std::int64_t since_ms = 0; int tries = 0, fails = 0; };
    std::map<std::uint32_t, LoginTries> login_tries_;  // [U-103] per address: logins in the last 15 min (rate limit)
    // [U-182] friends: requests, answers, removals; who is online is sent to each player when it changes (send_friends)
    void on_friend(Player& p, Reader& r);
    void send_friends();
    std::int64_t friends_ms_ = 0;
    double tick_sum_ms_ = 0;  // [U-330] the ticks of this second
    int tick_n_ = 0;
    std::int64_t tick_avg_at_ = 0;
    // [U-636] picks / bans mark the lobby changed; it is sent at most every 50 ms (each pick sent the whole lobby to everyone at once:
    // n players picking fast = n x n messages)
    bool lobby_dirty_ = false;
    std::int64_t lobby_sent_ms_ = 0;
    // [U-636] the pick of a player who left the lobby: they get it back when they join again before the match (name + secret)
    struct LeftPick {
        std::string name;
        std::uint64_t secret = 0;
        LobbySlot slot;
    };
    std::vector<LeftPick> left_picks_;
    void send_chat(Chat ch, std::string_view from, std::string_view text, const Player* team_of, const Player* to);
    mutable std::mutex log_mx_;  // [U-737] chat_log(): read from the window's thread
    std::vector<LogLine> log_;
    [[nodiscard]] bool champion_banned(int champ) const;
    void end_bans();  // [U-636]
    // [U-735] server_devshare.cpp: the shared development data (the collection; the players' lists, uploads, downloads)
    DevCollection dev_;
    void on_dev_share(Player& p, Reader& r);
    void dev_done(Player& p, DevOp op, DevRefuse why, int done, int refused, std::uint64_t bytes);
    // server_match.cpp
    void start_match();
    void send_match_start(Player& p);
    void send_skins(const Player* only = nullptr);       // (only: to one player who came in during the match)
    void send_own_emotes(const Player* only = nullptr);  // [U-414]
    void on_emote(Player& p, Reader& r);
    void send_snapshot(Player& p);
    // [U-748] one round of snapshots builds the unit table and the scoreboard once per team (they were built again for every
    // player: with 10 players 5× the same work); cleared before every round
    struct SnapCache {
        std::uint64_t tick = 0;
        Team team{};
        bool spectator = false;
        std::vector<NetUnit> units;
        std::vector<NetScore> scores;
    };
    std::vector<SnapCache> snap_cache_;
    void send_all_cells(Player& p);
    void finish_match();  // final statistics, then back to the lobby
    void back_to_lobby();  // the match is over or disbanded: everyone in the lobby again
    // [U-721] the loading screen: the world stands still until every player has loaded (at least load_min_s, at most load_max_s)
    bool loading_ = false, load_dirty_ = false;
    std::int64_t load_from_ms_ = 0, load_sent_ms_ = 0, hold_snap_ms_ = 0;
    int load_min_ms_ = kLoadMinS * 1000, load_max_ms_ = kLoadMaxS * 1000;
    [[nodiscard]] bool must_load(const Player& p) const { return (p.unit && !p.spectator) || (replaying_ && p.connected && p.joined); }
    void begin_loading();
    void step_loading();
    void send_load_state(LoadPhase phase, const std::vector<std::string>& late = {}, Player* only = nullptr);
    // [U-722] the pause (Dota-like): a countdown before it stops (none when somebody is disconnected), the pausing team may unpause
    // at once, the others after kUnpauseWaitMs (kUnpauseWaitDcMs when the pausing side has somebody disconnected) or by everyone's vote
    struct Pause {
        PausePhase phase = PausePhase::Running;
        int by = -1;                // the player who paused
        Team team = Team::FireNation;
        std::int64_t until_ms = 0;  // wall clock: the countdown ends
        std::int64_t from_ms = 0;   // wall clock: it stands still since
        std::int64_t counted_ms = 0, sent_ms = 0;
        std::array<std::int64_t, kMaxTeams> used_ms{};  // pause time used per team (team_slot), this match
    } pause_;
    [[nodiscard]] bool held() const { return loading_ || pause_.phase == PausePhase::Paused || pause_.phase == PausePhase::Resuming; }
    struct Ballot {
        Proposal type = Proposal::None;
        std::uint32_t proposer = 0;
        Team team = Team::Neutral;
        std::int64_t deadline = 0, sent = 0;
        std::map<std::uint32_t, int> votes;  // keyed by the authoritative unit, never the connection slot
        int needed = 0;
        std::string name;
    } ballot_;
    std::uint32_t ballot_serial_ = 0;
    void start_vote(Player& p, Proposal type, int mode = 1);
    void cast_vote(Player& p, bool yes);
    void step_vote(bool force = false);
    void close_vote();
    void pause_command(Player& p, bool pause, bool approved = false);
    [[nodiscard]] std::int64_t unpause_wait_ms(const Player& p) const;  // until its /unpause alone counts (0 = now)
    void resume(std::string_view why);
    void step_pause();
    void send_pause_state();

    [[nodiscard]] bool last_hit_on() const { return cfg_.last_hit_marker || (cfg_.practice && cfg_.loopback_only); }  // [U-765]

    ServerConfig cfg_;
    _ENetHost* host_ = nullptr;
    std::vector<Player> players_;
    // [U-553][U-554] the voice server: its own program; it learns from here who is who and where
    SDL_Process* voice_ = nullptr;
    std::int64_t voice_pos_ms_ = 0;
    void voice_start();
    void voice_line(const std::string& l);
    void voice_join(const Player& p, int pid);
    void voice_positions();
    void send_voice_info(Player& p, int pid);
    std::unique_ptr<World> world_;
    std::size_t feed_sent_ = 0;
    DraftPhase phase_ = DraftPhase::Picking;
    std::int64_t over_ms_ = -1;  // match time when it ended
    std::vector<Writer> end_msgs_;  // [U-755] GameOver, Timeline, FinalStats: whoever reconnects or watches while the result is shown gets them too
    std::int64_t skip_to_ms_ = 0;               // [cmp-lol] test hook EM_SKIP_MIN: played at once up to then (by the bots), in pieces …
    std::vector<std::uint32_t> skip_humans_;    // … the players' champions, given back to them then
    std::int64_t over_ticks_ = 0;
    Ratings ratings_;                       // [U-276]
    std::int64_t lobby_deadline_ms_ = -1;
    int owner_ = -1;                        // [U-422] the lobby owner (player index): map, rule set, start, hand over
    void pick_owner();                      // after the owner left
    void try_pop_queue();                   // [U-423]
    void start_queue_match(std::vector<Player*> group);  // [U-423] map + mode of the queue, random teams, the pick timer
    std::int64_t accept_deadline_ms_ = -1;  // [U-623] a found match waits for every "accept" until then (−1 = none)
    void check_accept(bool declined);   // [U-276] steady-clock ms when the pick timer ends (−1 = not running)
    void lobby_timer();
    [[nodiscard]] static std::int64_t wall_ms();
};

}  // namespace em::net
