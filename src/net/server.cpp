// [X-01][U-102][U-103] Server core: binding the port, sending, the fixed-tick loop, disconnects.
// Lobby / draft / chat: server_lobby.cpp. Match / snapshots / statistics: server_match.cpp.
#include "game/match/pipeline.hpp"  // [U-698]
#include "game/match/setup_parts.hpp"  // [U-742]
#include "game/packs.hpp"           // [U-698]
#include "game/match/map_file.hpp"
#include "game/versions.hpp"
#include "game/own_games.hpp"
#include "game/champions/custom.hpp"
#include "net/dev_share.hpp"  // [U-735] the private files
#include <filesystem>
#include <fstream>
#include <iterator>
#include "net/server.hpp"

#include <enet/enet.h>
#undef near  // (Windows headers define these words)
#undef far

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <thread>

namespace em::net {

Server::Server(ServerConfig cfg) : cfg_(cfg) {
    // [U-753] The private map is never selectable by a public server config.
    if (cfg_.map == kTutorialMap && !(cfg_.practice && cfg_.loopback_only)) cfg_.map = 0;
    players_.resize(kMaxPlayers);
    for (auto& team : bot_levels_) team.fill(cfg_.bot_level);  // [U-752]
    phase_ = cfg_.bans ? DraftPhase::Banning : DraftPhase::Picking;  // [U-636] (the first lobby had no ban phase: only those after a match did)
}

Server::~Server() {
    if (voice_) {  // [U-553] closing its input ends it; if not, it is stopped
        voice_line("quit");
        SDL_KillProcess(voice_, true);  // (forced: never wait on a program that ignores the polite way)
        SDL_WaitProcess(voice_, true, nullptr);  // (reaped: without it every hosted match left an em_voice zombie until the game quit)
        SDL_DestroyProcess(voice_);
    }
    if (world_) save_replay();  // [X-19] (a match that was left unfinished is still worth having)
    if (host_) enet_host_destroy(host_);
}

// [U-277][U-782] A host supplies the exact files the offline loader accepted.
// Matching a second directory scan by champion name could promote a disabled
// duplicate, or even a disabled replacement for a pack champion.
void Server::load_custom_champions(ChampionFiles enabled) {
    custom_files_.clear();
    refused_.clear();
    if (cfg_.host_secret != 0) {
        for (const auto& entry : enabled) {
            if (!uses_local_roster()) {
                if (dev_is_private(entry.first)) continue;
                if (entry.second.size() > 64'000) {
                    refused_.push_back(champion_refused(entry.first, "the file is too big (max 64 000 bytes)"));
                    continue;
                }
            }
            custom_files_.push_back(entry);
        }
        own_files_ = custom_files_.size();
        own_refused_ = refused_.size();
        return;
    }

    // A dedicated server reads both folders, ignoring the client's choices.
    namespace fs = std::filesystem;
    std::vector<std::pair<std::string, std::string>> files;
    std::error_code ec;
    for (const std::string_view dir : kChampionDirs)  // [U-734] and custom_makers/champions/ (a name in both: the first folder's)
        for (const auto& e : fs::directory_iterator(dir, ec)) {
            if (e.path().extension() != ".champ" || !e.is_regular_file(ec) ||
                std::ranges::any_of(files, [&](const auto& f) { return f.first == e.path().filename().string(); })) continue;
            if (dev_is_private(e.path().filename().string())) continue;  // [U-735] a private file (dev_share_private.txt) never leaves this PC
            std::ifstream in(e.path(), std::ios::binary);
            // ([U-734] with the saved skills it names written out: the players get the whole champion)
            files.push_back({e.path().filename().string(), expand_saved_skills(std::string((std::istreambuf_iterator<char>(in)), {}))});
        }
    std::ranges::sort(files);
    load_custom_maps();
    reset_custom_champions();
    for (auto& [file, text] : files) {
        ChampionDef d;
        auto why = text.size() > 64'000 ? std::string("the file is too big (max 64 000 bytes)") : parse_champion_text(text, d);
        if (why.empty() && register_champion(d, &why) >= 0) custom_files_.emplace_back(std::move(file), std::move(text));
        else refused_.push_back(champion_refused(file, why));
    }
    own_refused_ = refused_.size();
    own_files_ = custom_files_.size();  // [U-719]
}

// [U-719] the champions the lobby's packs carry (game/packs.hpp) join custom_files_ after the own champions (an own champion or an
// earlier pack's of the same name wins). register_now: the roster becomes custom_files_ here ([U-769] nothing else; the start; a dedicated server's
// lobby). A hosting client shares its roster with this server: in its lobby its own client registers the list when it arrives
// (Msg::CustomChampions), like every other player, so the roster is never changed by two threads.
void Server::pack_champions(bool register_now) {
    custom_files_.resize(std::min(own_files_, custom_files_.size()));
    refused_.resize(std::min(own_refused_, refused_.size()));  // [roster16]
    const std::size_t cap = kMaxChampions;  // (the roster's cap: send_custom_champions; [roster16] was 127)
    std::vector<std::string> names;
    for (const auto& [file, text] : custom_files_) {
        ChampionDef d;
        names.push_back(parse_champion_text(text, d).empty() ? std::string(d.name) : std::string());
    }
    for (auto& [file, text] : pack_champion_files(split_pack_list(cfg_.packs))) {
        ChampionDef d;
        // [roster16] a file that stays out says why (it vanished silently: the roster's old cap of 127 left the last files by name out)
        std::string why = custom_files_.size() >= cap  ? std::format("the roster is full ({} champions at most)", kMaxChampions)
                          : text.size() > 64'000       ? std::string("the file is too big (max 64 000 bytes)")
                                                       : parse_champion_text(text, d);
        const bool parsed = why.empty();
        if (parsed && std::ranges::find(names, d.name) != names.end()) why = "a champion of that name is already in the roster (an own file or an earlier pack wins)";
        if (!why.empty()) {
            refused_.push_back(champion_refused(parsed ? std::format("{} ({})", d.name, file) : file, why));
            continue;
        }
        names.emplace_back(d.name);
        custom_files_.push_back({std::move(file), std::move(text)});
    }
    if (!register_now) return;
    // A shared host can be switching from a private override to a pack's
    // definition with the same name. Rebuild before accepting other players.
    bool same = uses_local_roster() && champions().size() == names.size();
    for (std::size_t i = 0; same && i < names.size(); ++i) same = champions()[i].name == names[i];
    if (same) return;
    reset_custom_champions();
    // A public lobby can omit a private base that was present offline.
    // Keep only successfully registered definitions, in their actual ID order.
    std::size_t next = 0, accepted_own = 0;
    for (std::size_t i = 0; i < custom_files_.size(); ++i) {
        const auto& [file, text] = custom_files_[i];
        ChampionDef d;
        auto why = parse_champion_text(text, d);
        if (!why.empty() || register_champion(d, &why) < 0) {
            refused_.push_back(champion_refused(file, why));
            continue;
        }
        if (i < own_files_) ++accepted_own;
        if (next != i) custom_files_[next] = std::move(custom_files_[i]);
        ++next;
    }
    custom_files_.resize(next);
    own_files_ = accepted_own;
}

std::int64_t Server::wall_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// [U-276] the pick timer (servers with pick_seconds > 0): it starts when 2+ players are in the lobby. When it ends:
// everybody picked → the match starts; somebody did not → the lobby is disbanded: they are sent away, picks reset.
void Server::lobby_timer() {
    if (cfg_.pick_seconds <= 0 && !cfg_.queue_mode) return;
    if (accept_deadline_ms_ >= 0) return check_accept(false);  // [U-623]
    if (cfg_.queue_mode && lobby_deadline_ms_ < 0) return;  // [U-423] queue mode: the timer runs only after a queue popped
    int humans = 0;
    for (const Player& p : players_) humans += p.connected && p.joined && p.slot.plays;
    if (humans < (cfg_.queue_mode ? 1 : 2)) {
        if (lobby_deadline_ms_ >= 0) {
            lobby_deadline_ms_ = -1;
            send_lobby();
        }
        return;
    }
    if (lobby_deadline_ms_ < 0) {
        lobby_deadline_ms_ = wall_ms() + std::int64_t(cfg_.pick_seconds) * 1000;
        send_chat(Chat::System, "server", std::format("Pick your champion: {} s", cfg_.pick_seconds), nullptr, nullptr);
        send_lobby();
        return;
    }
    if (wall_ms() < lobby_deadline_ms_) return;
    if (phase_ == DraftPhase::Banning) return end_bans();  // [U-636] the ban time is over: now the picks (with their own time)
    bool all = true;
    for (const Player& p : players_)
        if (p.connected && p.joined && p.slot.plays && p.slot.champ < 0) all = false;
    if (all) {
        lobby_deadline_ms_ = -1;
        start_match();
        return;
    }
    if (!cfg_.pick_timeout_ends) return;  // [U-623] the time stays at 0: whoever has not picked can still pick; it starts when all did
    lobby_deadline_ms_ = -1;
    for (Player& p : players_) {
        if (!p.connected || !p.joined || !p.slot.plays) continue;
        if (cfg_.queue_mode) {  // [U-423] queue mode: nobody is sent away — back into the lobby (queue again)
            p.slot.plays = false, p.slot.champ = -1, p.slot.ready = false;
            continue;
        }
        if (p.slot.champ < 0) reject(p, "you did not pick a champion in time — the lobby was disbanded");  // did not pick → sent away
        p.slot.champ = -1;
        p.slot.ready = false;
    }
    send_chat(Chat::System, "server", "Somebody did not pick — the lobby was disbanded. Pick again.", nullptr, nullptr);
    send_lobby();
}

// [U-518] the server's own maps: every player gets them, so the map list and the terrain are the same everywhere
void Server::send_custom_maps(Player& p) {
    Writer w;
    w.put(Msg::CustomMaps);
    const auto& blobs = custom_map_blobs();
    w.put<std::uint8_t>(std::uint8_t(blobs.size()));
    for (const std::string& b : blobs) w.long_str(b);
    send(p.peer, w, true);
}

void Server::send_custom_champions(Player& p) {
    Writer w;
    w.put(Msg::CustomChampions);
    // the same cap as the roster (kMaxChampions in total) → server and clients number the champions the same way ([roster16] was 127;
    // the count is a u16 now: more than 255 files fit)
    const std::size_t cap = kMaxChampions;
    // Local practice and replays already have the own files in memory. Only the pack
    // suffix goes through ENet, including after a lobby pack change.
    const auto count = std::min(custom_files_.size(), cap);
    const std::size_t first = uses_local_roster() ? std::min(own_files_, count) : 0;
    w.put<std::uint16_t>(std::uint16_t(count - first));
    for (std::size_t i = first; i < count; ++i) {
        w.str(custom_files_[i].first);
        w.long_str(custom_files_[i].second);  // [U-425] (was cut at 4 000 bytes → bigger files were dropped)
    }
    send(p.peer, w, true);
}

// [U-553][U-554] the voice server, a program of its own on its own processor (em_voice next to this program)
void Server::voice_start() {
    if (voice_ || cfg_.practice || replaying_ || !(cfg_.voice_team || cfg_.voice_near || cfg_.voice_all)) return;
    const char* base = SDL_GetBasePath();
    std::filesystem::path p = std::filesystem::path(base ? base : "") / "em_voice";
#if defined(_WIN32)
    p += ".exe";
#endif
    std::error_code ec;
    if (!std::filesystem::exists(p, ec)) return;
    const std::string path = p.string(), port = std::to_string(cfg_.voice_port ? cfg_.voice_port : cfg_.port + 1);
    const char* args[] = {path.c_str(), "--server", port.c_str(), nullptr};
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, const_cast<char**>(args));
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_NULL);
    voice_ = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (voice_) voice_line(std::format("policy {} {} {} 600 2200", int(cfg_.voice_team), int(cfg_.voice_near), int(cfg_.voice_all)));
}
void Server::voice_line(const std::string& l) {
    if (!voice_) return;
    if (SDL_IOStream* io = SDL_GetProcessInput(voice_)) {
        const std::string s = l + "\n";
        SDL_WriteIO(io, s.data(), s.size());
        SDL_FlushIO(io);
    }
}
void Server::voice_join(const Player& p, int pid) {
    if (voice_ && !p.spectator) voice_line(std::format("join {} {} {}", pid, int(p.slot.team), p.voice_token));
}
void Server::voice_positions() {
    if (!voice_ || !world_) return;
    for (std::size_t i = 0; i < players_.size(); ++i) {
        const Player& p = players_[i];
        if (!p.connected || !p.unit) continue;
        if (const Unit* u = world_->find(p.unit)) voice_line(std::format("pos {} {} {} {}", i, u->ux(), u->uy(), u->alive ? 1 : 0));
    }
}

