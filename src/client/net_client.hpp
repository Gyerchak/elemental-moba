#pragma once
// [X-01][X-02][U-173] Client side of the protocol. A dedicated network thread services enet every
// millisecond (acks + packets are not delayed by the frame rate); the game thread reads the decoded
// state in poll(). Pure data — rendering lives in game_view / hud.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <future>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "core/grid.hpp"
#include "game/world.hpp"
#include "net/accounts.hpp"
#include "net/dev_share.hpp"  // [U-735]
#include "net/protocol.hpp"
#include "net/skin_token.hpp"
#include "net/loading.hpp"

struct _ENetHost;
struct _ENetPeer;

namespace em {

struct Snapshot {
    std::uint64_t tick = 0;
    std::int64_t now_ms = 0;
    std::int32_t kills[2] = {};
    std::vector<net::NetUnit> units;
    std::vector<net::NetFx> fx;
    std::vector<net::NetFxPoly> fx_polys;  // [U-510]
    std::vector<net::NetTether> tethers;  // [U-456]
    std::vector<net::NetLight> lights;
    std::vector<net::NetPath> paths;  // [U-203]
    std::vector<net::NetPing> pings;  // [U-246]
    std::vector<net::NetCloud> clouds;  // [U-241]
    std::vector<net::NetWallHp> walls;  // [U-288] damaged wall pieces
    std::vector<net::NetCamp> camps;    // [U-365] jungle camps + respawn timers
    net::NetObjectives objectives{};    // [U-689] [sec-epic] the League-like objectives (on = 0: none in this match)
    std::vector<net::NetCompanion> companions;  // [U-407]
    std::vector<net::NetPickup> pickups;        // [U-657] items / runes on the ground, couriers
    bool has_mode = false;                      // [U-691] [sec-modes] the League mode blocks (NetMode) …
    net::NetMode mode{};
    std::vector<net::NetModePoint> points;      // … and the capture points
    std::vector<net::NetWallSeg> segs;          // [U-443] wall segments (drawn rotated)
    std::vector<net::NetFalcon> falcons;  // [U-235]
    std::vector<net::NetGhost> ghosts;
    std::vector<net::NetUnit> veiled;  // [sec-vision] [U-688] shimmers / silhouettes of units my team does not see (NetUnit::vis)
    std::vector<net::NetScore> scores;
    net::NetMe me{};
    std::uint16_t server_tick_cs = 0;  // [U-330] the server's own time per tick (average of a second), 0.01 ms
    double arrived = 0;  // local seconds
};

struct RosterEntry {
    std::uint32_t id = 0;
    std::uint8_t team = 0;
    ChampId champ = 0;  // [roster16] was int8
    PickId q = 0, f = -1, g = -1;  // [leftovers] was int8
    std::string name;
    Loadout loadout{};  // [U-586] (a server without it: nothing picked)
    bool reportable = false;
};

struct LocalWave {
    net::NetWave w;
    double born = 0;  // local seconds
};
struct LocalHit {
    net::NetHit h;
    double born = 0;
    std::uint8_t stage = 0;  // Freeze the observed stage for this hit's entire lifetime.
};
struct LocalReward {
    net::NetReward r;
    double born = 0;
};
struct LocalMix {  // [U-640]
    net::NetMix m;
    double born = 0;
};
struct TextLine {
    std::string text;
    double born = 0;
};
struct LocalAnnounce {  // [U-263]
    net::NetAnnounce a;
    double born = 0;
};
struct DeathRecapView {  // [U-262]
    std::uint32_t killer = 0;
    std::vector<net::NetRecapHit> hits;
    std::vector<net::NetRecapHit> dealt;  // [U-655] my hits in that time (src = the unit I hit)
    double born = -1;
};
struct ChatLine {  // [U-182]
    net::Chat channel = net::Chat::Lobby;
    std::string from, text;
    double born = 0;
};

class NetClient {
public:
    enum class State { Idle, Connecting, Lobby, Match, Rejected, Disconnected };

    NetClient();
    ~NetClient();
    bool connect(const std::string& host, std::uint16_t port, const std::string& name, std::uint64_t secret,
                 std::string version, bool allow_skins = true);
    void disconnect();
    void poll(double now_s);  // call every frame: decodes what the network thread received

