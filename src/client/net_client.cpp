// Client networking. See net_client.hpp.
#include "game/match/pipeline.hpp"  // [U-698]
#include "game/match/setup_parts.hpp"  // [U-742]
#include "game/packs.hpp"           // [U-698]
#include "game/match/game_rules.hpp"
#include "game/champions/custom.hpp"
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include "client/net_client.hpp"
#include "client/motion_events.hpp"
#include "game/match/map_file.hpp"
#include "game/versions.hpp"
#include <ctime>
#include "game/match/maps.hpp"

#include <enet/enet.h>
#undef near  // (Windows headers define these words)
#undef far

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <functional>
#include <random>
#include <SDL3/SDL.h>

namespace em {

using namespace net;

// [U-778] The lobby uses the map metadata and pack only. Generate the
// authoritative terrain once at MatchStart. Keep the two terrain sources
// alive independently of map reloads while the worker is in flight.
void NetClient::start_match_grid() {
    static const bool timed = std::getenv("EM_TIME_GRID") != nullptr;
    grid_job_ = {}, cells_wait_.clear();
    const MapDef& m = cur_map();
    grid_started_ = std::chrono::steady_clock::now();
    grid_job_ = std::async(std::launch::async, [make=m.make,cells=m.cells] {
        MapDef terrain;
        terrain.make = make;
        terrain.cells = cells;
        return map_grid(terrain);
    });
    if (timed) std::fprintf(stderr, "grid MatchStart   started on a worker (the frame's share: %.2f ms)\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - grid_started_).count());
}

bool NetClient::grid_ready() {
    if (!grid_job_.valid()) return true;
    if (grid_job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
    static const bool timed = std::getenv("EM_TIME_GRID") != nullptr;
    const auto t0 = std::chrono::steady_clock::now();
    grid = grid_job_.get();
    prepare_match_grid(grid);
    seen = grid;
    for (const CellChange& c : cells_wait_) apply_cell(c);
    cells_wait_.clear();
    grid_dirty = true;
    if (timed) {
        const auto t1 = std::chrono::steady_clock::now();
        std::fprintf(stderr, "grid MatchStart   done %6.1f ms after the MatchStart; the frame that took it: %.2f ms (prepare_match_grid + copies)\n",
                     std::chrono::duration<double, std::milli>(t0 - grid_started_).count(), std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    return true;
}

void NetClient::apply_cell(const CellChange& c) {
    if (!Grid::in_bounds(c.x, c.y)) return;
    grid.at(c.x, c.y) = Cell(c.raw);
    // [U-288] changes by time: every map, seen or not; [U-436] my team's own bending: mine at once
    const int mine = team_index(Team(my_team));  // (my team's index; a spectator's is the team it watches)
    if ((c.pub & 1) || (mine >= 0 && mine <= 1 && (c.pub & (2 << mine))) || (mine >= 2 && (c.more & (1 << (mine - 2))))) seen.at(c.x, c.y) = Cell(c.raw);
}

// [U-420] the server's map: the same terrain here (and its resource pack, see Resources::map_pack)
void NetClient::use_map(int index) {
    set_map(index);
    map = cur_map().id;
}

NetClient::NetClient() = default;

NetClient::~NetClient() { disconnect(); }

bool NetClient::connect(const std::string& host, std::uint16_t port, const std::string& name, std::uint64_t secret,
                        std::string version, bool allow_skins) {
    disconnect();
    address = host, this->port = port;  // [U-422] for invites
    voice_port = 0, voice_token = 0, voice_allows = 0;  // [U-553] (the new server says its own)
    replay_speed = 100;  // (a new server runs at 100 %: a replay started again to go back kept 3200 here, so the
                         //  seek never asked for the fast speed and crawled back to the moment at 1×)
    host_ = enet_host_create(nullptr, 1, 2, 0, 0);
    if (host_) enet_host_compress_with_range_coder(host_);  // [U-280] must match the server
    if (!host_) return false;
    ENetAddress addr{};
    if (enet_address_set_host(&addr, host.c_str()) != 0) {
        reject_reason = "unknown host";
        state = State::Rejected;
        enet_host_destroy(host_);
        host_ = nullptr;
        return false;
    }
    addr.port = port;
    peer_ = enet_host_connect(host_, &addr, 2, 0);
    if (!peer_) return false;
    name_ = name;
    secret_ = secret;
    allow_skins_ = allow_skins;
    client_version = std::move(version);
    state = State::Connecting;
    map = {};
    have_snapshot = false;
    forget_bases();  // [U-572]
    pos_hist.clear();  // [U-338]
    roster.clear();
    skins.clear();
    skin_tokens.clear();
    final_stats.clear();
    back_in_lobby = false;
    winner = -1;
    feed.clear();
    announces.clear();
    wall_anims.clear();
    last_break_ms = -1;
    recap = {};
    waves.clear();
    drop_pct_ = SDL_getenv("EM_NET_DROP") ? std::clamp(std::atoi(SDL_getenv("EM_NET_DROP")), 0, 100) : 0;
    no_acks_ = SDL_getenv("EM_NO_ACK") != nullptr;
    cnonce_ = random16(), account_key_got.clear(), account_name.clear();  // [U-103]
    friends_online.clear(), friend_requests.clear(), friend_events.clear();  // [U-182] (another server)
    dev_share = false, dev = {};  // [U-735] (the new server says its own)
    last_hit_ok = false, review_match.clear();
    rtt_ = 0, own_rtt_ = -1, ping_sent_s_ = 0;  // [U-748] (measured again on this server)
    thread_ =std::jthread([this](std::stop_token st) { net_loop(st); });
    return true;
}

void NetClient::disconnect() {
    local_roster_prefix.clear();
    // [U-698] the server's rules leave with it (its packs' data stay until the next lobby says otherwise: taking them away here would
    // build the tables again while a practice server's world may still run)
    if (!lobby_rules.empty()) lobby_rules.clear(), set_server_rules({});
    if (!lobby_parts.empty()) lobby_parts.clear(), set_lobby_parts({});  // [U-742] (the setup parts too)
    asked_version_id.clear(), lobby_packs.clear(), lobby_version.clear(), lobby_version_id.clear();
    if (thread_.joinable()) {
        thread_.request_stop();
        thread_.join();
    }
    if (peer_) {
        enet_peer_disconnect_now(peer_, 0);
        peer_ = nullptr;
    }
    if (host_) {
        enet_host_destroy(host_);
        host_ = nullptr;
    }
    grid_job_ = {}, cells_wait_.clear();  // [leftovers]
    std::scoped_lock lk(mu_);
    inbox_.clear();
    outbox_.clear();
    state = State::Idle;
    dev.job = DevJob::None, dev_want_.clear(), dev_chunk_.clear(), dev_own_.clear();  // [U-735] a job left unfinished stops here
    if (maps_from_server) {  // [U-518] back to my own maps
        maps_from_server = false;
        load_custom_maps();
    }
    if (custom_from_server >= 0) {  // [U-415] the server's own champions are dropped; the app loads mine again
        custom_from_server = -1;
        reload_own_champions = true;
    }
}

// The network thread: sends what the game queued, services enet with a 1 ms wait, hands packets over.
void NetClient::net_loop(std::stop_token st) {
    while (!st.stop_requested()) {
        {
            std::scoped_lock lk(mu_);
            for (auto& [bytes, reliable] : outbox_) {
                if (!peer_) break;
                ENetPacket* p = enet_packet_create(bytes.data(), bytes.size(), reliable ? ENET_PACKET_FLAG_RELIABLE : 0);
                enet_peer_send(peer_, reliable ? 0 : 1, p);
            }
            outbox_.clear();
        }
        // [U-748] my own ping: enet's round trip moves in integer steps of 1/8 of a difference, so below 8 ms off it never
        // comes down again — after one lag spike it showed up to 7 ms too much for the rest of the match
        const double now_s = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (peer_ && peer_->state == ENET_PEER_STATE_CONNECTED && now_s - ping_sent_s_ >= 0.5) {
            ping_sent_s_ = now_s;
            Writer w;
            w.put(net::Msg::Ping), w.put(std::uint64_t(now_s * 1e6));
            enet_peer_send(peer_, 1, enet_packet_create(w.buf.data(), w.buf.size(), 0));
        }
        ENetEvent ev;
        int got = enet_host_service(host_, &ev, 1);
        while (got > 0) {
            Packet pk;
            if (ev.type == ENET_EVENT_TYPE_RECEIVE && ev.packet->dataLength == 9 && ev.packet->data[0] == std::uint8_t(net::Msg::Pong)) {
                std::uint64_t sent_us = 0;
                std::memcpy(&sent_us, ev.packet->data + 1, 8);
                enet_packet_destroy(ev.packet);
                const double now2 = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
                if (const double ms = (now2 - double(sent_us) / 1e6) * 1000.0; ms >= 0 && ms < 10'000)
                    own_rtt_ = own_rtt_ < 0 ? ms : own_rtt_ + (ms - own_rtt_) * 0.25;  // (half of it after ~2.5 samples: 1.2 s)
                got = enet_host_check_events(host_, &ev);
                continue;
            }
            if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
                pk.data.assign(ev.packet->data, ev.packet->data + ev.packet->dataLength);
                enet_packet_destroy(ev.packet);
                if (static thread_local std::minstd_rand drop_rng{7}; ev.channelID == 1 && drop_pct_ > 0 && int(drop_rng() % 100) < drop_pct_) {  // (EM_NET_DROP=<%>: a test of lost snapshots)
                    got = enet_host_check_events(host_, &ev);
                    continue;
                }
            } else if (ev.type == ENET_EVENT_TYPE_CONNECT) {
                pk.event = 1;
            } else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) {
                pk.event = 2;
            }
            {
                std::scoped_lock lk(mu_);
                inbox_.push_back(std::move(pk));
            }
            got = enet_host_check_events(host_, &ev);
        }
        if (peer_) rtt_ = own_rtt_ >= 0 ? own_rtt_ : double(peer_->roundTripTime);
    }
}

void NetClient::send_raw(const Writer& w, bool reliable) {
    std::scoped_lock lk(mu_);
    outbox_.push_back({w.buf, reliable});
}

void NetClient::send_pick(int team, int champ, int q, int f, int g, bool ready, const Loadout& lo, int pos, int pos2) {
    Writer w;
    w.put(Msg::Pick);
    w.put(std::int8_t(team));
    w.put(ChampId(champ));  // [roster16] (int16)
    w.put(PickId(q));  // [leftovers] (int16)
    w.put(PickId(f));
    w.put(PickId(g));
    w.put<std::uint8_t>(ready);
    w.put(lo);
    w.put(std::uint8_t(pos)), w.put(std::uint8_t(pos2));  // [sec-roles] [U-687]
    send_raw(w, true);
}
void NetClient::send_swap(int slot_id) {  // [sec-roles] [U-687]
    Writer w;
    w.put(Msg::PositionSwap);
    w.put(std::uint8_t(slot_id));
    send_raw(w, true);
}
void NetClient::send_ban(int champ) {
    Writer w;
    w.put(Msg::Ban);
    w.put(ChampId(champ));  // [roster16] (int16)
    send_raw(w, true);
}
void NetClient::send_start() {
    Writer w;
    w.put(Msg::StartMatch);
    send_raw(w, true);
}
void NetClient::select_all_units() {
    std::vector<std::uint32_t> list{player_unit};
    for (const auto& pair : controllers) if (pair.first != player_unit) list.push_back(pair.first);
    std::sort(list.begin() + 1, list.end());
    select_units(list);
}
void NetClient::select_units(const std::vector<std::uint32_t>& ids) {
    std::vector<std::uint32_t> list;
    for (auto id : ids) {
        if (controllers.contains(id) && std::ranges::find(list, id) == list.end()) list.push_back(id);
        if (list.size() == 32) break;
    }
    if (list.empty() && player_unit) list.push_back(player_unit);
    if (list.empty()) return;
    Writer w;
    w.put(Msg::Control);
    w.put<std::uint8_t>(std::uint8_t(list.size()));
    for (auto id : list) w.put(id);
    send_raw(w, true);
}
void NetClient::send_cmd(const Cmd& c) {
    Writer w;
    w.put(Msg::Command);
    w.put(c);
    send_raw(w, true);  // orders must not get lost; enet keeps them in order
}
void NetClient::send_chat(Chat ch, const std::string& text, const std::string& to) {
    Writer w;
    w.put(Msg::Chat);
    w.put(ch);
    w.str(to);
    w.str(text);
    send_raw(w, true);
}
void NetClient::send_friend(FriendOp op, const std::string& name) {  // [U-182]
    Writer w;
    w.put(Msg::Friend);
    w.put(op);
    w.str(name);
    send_raw(w, true);
    if (op == FriendOp::Accept || op == FriendOp::Decline) std::erase(friend_requests, name);
}
void NetClient::send_friend_list(const std::vector<std::string>& names) {
    Writer w;
    w.put(Msg::Friend);
    w.put(FriendOp::List);
    w.str("");
    w.put<std::uint8_t>(std::uint8_t(std::min(names.size(), kMaxFriends)));
    for (std::size_t i = 0; i < names.size() && i < kMaxFriends; ++i) w.str(names[i]);
    send_raw(w, true);
}
void NetClient::send_skin(const std::vector<std::uint8_t>& bmp, const SkinToken& token) {
    Writer w;
    w.put(Msg::SkinUpload);
    w.put<std::uint32_t>(std::uint32_t(bmp.size()));
    w.bytes(bmp);
    write_skin_token(w, token);
    send_raw(w, true);
}

void NetClient::send_own_emote(std::uint8_t idx, const std::vector<std::uint8_t>& png, const std::vector<std::uint8_t>& wav) {
    Writer w;  // [U-414]
    w.put(Msg::EmoteUpload);
    w.put(idx);
    w.put<std::uint32_t>(std::uint32_t(png.size()));
    for (std::uint8_t b : png) w.put(b);
    w.put<std::uint32_t>(std::uint32_t(wav.size()));
    for (std::uint8_t b : wav) w.put(b);
    send_raw(w, true);
}

void NetClient::cycle_vision() {
    const int teams = std::clamp(cur.has_mode ? int(cur.mode.teams) : 2, 2, kMaxTeams);
    spec_team = (spec_team + 1) % teams;
    my_team = std::uint8_t(team_of_index(spec_team));
    send_spectate();
    grid_dirty = true;
}

void NetClient::send_spectate() {  // [X-20]
    Writer w;
    w.put(Msg::Spectate);
    w.put<std::uint8_t>(std::uint8_t(spec_team));
    w.put<std::uint16_t>(std::uint16_t(replay_speed));
    send_raw(w, true);
}

void NetClient::send_lobby_config(int map_index, int rules, int game_mode, int feats, int preset_index, std::int64_t block_bits) {
    send_lobby_setup(map_index, rules, game_mode, feats, preset_index, block_bits, "", lobby_packs, "", lobby_parts);
}
void NetClient::send_lobby_setup(int map_index, int rules, int game_mode, int feats, int preset_index, std::int64_t block_bits, const std::string& version,
                                 const std::string& packs, const std::string& loadout, const std::string& parts) {
    Writer w;
    w.put(Msg::LobbyConfig);
    w.put(std::uint8_t(map_index)), w.put(std::uint8_t(rules)), w.put(std::uint8_t(game_mode));
    w.put<std::uint16_t>(std::uint16_t(feats < 0 ? features : feats));  // [U-478]
    w.put<std::uint8_t>(std::uint8_t(preset_index < 0 ? preset : preset_index));            // [U-691] [sec-modes]
    w.put<std::uint64_t>(block_bits < 0 ? blocks : std::uint64_t(block_bits));
    w.str(version), w.str(packs), w.str(loadout);  // [U-698][U-700] (at the end)
    w.str(parts);                                  // [U-742] (after them)
    send_raw(w, true);
}
void NetClient::request_version() {  // [U-698]
    Writer w;
    w.put(Msg::GetVersion);
    send_raw(w, true);
}
void NetClient::send_transfer_owner(std::uint8_t slot_id) {
    Writer w;
    w.put(Msg::TransferOwner);
    w.put(slot_id);
    send_raw(w, true);
}
void NetClient::send_bot_level(std::uint8_t team, std::uint8_t seat, BotLevel level) {  // [U-752]
    Writer w;
    w.put(Msg::BotLevels);
    w.put(team), w.put(seat), w.put(level);
    send_raw(w, true);
}
void NetClient::send_accept(bool yes) {  // [U-623]
    Writer w;
    w.put(Msg::AcceptMatch);
    w.put(std::uint8_t(yes));
    send_raw(w, true);
}
void NetClient::report(std::uint32_t id, std::string_view description) {
    if (review_match.empty() || !roster.contains(id) || !roster.at(id).reportable || id == player_unit || spectator) return;
    Writer w;
    w.put(Msg::Report);
    w.str(review_match);
    w.put(id);
    w.str(description.substr(0, 400));
    send_raw(w, true);
}
void NetClient::vote(bool yes) {
    Writer w;
    w.put(Msg::Vote);
    w.put(ballot.serial);
    w.put<std::uint8_t>(yes);
    send_raw(w, true);
}
void NetClient::send_load_hold(bool hold) {
    Writer w;
    w.put(Msg::LoadHold);
    w.put<std::uint8_t>(hold);
    send_raw(w, true);
}
void NetClient::send_load(int pct) {  // [U-721]
    Writer w;
    w.put(Msg::LoadProgress);
    w.put(std::uint8_t(std::clamp(pct, 0, 100)));
    send_raw(w, true);
}
void NetClient::send_queue(bool on, int map_index, int rules) {
    Writer w;
    w.put(Msg::Queue);
    w.put(std::uint8_t(on)), w.put(std::uint8_t(map_index)), w.put(std::uint8_t(rules));
    send_raw(w, true);
}

void NetClient::poll(double now_s) {
    std::deque<Packet> got;
    {
        std::scoped_lock lk(mu_);
        got.swap(inbox_);
    }
    for (Packet& p : got) {
        if (!host_) break;  // [U-769] a packet's handler left the server (disconnect): the rest of what came is not used
        if (p.event == 1) {  // connected → say hello
            Writer w;
            if (fetch_version) {  // [U-374] only the files, no joining
                fetch_version = false;
                Writer gv;
                gv.put(Msg::GetVersion);
                send_raw(gv, true);
                continue;
            }
            w.put(Msg::Hello);
            w.put(kProtocol);
            w.str(client_version);
            w.str(name_);
            w.put(secret_);
            w.put<std::uint8_t>(this_platform());  // [U-213]
            w.put<std::uint8_t>(allow_skins_);     // [U-98]
            w.str(password);                       // [U-374]
            w.put<std::uint8_t>(spectator ? 1 : 0);  // [X-20]
            w.str(version_id(client_version));       // [U-375]
            w.put(account), w.put(cnonce_);          // [U-103]
            send_raw(w, true);
        } else if (p.event == 2) {
            if (state != State::Rejected) state = State::Disconnected;
        } else {
            handle(p.data.data(), p.data.size(), now_s);
        }
    }
    ping_ms = rtt_.load();
    if (paused()) cur.arrived = now_s;  // [U-722] the clocks the picture and the HUD run on stand still with the game
    std::erase_if(waves, [&](const LocalWave& w) { return now_s - w.born > 1.6; });
    std::erase_if(feed, [&](const TextLine& t) { return now_s - t.born > 12; });
    std::erase_if(hits, [&](const LocalHit& h) { return now_s - h.born > 0.9; });
    std::erase_if(kills, [&](const LocalHit& h) { return now_s - h.born > 0.9; });  // [U-738]
    std::erase_if(rewards, [&](const LocalReward& r) { return now_s - r.born > 1.6; });
    std::erase_if(mixes, [&](const LocalMix& m) { return now_s - m.born > 2.2; });
    if (chat.size() > 200) chat.erase(chat.begin(), chat.begin() + std::ptrdiff_t(chat.size() - 200));
}

void NetClient::handle(const std::uint8_t* data, std::size_t n, double now_s) {
    Reader r({data, n});
    const Msg m = r.get<Msg>();
    switch (m) {
        case Msg::LoginAsk: {  // [U-103] prove the password (accounts.hpp); the slow part (PBKDF2) runs here, once per login
            const AccountMode mode = r.get<AccountMode>();
            const std::string name = r.str();
            const Bytes16 salt = r.get<Bytes16>();
            const std::uint32_t rounds = r.get<std::uint32_t>();
            const Bytes16 snonce = r.get<Bytes16>();
            if (r.bad() || rounds == 0 || rounds > 5'000'000 || mode != account) break;
            Key32 ck{};
            const bool remembered = mode == AccountMode::Login && account_password.empty() && from_hex(account_key, ck);
            if (!remembered && account_password.empty()) {
                disconnect();
                reject_reason = "this server needs your account password", state = State::Rejected;
                return;
            }
            if (!remembered) ck = scram_client_key(account_password, salt, rounds);
            account_password.assign(account_password.size(), '\0'), account_password.clear();  // (gone once used)
            account_name = name, account_key_got = to_hex(ck);
            const Key32 out = mode == AccountMode::Register ? scram_stored_key(ck) : scram_proof(ck, scram_auth(name, cnonce_, snonce, salt));
            Writer w;
            w.put(Msg::LoginProof);
            w.put(mode);
            w.put(out);
            send_raw(w, true);
            break;
        }
        case Msg::FriendInfo: {  // [U-182]
            const FriendOp op = r.get<FriendOp>();
            if (op == FriendOp::Online) {
                std::vector<std::pair<std::string, std::uint8_t>> on;
                for (int i = 0, k = r.get<std::uint8_t>(); i < k && !r.bad(); ++i) {
                    std::string who = r.str();
                    on.push_back({std::move(who), r.get<std::uint8_t>()});
                }
                if (!r.bad()) friends_online = std::move(on);
                break;
            }
            const std::string who = r.str().substr(0, 24);
            if (r.bad() || who.empty()) break;
            if (op == FriendOp::Request) {
                if (std::ranges::find(friend_requests, who) == friend_requests.end() && friend_requests.size() < 20) friend_requests.push_back(who);
            } else if (op == FriendOp::Accept || op == FriendOp::Decline || op == FriendOp::Remove) {
                std::erase(friend_requests, who);
                friend_events.push_back({op, who});
            }
            break;
        }
        case Msg::Welcome:
            ++welcome_seq;  // [U-182]
            my_id = r.get<std::uint8_t>();
            server_version = r.str();
            tick_hz = r.get<std::uint32_t>();
            practice = r.get<std::uint8_t>() != 0;
            is_host = r.get<std::uint8_t>() != 0;
            practice_tools = r.get<std::uint8_t>() != 0;  // [U-571]
            server_name = r.str();
            server_motd = r.str();
            ruleset = r.get<std::uint8_t>();          // [U-416]
            set_match_ruleset(ruleset);               // [U-591] the client hides what is not allowed, as the server does
            own_emotes_allowed = r.get<std::uint8_t>() != 0;  // [U-414]
            use_map(r.get<std::uint8_t>());                   // [U-420]
            dev_share = r.get<std::uint8_t>() != 0;           // [U-735] (an older server sends none: off)
            dev_file_max = r.get<std::uint32_t>(), dev_upload_max = r.get<std::uint32_t>();
            if (r.bad()) dev_share = false;
            last_hit_ok = r.get<std::uint8_t>() != 0;          // [U-765] (an older server sends none: off)
            if (r.bad()) last_hit_ok = false;
            if (state != State::Match) state = State::Lobby;
            break;
        case Msg::Reject: {
            reject_reason = r.str();
            server_version = r.str();
            server_version_id = r.str(), server_name_seen = r.str();  // [U-525]
            // [final-net2] a protocol mismatch said "update the game" either way: the server's protocol (none from a server older than
            // this field: an older one) says who must update
            const std::uint16_t theirs = r.get<std::uint16_t>();
            if (reject_reason == "protocol mismatch — update the game")
                reject_reason = !r.bad() && theirs > kProtocol ? "protocol mismatch — the server runs a newer release of the game: update yours"
                                                               : "protocol mismatch — the server runs an older release of the game: its owner must update it";
            state = State::Rejected;
            break;
        }
        case Msg::Lobby: {
            ++lobby_msgs;
            lobby.clear();
            const std::uint8_t k = r.get<std::uint8_t>();
            for (int i = 0; i < k && !r.bad(); ++i) {
                LobbySlot s;
                s.id = r.get<std::uint8_t>();
                s.name = r.str();
                s.team = r.get<std::int8_t>();
                s.champ = r.get<ChampId>();  // [roster16] (int16)
                if (s.champ < -1 || s.champ >= int(champions().size())) s.champ = -1;  // [U-383]
                s.q = r.get<PickId>();  // [leftovers] (int16)
                s.f = r.get<PickId>();
                s.g = r.get<PickId>();
                s.ready = r.get<std::uint8_t>() != 0;
                s.bot = r.get<std::uint8_t>() != 0;
                s.host = r.get<std::uint8_t>() != 0;
                s.ban = r.get<ChampId>();  // [roster16]
                s.platform = r.get<std::uint8_t>();
                s.has_skin = r.get<std::uint8_t>() != 0;
                s.lp = r.get<std::int32_t>();
                s.queued = r.get<std::uint8_t>() != 0, s.q_map = r.get<std::uint8_t>(), s.q_rules = r.get<std::uint8_t>();  // [U-423]
                s.plays = r.get<std::uint8_t>() != 0;
                lobby.push_back(std::move(s));
            }
            lobby_in_match = r.get<std::uint8_t>() != 0;
            phase = r.get<DraftPhase>();
            bans_enabled = r.get<std::uint8_t>() != 0;
            lobby_timer_s = r.get<std::uint16_t>();  // [U-276]
            lobby_timer_at = now_s;
            {  // [U-420][U-422][U-423] the lobby's map / rules / queue mode (the owner may change them)
                const std::uint8_t m = r.get<std::uint8_t>();
                ruleset = r.get<std::uint8_t>();
                set_match_ruleset(ruleset);  // [U-591]
                queue_mode = r.get<std::uint8_t>() != 0;
                mode = r.get<std::uint8_t>();  // [U-454]
                features = r.get<std::uint16_t>();  // [U-478]
                if (!r.bad() && state != State::Match && map_at(m).id != map) use_map(m);
            }
            {  // [U-623] a found match waiting for answers, and how the pick time ends (an older server sends none of it)
                const std::uint16_t left = r.get<std::uint16_t>();
                std::vector<std::uint8_t> acc(lobby.size());
                for (auto& a : acc) a = r.get<std::uint8_t>();
                const bool ends = r.get<std::uint8_t>() != 0;
                if (!r.bad()) {
                    accept_left_s = left, accept_at = now_s, pick_timeout_ends = ends;
                    for (std::size_t i = 0; i < acc.size(); ++i) lobby[i].accept = acc[i];
                } else {
                    accept_left_s = 0, pick_timeout_ends = true;
                }
            }
            for (LobbySlot& s : lobby) {  // [sec-roles] [U-687] the allies' positions (an older server sends none)
                const std::uint8_t a = r.get<std::uint8_t>(), b = r.get<std::uint8_t>(), c = r.get<std::uint8_t>();
                if (!r.bad()) s.position = a, s.position2 = b, s.swap_ask = c;
            }
            {  // [U-691] [sec-modes] the mode preset, the switched blocks, my team's bench and everyone's redraws (an older server: none)
                const std::uint8_t pr = r.get<std::uint8_t>();
                const std::uint64_t bl = r.get<std::uint64_t>();
                std::vector<ChampId> b(r.get<std::uint8_t>());
                for (auto& c : b) c = r.get<ChampId>();  // [roster16] (int16)
                std::vector<std::uint8_t> rd(lobby.size());
                for (auto& x : rd) x = r.get<std::uint8_t>();
                if (!r.bad()) {
                    preset = pr, blocks = bl, bench = std::move(b);
                    for (std::size_t i = 0; i < rd.size(); ++i) lobby[i].redraws = rd[i];
                    for (auto& c : bench)
                        if (c < -1 || c >= int(champions().size())) c = -1;  // (never trusted; [roster16] int8(size) went negative past 127)
                    if (state != State::Match) set_mode_preset(preset, blocks);
                } else {
                    preset = 0, blocks = 0, bench.clear();
                }
            }
            {  // [U-698][U-700] the server's pipeline: version, packs, its rule lines (level Rules), the game loadout (an older server: none)
                std::string v = r.str(), vid = r.str(), pk = r.str(), ru = r.str(), gl = r.str();
                const bool lv = r.get<std::uint8_t>() != 0;
                std::string pd = r.long_str();  // [U-698] the lobby's packs' data
                if (!r.bad() && state != State::Match) set_pack_data(pd);
                if (!r.bad()) {
                    lobby_version = std::move(v), lobby_version_id = std::move(vid), lobby_packs = std::move(pk), lobby_loadout = std::move(gl), lobby_versions = lv;
                    if (ru != lobby_rules && check_rule_lines(ru).empty()) lobby_rules = ru;
                    if (state != State::Match) set_server_rules(lobby_rules);
                } else {
                    lobby_version.clear(), lobby_version_id.clear(), lobby_packs.clear(), lobby_loadout.clear(), lobby_versions = false;
                }
            }
            {  // [U-742] the lobby's setup parts (an older server: none)
                std::string pa = r.str();
                if (r.bad()) pa.clear();
                lobby_parts = std::move(pa);
                if (state != State::Match) set_lobby_parts(lobby_parts);
            }
            {  // [U-752] the bots' levels per team and seat (an older server: none)
                std::vector<std::vector<BotLevel>> lv(std::min<std::size_t>(r.get<std::uint8_t>(), kMaxTeams));
                for (auto& team : lv) {
                    team.resize(std::min<std::size_t>(r.get<std::uint8_t>(), kMaxBotSeats));
                    for (BotLevel& l : team) l = bot_level_clamped(r.get<std::uint8_t>());
                }
                if (r.bad()) lv.clear();
                bot_levels = std::move(lv);
            }
            if (state == State::Match && !lobby_in_match && winner >= 0) back_in_lobby = true;
            break;
        }
        case Msg::MatchStart: {
            player_unit = my_unit = r.get<std::uint32_t>();
            controllers.clear(), selection.clear();
            my_team = r.get<std::uint8_t>();
            tick_hz = r.get<std::uint32_t>();
            start_ms = r.get<std::int64_t>();
            practice = r.get<std::uint8_t>() != 0;
            roster.clear();
            skins.clear(), skin_tokens.clear(), own_emotes.clear();  // (unit ids start again each match: last match's skin of id N went to the new id N; the server sends them after this)
            announces.clear();
            wall_anims.clear();
            last_break_ms = -1;
            recap = {};
            const std::uint8_t k = r.get<std::uint8_t>();
            std::vector<std::uint32_t> order;  // [U-586]
            for (int i = 0; i < k && !r.bad(); ++i) {
                RosterEntry e;
                e.id = r.get<std::uint32_t>();
                e.team = r.get<std::uint8_t>();
                e.champ = r.get<ChampId>();  // [roster16] (int16)
                if (e.champ < 0 || e.champ >= int(champions().size())) e.champ = 0;  // [U-383] a server can't make me index past the roster
                e.q = r.get<PickId>();  // [leftovers] (int16)
                e.f = r.get<PickId>();
                e.g = r.get<PickId>();
                // [leftovers] a server can't make me index past the Q / special tables either (the picks are int16 now)
                if (e.q < -1 || e.q >= int(q_options().size())) e.q = -1;
                if (e.f < -1 || e.f >= int(specials().size())) e.f = -1;
                if (e.g < -1 || e.g >= int(specials().size())) e.g = -1;
                e.name = r.str();
                e.reportable = r.get<std::uint8_t>() != 0;
                order.push_back(e.id);
                roster[e.id] = std::move(e);
            }
            review_match = r.str();
            for (const std::uint32_t id : order) {
                const Loadout lo = r.get<Loadout>();
                if (r.bad()) break;
                roster[id].loadout = validated(lo);
            }
            start_match_grid();  // (not here: 85-210 ms of the frame; the loading screen waits for grid_ready())
            grid_dirty = true;
            have_snapshot = false;
            forget_bases();  // [U-572] (a table of the last match with the same tick was taken as the base: wrong units until a whole one)
            pos_hist.clear();  // [U-338]
            winner = -1;
            final_stats.clear();
            back_in_lobby = false;
            load = {}, pause = {}, pause_by.clear(), ballot = {}, proposer.clear();
            state = State::Match;
            break;
        }
        case Msg::LoadState: {  // [U-721]
            LoadInfo l;
            l.phase = r.get<LoadPhase>();
            l.since_s = r.get<std::uint32_t>() / 1000.0;
            l.min_s = r.get<std::uint16_t>(), l.max_s = r.get<std::uint16_t>();
            l.can_hold = r.get<std::uint8_t>() && my_unit && !spectator;
            for (int i = 0, k = r.get<std::uint8_t>(); i < k && !r.bad(); ++i) {
                const std::uint32_t unit = r.get<std::uint32_t>();
                l.pct[unit] = r.get<std::uint8_t>();
                if (r.get<std::uint8_t>()) l.holders.insert(unit);
            }
            if (l.phase == LoadPhase::Disbanded)
                for (int i = 0, k = r.get<std::uint8_t>(); i < k && !r.bad(); ++i) l.late.push_back(r.str());
            if (r.bad() || state != State::Match) break;
            l.got = true, l.at = now_s;
            load = std::move(l);
            if (load.phase == LoadPhase::Disbanded) state = State::Lobby, winner = -1;  // (the app goes back to champion select)
            break;
        }
        case Msg::Control: {
            std::unordered_map<std::uint32_t, std::uint32_t> available;
            const auto count = r.get<std::uint8_t>();
            for (int i = 0; i < count && !r.bad(); ++i) {
                const auto id = r.get<std::uint32_t>(), source = r.get<std::uint32_t>();
                if (roster.contains(source)) available[id] = source;
            }
            std::vector<std::uint32_t> group;
            const auto n = r.get<std::uint8_t>();
            for (int i = 0; i < n && !r.bad(); ++i) group.push_back(r.get<std::uint32_t>());
            const auto focus = r.get<std::uint32_t>();
            if (r.bad() || !available.contains(focus) || !available.contains(player_unit) || n > 32 || !n) break;
            for (const auto& [id, source] : controllers) if (source != id) roster.erase(id);
            controllers = std::move(available);
            selection = std::move(group);
            if (const auto source = controllers.at(focus); source != focus && roster.contains(source)) {
                auto clone = roster.at(source);
                clone.id = focus;
                clone.reportable = false;
                roster[focus] = std::move(clone);
            }
            my_unit = focus;
            break;
        }
        case Msg::Ballot: {
            const auto v = r.get<NetBallot>();
            auto who = r.str();
            if (!r.bad() && v.type <= Proposal::Accept && state == State::Match)
                ballot = v, proposer = std::move(who);
            break;
        }
        case Msg::PauseState: {  // [U-722]
            const NetPause p = r.get<NetPause>();
            std::string by = r.str();
            if (r.bad()) break;
            pause = p, pause_by = std::move(by), pause_at = now_s;
            break;
        }
        case Msg::Cells: {
            const std::uint32_t k = r.get<std::uint32_t>();
            for (std::uint32_t i = 0; i < k && !r.bad(); ++i) {
                const CellChange c = r.get<CellChange>();
                if (r.bad()) break;
                if (grid_job_.valid()) cells_wait_.push_back(c);  // (the grid of this match is still being built)
                else apply_cell(c);
            }
            grid_dirty = true;
            break;
        }
        case Msg::Snapshot: {
            Snapshot s;
            s.tick = r.get<std::uint64_t>();
            if (have_snapshot && s.tick <= cur.tick) return;  // old / out of order (unreliable channel)
            s.now_ms = r.get<std::int64_t>();
            s.kills[0] = r.get<std::int32_t>();
            s.kills[1] = r.get<std::int32_t>();
            const std::uint64_t base_tick = r.get<std::uint64_t>();  // [U-572] units: whole (0) or changes against a table I confirmed
            const SnapBase* sb = nullptr;
            for (const SnapBase& b : unit_bases_)
                if (base_tick && b.tick == base_tick) sb = &b;
            const std::vector<NetUnit>* base = sb ? &sb->units : nullptr;
            // [U-572] a record from its changes: (skip, n, n bytes XOR) … over len bytes
            const auto unpack = [&r](std::uint8_t* bytes, std::size_t size, std::size_t len) {
                std::size_t at = 0, used = 0;
                while (used < len && !r.bad()) {
                    const std::size_t z = r.get<std::uint8_t>(), n = r.get<std::uint8_t>();
                    used += 2 + n;
                    at += z;
                    for (std::size_t k = 0; k < n; ++k, ++at) {
                        const std::uint8_t x = r.get<std::uint8_t>();
                        if (at < size) bytes[at] ^= x;
                    }
                }
            };
            if (base_tick && !base) {  // I no longer have it: ask for whole ones again
                ++base_misses;
                Writer ack;
                ack.put(Msg::SnapAck);
                ack.put<std::uint64_t>(0);
                send_raw(ack, false);
                return;
            }
            s.units.resize(r.get<std::uint16_t>());
            std::vector<NetUnit> raw_units;  // (the table exactly as the server has it: the base for the next ones)
            raw_units.reserve(s.units.size());
            std::size_t bi = 0;
            std::uint32_t prev_id = 0;
            for (auto& u : s.units) {
                if (!base) u = r.get<NetUnit>();
                else {
                    const std::uint32_t id = prev_id + r.var();  // [U-748] the step from the last id; how: 0 whole, 1 changes, 2 the same
                    prev_id = id;
                    if (const std::uint8_t how = r.get<std::uint8_t>(); how == 0) u = r.get<NetUnit>();
                    else {
                        while (bi < base->size() && (*base)[bi].id < id) ++bi;
                        if (bi >= base->size() || (*base)[bi].id != id) return;  // (cannot be: the server only packs units the base has)
                        u = (*base)[bi];
                        if (how == 1) unpack(reinterpret_cast<std::uint8_t*>(&u), sizeof(NetUnit), r.get<std::uint8_t>());
                    }
                }
                raw_units.push_back(u);
                // [U-383] never trust indices from the server: champion / body / monster name in range
                if (u.champ < -1 || u.champ >= int(champions().size())) u.champ = -1;
                if (u.kind == std::uint8_t(UnitKind::Champion) && u.champ < 0) u.champ = 0;  // (a champion is always somebody: drawn by its definition)
                if (u.name_id >= std::size(net::kMobNames)) u.name_id = 0;
            }
            // [sec-vision] [U-688] shimmers and silhouettes (units my team does not see): only drawn, never clicked, no bars — kept apart
            for (const NetUnit& u : s.units)
                if (u.vis & (kVisShimmer | kVisObscured)) s.veiled.push_back(u);
            std::erase_if(s.units, [](const NetUnit& u) { return (u.vis & (kVisShimmer | kVisObscured)) != 0; });
            s.fx.resize(r.get<std::uint16_t>());
            for (auto& f : s.fx) f = r.get<NetFx>();
            s.fx_polys.resize(r.get<std::uint16_t>());
            for (auto& f : s.fx_polys) f = r.get<NetFxPoly>();
            s.tethers.resize(r.get<std::uint16_t>());
            for (auto& t : s.tethers) t = r.get<NetTether>();
            // [U-487] waves / hits / rewards are kept only if the whole snapshot checks out (end marker)
            std::vector<NetWave> new_waves;
            std::vector<NetHit> new_hits;
            const std::uint16_t nw = r.get<std::uint16_t>();
            for (int i = 0; i < nw && !r.bad(); ++i) new_waves.push_back(r.get<NetWave>());
            const std::uint16_t nh = r.get<std::uint16_t>();
            for (int i = 0; i < nh && !r.bad(); ++i) new_hits.push_back(r.get<NetHit>());
            {  // [U-341] new falling wall pieces → local animations (each once)
                const std::uint16_t nb = r.get<std::uint16_t>();
                for (int i = 0; i < nb && !r.bad(); ++i) {
                    const NetWallBreak b = r.get<NetWallBreak>();
                    if (b.ms > last_break_ms) wall_anims.push_back({b, now_s});
                }
                for (const auto& a : wall_anims) last_break_ms = std::max(last_break_ms, a.b.ms);
                std::erase_if(wall_anims, [&](const WallAnim& a) { return now_s - a.born > 1.2; });
            }
            s.pings.resize(r.get<std::uint8_t>());
            for (auto& p : s.pings) p = r.get<NetPing>();
            s.scores.resize(r.get<std::uint8_t>());
            if (r.get<std::uint8_t>() == 0)
                for (auto& sc : s.scores) sc = r.get<NetScore>();
            else {
                if (!sb || sb->scores.size() != s.scores.size()) return;
                for (std::size_t i = 0; i < s.scores.size(); ++i) {
                    s.scores[i] = sb->scores[i];
                    unpack(reinterpret_cast<std::uint8_t*>(&s.scores[i]), sizeof(NetScore), r.get<std::uint16_t>());
                }
            }
            if (r.get<std::uint8_t>() == 0) s.me = r.get<NetMe>();
            else {
                if (!sb) return;
                s.me = sb->me;
                unpack(reinterpret_cast<std::uint8_t*>(&s.me), sizeof(NetMe), r.get<std::uint16_t>());
            }
            const NetMe raw_me = s.me;
            const std::vector<NetScore> raw_scores = s.scores;  // [final-net2] (the base must be what the server sent: the item check below changed it)
            s.me.nstatus = std::min<std::uint8_t>(s.me.nstatus, std::uint8_t(std::size(s.me.status)));  // [U-383]
            s.me.way_n = std::min<std::uint8_t>(s.me.way_n, std::uint8_t(std::size(s.me.way)));     // [U-333]
            const std::uint16_t nr = r.get<std::uint16_t>();
            std::vector<NetReward> new_rewards;
            for (int i = 0; i < nr && !r.bad(); ++i) new_rewards.push_back(r.get<NetReward>());
            std::vector<NetMix> new_mixes;  // [U-640]
            const std::uint16_t nm = r.get<std::uint16_t>();
            for (int i = 0; i < nm && !r.bad(); ++i) new_mixes.push_back(r.get<NetMix>());
            // [U-748] the slow parts (protocol.hpp kSnapParts): each whole, as changes against the base's same part, or the same
            std::array<std::vector<std::uint8_t>, kSnapParts> parts;
            for (std::size_t k = 0; k < kSnapParts && !r.bad(); ++k) {
                const std::uint32_t len = r.var();
                const std::uint8_t how = r.get<std::uint8_t>();
                if (r.bad() || len > (1u << 22) || how > 2) {  // (never trust a length: dropped like a bad snapshot)
                    ++bad_snapshots;
                    return;
                }
                if (how == 0) {
                    parts[k].resize(len);
                    r.bytes(parts[k].data(), len);
                    continue;
                }
                if (!sb) return;
                parts[k] = sb->parts[k];
                parts[k].resize(len, 0);
                if (how == 1) unpack(parts[k].data(), len, r.var());
            }
            s.server_tick_cs = r.get<std::uint16_t>();  // [U-330]
            if (r.bad() || r.get<std::uint32_t>() != kSnapshotEnd || r.bad()) {  // [U-487] out of step: drop it, keep the last good one
                ++bad_snapshots;
                return;
            }
            {
                Reader q0(parts[0]);  // lights: team-neutral, every team gets all [U-116][U-117]
                s.lights.resize(q0.get<std::uint16_t>());
                for (auto& l : s.lights) l = q0.get<NetLight>();
                Reader q1(parts[1]);  // [U-203] my allies' paths, [U-235] falcons + ghosts
                s.paths.resize(q1.get<std::uint8_t>());
                for (auto& p : s.paths) p = q1.get<NetPath>();
                s.falcons.resize(q1.get<std::uint8_t>());
                for (auto& f : s.falcons) f = q1.get<NetFalcon>();
                s.ghosts.resize(q1.get<std::uint8_t>());
                for (auto& g : s.ghosts) g = q1.get<NetGhost>();
                Reader q2(parts[2]);  // [U-241] clouds, [U-603] marked ground
                s.clouds.resize(q2.get<std::uint16_t>());
                for (auto& c : s.clouds) c = q2.get<NetCloud>();
                Reader q3(parts[3]);
                s.walls.resize(q3.get<std::uint16_t>());  // [U-288]
                for (auto& wh : s.walls) wh = q3.get<NetWallHp>();
                s.segs.resize(q3.get<std::uint16_t>());   // [U-443]
                for (auto& sg : s.segs) sg = q3.get<NetWallSeg>();
                Reader q4(parts[4]);
                s.companions.resize(q4.get<std::uint8_t>());  // [U-407]
                for (auto& c : s.companions) c = q4.get<NetCompanion>();
                s.camps.resize(q4.get<std::uint8_t>());  // [U-365]
                for (auto& c : s.camps) c = q4.get<NetCamp>();
                s.objectives = q4.get<NetObjectives>();  // [U-689] [sec-epic]
                s.objectives.next_drake = s.objectives.next_drake < 6 ? s.objectives.next_drake : 255;  // (never trust indices)
                s.objectives.rift = s.objectives.rift < 6 ? s.objectives.rift : 255;
                s.objectives.soul = s.objectives.soul < 6 ? s.objectives.soul : 255;
                Reader q5(parts[5]);
                s.pickups.resize(std::min<std::size_t>(q5.get<std::uint16_t>(), 400));  // [U-657]
                for (auto& p : s.pickups) p = q5.get<NetPickup>();
                if ((s.has_mode = q5.get<std::uint8_t>() != 0)) {  // [U-691] [sec-modes]
                    s.mode = q5.get<NetMode>();
                    s.points.resize(std::min<std::size_t>(s.mode.npoints, 16));
                    for (auto& p : s.points) p = q5.get<NetModePoint>();
                    s.mode.offer_n = std::min<std::uint8_t>(s.mode.offer_n, 6);  // (never trusted: checked where they are drawn too)
                }
                if (q0.bad() || q1.bad() || q2.bad() || q3.bad() || q4.bad() || q5.bad()) {  // (a part that does not read: dropped like a bad snapshot)
                    ++bad_snapshots;
                    return;
                }
            }
            for (const NetWave& wv : new_waves) waves.push_back({wv, now_s});
            for (const NetHit& h : new_hits) {
                if (h.pad & kHitKill) {  // [U-738] a death (sent again for a moment: taken once; a death without damage shows no number)
                    if (std::ranges::any_of(kills, [&](const LocalHit& k) { return k.h.dst == h.dst && k.h.ms == h.ms; })) continue;
                    kills.push_back({h, now_s});
                }
                if (h.amount > 0) {
                    const int ability = hit_ability(h.pad);
                    std::uint8_t stage = 0;
                    if (!h.is_auto && ability >= 1 && ability <= 4) {
                        const auto caster = std::ranges::find(s.units, h.src, &NetUnit::id);
                        if (caster != s.units.end())
                            stage = std::uint8_t(contact_stage(*caster, ability, s.now_ms, h.ms));
                    }
                    hits.push_back({h, now_s, stage});
                }
            }
            for (const NetReward& rw : new_rewards) rewards.push_back({rw, now_s});
            for (const NetMix& m : new_mixes)  // [U-640] (never trust indices: checked where they are drawn)
                if (mixes.size() < 40) mixes.push_back({m, now_s});
            mixes_got += std::uint32_t(new_mixes.size());
            // [U-487] never trust indices: an item number outside the list is "no item"
            for (auto& it : s.me.items)
                if (it >= std::int16_t(kItems.size())) it = -1;
            for (auto& it : s.me.stash)  // [U-657]
                if (it >= std::int16_t(kItems.size())) it = -1;
            for (auto& sc : s.scores)  // (the scoreboard and the tooltips name these items too)
                for (auto& it : sc.items)
                    if (it >= std::int16_t(kItems.size())) it = -1;
            {  // [U-572] keep this table (as sent, sorted by id) and confirm it: the next snapshots come as changes against it
                auto& slot = unit_bases_[next_base_++ % unit_bases_.size()];
                slot.tick = s.tick, slot.units = std::move(raw_units), slot.scores = raw_scores, slot.me = raw_me, slot.parts = std::move(parts);
                Writer ack;
                ack.put(Msg::SnapAck);
                ack.put<std::uint64_t>(s.tick);
                if (!no_acks_) send_raw(ack, false);  // (EM_NO_ACK: a test of a client that never confirms)
            }
            s.arrived = now_s;
            ++good_snapshots;
            if (SDL_getenv("EM_FORGET_BASES") && good_snapshots % 300 == 0) forget_bases();  // (a test: the SnapAck 0 way back)
            if (SDL_getenv("EM_NET_STATS") && good_snapshots % 640 == 0)  // (a test: every ~10 s)
                std::fprintf(stderr, "client tick %llu good %u bad %u base misses %u delta %d units %zu mix labels %u\n", static_cast<unsigned long long>(s.tick), good_snapshots,
                             bad_snapshots, base_misses, sb ? 1 : 0, s.units.size(), mixes_got);
            cur = std::move(s);
            {  // [U-338] position history for the delayed interpolation
                PosFrame f{double(cur.now_ms) / 1000.0, {}};
                for (const auto& u : cur.units) f.pos[u.id] = {u.x, u.y, u.walk};
                for (const auto& e : cur.fx) f.fx[e.id] = e;                        // [U-389] effects and companions
                for (const auto& c : cur.companions) f.comp[c.owner] = {c.x, c.y};  // ride the same delayed timeline
                pos_hist.push_back(std::move(f));
                while (pos_hist.size() > 8) pos_hist.pop_front();
            }
            have_snapshot = true;
            break;
        }
        case Msg::Feed: feed.push_back({r.str(), now_s}); break;
        case Msg::VoiceInfo: {  // [U-553]
            voice_port = r.get<std::uint16_t>();
            voice_token = r.get<std::uint32_t>();
            voice_allows = r.get<std::uint8_t>();
            if (r.bad()) voice_port = 0;
            break;
        }
        case Msg::ChatLine: {
            ChatLine c;
            c.channel = r.get<Chat>();
            c.from = r.str();
            c.text = r.str();
            c.born = now_s;
            if (!r.bad()) chat.push_back(std::move(c));
            break;
        }
        case Msg::GameOver: winner = r.get<std::uint8_t>(); break;
        case Msg::Announce: {
            const NetAnnounce a = r.get<NetAnnounce>();
            if (!r.bad()) announces.push_back({a, now_s});
            break;
        }
        case Msg::DeathRecap: {
            DeathRecapView v;
            v.killer = r.get<std::uint32_t>();
            v.hits.resize(std::min<std::size_t>(r.get<std::uint16_t>(), 200));
            for (auto& h : v.hits) h = r.get<NetRecapHit>();
            if (!r.done()) {  // [U-655] (an older server sends no second list)
                v.dealt.resize(std::min<std::size_t>(r.get<std::uint16_t>(), 200));
                for (auto& h : v.dealt) h = r.get<NetRecapHit>();
            }
            v.born = now_s;
            if (!r.bad()) recap = std::move(v);
            break;
        }
        case Msg::CustomMaps: {  // [U-518] the server's own maps (a hosting client already has the same ones)
            const int cnt = r.get<std::uint8_t>();
            std::vector<std::string> blobs;
            for (int i = 0; i < cnt && !r.bad(); ++i) blobs.push_back(r.long_str());
            if (r.bad() || blobs == custom_map_blobs()) break;
            set_custom_maps(blobs);
            maps_from_server = true;
            break;
        }
        case Msg::CustomChampions: {  // [U-277] take the server's own champions (save the files, same order)
            const int n = r.get<std::uint16_t>();  // ([roster16] was u8)
            auto files = local_roster_prefix;
            for (int i = 0; i < n && !r.bad(); ++i) {
                std::string f = r.str(), text = r.long_str();  // [U-425]
                std::erase_if(f, [](char c) { return !(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.'); });
                if (f.size() > 6 && f.ends_with(".champ")) files.push_back({f, text});
            }
            if (r.bad()) break;
            std::vector<ChampionDef> defs;
            // [roster16] a file or champion that does not join says why (the lobby chat; logged once)
            const auto refused = [&](std::string line) { chat.push_back({Chat::System, "server", std::move(line), now_s}); };
            std::vector<std::string> def_files;
            std::string no_base;  // [U-769] a file built on a champion I do not have (an older server: its built-in champions are gone here)
            for (auto& [f, text] : files) {
                ChampionDef d;
                if (std::string why = parse_champion_text(text, d, defs); why.empty()) defs.push_back(d), def_files.push_back(f);
                else if (why.contains("unknown base champion")) no_base = f + ": " + why;
                else refused(champion_refused(f, why));
            }
            // [U-769] its champion numbers would not match mine (wrong champions, a crash): leave before anything of it is kept (nothing
            // is written to custom_champions/_server, my roster stays as it is)
            if (!no_base.empty()) {
                (void)champion_refused(no_base, "the base champion is not in this game");
                disconnect();
                reject_reason = "the server's champions need champions this game no longer has (an older release of the game): update the server";
                state = State::Rejected;
                return;
            }
            bool same = is_host && champions().size() == defs.size();
            for (std::size_t i = 0; same && i < defs.size(); ++i) same = champions()[i].name == defs[i].name;
            if (same) {  // already the same list (e.g. I am the host)
                custom_from_server = int(defs.size());  // [U-719] (a pack's champions the host's server registered leave with the server)
                break;
            }
            std::error_code ec;
            // the server's files go into their own folder: they never overwrite my own champions (same file name) [U-415]
            if (!is_host) {
                std::filesystem::create_directories("custom_champions/_server", ec);
                for (std::size_t i = local_roster_prefix.size(); i < files.size(); ++i)
                    std::ofstream(std::filesystem::path("custom_champions/_server") / files[i].first, std::ios::binary) << files[i].second;
            }
            reset_custom_champions();
            for (std::size_t i = 0; i < defs.size(); ++i)
                if (std::string why; register_champion(defs[i], &why) < 0) refused(champion_refused(std::format("{} ({})", defs[i].name, def_files[i]), why));  // [roster16]
            custom_from_server = int(defs.size());
            break;
        }
        case Msg::VersionFiles: {  // [U-374][U-525] what I asked for: the server's game version, file by file
            server_name_seen = r.str(), server_version_id = r.str();
            version_expected = r.get<std::uint16_t>();
            version_got.clear();
            if (version_expected == 0) reject_reason = "the version could not be downloaded", state = State::Rejected;
            break;
        }
        case Msg::VersionFile: {
            std::string rel = r.str(), bytes = r.long_str();
            if (r.bad() || version_expected == 0) break;
            version_got.push_back({std::move(rel), std::move(bytes)});
            if (int(version_got.size()) < version_expected) break;
            version_expected = 0;
            char day[16] = {};
            const std::time_t now_t = std::time(nullptr);
            std::strftime(day, sizeof day, "%Y-%m-%d", std::localtime(&now_t));
            const std::string name = next_server_version_name(server_name_seen, day);  // a snapshot: "Server v2 2026-11-06"
            if (store_version_files(name, version_got) && version_id(name) == server_version_id) {
                std::ofstream(std::filesystem::path("versions") / name / "source.info") << "server=" << server_name_seen << "\nid=" << server_version_id << "\ndate=" << day << "\n";
                downloaded_version = name;
            } else {
                reject_reason = "the version could not be downloaded", state = State::Rejected;
            }
            version_got.clear();
            break;
        }
        case Msg::Timeline: {  // [U-371]
            const std::uint32_t cnt = std::min<std::uint32_t>(r.get<std::uint32_t>(), 12'000);
            timeline.resize(cnt);
            for (auto& q : timeline) q = r.get<NetTimeline>();
            if (r.bad()) timeline.clear();
            break;
        }
        case Msg::FinalStats: {
            final_stats.resize(r.get<std::uint8_t>());
            for (auto& f : final_stats) f = r.get<FinalRow>();
            if (r.bad()) final_stats.clear();  // (a cut message: no rows of zeros)
            sanitize_rows(final_stats);
            break;
        }
        case Msg::MatchFiles: (void)save_match_files(r); break;  // [U-587] the match's replay + history record → replays/
        case Msg::SkinData: {
            const std::uint32_t unit = r.get<std::uint32_t>();
            const std::uint32_t sz = r.get<std::uint32_t>();
            const auto entry = roster.find(unit);
            if (sz > kMaxSkinBmp || sz > r.remaining() || entry == roster.end() ||
                (!allow_skins_ && unit != player_unit)) return;
            std::vector<std::uint8_t> bmp(sz);
            if (sz && !r.bytes(bmp.data(), bmp.size())) return;
            if (!r.done()) {
                auto token = read_skin_token(r);
                if (!token || token->kit != skin_kit_name(entry->second.champ)) return;
                skin_tokens.insert_or_assign(unit, std::move(*token));
            } else {
                skin_tokens.erase(unit);
            }
            skins.insert_or_assign(unit, std::move(bmp));
            break;
        }
        case Msg::EmoteData: {  // [U-414]
            const std::uint32_t unit = r.get<std::uint32_t>();
            const std::uint8_t idx = r.get<std::uint8_t>();
            const std::uint32_t np = r.get<std::uint32_t>();
            if (idx >= kOwnEmotes || np > kOwnEmotePngMax) return;
            std::vector<std::uint8_t> png(np);
            for (auto& x : png) x = r.get<std::uint8_t>();
            const std::uint32_t nw = r.get<std::uint32_t>();
            if (nw > kOwnEmoteWavMax) return;
            std::vector<std::uint8_t> wav(nw);
            for (auto& x : wav) x = r.get<std::uint8_t>();
            if (!r.bad()) own_emotes[unit][idx] = {std::move(png), std::move(wav)};
            break;
        }
        case Msg::Notice:
            notice = r.str();
            ++notice_seq;
            break;
        case Msg::DevShareInfo: {  // [U-735] the collection's list, a file of it, the end of an op (never trusted: names and sizes checked)
            const DevOp op = r.get<DevOp>();
            if (op == DevOp::List) {
                std::vector<DevFile> list(std::min<std::size_t>(r.get<std::uint16_t>(), kDevMaxFiles));
                for (DevFile& f : list) f.kind = r.get<DevKind>(), f.name = r.str(), f.size = r.get<std::uint32_t>(), f.hash = r.get<std::uint64_t>(), f.sender = r.str();
                if (r.bad()) break;
                std::erase_if(list, [](const DevFile& f) { return !dev_name_problem(f.kind, f.name).empty(); });
                dev.list = std::move(list), dev.listed = true;
                dev_on_list();
            } else if (op == DevOp::File) {
                const DevKind k = r.get<DevKind>();
                const std::string name = r.str(), sender = r.str(), bytes = r.long_str();
                const auto asked = std::ranges::find_if(dev_chunk_, [&](const DevFile& f) { return f.kind == k && f.name == name; });
                if (r.bad() || asked == dev_chunk_.end() || !dev_name_problem(k, name).empty() || bytes.size() > kDevKinds[std::size_t(k)].max_bytes) break;
                dev_chunk_.erase(asked);
                const auto own = std::ranges::find_if(dev_own_, [&](const DevFile& f) { return f.kind == k && f.name == name; });
                std::error_code ec;
                std::filesystem::path to = dev_new_path(k, name);
                if (dev.job == DevJob::Missing && (own != dev_own_.end() || std::filesystem::exists(to, ec))) break;  // (never overwritten)
                if (dev_is_private(name)) break;  // (my private files are never replaced)
                if (own != dev_own_.end()) {  // a full sync: mine moves to the backup first, the new one takes its place
                    if (!dev_to_backup(own->path, dev_backup_)) {
                        ++dev.failed;
                        break;
                    }
                    ++dev.backed, to = own->path;
                }
                if (dev_write(to, bytes)) {
                    ++dev.files, dev.bytes += bytes.size();
                    if (k == DevKind::Champion) dev.new_champions.push_back(name);
                } else {
                    ++dev.failed;
                }
                if (k == DevKind::Map) maps_from_server = true;  // (my maps changed on disk: loaded again when I leave)
            } else if (op == DevOp::Done) {
                const DevOp what = r.get<DevOp>();
                const DevRefuse why = r.get<DevRefuse>();
                const int done = r.get<std::uint16_t>(), refused = r.get<std::uint16_t>();
                const std::uint32_t bytes = r.get<std::uint32_t>();
                if (r.bad() || dev.job == DevJob::None) break;
                if (why != DevRefuse::Ok) {
                    dev.refused += refused;
                    dev_finish(why);
                } else if (what == DevOp::End) {
                    dev.files = done, dev.refused += refused, dev.bytes = bytes;
                    dev_finish(why);
                } else if (what == DevOp::Get) {
                    dev.refused += int(dev_chunk_.size());  // (asked for, did not come: gone from the collection meanwhile)
                    dev_chunk_.clear();
                    if (done > 0 && !dev_want_.empty()) dev_next_get();
                    else dev.refused += int(dev_want_.size()), dev_want_.clear(), dev_finish(DevRefuse::Ok);
                }
            }
            break;
        }
        default: break;
    }
}

// ---------------------------------------------------------------- [U-735] shared development data: my side of the jobs
void NetClient::dev_list() {
    if (dev.job != DevJob::None || !dev_share || state != State::Lobby || lobby_in_match) return;
    Writer w;
    w.put(Msg::DevShare);
    w.put(DevOp::List);
    send_raw(w, true);
}

void NetClient::dev_start(DevJob job) {
    if (dev.job != DevJob::None || !dev_share || state != State::Lobby || lobby_in_match) return;
    const int seq = dev.seq;
    std::vector<DevFile> list = std::move(dev.list);
    dev = {}, dev.seq = seq, dev.list = std::move(list), dev.job = job;
    dev_want_.clear(), dev_chunk_.clear(), dev_backup_.clear();
    Writer w;  // every job starts from the collection's list
    w.put(Msg::DevShare);
    w.put(DevOp::List);
    send_raw(w, true);
}

void NetClient::dev_on_list() {
    if (dev.job == DevJob::None) return;
    dev_own_ = dev_own_files();
    const auto in = [](const std::vector<DevFile>& v, const DevFile& f) {
        return std::ranges::find_if(v, [&](const DevFile& o) { return o.kind == f.kind && o.name == f.name; });
    };
    if (dev.job == DevJob::Send) {  // mine that are new or changed, up to the server's limits
        std::vector<std::pair<const DevFile*, std::string>> up;
        std::uint64_t total = 0;
        for (const DevFile& f : dev_own_) {
            if (const auto it = in(dev.list, f); it != dev.list.end() && it->hash == f.hash && it->size == f.size) {
                ++dev.same;
                continue;
            }
            std::ifstream file(f.path, std::ios::binary);
            std::string bytes((std::istreambuf_iterator<char>(file)), {});
            if (bytes.size() > std::min(dev_file_max, kDevKinds[std::size_t(f.kind)].max_bytes) || total + bytes.size() > dev_upload_max) {
                ++dev.refused;
                continue;
            }
            total += bytes.size();
            up.push_back({&f, std::move(bytes)});
        }
        if (up.empty()) return dev_finish(DevRefuse::Ok);
        Writer b;
        b.put(Msg::DevShare);
        b.put(DevOp::Begin);
        b.put<std::uint16_t>(std::uint16_t(std::min<std::size_t>(up.size(), 65'535))), b.put<std::uint32_t>(std::uint32_t(total));
        send_raw(b, true);
        for (const auto& [f, bytes] : up) {  // one packet per file (as the server's version download)
            Writer w;
            w.put(Msg::DevShare);
            w.put(DevOp::File);
            w.put(f->kind), w.str(f->name), w.long_str(bytes);
            send_raw(w, true);
        }
        Writer e;
        e.put(Msg::DevShare);
        e.put(DevOp::End);
        send_raw(e, true);
        return;
    }
    if (dev.job == DevJob::Full) {  // mine that the collection does not have: to the backup now; the changed ones when the new one comes
        dev_backup_ = dev_backup_dir();
        for (const DevFile& f : dev_own_)
            if (in(dev.list, f) == dev.list.end()) {
                if (dev_to_backup(f.path, dev_backup_)) ++dev.backed;
                else ++dev.failed;
            }
    }
    for (const DevFile& f : dev.list) {
        if (dev_is_private(f.name)) continue;  // (a private file of mine keeps its name: never asked for)
        const auto own = in(dev_own_, f);
        if (own == dev_own_.end()) dev_want_.push_back(f);
        else if (dev.job == DevJob::Full && (own->hash != f.hash || own->size != f.size)) dev_want_.push_back(f);
        else ++dev.same;
    }
    if (dev_want_.empty()) return dev_finish(DevRefuse::Ok);
    dev_next_get();
}

void NetClient::dev_next_get() {  // the next part: files up to one upload's size (at least one)
    std::uint64_t total = 0;
    std::size_t n = 0;
    while (n < dev_want_.size() && n < 65'535 && (n == 0 || total + dev_want_[n].size <= dev_upload_max)) total += dev_want_[n++].size;
    dev_chunk_.assign(dev_want_.begin(), dev_want_.begin() + std::ptrdiff_t(n));
    dev_want_.erase(dev_want_.begin(), dev_want_.begin() + std::ptrdiff_t(n));
    Writer w;
    w.put(Msg::DevShare);
    w.put(DevOp::Get);
    w.put<std::uint16_t>(std::uint16_t(n));
    for (const DevFile& f : dev_chunk_) w.put(f.kind), w.str(f.name);
    send_raw(w, true);
}

void NetClient::dev_finish(DevRefuse why) {
    // (what came is used when I leave this server: my own champions and maps are loaded again then)
    dev.why = why, dev.last = dev.job, dev.job = DevJob::None;
    if (dev.backed > 0) dev.backup = dev_backup_.generic_string();
    dev_want_.clear(), dev_chunk_.clear(), dev_own_.clear();
    ++dev.seq;
}

// ---------------------------------------------------------------- server list ping [U-212]
// [U-587][U-771] a file already there stays (my own server wrote it); only plain names of replays and records
std::vector<std::string> save_match_files(Reader& r) {
    std::vector<std::string> saved;
    const std::uint8_t n = r.get<std::uint8_t>();
    for (int i = 0; i < n && !r.bad(); ++i) {
        const std::string name = r.str(), bytes = r.long_str();
        const bool safe = !name.empty() && name.size() < 80 && name.front() != '.' && (name.ends_with(".emr") || name.ends_with(".emh")) &&
                          std::ranges::all_of(name, [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.'; });
        std::error_code ec;
        const std::filesystem::path path = std::filesystem::path("replays") / name;
        if (r.bad() || !safe) continue;
        if (std::filesystem::exists(path, ec)) {
            // Different servers can finish matches on the same map in the same second.
            // Keep the local file and only play it if it really is the requested replay.
            if (std::filesystem::file_size(path, ec) != bytes.size() || ec) continue;
            std::ifstream in(path, std::ios::binary);
            if (in && std::equal(bytes.begin(), bytes.end(), std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>())) saved.push_back(name);
            continue;
        }
        std::filesystem::create_directories("replays", ec);
        if (ec) continue;
        auto temp = path;
        temp += ".part";
        std::ofstream out(temp, std::ios::binary);
        out.write(bytes.data(), std::streamsize(bytes.size()));
        out.close();
        if (!out) continue;
        std::filesystem::rename(temp, path, ec);
        if (!ec) saved.push_back(name);
    }
    return saved;
}

namespace {
// [U-212][U-771] one question to a server on a short connection of its own (no join): `ask` once connected, then every message to
// `answer` until it returns true (done) or the time is up; false = no connection / no answer (why in `error`)
bool ask_server(const std::string& host, std::uint16_t port, int timeout_ms, const Writer& ask, const std::function<bool(Reader&, Msg, ENetPeer*)>& answer,
                std::string& error) {
    ENetHost* h = enet_host_create(nullptr, 1, 2, 0, 0);
    if (h) enet_host_compress_with_range_coder(h);
    if (!h) return error = "no socket", false;
    ENetAddress addr{};
    if (enet_address_set_host(&addr, host.c_str()) != 0) {
        enet_host_destroy(h);
        return error = "unknown host", false;
    }
    addr.port = port;
    ENetPeer* p = enet_host_connect(h, &addr, 2, 0);
    const auto t0 = std::chrono::steady_clock::now();
    auto left = [&] {
        return std::max<long long>(0, timeout_ms - std::chrono::duration_cast<std::chrono::milliseconds>(
                                                       std::chrono::steady_clock::now() - t0).count());
    };
    bool done = false;
    ENetEvent ev;
    while (!done && left() > 0 && enet_host_service(h, &ev, std::uint32_t(left())) > 0) {
        if (ev.type == ENET_EVENT_TYPE_CONNECT) {
            enet_peer_send(p, 0, enet_packet_create(ask.buf.data(), ask.buf.size(), ENET_PACKET_FLAG_RELIABLE));
        } else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
            Reader r({ev.packet->data, ev.packet->dataLength});
            const Msg m = r.get<Msg>();
            done = answer(r, m, p);
            enet_packet_destroy(ev.packet);
        }
    }
    if (!done && error.empty()) error = "no answer";
    enet_peer_disconnect_now(p, 0);
    enet_host_destroy(h);
    return done;
}

std::string share_refusal(ReplayShare why) {
    switch (why) {
        case ReplayShare::Off: return "this server does not share its replays";
        case ReplayShare::WrongPassword: return "wrong password";
        case ReplayShare::Missing: return "the server no longer has this match (or it is too big to send)";
        case ReplayShare::TooOften: return "too many requests: try again in a moment";
        default: return "refused";
    }
}
}  // namespace

ServerInfo ping_server(const std::string& host, std::uint16_t port, int timeout_ms, std::vector<std::string> friends) {
    ServerInfo info;
    info.done = true;
    Writer w;
    w.put(Msg::StatusQuery);
    w.put<std::uint8_t>(std::uint8_t(std::min<std::size_t>(friends.size(), 255)));  // [U-182] which of them are there?
    for (std::size_t i = 0; i < friends.size() && i < 255; ++i) w.str(friends[i]);
    (void)ask_server(host, port, timeout_ms, w, [&](Reader& r, Msg m, ENetPeer* p) {
        if (m != Msg::StatusReply) return false;
        info.name = r.str();
        info.motd = r.str();
        info.version = r.str();
        info.players = r.get<std::uint8_t>();
        info.max_players = r.get<std::uint8_t>();
        info.in_match = r.get<std::uint8_t>() != 0;
        info.platforms = r.get<std::uint8_t>();
        info.ok = !r.bad();
        const int nr = r.get<std::uint8_t>();  // [U-276] ranking (older servers: none)
        for (int i = 0; i < nr && !r.bad(); ++i) {
            ServerInfo::Ranked e;
            e.name = r.str();
            e.lp = r.get<std::int32_t>();
            e.wins = r.get<std::uint16_t>();
            e.losses = r.get<std::uint16_t>();
            if (!r.bad()) info.ranking.push_back(e);
        }
        for (int i = 0, k = r.get<std::uint8_t>(); i < k && !r.bad(); ++i)  // [U-182] (older servers: none)
            if (std::string f = r.str(); !r.bad()) info.friends_online.push_back(std::move(f));
        info.ping_ms = double(p->roundTripTime);
        return info.ok;
    }, info.error);
    if (!info.ok && info.error.empty()) info.error = "no answer";
    return info;
}

ServerReplays list_server_replays(const std::string& host, std::uint16_t port, const std::string& password, int timeout_ms) {
    ServerReplays out;
    out.done = true;
    Writer w;
    w.put(Msg::ReplayList), w.str(password);
    (void)ask_server(host, port, timeout_ms, w, [&](Reader& r, Msg m, ENetPeer*) {
        if (m != Msg::ReplayIndex) return false;
        if (const ReplayShare why = r.get<ReplayShare>(); why != ReplayShare::Ok) return out.error = share_refusal(why), true;
        const std::uint16_t n = r.get<std::uint16_t>();
        for (int i = 0; i < n && !r.bad(); ++i) {
            ServerReplay e;
            e.stem = r.str(), e.proto = r.get<std::uint16_t>(), e.map_id = r.str();
            e.mode = r.get<std::uint8_t>(), e.ruleset = r.get<std::uint8_t>(), e.winner = r.get<std::uint8_t>();
            e.ms = r.get<std::uint32_t>(), e.bytes = r.get<std::uint32_t>();
            e.champs.resize(r.get<std::uint8_t>());
            for (ServerReplay::Champ& c : e.champs) c.team = r.get<std::uint8_t>(), c.champ = r.str(), c.player = r.str();
            if (!r.bad()) out.list.push_back(std::move(e));
        }
        out.ok = !r.bad();
        if (!out.ok) out.error = "the server's answer was damaged";
        return true;
    }, out.error);
    return out;
}

std::string fetch_server_replay(const std::string& host, std::uint16_t port, const std::string& password, const std::string& stem, std::string* error,
                                int timeout_ms) {
    std::string path, why;
    Writer w;
    w.put(Msg::ReplayGet), w.str(password), w.str(stem);
    (void)ask_server(host, port, timeout_ms, w, [&](Reader& r, Msg m, ENetPeer*) {
        if (m == Msg::ReplayIndex) return why = share_refusal(r.get<ReplayShare>()), true;
        if (m != Msg::MatchFiles) return false;
        for (const std::string& f : save_match_files(r))
            if (f == stem + ".emr") path = (std::filesystem::path("replays") / f).string();
        if (path.empty()) why = "Could not save this replay. Check free space and existing replay files.";
        return true;
    }, why);
    if (error) *error = why;
    return path;
}

}  // namespace em