bool Server::start(std::string* error, ChampionFiles enabled) {
    const bool own_game = cfg_.replay_file.empty() && cfg_.map != kTutorialMap && games::active().enabled();
    if (own_game) {
        const auto& build = games::active();
        const auto& v = build.version;
        if (cfg_.version != v.id || cfg_.own_game != build.game.id) {
            if (error) *error = "Choose the game and its installed version together.";
            return false;
        }
        load_custom_maps();
        const int map = map_index(v.map), preset = mode_preset_index(v.preset);
        if (map < 0 || preset < 0 || preset > 255) {
            if (error) *error = "The selected game needs a different map or mode.";
            return false;
        }
        cfg_.map = map;
        cfg_.preset = std::uint8_t(preset);
        cfg_.ruleset = std::uint8_t(v.systems);
        cfg_.packs = v.packs;
        cfg_.game_loadout = v.name;
        cfg_.features = v.features < 0 ? default_features(map, cfg_.ruleset) : std::uint16_t(v.features);
        cfg_.parts = v.parts;
        cfg_.lobby_versions = false;
    }
    if (!cfg_.replay_file.empty() && !load_replay(error)) return false;  // [X-19]
    if (cfg_.version != current_version()) {  // [U-95] own game version (the hosting client has usually applied it already)
        if (const std::string e = apply_version(cfg_.version); !e.empty()) {
            if (error) *error = std::format("version {}: {}", cfg_.version, e);
            return false;
        }
    }
    if (const std::string e = check_rule_lines(cfg_.rules); !e.empty()) {  // [U-698] the server's rules (level Rules)
        if (error) *error = std::format("rules: {}", e);
        return false;
    }
    set_server_rules(cfg_.rules);
    if (own_game || replaying_ || hollow_trios(cfg_.preset)) {
        set_map(cfg_.map);
        set_match_ruleset(cfg_.ruleset);
        set_mode_preset(cfg_.preset, cfg_.blocks);
    }
    set_lobby_parts(cfg_.parts);  // [U-742] the lobby's setup parts (the owner changes them: server_lobby.cpp)
    // [U-768] no packs set (server.cfg, practice, hosting): the packs with "lobby = on"; "none" = no packs
    if (cfg_.packs.empty()) cfg_.packs = default_lobby_packs();
    else if (cfg_.packs == "none") cfg_.packs.clear();
    if (archived_match()) {
        cfg_.packs.clear();
        set_pack_data(replay_.numbers);
        if (!pack_data_error().empty()) {
            if (error) *error = pack_data_error();
            return false;
        }
        custom_files_ = std::move(replay_.roster);
        own_files_ = custom_files_.size();
        reset_custom_champions();
    } else {
        set_pack_data(pack_data_text(split_pack_list(cfg_.packs)));
        if (cfg_.allow_custom_champions) load_custom_champions(enabled);
    }
    pack_champions(true);  // [U-719] (the lobby's packs at the start)
    if (cfg_.ranked && !cfg_.practice) ratings_.load(std::format("server_data/ratings_{}.txt", cfg_.port));  // [U-276]
    if (cfg_.registration && !cfg_.practice) accounts_.load(std::format("server_data/accounts_{}.txt", cfg_.port));  // [U-103]
    if (cfg_.dev_share) dev_.open("server_data/shared_dev");  // [U-735]
    ENetAddress addr{};
    addr.host = ENET_HOST_ANY;
    if (cfg_.loopback_only) {
        if (enet_address_set_host_ip(&addr, "127.0.0.1") != 0) {
            if (error) *error = "cannot bind the loopback address";
            return false;
        }
    }
    else if (!cfg_.bind_ip.empty() && enet_address_set_host(&addr, cfg_.bind_ip.c_str()) != 0) {  // [U-537]
        if (error) *error = std::format("{}: unknown address", cfg_.bind_ip);
        return false;
    }
    addr.port = cfg_.port;
    host_ = enet_host_create(&addr, kMaxPlayers + 4, 2, 0, 0);
    voice_start();  // [U-553]
    if (host_) enet_host_compress_with_range_coder(host_);  // [U-280] smaller packets → less lag (clients do the same)
    if (!host_) {
        if (error) *error = cfg_.bind_ip.empty() ? std::format("cannot bind UDP port {}", cfg_.port)
                                                 : std::format("cannot listen on {}:{}: it is not an address of this PC. A public IP belongs to the router: leave this field empty and write it in Public address.", cfg_.bind_ip, cfg_.port);
        return false;
    }
    return true;
}