    void send_pick(int team, int champ, int q, int f, int g, bool ready, const Loadout& lo, int pos = 255, int pos2 = 255);  // ([sec-roles] League positions)
    void send_swap(int slot_id);  // [sec-roles] [U-687] ask an ally to swap positions (or accept its ask)
    void send_ban(int champ);
    void send_start();
    void send_cmd(const Cmd& c);
    void send_chat(net::Chat ch, const std::string& text, const std::string& to = {});
    void send_skin(const std::vector<std::uint8_t>& bmp, const net::SkinToken& token);
    // [U-103] my account on a registration server: Login / Register with this password (held only until the server asks; never
    // saved), or log in with a remembered key (account_key, hex — never the password). After the answer: account_key_got = the
    // key to remember, account_name = the nickname the server checked
    net::AccountMode account = net::AccountMode::None;
    std::string account_password, account_key, account_key_got, account_name;
    // [U-182] friends here: who of mine is online (name, 1 lobby / 2 in a match / 3 watching), requests waiting for my answer, and
    // what happened (Accept / Decline / Remove + who) for the app to keep in my list
    std::vector<std::pair<std::string, std::uint8_t>> friends_online;
    std::vector<std::string> friend_requests;
    std::vector<std::pair<net::FriendOp, std::string>> friend_events;
    void send_friend(net::FriendOp op, const std::string& name);
    void send_friend_list(const std::vector<std::string>& names);
    int welcome_seq = 0;  // [U-182] counts Welcome messages (the app sends my friend list after each)

    State state = State::Idle;
    std::string reject_reason, server_version, client_version, server_name, server_motd;
    std::uint8_t my_id = 0;
    bool is_host = false, practice = false, practice_tools = false;  // [U-571] practice_tools: this server gives everyone the practice tools
    std::uint32_t tick_hz = 128;
    std::vector<net::LobbySlot> lobby;
    int lobby_msgs = 0;  // [U-636] lobby messages received (the EM_PICK_CYCLE test counts them)
    bool lobby_in_match = false;
    net::DraftPhase phase = net::DraftPhase::Picking;
    bool bans_enabled = false;
    int lobby_timer_s = 0;        // [U-276] seconds left on the pick timer when the lobby came (0 = no timer)
    double lobby_timer_at = 0;