void Server::send(ENetPeer* p, const Writer& w, bool reliable) {
    if (!p) return;
    // [X-105] snapshots are bigger than one UDP packet: without UNRELIABLE_FRAGMENT enet sends their
    // fragments RELIABLY → the reliable queue backs up 64× a second and the ping keeps growing.
    const enet_uint32 flags = reliable ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT;
    ENetPacket* pk = enet_packet_create(w.buf.data(), w.buf.size(), flags);
    enet_peer_send(p, reliable ? 0 : 1, pk);
}

void Server::broadcast(const Writer& w, bool reliable) {
    for (Player& p : players_)
        if (p.connected) send(p.peer, w, reliable);
}


void Server::drop(int pid) {
    Player& p = players_[std::size_t(pid)];
    voice_line(std::format("leave {}", pid));  // [U-553]
    p.connected = false;
    p.peer = nullptr;
    if (loading_ && p.unit) load_dirty_ = true;
    p.new_match();  // [U-572] a new connection starts from whole snapshots
    p.friends_sent.clear(), p.hello.asked_ms = -1;  // [U-182] (a new connection learns its online friends again) [U-103]
    if (p.joined) --players;
    p.joined = false;
    if (world_ && p.unit) {  // [X-22] keep the champion: a bot plays it until the player reconnects
        if (Unit* u = world_->find(p.unit)) {
            u->bot = true;
            replay_note(1, p.unit);  // [X-19]
            world_->add_feed(std::format("{} disconnected (bot takes over)", p.slot.name));
        }
    }
    if (!world_ && p.slot.champ >= 0 && !p.spectator) {  // [U-636] kept for a return to this lobby (one per player, a few at most)
        std::erase_if(left_picks_, [&](const LeftPick& l) { return l.name == p.slot.name && l.secret == p.secret; });
        if (left_picks_.size() >= 16) left_picks_.erase(left_picks_.begin());
        left_picks_.push_back({p.slot.name, p.secret, p.slot});
    }
    if (!world_) p = Player{};
    if (pid == owner_) pick_owner();  // [U-422]
    send_lobby();
}