    // match
    std::uint32_t my_unit = 0;
    std::uint32_t player_unit = 0; // persistent seat, independent of focused unit
    std::unordered_map<std::uint32_t, std::uint32_t> controllers;
    std::vector<std::uint32_t> selection;
    void select_units(const std::vector<std::uint32_t>& ids);
    void select_all_units();
    std::uint8_t my_team = 0;
    std::int64_t start_ms = 0;
    std::unordered_map<std::uint32_t, RosterEntry> roster;
    Grid grid;       // what the server says
    Grid seen;       // what my team last saw: bending under the fog stays hidden [U-142][X-92]
    bool grid_dirty = true;
    Snapshot cur;
    struct SnapBase {
        std::uint64_t tick = 0;
        std::vector<net::NetUnit> units;
        std::vector<net::NetScore> scores;
        net::NetMe me{};
        std::array<std::vector<std::uint8_t>, net::kSnapParts> parts;  // [U-748] the slow parts as the server sent them
    };
    std::array<SnapBase, net::kSnapBases> unit_bases_{};  // [U-572] decoded tables (as the server has them), the last kSnapBases
    std::size_t next_base_ = 0;                           //         … filled in turn (by tick % 32 only every other slot was used)
    void forget_bases() { unit_bases_ = {}, next_base_ = 0; }  // a new match / connection: its ticks start again
    // [U-338] unit positions of the last snapshots (arrival time, id → x / y) for smooth, delayed interpolation
    struct PosFrame {
        double t = 0;  // [U-608] the server's time of this snapshot (s): the picture runs on it, not on when the packet arrived
        struct At { std::int32_t x, y; std::uint16_t walk; };  // [U-597] with the step phase (the walk pictures glide too)
        std::unordered_map<std::uint32_t, At> pos;
        std::unordered_map<std::uint32_t, net::NetFx> fx;  // [U-389] effects; [U-597] whole: their size, turn and life glide between snapshots
        std::unordered_map<std::uint32_t, std::pair<std::int32_t, std::int32_t>> comp;  // [U-389] companions
    };
    std::deque<PosFrame> pos_hist;
    bool have_snapshot = false;
    std::uint32_t bad_snapshots = 0;  // [U-487] snapshots dropped (read out of step / end marker wrong)
    std::uint32_t good_snapshots = 0, base_misses = 0;
    std::uint32_t mixes_got = 0;  // [U-640] (EM_NET_STATS) labels of skills that met  // [U-572] (EM_NET_STATS) taken / changes against a base I no longer had
    std::vector<LocalWave> waves;
    std::vector<TextLine> feed;
    std::vector<ChatLine> chat;        // all channels, newest last [U-182]
    std::vector<LocalHit> hits;        // [X-103]
    std::vector<LocalHit> kills;       // [U-738] the killing hits of minions / monsters (kHitKill; each once): their deaths play
    std::vector<LocalReward> rewards;  // [U-159]
    std::vector<LocalMix> mixes;       // [U-640] skills that met: labels at the spot
    std::unordered_map<std::uint32_t, std::vector<std::uint8_t>> skins;  // unit id → BMP [U-200]
    std::unordered_map<std::uint32_t, net::SkinToken> skin_tokens;
    std::vector<net::FinalRow> final_stats;  // [U-179]
    std::vector<net::NetTimeline> timeline;  // [U-371]
    std::string password;                    // [U-374] of the next server I join
    bool fetch_version = false;              // [U-374] the next connection only downloads the server's game version
    std::string downloaded_version;          //         … done: its name
    std::string server_version_id, server_name_seen;  // [U-525]
    int version_expected = 0;
    std::vector<std::pair<std::string, std::string>> version_got;
    bool spectator = false;                  // [X-20] the next join only watches
    int spec_team = 0, replay_speed = 100;   // whose vision (a team INDEX 0 … teams − 1; my_team holds it as the Team value), replay speed % (0 = pause)
    void send_spectate();
    void cycle_vision();                     // a watcher: the next team's vision (every team of the match, not only Fire / Earth)
    // [U-553] the voice server of this match (0 = none)
    std::uint16_t voice_port = 0;
    std::uint32_t voice_token = 0;
    std::uint8_t voice_allows = 0;
    std::vector<LocalAnnounce> announces;    // [U-263] newest last (the whole match: the announcements window)
    struct WallAnim {  // [U-341]
        net::NetWallBreak b;
        double born = 0;
    };
    std::vector<WallAnim> wall_anims;
    std::int64_t last_break_ms = -1;
    DeathRecapView recap;                    // [U-262] the last death
    bool reload_own_champions = false;      // [U-415] set on disconnect after a server sent its own champions
    int custom_from_server = -1;
    // [U-782] The embedded practice host keeps this prefix out of ENet and the server cache.
    std::vector<std::pair<std::string, std::string>> local_roster_prefix;
    bool maps_from_server = false;  // [U-518]
    std::uint8_t ruleset = 0;               // [U-416] the server's rule set (RuleSet)
    std::string_view map;                   // [U-420] the server's map id
    bool queue_mode = false;                // [U-423] the server matches players by queue (map + mode)
    std::string address;                    // [U-422] the server address I joined (for invites)
    std::uint16_t port = 0;
    void send_lobby_config(int map_index, int rules, int game_mode, int feats = -1, int preset_index = -1, std::int64_t block_bits = -1);  // feats −1 = keep  // [U-422][U-454] owner only ([sec-modes] preset / blocks −1 = keep)
    // [U-698][U-700] … with the pipeline's other steps: the version ("" = keep), the lobby's resource packs, the game loadout's name
    // ("" = a change by hand), [U-742] the setup parts ("turret league_s9; …": match/setup_parts.hpp)
    void send_lobby_setup(int map_index, int rules, int game_mode, int feats, int preset_index, std::int64_t block_bits, const std::string& version,
                          const std::string& packs, const std::string& loadout, const std::string& parts);
    void request_version();                 // [U-698] the server's game version files, over this connection (downloaded_version, then rejoin)
    std::string lobby_version, lobby_version_id, lobby_packs, lobby_rules, lobby_loadout;  // [U-698][U-700] the server's pipeline
    std::string lobby_parts;                // [U-742] the lobby's setup parts
    bool lobby_versions = false;            // [U-698] the owner may switch the version here
    std::string asked_version_id;           // [U-698] the lobby's version I already followed / asked for
    std::uint8_t preset = 0;                // [U-691] [sec-modes] the lobby's mode preset (mode_presets()) …
    std::uint64_t blocks = 0;               // … the blocks the owner switched (2 bits each: 0 as the preset, 1 off, 2 on)
    std::vector<ChampId> bench;             // … my team's bench (random + bench champion select) ([roster16] was int8)
    std::uint8_t mode = 0;                  // [U-454] the lobby's game mode
    std::uint16_t features = 0;             // [U-478] the lobby's switched-on Feature bits
    void send_transfer_owner(std::uint8_t slot_id);
    // [U-752] each team's bots' levels (BotLevel; seat k = the k-th bot that fills the team; an older server: none); the owner sets one
    // seat, a team (seat 255) or every bot (team 255, seat 255)
    std::vector<std::vector<BotLevel>> bot_levels;
    void send_bot_level(std::uint8_t team, std::uint8_t seat, BotLevel level);
    void send_queue(bool on, int map_index, int rules);  // [U-423]
    void send_accept(bool yes);                          // [U-623] my answer to a found match
    int accept_left_s = 0;                               // [U-623] seconds left to accept when the lobby came (0 = no match waiting)
    double accept_at = 0;
    bool pick_timeout_ends = true;                       // [U-623] the server ends the champion select when the pick time is over
    void use_map(int index);
    // [U-778] grid and seen are available to the first paint after
    // MatchStart and grid_ready(). Earlier cell updates queue in cells_wait_.
    bool grid_ready();
    void start_match_grid();
    // [U-414] other players' own emotes: unit → 4 × (PNG, WAV)
    std::unordered_map<std::uint32_t, std::array<std::pair<std::vector<std::uint8_t>, std::vector<std::uint8_t>>, 4>> own_emotes;
    void send_own_emote(std::uint8_t idx, const std::vector<std::uint8_t>& png, const std::vector<std::uint8_t>& wav);
    bool own_emotes_allowed = false;        // [U-414] the server passes players' own emotes on             // [U-277] own champions taken from the server (−1 = none sent)
    // [U-721] the one loading screen: the server's phase, how long it has loaded (when it came), its limits, every player's progress
    // (unit → %; a champion not in it is a bot's: ready), who had not loaded when it was disbanded
    struct LoadInfo {
        net::LoadPhase phase = net::LoadPhase::Loading;
        bool got = false;           // a LoadState came in this match
        double since_s = 0, at = 0;  // seconds of loading when it came; my clock then
        int min_s = net::kLoadMinS, max_s = net::kLoadMaxS;
        std::unordered_map<std::uint32_t, std::uint8_t> pct;
        bool can_hold = false;
        std::unordered_set<std::uint32_t> holders;
        std::vector<std::string> late;
        [[nodiscard]] int of(std::uint32_t unit) const { const auto it = pct.find(unit); return it == pct.end() ? 100 : it->second; }
    } load;
    void send_load_hold(bool hold);
    net::NetBallot ballot{};
    std::string proposer;
    void vote(bool yes);
    std::string review_match;
    void report(std::uint32_t id, std::string_view description = {});
    void send_load(int pct);  // how much of the match I have loaded (100 = ready)
    // [U-722] the pause as the server tells me (net::NetPause), who paused, my clock when it came
    net::NetPause pause{};
    std::string pause_by;
    double pause_at = 0;
    [[nodiscard]] bool paused() const { return pause.phase == net::PausePhase::Paused || pause.phase == net::PausePhase::Resuming; }
    // [U-735] shared development data (a server with dev_share on; only in the lobby, no match running): the server's limits, the job
    // running now and the result of the last one (the lobby's panel shows them), the collection as the server listed it last
    bool dev_share = false;
    bool last_hit_ok = false;  // [U-765] this server allows the last-hit marker (Welcome)
    std::uint32_t dev_file_max = 0, dev_upload_max = 0;
    enum class DevJob : std::uint8_t { None, Send, Missing, Full };
    struct DevStatus {
        DevJob job = DevJob::None, last = DevJob::None;  // running now; the last one finished …
        net::DevRefuse why = net::DevRefuse::Ok;          // … the server's answer
        int files = 0, same = 0, refused = 0, backed = 0, failed = 0;  // … sent / written here, already the same, refused / not got, moved to the backup, not writable here
        std::uint64_t bytes = 0;
        std::string backup;                   // a full sync: the backup folder (empty: nothing was moved)
        std::vector<std::string> new_champions;  // champion files written (the app switches them on in my own champions list)
        std::vector<net::DevFile> list;       // the collection
        bool listed = false;
        int seq = 0;                          // counts finished jobs
    } dev;
    void dev_list();  // only the collection's list (the panel shows what it holds); the jobs list it again themselves
    void dev_start(DevJob job);  // Send: my files that are new or changed; Missing: what I do not have (nothing overwritten); Full: my folders
                                 // become the collection (what is replaced or not in it moves to sync_backup/<date>_<time>/)
    bool back_in_lobby = false;              // server returned to the lobby after the match
    std::string notice;           // last "why nothing happened" from the server
    int notice_seq = 0;
    int winner = -1;
    double ping_ms = 0;

private:
    void handle(const std::uint8_t* data, std::size_t n, double now_s);
    void send_raw(const net::Writer& w, bool reliable);
    // [U-735] the files of the running job still to download (in parts of at most one upload's size: dev_chunk_ is asked for now)
    std::vector<net::DevFile> dev_want_, dev_chunk_, dev_own_;
    std::filesystem::path dev_backup_;
    void dev_on_list();
    void dev_next_get();
    void dev_finish(net::DevRefuse why);
    void net_loop(std::stop_token st);