void Server::run(std::stop_token stop) {
    using clock = std::chrono::steady_clock;
    const auto tick_len = std::chrono::nanoseconds(1'000'000'000LL / cfg_.tick_hz);
    auto next = clock::now() + tick_len;
    while (!stop.stop_requested()) {
        // network until the next tick is due
        ENetEvent ev;
        for (;;) {
            const auto now = clock::now();
            const auto wait_ms = std::chrono::duration_cast<std::chrono::milliseconds>(next - now).count();
            if (enet_host_service(host_, &ev, std::uint32_t(std::max<long long>(0, wait_ms))) <= 0) {
                if (clock::now() >= next) break;
                continue;
            }
            switch (ev.type) {
                case ENET_EVENT_TYPE_CONNECT: {
                    int pid = -1;
                    for (int i = 0; i < kMaxPlayers; ++i)
                        if (!players_[std::size_t(i)].connected && !players_[std::size_t(i)].unit) {
                            pid = i;
                            break;
                        }
                    if (pid < 0) {
                        enet_peer_disconnect(ev.peer, 0);
                        break;
                    }
                    players_[std::size_t(pid)] = Player{};
                    players_[std::size_t(pid)].peer = ev.peer;
                    players_[std::size_t(pid)].connected = true;
                    ev.peer->data = reinterpret_cast<void*>(std::intptr_t(pid));
                    enet_peer_timeout(ev.peer, 0, 5'000, 10'000);
                    break;
                }
                case ENET_EVENT_TYPE_RECEIVE: {
                    const int pid = int(reinterpret_cast<std::intptr_t>(ev.peer->data));
                    if (pid >= 0 && pid < kMaxPlayers && players_[std::size_t(pid)].peer == ev.peer) {
                        Reader r({ev.packet->data, ev.packet->dataLength});
                        receive(pid, r);
                    }
                    enet_packet_destroy(ev.packet);
                    break;
                }
                case ENET_EVENT_TYPE_DISCONNECT: {
                    const int pid = int(reinterpret_cast<std::intptr_t>(ev.peer->data));
                    if (pid >= 0 && pid < kMaxPlayers && players_[std::size_t(pid)].peer == ev.peer) drop(pid);
                    break;
                }
                default: break;
            }
        }
        if (!world_) lobby_timer();  // [U-276]
        if (!replaying_ && (cfg_.replay_max_count > 0 || cfg_.replay_max_hours > 0) && wall_ms() >= next_prune_) prune_replays();
        if (world_ && ballot_.type != Proposal::None) step_vote();
        if (world_ && loading_) step_loading();  // [U-721]
        if (world_ && pause_.phase != PausePhase::Running) step_pause();  // [U-722]
        check_logins();                                         // [U-103]
        if (wall_ms() - friends_ms_ >= 1'000) send_friends();  // [U-182] who of each player's friends is online (joins, leaves, matches)
        if (lobby_dirty_ && wall_ms() - lobby_sent_ms_ >= 50) send_lobby();  // [U-636] picks / bans: at most 20 lobbies a second
        if (voice_ && world_ && world_->now_ms - voice_pos_ms_ >= 200) voice_pos_ms_ = world_->now_ms, voice_positions();  // [U-553] where everyone is (for proximity)
        // fixed ticks; catch up at most 4 behind
        int steps = 0;
        const auto t0 = clock::now();
        if (clock::now() - next > std::chrono::milliseconds(250)) next = clock::now();  // [U-469] after a stall: drop the lost time
                                                                                       // (no fast-forward burst of ticks)
        if (world_ && !replaying_ && skip_to_ms_ > 0 && !held()) {  // [cmp-lol] EM_SKIP_MIN: 64 more ticks a loop until then, then the players get their champions
            for (int k = 0; k < 64 && world_->now_ms < skip_to_ms_ && !world_->over; ++k) world_->step();
            if (world_->now_ms >= skip_to_ms_ || world_->over) {
                for (const std::uint32_t id : skip_humans_)
                    if (Unit* u = world_->find(id)) u->bot = false;
                skip_to_ms_ = 0, skip_humans_.clear();
            }
        }
        while (clock::now() >= next && steps < (replaying_ ? 16 : 4)) {
            // [X-19] a replay can run faster or slower
            next += replaying_ && replay_speed_pct_ > 0 ? std::chrono::duration_cast<std::remove_cvref_t<decltype(tick_len)>>(tick_len * 100 / replay_speed_pct_) : tick_len;
            ++steps;
            if (!world_) continue;
            if (held()) {  // [U-721][U-722] loading / paused: the world stands still; a snapshot now and then (who joins or loads gets one)
                if (const std::int64_t t = wall_ms(); t - hold_snap_ms_ >= 500) {
                    hold_snap_ms_ = t;
                    snap_cache_.clear();  // [U-748]
                    for (Player& p : players_)
                        if (p.connected && (p.unit || p.spectator)) send_snapshot(p);
                }
                continue;
            }
            const auto s0 = clock::now();
            if (replaying_) {  // [X-19]
                if (replay_speed_pct_ == 0) continue;
                replay_step();
            } else if (world_->tick % (std::uint64_t(cfg_.tick_hz) * 10) == 0) {
                replay_note(3, 0, {}, world_checksum());
            }
            if (!world_->over) world_->step();
            if (!replaying_ && cfg_.record_replays && world_->now_ms >= track_at_ && !replay_saved_) capture_replay();
            if (const char* e = SDL_getenv("EM_MATCH_END_S"); e && !world_->over && world_->now_ms >= std::atoll(e) * 1000)  // (a test: the match
                world_->over = true, world_->winner = Team(world_->tick % 2);                                                   //  ends now)
            if (const auto took = clock::now() - s0; took > std::chrono::milliseconds(50)) {  // [U-469] watchdog → logs/slow_ticks.txt
                std::string parts;
                for (int k = 0; k < World::kProfParts; ++k)
                    if (world_->prof_ms[std::size_t(k)] > 1) parts += std::format(" {} {:.0f}", World::kProfNames[k], world_->prof_ms[std::size_t(k)]);
                std::error_code ec;
                std::filesystem::create_directories("logs", ec);
                if (std::ofstream lg("logs/slow_ticks.txt", std::ios::app); lg)
                    lg << std::format("tick {} ({:.1f} s)  {:.0f} ms:{}  units {} fx {}\n", world_->tick, world_->now_ms / 1000.0,
                                      std::chrono::duration<double, std::milli>(took).count(), parts, world_->units.size(), world_->fx.size());
            }
            match_ms = world_->now_ms;
            // terrain changes (reliable)
            if (!world_->cell_changes.empty()) {
                Writer w;
                w.put(Msg::Cells);
                w.put<std::uint32_t>(std::uint32_t(world_->cell_changes.size()));
                for (const CellChange& c : world_->cell_changes) w.put(c);
                broadcast(w, true);
                world_->cell_changes.clear();
            }
            for (const Announce& an : world_->announces) {  // [U-263] everybody hears them
                Writer w;
                w.put(Msg::Announce);
                w.put(NetAnnounce{std::uint8_t(an.kind), std::uint8_t(an.team), an.a_kind, 0, an.a_extra, 0, an.a, an.b});  // ([roster16] a_extra: u16)
                broadcast(w, true);
            }
            world_->announces.clear();
            for (const DeathRecap& rc : world_->recaps)  // [U-262] only the player who died
                for (Player& p : players_)
                    if (p.connected && p.unit == rc.victim) {
                        Writer w;
                        w.put(Msg::DeathRecap);
                        w.put<std::uint32_t>(rc.killer);
                        // the hits taken (the last 200), then [U-655] (added at the end) the hits dealt in that time: src = the unit hit
                        for (const std::vector<TakenHit>* list : {&rc.hits, &rc.dealt}) {
                            const std::size_t n = std::min<std::size_t>(list->size(), 200);
                            w.put<std::uint16_t>(std::uint16_t(n));
                            for (std::size_t i = list->size() - n; i < list->size(); ++i) {
                                const TakenHit& h = (*list)[i];
                                w.put(NetRecapHit{std::int32_t(rc.ms - h.ms), h.src, std::uint8_t(h.tag.from), h.tag.slot, h.sub,
                                                  std::uint8_t(h.physical), h.tag.item, h.src_kind, 0, h.src_extra, 0, h.amount, h.shielded, h.cc, 0,
                                                  std::uint16_t(std::clamp(h.cc_ms / 10, 0, 65'535)), h.pre, h.pre_pen, h.dtype, {}});
                            }
                        }
                        send(p.peer, w, true);
                    }
            world_->recaps.clear();
            for (; feed_sent_ < world_->feed.size(); ++feed_sent_) {
                Writer w;
                w.put(Msg::Feed);
                w.str(world_->feed[feed_sent_].text);
                broadcast(w, true);
            }
            if (world_->tick % std::uint64_t(std::max(1, cfg_.snap_div)) == 0) {
                snap_cache_.clear();  // [U-748] (the tables of the last round are of another tick)
                for (Player& p : players_)
                    if (p.connected && (p.unit || p.spectator)) send_snapshot(p);
            }
            {  // [U-330] this tick's whole work (the world, the messages, the snapshots): the average of each second goes out
                tick_sum_ms_ += std::chrono::duration<double, std::milli>(clock::now() - s0).count(), ++tick_n_;
                if (const std::int64_t t = wall_ms(); t - tick_avg_at_ >= 1'000) {
                    tick_cs = int(std::lround(tick_sum_ms_ * 100 / std::max(1, tick_n_)));
                    tick_sum_ms_ = 0, tick_n_ = 0, tick_avg_at_ = t;
                }
            }
            if (world_->over) {  // [U-179] statistics now, back to the lobby a few seconds later
                finish_match();
                break;
            }
        }
        if (clock::now() > next + tick_len * 8) next = clock::now() + tick_len;  // too far behind: drop time
        if (steps) {
            const double used = std::chrono::duration<double>(clock::now() - t0).count();
            tick_load = used / (steps * std::chrono::duration<double>(tick_len).count());
        }
        enet_host_flush(host_);
    }
}

}  // namespace em::net