    // network thread ↔ game thread
    struct Packet {
        std::vector<std::uint8_t> data;
        int event = 0;  // 0 data, 1 connected, 2 disconnected
    };
    std::future<Grid> grid_job_;           // [leftovers] the worker building this match's grid (valid until grid_ready() took it)
    std::vector<CellChange> cells_wait_;   // … the terrain changes that came before it was done
    std::chrono::steady_clock::time_point grid_started_{};
    void apply_cell(const CellChange& c);  // one terrain change: grid, and seen where my team sees it ([U-288] [U-436])
    std::mutex mu_;
    std::deque<Packet> inbox_;
    std::deque<std::pair<std::vector<std::uint8_t>, bool>> outbox_;
    std::atomic<double> rtt_{0};  // [U-748] the ping shown: my own Ping / Pong measure (enet's while the server never answered)
    double own_rtt_ = -1;         // (network thread) the smoothed own measure, −1 = none yet
    double ping_sent_s_ = 0;      // (network thread) when the last Ping went
    std::jthread thread_;

    _ENetHost* host_ = nullptr;
    _ENetPeer* peer_ = nullptr;
    std::string name_;
    std::uint64_t secret_ = 0;
    net::Bytes16 cnonce_{};  // [U-103] this connection's login nonce
    bool allow_skins_ = true;
    int drop_pct_ = 0;     // (tests: EM_NET_DROP = % of snapshots lost on the way)
    bool no_acks_ = false; // (EM_NO_ACK: never confirm a snapshot)
};

// [U-212] Minecraft-like server list entry ping (own short connection, no join).
struct ServerInfo {
    bool ok = false, done = false;
    std::string name, motd, version, error;
    int players = 0, max_players = 0;
    bool in_match = false;
    std::uint8_t platforms = 0;
    double ping_ms = 0;
    struct Ranked {  // [U-276]
        std::string name;
        int lp = 0, wins = 0, losses = 0;
    };
    std::vector<Ranked> ranking;
    std::vector<std::string> friends_online;  // [U-182] which of the friends asked about are there
};
[[nodiscard]] ServerInfo ping_server(const std::string& host, std::uint16_t port, int timeout_ms = 800, std::vector<std::string> friends = {});

// [U-771] a server's stored matches (own short connection, no join, the server's password): the list, and one of them downloaded
struct ServerReplay {
    [[nodiscard]] bool playable() const { return net::replay_protocol_supported(proto) && !champs.empty(); }
    std::string stem, map_id;  // stem = <date>-<time>_<map>
    std::uint16_t proto = 0;   // recording protocol
    std::uint8_t mode = 0, ruleset = 0, winner = 255;  // winner: a team index, 255 = unknown (no record of the statistics)
    std::uint32_t ms = 0, bytes = 0;
    struct Champ {
        std::uint8_t team = 0;
        std::string champ, player;
    };
    std::vector<Champ> champs;
};
struct ServerReplays {
    bool ok = false, done = false;
    std::string error;
    std::vector<ServerReplay> list;
};
[[nodiscard]] ServerReplays list_server_replays(const std::string& host, std::uint16_t port, const std::string& password, int timeout_ms = 3'000);
// → the replay's path in replays/ ("" = not downloaded: why in *error)
[[nodiscard]] std::string fetch_server_replay(const std::string& host, std::uint16_t port, const std::string& password, const std::string& stem,
                                              std::string* error, int timeout_ms = 20'000);
// [U-587][U-771] the files of a MatchFiles message → replays/ (a file already there stays); the names of the files saved
std::vector<std::string> save_match_files(net::Reader& r);

}  // namespace em
