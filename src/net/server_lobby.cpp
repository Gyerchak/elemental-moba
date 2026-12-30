// [U-10][U-101][U-181][U-182][U-200][U-212][U-213] Lobby side of the server: who joins, picks and bans,
// chat channels, skins, and the answer to a server-list ping.
#include <random>
#include <cstdio>
#include <SDL3/SDL.h>
#include <enet/enet.h>
#undef near  // (Windows headers define these words)
#undef far

#include <algorithm>
#include <cctype>
#include <format>

#include "net/server.hpp"
#include "game/own_games.hpp"
#include "game/match/maps.hpp"
#include "game/versions.hpp"
#include "game/match/pipeline.hpp"  // [U-698]
#include "game/match/setup_parts.hpp"  // [U-742]
#include "game/packs.hpp"           // [U-698] pack data
#include "game/champions/custom.hpp"  // [U-719] the packs' champions
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]

namespace em::net {

bool Server::hollow_trios(std::uint8_t preset) {
    if (preset >= mode_presets().size()) return false;
    const auto id = mode_presets()[preset].id;
    return id == "hollow_altars" || id == "hollow_altars_2015" || id == "hollow_altars_classic";
}

std::array<int, 2> Server::hollow_counts() const {
    // Match the team clamp used when a lobby changes from a mode with more teams.
    std::array<int, 2> counts{};
    for (const Player& p : players_)
        if (p.connected && p.joined && p.slot.plays && !p.spectator)
            ++counts[std::size_t(std::clamp<int>(p.slot.team, 0, 1))];
    return counts;
}

bool Server::hollow_fits(std::uint8_t preset, const Player* notify) {
    if (!hollow_trios(preset) || std::ranges::max(hollow_counts()) <= kHollowSeats) return true;
    send_chat(Chat::System, "server", "3v3: Limit each team to three players before choosing this mode.", nullptr, notify);
    return false;
}

namespace {
struct QueueLayout {
    int teams, seats;
    constexpr int capacity() const { return teams * seats; }
    constexpr std::int8_t team_for(std::size_t i) const { return std::int8_t(i % std::size_t(teams)); }
};

constexpr QueueLayout queue_layout(int map_size, int teams, int team_size) {
    return {teams, team_size > 0 ? team_size : map_size};
}

// -1 is the public broadcast. A waiting slot has no team in a private draft.
constexpr int draft_viewer(bool fixed_queue, bool playing, int team) {
    return fixed_queue && !playing ? kMaxTeams : team;
}
static_assert(draft_viewer(true, false, 0) == kMaxTeams);
static_assert(draft_viewer(true, true, 7) == 7 && draft_viewer(false, false, 1) == 1);

QueueLayout active_queue(const ServerConfig& cfg, int map) {
    // Public queues can choose another map. Only a fixed game has an active
    // map and mode before the first player enters the queue.
    if (cfg.own_game.empty()) return {2, maps()[map].team_size};
    return queue_layout(maps()[map].team_size, mode_team_count(),
                        mode_on(MB::Match) ? mode_rules()[MK::TeamSize] : 0);
}

// A normal map keeps its seats, a match override may reduce them, and a
// multi-team queue must distribute one player to each team before repeating.
static_assert(queue_layout(5, 2, 0).capacity() == 10);
static_assert(queue_layout(5, 2, 3).capacity() == 6);
static_assert(queue_layout(2, 4, 2).capacity() == 8);
static_assert(queue_layout(2, 8, 2).capacity() == 16);
static_assert(queue_layout(2, 8, 2).team_for(7) == 7 && queue_layout(2, 8, 2).team_for(8) == 0);
}  // namespace

int Server::queue_capacity(int map) const {
    return hollow_trios(cfg_.preset) ? 2 * kHollowSeats : active_queue(cfg_, map).capacity();
}

// ---------------------------------------------------------------- message dispatch
void Server::receive(int pid, Reader& r) {
    Player& p = players_[std::size_t(pid)];
    const Msg m = r.get<Msg>();
    if (m == Msg::StatusQuery) return on_status_query(p, r);
    if (m == Msg::ReplayList) return on_replay_list(p, r);  // [U-771] (no Hello needed either: a phone that only watches replays)
    if (m == Msg::ReplayGet) return on_replay_get(p, r);
    if (m == Msg::GetVersion) {  // [U-374] (no Hello needed: a player who does not have the version cannot join yet)
        const auto files = version_files(cfg_.version);
        {
            Writer w;
            w.put(Msg::VersionFiles);
            w.str(cfg_.name), w.str(version_id(cfg_.version));
            w.put<std::uint16_t>(std::uint16_t(std::min<std::size_t>(files.size(), 2'000)));
            send(p.peer, w, true);
        }
        for (std::size_t i = 0; i < files.size() && i < 2'000; ++i) {  // one packet per file: pictures are big
            Writer w;
            w.put(Msg::VersionFile);
            w.str(files[i].first), w.long_str(files[i].second);
            send(p.peer, w, true);
        }
        return;
    }
    if (m == Msg::Hello) return on_hello(pid, r);
    if (m == Msg::LoginProof) return on_login(pid, r);  // [U-103] (before joining)
    if (!p.joined) return;  // everything else needs a Hello first
    // In a fixed queue only matched players draft, and only the timer starts play.
    if (cfg_.queue_mode && !cfg_.own_game.empty()) {
        if (m == Msg::StartMatch) return;
        if (!p.slot.plays && (m == Msg::Pick || m == Msg::Ban || m == Msg::PositionSwap)) return;
    }
    switch (m) {
        case Msg::Pick: on_pick(p, r); break;
        case Msg::BotLevels: on_bot_levels(p, r); break;  // [U-752]
        case Msg::PositionSwap: {  // [sec-roles] [U-687] League: a swap of positions with an ally asks first; the ally's own ask back swaps them
            const std::uint8_t to = r.get<std::uint8_t>();
            if (r.bad() || world_ || p.spectator) break;
            for (Player& o : players_)
                if (o.connected && o.joined && &o != &p && o.slot.id == to && o.slot.team == p.slot.team) {
                    if (o.slot.swap_ask == p.slot.id && wall_ms() - o.swap_ms <= lol::kSwapAskMs) {
                        std::swap(p.slot.position, o.slot.position);
                        p.slot.swap_ask = o.slot.swap_ask = 255;
                    } else {
                        p.slot.swap_ask = to, p.swap_ms = wall_ms();
                    }
                    send_lobby();
                }
            break;
        }
        case Msg::Ban: on_ban(p, r); break;
        case Msg::Chat: on_chat(p, r); break;
        case Msg::Report: on_report(p, r); break;
        case Msg::Friend: on_friend(p, r); break;  // [U-182]
        case Msg::SkinUpload: on_skin(p, r); break;
        case Msg::EmoteUpload: on_emote(p, r); break;  // [U-414]
        case Msg::DevShare: on_dev_share(p, r); break;  // [U-735]
        case Msg::Ping: {  // [U-748] the client measures its ping itself: its clock goes back at once (unreliable, like the snapshots)
            const std::uint64_t t = r.get<std::uint64_t>();
            if (r.bad()) break;
            Writer w;
            w.put(Msg::Pong), w.put(t);
            send(p.peer, w, false);
            break;
        }
        case Msg::SnapAck: {  // [U-572]
            const std::uint64_t t = r.get<std::uint64_t>();
            // (0: the client lost its base — whole snapshots again). Only a snapshot sent in this match counts: a late ack of
            // the last match (a bigger tick) used to stick and turned every snapshot of the next match into a whole one.
            if (r.bad()) break;
            if (t == 0) p.acked = 0;
            else if (t > p.acked && std::ranges::any_of(p.sent, [t](const auto& s) { return s.tick == t; })) p.acked = t;
            break;
        }
        case Msg::LobbyConfig: {  // [U-422] the owner chooses the map + rule set (before the match; not in queue mode)
            const bool own_game = games::active().enabled();
            std::uint8_t m = r.get<std::uint8_t>();
            const std::uint8_t rs = r.get<std::uint8_t>(), md = r.get<std::uint8_t>();
            const std::uint16_t ft = r.get<std::uint16_t>();  // [U-478]
            if (r.bad() || world_ || cfg_.queue_mode || pid != owner_ || (own_game && p.spectator)) break;
            bool loadout_pick = false;  // [U-700] a game loadout was clicked: its features count even on a new map
            {  // [U-691] [sec-modes] the mode preset and the switched blocks (at the end: an older client sends none); a new preset made
               // for one map brings that map
                const std::uint8_t pr = r.get<std::uint8_t>();
                const std::uint64_t bl = r.get<std::uint64_t>();
                const bool got_preset = !r.bad();
                // Validate the entire packet before touching any shared version, packs or setup parts.
                const std::string ver = r.str(), pack_list = r.str(), gl = r.str().substr(0, 60);
                const bool got_setup = !r.bad();
                const std::string parts = r.str();
                const bool strict = own_game && league_combat();
                if (own_game && (r.bad() || cfg_.own_game != games::active().game.id || m != cfg_.map || pr != cfg_.preset ||
                                 (!ver.empty() && ver != cfg_.version) || pack_list != cfg_.packs || !games::valid_parts(parts, strict) ||
                                 md >= int(GameMode::Count) || rs >= int(RuleSet::Count) || (strict && rs != cfg_.ruleset) ||
                                 !games::valid_blocks(cfg_.blocks, bl, strict))) break;
                // [U-784] Refuse before applying any version, pack, map or rules from this request.
                if (got_preset && !hollow_fits(pr, &p)) {
                    send_lobby();
                    break;
                }
                // [U-698][U-700] (at the end) step 1 the version, step 3 the resource packs, the game loadout's name. The version comes first:
                // the map, the mode and the patches are resolved in it
                if (got_preset) {
                    const std::string packs = own_game ? pack_list : pack_list.substr(0, 300);
                    if (got_setup) {
                        if (!ver.empty() && ver != cfg_.version) {
                            const auto all = list_versions();
                            if (!cfg_.lobby_versions) send_chat(Chat::System, "server", "this server keeps its game version", nullptr, &p);
                            else if (std::ranges::find(all, ver) == all.end()) send_chat(Chat::System, "server", std::format("this server has no version {}", ver), nullptr, &p);
                            else if (const std::string e = apply_version(ver); !e.empty()) {
                                send_chat(Chat::System, "server", std::format("version {}: {}", ver, e), nullptr, &p);
                                (void)apply_version(cfg_.version);
                            } else {
                                cfg_.version = ver;
                                send_chat(Chat::System, "server", std::format("Version: {} ({})", ver, version_id(ver)), nullptr, nullptr);
                            }
                        }
                        if (packs != cfg_.packs) {  // [U-698] the lobby's packs' data (their data/ files) join the version
                            std::string perr;
                            set_pack_data(pack_data_text(split_pack_list(packs), &perr));
                            if (!perr.empty() || !pack_data_error().empty())
                                send_chat(Chat::System, "server", std::format("pack data: {}", perr.empty() ? pack_data_error() : perr), nullptr, &p);
                        }
                        const bool new_packs = packs != cfg_.packs;
                        cfg_.packs = packs, cfg_.game_loadout = gl, loadout_pick = !gl.empty();
                        if (new_packs) lobby_pack_champions();  // [U-719] the champions the packs carry come and go with them
                        // [U-742] (at the end) the setup parts: the turret, the fountain … versions (an older client sends none: kept)
                        if (!r.bad() && parts != cfg_.parts) {
                            set_lobby_parts(parts.substr(0, 300));
                            cfg_.parts = lobby_parts();  // (what was understood: bad lines left out)
                            send_chat(Chat::System, "server", std::format("Setup parts: {}", cfg_.parts.empty() ? "as the game has them" : cfg_.parts), nullptr, nullptr);
                        }
                    }
                }
                if (got_preset && pr < mode_presets().size()) {
                    const bool new_preset = pr != cfg_.preset;
                    cfg_.preset = pr, cfg_.blocks = new_preset ? 0 : bl;
                    if (const int pm = mode_presets()[pr].map.empty() ? -1 : map_index(mode_presets()[pr].map); new_preset && pm >= 0) m = std::uint8_t(pm);
                }
            }
            const bool new_map = std::clamp<int>(m, 0, int(maps().size()) - 1) != cfg_.map;
            const bool new_rules = std::min<int>(rs, int(RuleSet::Count) - 1) != cfg_.ruleset;  // [U-695]
            cfg_.map = std::clamp<int>(m, 0, int(maps().size()) - 1);
            cfg_.ruleset = std::uint8_t(std::min<int>(rs, int(RuleSet::Count) - 1));  // ([U-614] Smite-like)
            cfg_.mode = std::uint8_t(std::min<int>(md, int(GameMode::Count) - 1));  // [U-454]
            set_map(cfg_.map);
            set_mode_preset(cfg_.preset, cfg_.blocks);  // [sec-modes]
            if (!world_) set_match_ruleset(cfg_.ruleset);  // ([U-695] its blocks are on by the rule set)
            for (Player& o : players_)  // [U-695] a mode with fewer teams: everyone in one of its teams
                o.slot.team = std::int8_t(std::clamp<int>(o.slot.team, 0, mode_team_count() - 1));
            // a new map ([U-695] or rule set): its defaults ([U-700] a game loadout's own features count)
            cfg_.features = (new_map || new_rules) && !loadout_pick ? default_features(cfg_.map, cfg_.ruleset) : std::uint16_t(ft & ((1u << kFeatureCount) - 1));
            if (own_game) cfg_.features &= allowed_features();
            std::string fs;
            for (int f = 0; f < kFeatureCount; ++f)
                if (cfg_.features & (1u << f)) fs += (fs.empty() ? "" : ", ") + std::string(kFeatureNames[f]);
            send_chat(Chat::System, "server", std::format("Map: {} — mode: {} — systems: {} — features: {}{}", cur_map().name, kGameModeNames[cfg_.mode],
                                                          kRuleSetNames[cfg_.ruleset], fs.empty() ? "none" : fs,
                                                          cfg_.preset ? std::format(" — mode preset: {}", mode_presets()[cfg_.preset].name) : ""), nullptr, nullptr);
            send_lobby();
            break;
        }
        case Msg::TransferOwner: {  // [U-422]
            const std::uint8_t to = r.get<std::uint8_t>();
            if (r.bad() || pid != owner_ || to >= players_.size()) break;
            const Player& t = players_[to];
            if (!t.connected || !t.joined) break;
            owner_ = to;
            send_chat(Chat::System, "server", std::format("{} owns the lobby now", t.slot.name), nullptr, nullptr);
            send_lobby();
            break;
        }
        case Msg::Queue: {  // [U-423] join / leave the queue for a map + mode
            const std::uint8_t on = r.get<std::uint8_t>(), m = r.get<std::uint8_t>(), rs = r.get<std::uint8_t>();
            if (r.bad() || !cfg_.queue_mode || world_ || (p.slot.plays && lobby_deadline_ms_ >= 0)) break;
            if (p.spectator && (!cfg_.own_game.empty() || hollow_trios(cfg_.preset))) break;
            if (p.slot.accept) {  // [U-623] leaving the queue while a match waits for me = declining it
                if (!on) p.slot.accept = 0, p.slot.queued = false, check_accept(true);
                break;
            }
            p.slot.queued = on != 0;
            p.slot.q_map = std::uint8_t(cfg_.own_game.empty() ? std::min<int>(m, int(maps().size()) - 1) : cfg_.map);
            p.slot.q_rules = std::uint8_t(std::min<int>(rs, int(GameMode::Count) - 1));  // (the game mode)
            try_pop_queue();
            send_lobby();
            break;
        }
        case Msg::AcceptMatch: {  // [U-623]
            const std::uint8_t yes = r.get<std::uint8_t>();
            if (r.bad() || accept_deadline_ms_ < 0 || p.slot.accept != 1) break;
            if (yes) p.slot.accept = 2;
            else p.slot.accept = 0, p.slot.queued = false;
            check_accept(!yes);
            send_lobby();
            break;
        }
        case Msg::StartMatch:
            // [U-383] only the host starts; a server without a host secret starts when every player in the lobby is ready to
            // pick (at least 2 players, or practice)
            if (world_ || !(p.slot.host || (cfg_.host_secret == 0 && (cfg_.practice || players >= 2)))) break;
            if (phase_ == DraftPhase::Banning) {  // [U-181] bans done → picks
                end_bans();
                break;
            }
            start_match();
            break;
        case Msg::LoadHold: {  // [U-788] absolute, idempotent request for this connection only
            const auto hold = r.get<std::uint8_t>();
            if (r.bad() || hold > 1 || !loading_ || !cfg_.load_pauses || replaying_ || !must_load(p)) break;
            if (hold && !p.load_hold && cfg_.load_pause_mode) return start_vote(p, Proposal::Load, cfg_.load_pause_mode);
            if (!hold && ballot_.type == Proposal::Load && ballot_.proposer == p.unit) close_vote();
            if (p.load_hold != bool(hold)) p.load_hold = bool(hold), load_dirty_ = true;
            break;
        }
        case Msg::Vote: {
            const auto serial = r.get<std::uint32_t>();
            const auto yes = r.get<std::uint8_t>();
            if (!r.bad() && yes <= 1 && serial == ballot_serial_) cast_vote(p, yes != 0);
            break;
        }
        case Msg::LoadProgress: {  // [U-721]
            const std::uint8_t pct = r.get<std::uint8_t>();
            if (r.bad() || !world_ || pct == p.load_pct) break;
            p.load_pct = std::min<std::uint8_t>(pct, 100);
            load_dirty_ = true;
            if (p.load_pct == 100 && p.load_back) {  // back in the running match and loaded: the champion is mine again
                p.load_back = false;
                if (Unit* u = world_->find(p.unit)) u->bot = cfg_.players_are_bots;
                replay_note(2, p.unit);  // [X-19]
                if (SDL_getenv("EM_NET_LOG")) std::fprintf(stderr, "[%lld] %s loaded again: plays its champion\n", static_cast<long long>(wall_ms() % 1'000'000), p.slot.name.c_str());
            }
            break;
        }
        case Msg::Control: on_selection(p, r); break;
        case Msg::Command: {
            if (!world_ || !p.unit || held()) break;  // ([U-721][U-722] loading / paused: no orders)
            Cmd c = r.get<Cmd>();
            // (an order this server does not know; [final-net2] it was UpgradeSkill: the Dota-like DropItem / PickUp / Courier orders after it were dropped)
            if (r.bad() || std::uint8_t(c.kind) > std::uint8_t(kLastCmdKind)) break;
            c.lag_ms = 0;  // [X-03] what a client says here does not count: the server measures it
            if (c.kind == CmdKind::Cast && p.peer) c.lag_ms = std::uint8_t(std::min<std::uint32_t>(p.peer->roundTripTime / 2, 100));
            if (!cfg_.practice && !cfg_.practice_tools && (c.kind == CmdKind::CheatGold || c.kind == CmdKind::CheatLevel || c.kind == CmdKind::CheatNoCooldowns || c.kind == CmdKind::PracticeSize))
                break;  // [X-24]
            issue_order(p, c);
            break;
        }
        case Msg::Spectate: {  // [X-20]
            const std::uint8_t team = r.get<std::uint8_t>();
            const std::uint16_t speed = r.get<std::uint16_t>();
            if (r.bad() || !p.spectator) break;
            p.spec_team = mode_team_count() > 2 ? std::uint8_t(team_of_index(std::min<int>(team, mode_team_count() - 1))) : std::uint8_t(team & 1);  // ([U-695])
            if (replaying_) replay_speed_pct_ = std::clamp<int>(speed, 0, 3200);  // ([U-549] fast to a moment)
            break;
        }
        default: break;
    }
}

// ---------------------------------------------------------------- server list ping [U-212]
void Server::on_status_query(Player& p, Reader& q) {
    int n = 0;
    for (const Player& o : players_) n += o.connected && o.joined;
    std::vector<std::string> online;  // [U-182] which of the names asked about are here (the asker's friends on this server)
    for (int i = 0, k = q.get<std::uint8_t>(); i < k && !q.bad(); ++i) {
        const std::string f = q.str().substr(0, 24);
        if (!q.bad() && std::ranges::any_of(players_, [&](const Player& o) { return o.connected && o.joined && o.slot.name == f; })) online.push_back(f);
    }
    Writer w;
    w.put(Msg::StatusReply);
    w.str(cfg_.name);
    w.str(cfg_.motd);
    w.str(cfg_.version);
    w.put<std::uint8_t>(std::uint8_t(n));
    w.put<std::uint8_t>(std::uint8_t(kMaxPlayers));
    w.put<std::uint8_t>(in_match.load());
    w.put<std::uint8_t>(cfg_.allowed_platforms);
    // [U-276] the server's ranking: top 10 (name, LP, wins, losses)
    const auto top = cfg_.ranked ? ratings_.top(10) : std::vector<std::pair<std::string, Rating>>{};
    w.put<std::uint8_t>(std::uint8_t(top.size()));
    for (const auto& [n, r] : top) {
        w.str(n);
        w.put<std::int32_t>(r.lp);
        w.put<std::uint16_t>(std::uint16_t(r.wins));
        w.put<std::uint16_t>(std::uint16_t(r.losses));
    }
    w.put<std::uint8_t>(std::uint8_t(std::min<std::size_t>(online.size(), 255)));  // [U-182]
    for (std::size_t i = 0; i < online.size() && i < 255; ++i) w.str(online[i]);
    send(p.peer, w, true);
    enet_peer_disconnect_later(p.peer, 0);
}

// ---------------------------------------------------------------- joining
void Server::reject(Player& p, std::string_view why) {
    if (char ip[64] = "?"; SDL_getenv("EM_NET_LOG")) {  // [final-net2] (a test: who was refused and why, beside the chat lines)
        if (p.peer) enet_address_get_host_ip(&p.peer->address, ip, sizeof ip);
        std::fprintf(stderr, "[%lld] refused %s:%u: %.*s\n", static_cast<long long>(wall_ms() % 1'000'000), ip, p.peer ? unsigned(p.peer->address.port) : 0u,
                     int(why.size()), why.data());
    }
    Writer w;
    w.put(Msg::Reject);
    w.str(why);
    w.str(cfg_.version);
    w.str(version_id(cfg_.version)), w.str(cfg_.name);  // [U-525]
    w.put<std::uint16_t>(kProtocol);  // [final-net2] (at the end: older clients stop before it) a protocol mismatch can say who must update
    send(p.peer, w, true);
    enet_peer_disconnect_later(p.peer, 0);
}

void Server::on_hello(int pid, Reader& r) {
    Player& p = players_[std::size_t(pid)];
    if (p.joined || p.hello.asked_ms >= 0) return;  // [U-383] a second Hello never joins twice ([U-103] nor starts a second login)
    const std::uint16_t proto = r.get<std::uint16_t>();
    const std::string version = r.str();
    Hello h;
    h.name = r.str().substr(0, 24);
    // [U-383] nicknames: no control characters or the separators of the ranking file / settings; no cut UTF-8 sequence
    std::erase_if(h.name, [](char c) { return static_cast<unsigned char>(c) < 32 || c == '|' || c == '=' || c == '#'; });
    while (!h.name.empty() && (static_cast<unsigned char>(h.name.back()) & 0xC0) == 0x80) h.name.pop_back();
    if (!h.name.empty() && static_cast<unsigned char>(h.name.back()) >= 0xC0) h.name.pop_back();
    h.secret = r.get<std::uint64_t>();
    h.platform = r.get<std::uint8_t>();
    h.allow_skins = r.get<std::uint8_t>() != 0;
    const std::string password = r.str();  // [U-374]
    h.watching = r.get<std::uint8_t>() != 0 || !cfg_.replay_file.empty();  // [X-20]
    const std::string their_id = r.str();  // [U-375]
    h.account = AccountMode(std::min<int>(r.get<std::uint8_t>(), int(AccountMode::Register)));  // [U-103]
    h.cnonce = r.get<Bytes16>();
    if (proto != kProtocol) return reject(p, "protocol mismatch — update the game");  // (older clients know this text; a newer one tells who is older)
    if (uses_local_roster() && h.secret != cfg_.host_secret) return reject(p, "local practice is for the host only");
    if (!cfg_.password.empty() && password != cfg_.password && !(cfg_.host_secret != 0 && h.secret == cfg_.host_secret)) return reject(p, "wrong password");  // [U-374]
    // [U-95] the client falls back to the server's version itself; we only refuse unknown ones
    (void)version;
    if (games::active().enabled() && their_id != version_id(cfg_.version))
        return reject(p, std::format("Choose {} / {} in OwnGames before joining.", games::active().game.name, cfg_.version));
    if (their_id != version_id(cfg_.version))  // [U-375][U-525] the content counts, not what a copy is called
        return reject(p, std::format("server runs version {}", cfg_.version));
    if (!(cfg_.allowed_platforms & h.platform))  // [U-213]
        return reject(p, std::format("this server does not allow {} players", platform_name(h.platform)));
    if (h.name.empty()) h.name = std::format("Player{}", pid);
    if (cfg_.registration && !cfg_.practice) return start_login(pid, std::move(h));  // [U-103]
    join(pid, h);
}

// [U-103] a registration server: the nickname must be registered (Register: it is made now) and its password proven
// (accounts.hpp: the password itself never comes here). Rate limit per address: 5 wrong passwords or 30 tries in 15 minutes.
void Server::start_login(int pid, Hello h) {
    Player& p = players_[std::size_t(pid)];
    const std::int64_t now = wall_ms();
    if (login_tries_.size() > 4'096) std::erase_if(login_tries_, [&](const auto& kv) { return now - kv.second.since_ms > 15 * 60'000; });
    LoginTries& t = login_tries_[p.peer ? p.peer->address.host : 0];
    if (now - t.since_ms > 15 * 60'000) t = {now, 0, 0};
    if (t.fails >= 5 || t.tries >= 30)
        return reject(p, std::format("too many logins from your address — try again in {} min", std::max<std::int64_t>(1, (t.since_ms + 15 * 60'000 - now + 59'999) / 60'000)));
    ++t.tries;
    const Account* a = accounts_.find(h.name);
    if (h.account == AccountMode::None)
        return reject(p, "this server needs an account: enter your account password (tick Register the first time)");
    if (h.account == AccountMode::Login && !a) return reject(p, "no account with this nickname here — tick Register to make one");
    if (h.account == AccountMode::Register) {
        if (a) return reject(p, "this nickname is already registered here");
        if (const Rating* rt = ratings_.find(h.name); rt && rt->secret != 0 && rt->secret != h.secret)  // its ranking belongs to another computer
            return reject(p, "this nickname belongs to another player here");
    }
    h.salt = a ? a->salt : random16();
    h.iterations = a ? a->iterations : kAccountIterations;
    h.snonce = random16();
    h.asked_ms = now;
    Writer w;
    w.put(Msg::LoginAsk);
    w.put(h.account);
    w.str(h.name);  // (the name the proof is about: as this server cleaned it)
    w.put(h.salt);
    w.put<std::uint32_t>(h.iterations);
    w.put(h.snonce);
    send(p.peer, w, true);
    p.hello = std::move(h);
}

void Server::on_login(int pid, Reader& r) {
    Player& p = players_[std::size_t(pid)];
    const AccountMode mode = r.get<AccountMode>();
    const Key32 k = r.get<Key32>();
    Hello& h = p.hello;
    if (r.bad() || h.asked_ms < 0 || mode != h.account) return;
    h.asked_ms = -1;
    LoginTries& t = login_tries_[p.peer ? p.peer->address.host : 0];
    if (h.account == AccountMode::Register) {  // k = the stored key (never the password)
        Account a;
        a.salt = h.salt, a.iterations = h.iterations, a.stored = k, a.secret = h.secret;
        if (!accounts_.add(h.name, a)) return reject(p, "this nickname is already registered here");  // (taken meanwhile)
        send_chat(Chat::System, "server", std::format("{} registered", h.name), nullptr, nullptr);
    } else {
        const Account* a = accounts_.find(h.name);
        if (!a || !scram_check(a->stored, scram_auth(h.name, h.cnonce, h.snonce, h.salt), k)) {
            ++t.fails;
            return reject(p, "wrong account password");
        }
        t.fails = 0;
        h.secret = a->secret;  // the account is who I am: its ranking, my champion when I reconnect, on any computer
    }
    join(pid, h);
}

void Server::check_logins() {
    const std::int64_t now = wall_ms();
    for (Player& p : players_)
        if (p.connected && !p.joined && p.hello.asked_ms >= 0 && now - p.hello.asked_ms > 20'000) {
            p.hello.asked_ms = -1;
            reject(p, "the login took too long");
        }
}

void Server::join(int pid, Hello h) {
    Player& p = players_[std::size_t(pid)];
    const std::string& name = h.name;
    const std::uint64_t secret = h.secret;
    if (cfg_.moderation && !replaying_) {
        if (const auto why = banned(secret); !why.empty()) return reject(p, why);
    }
    const bool watching = h.watching;
    auto welcome = [&](Player& to, int id) {
        Writer w;
        w.put(Msg::Welcome);
        w.put<std::uint8_t>(std::uint8_t(id));
        w.str(cfg_.version);
        w.put<std::uint32_t>(cfg_.tick_hz);
        w.put<std::uint8_t>(cfg_.practice);
        w.put<std::uint8_t>(to.slot.host);
        w.put<std::uint8_t>(cfg_.practice_tools);  // [U-571]
        w.str(cfg_.name);
        w.str(cfg_.motd);
        w.put<std::uint8_t>(cfg_.ruleset);                  // [U-416]
        w.put<std::uint8_t>(cfg_.allow_own_emotes ? 1 : 0); // [U-414]
        w.put<std::uint8_t>(std::uint8_t(cfg_.map));        // [U-420]
        // [U-735] (at the end: older clients stop before it) shared development data here, its limits per file and per upload
        w.put<std::uint8_t>(cfg_.dev_share ? 1 : 0);
        w.put<std::uint32_t>(std::uint32_t(cfg_.dev_share_file_kb) << 10), w.put<std::uint32_t>(std::uint32_t(cfg_.dev_share_upload_mb) << 20);
        w.put<std::uint8_t>(last_hit_on() ? 1 : 0);  // [U-765] (at the end) the last-hit marker may be shown here
        send(to.peer, w, true);
        send_custom_maps(to);      // [U-518]
        send_custom_champions(to);  // [U-277] before any lobby state that names champions
        for (std::size_t i = 0; i < refused_.size() && i < 20; ++i) send_chat(Chat::System, "server", refused_[i], nullptr, &to);  // [roster16]
    };
    // [X-22] reconnect: same name, match running, slot free
    if (world_) {
        for (int i = 0; i < kMaxPlayers; ++i) {
            Player& old = players_[std::size_t(i)];
            if (i != pid && !old.connected && old.unit && old.slot.name == name && old.secret == secret) {  // [U-383] the same player only
                old.peer = p.peer;
                old.connected = true;
                old.joined = true;
                old.allow_skins = h.allow_skins;
                old.peer->data = reinterpret_cast<void*>(std::intptr_t(i));
                p = Player{};
                ++players;  // (drop() counted it out)
                old.load_back = true;  // [U-721] its bot plays on until its client has loaded the match (LoadProgress 100)
                welcome(old, i);
                send_voice_info(old, i);  // [U-553] (drop() made the voice server forget it)
                send_match_start(old);
                for (const Writer& m : end_msgs_) send(old.peer, m, true);  // [U-755] (the result is shown now: it comes to this one too)
                send_skins(&old);  // (a new game process has none of them)
                if (cfg_.allow_own_emotes) send_own_emotes(&old);
                world_->add_feed(std::format("{} reconnected", name));
                return;
            }
        }
        if (watching && cfg_.allow_spectators) {  // [X-20] watch the running match
            p.joined = true, p.spectator = true, p.allow_skins = h.allow_skins, p.secret = secret;
            p.slot.id = std::uint8_t(pid), p.slot.name = name, p.slot.plays = false;
            ++players;
            welcome(p, pid);
            send_match_start(p);
            for (const Writer& m : end_msgs_) send(p.peer, m, true);  // [U-755]
            send_skins(&p);  // (the watcher came after they were sent)
            if (cfg_.allow_own_emotes) send_own_emotes(&p);
            return;
        }
        return reject(p, "match already running");
    }
    if (!cfg_.allow_duplicate_names || cfg_.registration)  // [U-102] ([U-103] a registered name is never there twice)
        for (const Player& o : players_)
            if (o.connected && o.joined && &o != &p && o.slot.name == name) return reject(p, "nickname already used");
    // Running matches have already handled reconnects above. A spectator or a queue waiter needs no seat.
    const bool trios = hollow_trios(cfg_.preset);
    const auto counts = trios ? hollow_counts() : std::array<int, 2>{};
    if (trios && !cfg_.queue_mode && !(watching && cfg_.allow_spectators) && std::ranges::min(counts) >= kHollowSeats)
        return reject(p, "3v3: Both teams are full.");
    p.joined = true;
    p.allow_skins = h.allow_skins;
    p.secret = secret;
    if (cfg_.ranked && !cfg_.practice)  // [U-276]
        if (const Rating* rt = ratings_.get(name, secret)) p.slot.lp = rt->lp;
    p.slot.id = std::uint8_t(pid);
    p.slot.name = name;
    p.slot.platform = h.platform;
    p.slot.host = cfg_.host_secret != 0 && h.secret == cfg_.host_secret;
    // [U-422] owner: the host of a hosted lobby; on a dedicated server the first player (until handed over / left)
    if (p.slot.host || owner_ < 0 || !players_[std::size_t(owner_)].joined) owner_ = pid;
    p.slot.plays = !cfg_.queue_mode;  // [U-423] in queue mode nobody plays until their queue pops
    if (trios) p.slot.team = std::int8_t(counts[0] > counts[1]);
    else {
        const int nteams = mode_team_count();  // [U-695] the mode's teams (2 unless a preset has more): the smallest one
        int n[kMaxTeams] = {};
        for (const Player& o : players_)
            if (o.connected && o.joined && &o != &p) ++n[std::clamp<int>(o.slot.team, 0, nteams - 1)];
        p.slot.team = std::int8_t(std::min_element(n, n + nteams) - n);
    }
    p.slot.champ = -1;
    if (watching && cfg_.allow_spectators) p.spectator = true, p.slot.plays = false;  // [X-20]
    bool changed_team = false;
    // [U-636] back in the lobby after a drop: my team and pick again (the champion only when nobody took it meanwhile and it is not banned)
    if (const auto lp = std::ranges::find_if(left_picks_, [&](const LeftPick& l) { return l.name == name && l.secret == secret; });
        lp != left_picks_.end() && !p.spectator) {
        const LobbySlot& o = lp->slot;
        const auto old_team = trios ? std::int8_t(std::clamp<int>(o.team, 0, 1)) : o.team;
        if (!trios || counts[std::size_t(old_team)] < kHollowSeats) p.slot.team = old_team;
        else changed_team = true;
        const bool held = std::ranges::any_of(players_, [&](const Player& q) { return &q != &p && q.connected && q.joined && q.slot.champ == o.champ; });
        const bool returning = o.plays && !changed_team && ((!trios && cfg_.own_game.empty()) || lobby_deadline_ms_ >= 0);
        if (o.champ >= 0 && !held && !champion_banned(o.champ) && phase_ == DraftPhase::Picking && (!cfg_.queue_mode || returning))
            p.slot.champ = o.champ, p.slot.q = o.q, p.slot.f = o.f, p.slot.g = o.g, p.slot.loadout = o.loadout, p.slot.plays = o.plays;
        left_picks_.erase(lp);
    }
    ++players;
    welcome(p, pid);
    if (changed_team)
        send_chat(Chat::System, "server", p.slot.plays ? "3v3: Your previous team is full. You joined the other team."
                                                       : "3v3: Your previous team is full. Queue again to play.", nullptr, &p);
    send_voice_info(p, pid);
    send_chat(Chat::System, "server", std::format("{} joined", name), nullptr, nullptr);
    send_lobby();
    if (replaying_ && !world_) start_replay_match();  // [X-19] the first viewer starts it
    else if (cfg_.practice && p.spectator && p.slot.host && !world_) start_match();  // [U-584] the host only watches the bots: they start at once
}

// [U-553] where the voice is, and the key to it (on joining and on reconnecting)
void Server::send_voice_info(Player& p, int pid) {
    if (!voice_ || p.spectator) return;
    if (!p.voice_token) p.voice_token = std::uint32_t(std::random_device{}()) | 1u;
    voice_join(p, pid);
    Writer vw;
    vw.put(Msg::VoiceInfo);
    vw.put<std::uint16_t>(std::uint16_t(cfg_.voice_port ? cfg_.voice_port : cfg_.port + 1));
    vw.put<std::uint32_t>(p.voice_token);
    vw.put<std::uint8_t>(std::uint8_t(int(cfg_.voice_team) | int(cfg_.voice_near) << 1 | int(cfg_.voice_all) << 2));
    send(p.peer, vw, true);
}

// [U-181] bans done → picks. [U-636] A champion still held from the last match and now banned is let go (it was swapped silently at the
// start); the pick time starts again (it ran from the ban phase: at 0 nobody had a champion and the lobby was disbanded)
void Server::end_bans() {
    phase_ = DraftPhase::Picking;
    for (Player& o : players_)
        if (o.slot.champ >= 0 && champion_banned(o.slot.champ)) o.slot.champ = -1, o.slot.ready = false;
    if (lobby_deadline_ms_ >= 0) lobby_deadline_ms_ = wall_ms() + std::int64_t(cfg_.queue_mode ? std::max(cfg_.pick_seconds, 60) : cfg_.pick_seconds) * 1000;
    send_chat(Chat::System, "server", "Ban phase over — pick your champions", nullptr, nullptr);
    send_lobby();
}

// [U-719] the lobby's packs changed: their champions join / leave (Server::pack_champions; a dedicated server changes its roster now, a
// hosting client's own client does it when the list arrives), every player gets the new list (before the lobby that names them),
// and the picks and bans of the champions that moved follow them by name (gone: no pick)
void Server::lobby_pack_champions() {
    std::vector<std::string> before;
    for (const auto& [file, text] : custom_files_) {
        ChampionDef d;
        before.push_back(parse_champion_text(text, d).empty() ? std::string(d.name) : std::string());
    }
    pack_champions(cfg_.host_secret == 0);
    for (std::size_t i = own_refused_; i < refused_.size() && i < own_refused_ + 20; ++i)  // [roster16] the pack champions that stay out: why
        send_chat(Chat::System, "server", refused_[i], nullptr, nullptr);
    std::vector<std::string> after;
    for (const auto& [file, text] : custom_files_) {
        ChampionDef d;
        after.push_back(parse_champion_text(text, d).empty() ? std::string(d.name) : std::string());
    }
    if (after == before) return;
    auto moved = [&](int champ) -> ChampId {  // ([roster16] was int8; [U-769] every champion is in the list: none is built in)
        if (champ < 0 || std::size_t(champ) >= before.size()) return -1;
        const auto it = std::ranges::find(after, before[std::size_t(champ)]);
        return it == after.end() ? ChampId(-1) : ChampId(it - after.begin());
    };
    for (Player& o : players_) {
        if (o.slot.champ >= 0 && (o.slot.champ = moved(o.slot.champ)) < 0) o.slot.ready = false;
        if (o.slot.ban >= 0) o.slot.ban = moved(o.slot.ban);
    }
    for (auto& bench : bench_) {
        for (ChampId& c : bench) c = moved(c);
        std::erase(bench, ChampId(-1));
    }
    for (LeftPick& l : left_picks_)
        if (l.slot.champ >= 0) l.slot.champ = moved(l.slot.champ);
    for (Player& o : players_)
        if (o.connected && o.joined) send_custom_champions(o);
}

bool Server::champion_banned(int champ) const {
    if (!champion_available(champ)) return true;  // [U-698] not in this match's champions (the version / mode / rules / patch: champions)
    for (const Player& o : players_)
        if (o.connected && o.joined && o.slot.ban == champ) return true;
    return false;
}

// ---------------------------------------------------------------- picks and bans [U-10][U-181]
void Server::on_pick(Player& p, Reader& r) {
    if (world_ || p.spectator) return;  // ([U-584] a watcher never takes a champion from the others)
    const std::int8_t team = r.get<std::int8_t>();
    const ChampId asked = r.get<ChampId>();  // [roster16] was int8
    const PickId q = r.get<PickId>(), f = r.get<PickId>(), g = r.get<PickId>();  // [leftovers] was int8
    const bool ready = r.get<std::uint8_t>() != 0;
    const Loadout lo = r.get<Loadout>();
    if (r.bad()) return;
    const bool trios = hollow_trios(cfg_.preset);
    const int last_team = trios ? 1 : mode_team_count() - 1;
    int requested = std::clamp<int>(team, 0, last_team);
    if (const char* tt = std::getenv("EM_TEST_TEAM"); tt && cfg_.practice) requested = std::clamp(std::atoi(tt), 0, last_team);  // [U-710]
    // A pick sent before the client saw the shuffle can carry its previous team.
    if (cfg_.queue_mode && !cfg_.own_game.empty()) requested = p.slot.team;
    if (trios && p.slot.plays && requested != p.slot.team && hollow_counts()[std::size_t(requested)] >= kHollowSeats) {
        send_chat(Chat::System, "server", "3v3: This team already has three players. You stayed on your team.", nullptr, &p);
        lobby_dirty_ = true;
        return;
    }
    if (const std::uint8_t want = r.get<std::uint8_t>(), want2 = r.get<std::uint8_t>(); !r.bad())  // [sec-roles] [U-687] (an older client sends none)
        p.slot.position = want <= 5 ? want : 255, p.slot.position2 = want2 <= 5 ? want2 : 255;
    ChampId champ = asked;
    // [U-690] (sec-smite) random champions (rule random_god, Assault-like): the server draws mine; −2 asks for a reroll (god_rerolls times);
    // asking for any other champion keeps the drawn one (the rest of the message — specials, loadout, ready — still counts)
    if (rule_value(RuleKey::RandomGod) > 0 && phase_ == DraftPhase::Picking) {
        const bool reroll = asked == -2 && p.rerolls < rule_value(RuleKey::GodRerolls) / 100;
        if (p.slot.champ < 0 || reroll) {
            std::vector<int> free;
            for (int c = 0; c < int(champions().size()); ++c)
                if (c != p.slot.champ && !champion_banned(c) &&
                    std::ranges::none_of(players_, [&](const Player& o) { return &o != &p && o.connected && o.joined && o.slot.champ == c; }))
                    free.push_back(c);
            if (!free.empty()) {
                p.slot.champ = ChampId(free[std::mt19937{std::random_device{}()}() % free.size()]);
                p.slot.loadout.aspects = bot_aspects(p.slot.champ);
                if (reroll) ++p.rerolls;
            }
        }
        champ = p.slot.champ;
    }
    p.slot.team = std::int8_t(requested);
    voice_join(p, int(&p - players_.data()));  // [U-553] (the team may have changed)
    // [U-08] unique: nobody else may hold this champion; [U-181] banned ones are out
    bool free = champ >= 0 && champ < int(champions().size()) && phase_ == DraftPhase::Picking && !champion_banned(champ);  // ([roster16] int8(size) went negative past 127)
    const int pm = pick_mode();  // [U-691] [sec-modes] 2: random + bench (only my champion, one of my team's bench, −2 = a redraw); 3, 4: votes
    if (pm == 2 && champ != p.slot.champ) {
        auto& bench = bench_[std::size_t(std::clamp<int>(p.slot.team, 0, kMaxTeams - 1))];
        if (champ == -2 && p.redraws > 0 && p.slot.champ >= 0) {  // a redraw: a champion nobody has; mine goes to the bench
            std::vector<int> pool;
            for (int c = 0; c < int(champions().size()); ++c)
                if (!champion_banned(c) && !on_any_bench(ChampId(c)) &&
                    std::ranges::none_of(players_, [&](const Player& o) { return o.connected && o.joined && o.slot.champ == c; }))
                    pool.push_back(c);
            if (!pool.empty()) {
                bench.push_back(p.slot.champ);
                p.slot.champ = ChampId(pool[std::size_t(std::random_device{}() % pool.size())]);
                --p.redraws;
            }
        } else if (const auto it = std::ranges::find(bench, champ); it != bench.end() && p.slot.champ >= 0) {  // a swap with the bench
            *it = p.slot.champ;
            p.slot.champ = champ;
        }
        p.check_skin(p.slot.champ);
        p.slot.q = q_choices_enabled() ? q : PickId(default_q(p.slot.champ)), p.slot.f = f, p.slot.g = g, p.slot.ready = ready;  // (the rest of the message: for the champion I hold now)
        p.slot.loadout = match_loadout(validated(lo));
        p.slot.loadout.aspects = validated_aspects(p.slot.champ, p.slot.loadout.aspects);
        lobby_dirty_ = true;
        return;
    }
    if (pm < 3)  // (one soul / mirror pond: the same champion may be voted by many)
        for (const Player& o : players_)
            if (o.connected && o.joined && &o != &p && o.slot.champ == champ) free = false;
    // [U-07] max one Avatar per team; [U-08] a normal + dark version (same unique group) only once per game
    if (free && champ >= 0) {
        const ChampionDef& c = champions()[std::size_t(champ)];
        for (const Player& o : players_) {
            if (!o.connected || !o.joined || &o == &p || o.slot.champ < 0) continue;
            const ChampionDef& oc = champions()[std::size_t(o.slot.champ)];
            if (c.avatar && oc.avatar && c.dark == oc.dark && o.slot.team == p.slot.team) free = false;  // one Avatar + one Dark Avatar per team
            if (c.unique_group && oc.unique_group == c.unique_group) free = false;
        }
    }
    // [U-636] a champion I may not have (taken a moment ago, banned): the rest of the message was meant for it, so none of it counts
    // (its Q / specials / runes / ready went onto the champion I still held); the lobby goes out anyway: the sender learns the truth
    if (free || champ < 0) {
        p.slot.champ = champ;
        p.check_skin(champ);
        p.slot.q = q_choices_enabled() ? q : PickId(default_q(champ));
        p.slot.f = f;
        p.slot.g = g;
        p.slot.ready = ready;
        p.slot.loadout = match_loadout(validated(lo));  // [U-177][X-24]
        p.slot.loadout.aspects = validated_aspects(champ, p.slot.loadout.aspects);  // [U-680] [fin-aspects] the ones this champion has
    }
    lobby_dirty_ = true;  // [U-636]
}

// [U-752] the lobby owner picks the level of one bot seat, of a whole team's, or of every bot (before the match)
void Server::on_bot_levels(Player& p, Reader& r) {
    const std::uint8_t team = r.get<std::uint8_t>(), seat = r.get<std::uint8_t>(), level = r.get<std::uint8_t>();
    if (r.bad() || world_ || cfg_.queue_mode || &p - players_.data() != owner_ || level >= std::uint8_t(BotLevel::Count)) return;
    for (int t = 0; t < kMaxTeams; ++t)
        for (int k = 0; k < kMaxBotSeats; ++k)
            if ((team == 255 || team == t) && (seat == 255 || seat == k)) bot_levels_[std::size_t(t)][std::size_t(k)] = BotLevel(level);
    if (team == 255 && seat == 255) cfg_.bot_level = BotLevel(level);  // (every bot: also the level of the bots that take over leavers)
    lobby_dirty_ = true;
}

void Server::on_ban(Player& p, Reader& r) {
    const ChampId champ = r.get<ChampId>();  // [roster16] was int8
    if (r.bad() || world_ || phase_ != DraftPhase::Banning) return;
    if (champ >= -1 && champ < int(champions().size())) p.slot.ban = champ;
    lobby_dirty_ = true;  // [U-636]
}

// ---------------------------------------------------------------- chat channels [U-182]
void Server::send_chat(Chat ch, std::string_view from, std::string_view text, const Player* team_of, const Player* to) {
    if (ch == Chat::System && SDL_getenv("EM_NET_LOG")) std::fprintf(stderr, "[%lld] %.*s\n", static_cast<long long>(wall_ms() % 1'000'000), int(text.size()), text.data());  // (a test: what the server says)
    if (ch != Chat::Whisper) {  // [U-737] the server's own view (chat_log)
        const std::scoped_lock lock(log_mx_);
        log_.push_back({ch, team_of ? std::uint8_t(team_of->slot.team) : std::uint8_t(0), std::string(from), std::string(text)});
        if (log_.size() > 300) log_.erase(log_.begin(), log_.begin() + 100);
        ++chat_lines;
    }
    Writer w;
    w.put(Msg::ChatLine);
    w.put(ch);
    w.str(from);
    w.str(text);
    for (Player& o : players_) {
        if (!o.connected || !o.joined) continue;
        if (team_of && o.slot.team != team_of->slot.team) continue;
        if (to && &o != to) continue;
        send(o.peer, w, true);
    }
}

std::vector<Server::LogLine> Server::chat_log() const {  // [U-737]
    const std::scoped_lock lock(log_mx_);
    return log_;
}
std::vector<Server::LogLine> Server::chat_since(std::uint64_t& seen) const {
    const std::scoped_lock lock(log_mx_);
    const std::uint64_t n = chat_lines.load();
    const std::size_t fresh = std::size_t(std::min<std::uint64_t>(log_.size(), n - std::min(n, seen)));
    seen = n;
    return {log_.end() - std::ptrdiff_t(fresh), log_.end()};
}

void Server::on_chat(Player& p, Reader& r) {
    const Chat ch = r.get<Chat>();
    const std::string target = r.str().substr(0, 24);
    const std::string text = r.str().substr(0, 200);
    if (r.bad() || text.empty()) return;
    if (world_ && text.starts_with('/')) {  // [U-722] the pause commands (any channel; never shown as chat)
        std::string cmd = text.substr(1, text.find(' ') == std::string::npos ? std::string::npos : text.find(' ') - 1);
        for (char& c : cmd) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (cmd == "pause" || cmd == "pauza") return pause_command(p, true);
        if (cmd == "yes" || cmd == "tak") return cast_vote(p, true);
        if (cmd == "no" || cmd == "nie") return cast_vote(p, false);
        if (cmd == "ff" || cmd == "surrender") return start_vote(p, Proposal::Surrender);
        if (cmd == "unpause" || cmd == "resume" || cmd == "wznow" || cmd == "wznów") return pause_command(p, false);
    }
    if (world_ && cfg_.moderation && !replaying_ && (ch == Chat::Team || ch == Chat::All))
        audit(ch == Chat::Team ? "team" : "all", {player_key(p.secret), p.slot.name}, text);
    switch (ch) {
        case Chat::Team: send_chat(ch, p.slot.name, text, &p, nullptr); break;
        case Chat::Whisper: {  // friends chat: to one player by name, echo to me
            Player* to = nullptr;
            for (Player& o : players_)
                if (o.connected && o.joined && o.slot.name == target) to = &o;
            if (!to) {
                send_chat(Chat::System, "server", std::format("{} is not online here", target), nullptr, &p);
                return;
            }
            send_chat(ch, p.slot.name, text, nullptr, to);
            if (to != &p) send_chat(ch, std::format("to {}", target), text, nullptr, &p);
            break;
        }
        case Chat::All:
        case Chat::Lobby:
        default: send_chat(ch, p.slot.name, text, nullptr, nullptr); break;
    }
}

// ---------------------------------------------------------------- friends [U-182]
// Each client keeps its friend list per server (settings.cpp) and sends it on joining and when it changes. A friend shows as
// online only while both have each other on their lists (one side removing the other ends it). Requests and answers go through
// here, between players online on this server; chat from the list is the whisper above.
void Server::on_friend(Player& p, Reader& r) {
    const FriendOp op = r.get<FriendOp>();
    const std::string name = r.str().substr(0, 24);
    if (r.bad()) return;
    auto info = [&](Player& to, FriendOp o, const std::string& who) {
        Writer w;
        w.put(Msg::FriendInfo);
        w.put(o);
        w.str(who);
        send(to.peer, w, true);
    };
    auto tell = [&](Player* to, const std::string& text) { send_chat(Chat::System, "server", text, nullptr, to); };
    auto has = [](const std::vector<std::string>& v, const std::string& n) { return std::ranges::find(v, n) != v.end(); };
    Player* other = nullptr;
    for (Player& o : players_)
        if (o.connected && o.joined && &o != &p && o.slot.name == name) other = &o;
    switch (op) {
        case FriendOp::List: {
            const int n = r.get<std::uint8_t>();
            std::vector<std::string> list;
            for (int i = 0; i < n && !r.bad(); ++i) list.push_back(r.str().substr(0, 24));
            if (r.bad()) return;
            if (list.size() > kMaxFriends) list.resize(kMaxFriends);
            p.friends = std::move(list);
            break;
        }
        case FriendOp::Request:
            if (!other) return tell(&p, std::format("{} is not online here", name));
            if (has(p.friends, name) && has(other->friends, p.slot.name)) return tell(&p, std::format("{} is already your friend", name));
            if (has(p.asked, name)) return;  // (asked already: no spam)
            if (p.asked.size() >= 20) return tell(&p, "too many friend requests are waiting for an answer");
            p.asked.push_back(name);
            info(*other, FriendOp::Request, p.slot.name);
            tell(other, std::format("{} sent you a friend request", p.slot.name));  // (Friends panel: accept / decline)
            tell(&p, std::format("friend request sent to {}", name));
            break;
        case FriendOp::Accept:
        case FriendOp::Decline: {
            if (!other || !has(other->asked, p.slot.name)) return;  // (only an open request of theirs)
            std::erase(other->asked, p.slot.name);
            if (op == FriendOp::Decline) return info(*other, FriendOp::Decline, p.slot.name);
            for (auto [a, b] : {std::pair{&p, other}, std::pair{other, &p}})  // both lists here at once (their clients save them, then send them)
                if (!has(a->friends, b->slot.name) && a->friends.size() < kMaxFriends) a->friends.push_back(b->slot.name);
            info(*other, FriendOp::Accept, p.slot.name);
            info(p, FriendOp::Accept, other->slot.name);
            break;
        }
        case FriendOp::Remove:
            std::erase(p.friends, name);
            if (other) std::erase(other->friends, p.slot.name), info(*other, FriendOp::Remove, p.slot.name);
            break;
        default: return;
    }
    send_friends();
}

// [U-182] each player's friends online here (1 lobby, 2 playing the match, 3 watching); sent only when it changed
void Server::send_friends() {
    friends_ms_ = wall_ms();
    for (Player& p : players_) {
        if (!p.connected || !p.joined) continue;
        std::vector<std::pair<std::string, std::uint8_t>> on;
        for (const std::string& f : p.friends)
            for (const Player& o : players_)
                if (&o != &p && o.connected && o.joined && o.slot.name == f && std::ranges::find(o.friends, p.slot.name) != o.friends.end())
                    on.push_back({f, std::uint8_t(o.spectator ? 3 : world_ && o.unit ? 2 : 1)});
        if (on == p.friends_sent) continue;
        p.friends_sent = on;
        Writer w;
        w.put(Msg::FriendInfo);
        w.put(FriendOp::Online);
        w.put<std::uint8_t>(std::uint8_t(on.size()));
        for (const auto& [n, where] : on) w.str(n), w.put(where);
        send(p.peer, w, true);
    }
}

// ---------------------------------------------------------------- skins (Minecraft-like) [U-200]
void Server::on_skin(Player& p, Reader& r) {
    if (world_ || p.spectator || !p.slot.plays || phase_ != DraftPhase::Picking) return;
    const auto kit = skin_kit_name(p.slot.champ);
    const auto n = r.get<std::uint32_t>();
    if (r.bad() || n > kMaxSkinBmp || n > r.remaining()) return;
    std::vector<std::uint8_t> bmp(n);
    if (n && !r.bytes(bmp.data(), bmp.size())) return;
    std::optional<SkinToken> token;
    if (!r.done()) {
        token = read_skin_token(r);
        if (!token || kit.empty() || token->kit != kit) return;
    }
    if (!n && !token) {
        p.clear_skin();
        lobby_dirty_ = true;
        return;
    }
    if (kit.empty()) return;
    if (n) {
        if (n < 54 || bmp[0] != 'B' || bmp[1] != 'M') return;
        const auto i32 = [&](std::size_t o) {
            return std::int32_t(bmp[o] | bmp[o + 1] << 8 | bmp[o + 2] << 16 | std::uint32_t(bmp[o + 3]) << 24);
        };
        const auto w = i32(18), h = i32(22), compression = i32(30);
        if (w <= 0 || w > 512 || h == 0 || h > 512 || h < -512 || (compression != 0 && compression != 3)) return;
    }
    p.skin = std::move(bmp);
    p.skin_kit = kit;
    p.skin_key = token ? std::move(token->key) : std::string{};
    p.slot.has_skin = true;
    lobby_dirty_ = true;
}

// ---------------------------------------------------------------- own emotes [U-414] (separate from skins)
// A small PNG (≤ 256 × 256, checked in the header) + an optional WAV (RIFF). Kept even when the server does not pass
// them on; send_own_emotes() decides at the match start.
void Server::on_emote(Player& p, Reader& r) {
    const std::uint8_t idx = r.get<std::uint8_t>();
    const std::uint32_t np = r.get<std::uint32_t>();
    if (r.bad() || idx >= kOwnEmotes || np < 33 || np > kOwnEmotePngMax) return;
    std::vector<std::uint8_t> png(np);
    for (auto& b : png) b = r.get<std::uint8_t>();
    const std::uint32_t nw = r.get<std::uint32_t>();
    if (r.bad() || nw > kOwnEmoteWavMax) return;
    std::vector<std::uint8_t> wav(nw);
    for (auto& b : wav) b = r.get<std::uint8_t>();
    if (r.bad() || png[0] != 0x89 || png[1] != 'P' || png[2] != 'N' || png[3] != 'G') return;
    auto be32 = [&](std::size_t o) { return std::uint32_t(png[o]) << 24 | std::uint32_t(png[o + 1]) << 16 | std::uint32_t(png[o + 2]) << 8 | png[o + 3]; };
    const std::uint32_t w = be32(16), h = be32(20);  // IHDR
    if (w == 0 || h == 0 || w > 256 || h > 256) return;
    if (!wav.empty() && (wav.size() < 44 || wav[0] != 'R' || wav[1] != 'I' || wav[2] != 'F' || wav[3] != 'F')) wav.clear();
    p.emotes[idx] = {std::move(png), std::move(wav)};
}

// [U-422] the owner left: the first player still in the lobby owns it
void Server::pick_owner() {
    owner_ = -1;
    for (std::size_t i = 0; i < players_.size(); ++i)
        if (players_[i].connected && players_[i].joined) {
            owner_ = int(i);
            send_chat(Chat::System, "server", std::format("{} owns the lobby now", players_[i].slot.name), nullptr, nullptr);
            return;
        }
}

// [U-423] matchmaking: when queue_min players wait in the SAME queue (map + mode), they get that map / mode and random
// teams, then pick their champions (pick timer); everyone else keeps waiting in the lobby.
// [U-623] with match_accept the found players first have to accept it (check_accept); meanwhile nobody else pops.
void Server::try_pop_queue() {
    if (!cfg_.queue_mode || world_ || lobby_deadline_ms_ >= 0 || accept_deadline_ms_ >= 0) return;
    for (const Player& a : players_) {
        if (!a.connected || !a.joined || !a.slot.queued) continue;
        std::vector<Player*> same;
        for (Player& b : players_)
            if (b.connected && b.joined && b.slot.queued && b.slot.q_map == a.slot.q_map && b.slot.q_rules == a.slot.q_rules) same.push_back(&b);
        const int team_cap = queue_capacity(a.slot.q_map);
        if (int(same.size()) < std::min(cfg_.queue_min, team_cap)) continue;
        if (int(same.size()) > team_cap) same.resize(std::size_t(team_cap));
        if (!cfg_.match_accept) return start_queue_match(std::move(same));
        for (Player* b : same) b->slot.accept = 1;
        accept_deadline_ms_ = wall_ms() + std::int64_t(cfg_.accept_seconds) * 1000;
        send_chat(Chat::System, "server", std::format("Match found: {} — {}. Accept it within {} s!", maps()[a.slot.q_map].name,
                                                      kGameModeNames[std::min<int>(a.slot.q_rules, int(GameMode::Count) - 1)], cfg_.accept_seconds), nullptr, nullptr);
        return;
    }
}

void Server::start_queue_match(std::vector<Player*> same) {
    if (hollow_trios(cfg_.preset) || !cfg_.own_game.empty()) left_picks_.clear();
    if (!cfg_.own_game.empty()) {
        // A previous match or timed-out draft may leave picks on waiting slots.
        // They must not reserve champions or bench offers for this group.
        phase_ = cfg_.bans ? DraftPhase::Banning : DraftPhase::Picking;
        for (auto& bench : bench_) bench.clear();
        for (Player& p : players_) {
            p.slot.champ = p.slot.ban = -1;
            p.slot.ready = false;
            p.slot.swap_ask = 255;
            p.rerolls = p.redraws = 0;
        }
    }
    cfg_.map = same.front()->slot.q_map;
    cfg_.mode = std::uint8_t(std::min<int>(same.front()->slot.q_rules, int(GameMode::Count) - 1));  // [U-454] the queue is map + game mode
    set_map(cfg_.map);
    if (cfg_.own_game.empty()) cfg_.features = default_features(cfg_.map, cfg_.ruleset);
    const auto layout = hollow_trios(cfg_.preset) ? QueueLayout{2, kHollowSeats} : active_queue(cfg_, cfg_.map);
    std::shuffle(same.begin(), same.end(), std::mt19937{std::random_device{}()});  // random teams
    for (Player& p : players_) p.slot.plays = false;
    for (std::size_t i = 0; i < same.size(); ++i) {
        same[i]->slot.plays = true;
        same[i]->slot.queued = false;
        same[i]->slot.team = layout.team_for(i);
        same[i]->slot.champ = -1;
    }
    lobby_deadline_ms_ = wall_ms() + std::int64_t(std::max(cfg_.pick_seconds, 60)) * 1000;
    send_chat(Chat::System, "server", std::format("Match found: {} — {} ({} players). Pick your champions!", cur_map().name,
                                                  kGameModeNames[cfg_.mode], same.size()), nullptr, nullptr);
}

// [U-623] the answers to a found match: everyone accepted → champion select. The time ran out → whoever did not accept leaves
// the queue; somebody declined or left → only they leave it. The others go back to waiting in it (the queue may pop again at once).
void Server::check_accept(bool declined) {
    if (accept_deadline_ms_ < 0) return;
    std::vector<Player*> group;
    bool all = true;
    for (Player& p : players_)
        if (p.connected && p.joined && p.slot.accept) group.push_back(&p), all = all && p.slot.accept == 2;
    const bool enough = !group.empty() && int(group.size()) >= std::min(cfg_.queue_min, queue_capacity(group.front()->slot.q_map));
    if (!declined && enough && all) {
        accept_deadline_ms_ = -1;
        for (Player* p : group) p->slot.accept = 0;
        start_queue_match(std::move(group));
        send_lobby();
        return;
    }
    if (!declined && enough && wall_ms() < accept_deadline_ms_) return;  // still waiting for answers
    accept_deadline_ms_ = -1;
    for (Player* p : group) {
        if (p->slot.accept != 2 && !declined) p->slot.queued = false;  // (somebody declined: who was still deciding stays in the queue,
        p->slot.accept = 0;                                             //  like League — it used to throw them out with the decliner)
    }
    send_chat(Chat::System, "server", "Not everyone accepted the match — back in the queue (who did not accept left it)", nullptr, nullptr);
    try_pop_queue();
    send_lobby();
}

// ---------------------------------------------------------------- lobby state for everyone
void Server::send_lobby() {
    lobby_dirty_ = false, lobby_sent_ms_ = wall_ms();  // [U-636]
    if (!world_) set_match_ruleset(cfg_.ruleset);  // [sec-roles] (the lobby's rule set decides whether positions are shown)
    std::vector<const LobbySlot*> slots;
    for (std::size_t i = 0; i < players_.size(); ++i) {
        Player& p = players_[i];
        p.slot.host = int(i) == owner_;  // [U-422] the owner flag is the "host" flag of the lobby
        if (p.connected && p.joined) slots.push_back(&p.slot);
    }
    // [U-454] Blind Pick: before the match nobody sees the other team's picks → one message per player
    const bool blind = (cfg_.mode == std::uint8_t(GameMode::BlindPick) || pick_mode() == 2) && !world_;  // ([sec-modes] the bench: blind too)
    if (!world_) {
        deal_bench();  // [U-691] [sec-modes]
        for (Player& p : players_)
            if (p.connected && p.joined) p.check_skin(p.slot.champ);
    }
    auto build = [&](int viewer_team) {
        Writer w;
        w.put(Msg::Lobby);
        w.put<std::uint8_t>(std::uint8_t(slots.size()));
        for (const LobbySlot* s : slots) {
            const bool hide = blind && viewer_team >= 0 && s->team != viewer_team;
            w.put(s->id);
            w.str(s->name);
            w.put(s->team);
            w.put<ChampId>(hide ? ChampId(-1) : s->champ);  // [roster16] (int16)
            w.put(s->q);
            w.put(s->f);
            w.put(s->g);
            w.put<std::uint8_t>(s->ready);
            w.put<std::uint8_t>(s->bot);
            w.put<std::uint8_t>(s->host);
            w.put<ChampId>(hide ? ChampId(-1) : s->ban);  // [roster16]
            w.put(s->platform);
            w.put<std::uint8_t>(s->has_skin);
            w.put<std::int32_t>(s->lp);
            w.put<std::uint8_t>(s->queued), w.put(s->q_map), w.put(s->q_rules), w.put<std::uint8_t>(s->plays);  // [U-423]
        }
        w.put<std::uint8_t>(in_match.load());
        w.put(phase_);
        w.put<std::uint8_t>(cfg_.bans);
        w.put<std::uint16_t>(std::uint16_t(lobby_deadline_ms_ < 0 ? 0 : std::max<std::int64_t>(1, (lobby_deadline_ms_ - wall_ms()) / 1000)));  // [U-276]
        w.put<std::uint8_t>(std::uint8_t(cfg_.map)), w.put(cfg_.ruleset), w.put<std::uint8_t>(cfg_.queue_mode);  // [U-420][U-422][U-423]
        w.put(cfg_.mode);  // [U-454]
        w.put<std::uint16_t>(cfg_.features);  // [U-478]
        // [U-623] (at the end: older clients stop reading before it) the accept time left, each slot's answer, how the pick time ends
        w.put<std::uint16_t>(std::uint16_t(accept_deadline_ms_ < 0 ? 0 : std::max<std::int64_t>(1, (accept_deadline_ms_ - wall_ms() + 999) / 1000)));
        for (const LobbySlot* s : slots) w.put(s->accept);
        w.put<std::uint8_t>(cfg_.pick_timeout_ends);
        // [sec-roles] [U-687] (at the end) League positions: the first / second choice and a swap ask of every ally (the other team's: none)
        for (const LobbySlot* s : slots) {
            const bool hide = viewer_team >= 0 && s->team != viewer_team;
            w.put<std::uint8_t>(hide ? 255 : s->position), w.put<std::uint8_t>(hide ? 255 : s->position2), w.put<std::uint8_t>(hide ? 255 : s->swap_ask);
        }
        // [U-691] [sec-modes] (at the end) the mode preset, the switched blocks, my team's bench, each slot's redraws
        w.put<std::uint8_t>(cfg_.preset), w.put<std::uint64_t>(cfg_.blocks);
        const auto& bench = bench_[std::size_t(std::clamp(viewer_team, 0, kMaxTeams - 1))];
        const bool show_bench = viewer_team >= 0 && viewer_team < kMaxTeams;
        w.put<std::uint8_t>(std::uint8_t(show_bench ? std::min<std::size_t>(bench.size(), 30) : 0));
        if (show_bench)
            for (std::size_t i = 0; i < bench.size() && i < 30; ++i) w.put<ChampId>(bench[i]);  // [roster16] (int16)
        for (const LobbySlot* s : slots) {
            std::uint8_t rd = 0;
            for (const Player& p : players_)
                if (&p.slot == s) rd = p.redraws;
            w.put(rd);
        }
        // [U-698][U-700] (at the end) the pipeline as the server has it: the version (name, id), the packs, its rule lines, the game loadout
        w.str(cfg_.version), w.str(version_id(cfg_.version)), w.str(cfg_.packs), w.str(cfg_.rules), w.str(cfg_.game_loadout);
        w.put<std::uint8_t>(cfg_.lobby_versions);
        w.long_str(pack_data());  // [U-698] the lobby's packs' data as the server read it (every player uses this text, not its own files)
        w.str(cfg_.parts);        // [U-742] (at the end) the setup parts
        // [U-752] (at the end) each team's bots' levels, a seat per place of the team (the k-th bot that fills it)
        const int team_size = mode_on(MB::Match) && mode_rules()[MK::TeamSize] > 0 ? mode_rules()[MK::TeamSize] : cur_map().team_size;
        const int seats = hollow_trios(cfg_.preset) ? kHollowSeats : std::clamp(team_size, 1, kMaxBotSeats);
        w.put<std::uint8_t>(std::uint8_t(mode_team_count()));
        for (int t = 0; t < mode_team_count(); ++t) {
            w.put<std::uint8_t>(std::uint8_t(seats));
            for (int k = 0; k < seats; ++k) w.put(bot_levels_[std::size_t(t)][std::size_t(k)]);
        }
        return w;
    };
    for (Player& p : players_)  // [sec-roles] a swap ask waits 15 s
        if (p.slot.swap_ask != 255 && wall_ms() - p.swap_ms > lol::kSwapAskMs) p.slot.swap_ask = 255;
    if (!blind && !positions_allowed()) {  // ([sec-roles] positions: one message per player, the other team's are hidden)
        Writer w = build(-1);
        broadcast(w, true);
        return;
    }
    for (Player& p : players_)
        if (p.connected && p.joined) {
            Writer w = build(draft_viewer(cfg_.queue_mode && !cfg_.own_game.empty(), p.slot.plays, p.slot.team));
            send(p.peer, w, true);
        }
}

// [U-691] [sec-modes] the mode's champion select (pick.mode of the preset): 1 random, 2 random + bench (ARAM), 3 one soul, 4 mirror pond
int Server::pick_mode() const { return mode_on(MB::Pick) ? mode_rules()[MK::PickMode] : 0; }

// random + bench: everyone who plays holds a random champion; each team's bench gets (offers − 1) more per player (sometimes one more)
bool Server::on_any_bench(ChampId c) const {
    return std::ranges::any_of(bench_, [&](const std::vector<ChampId>& b) { return std::ranges::find(b, c) != b.end(); });
}

void Server::deal_bench() {
    if (pick_mode() != 2) {
        for (auto& b : bench_) b.clear();
        return;
    }
    static std::mt19937 rng{std::random_device{}()};
    const ModeRules& m = mode_rules();
    std::vector<int> pool;
    for (int c = 0; c < int(champions().size()); ++c)
        if (!champion_banned(c) && !on_any_bench(ChampId(c)) &&
            std::ranges::none_of(players_, [&](const Player& o) { return o.connected && o.joined && o.slot.champ == c; }))
            pool.push_back(c);
    std::shuffle(pool.begin(), pool.end(), rng);
    const auto take = [&] {
        if (pool.empty()) return ChampId(-1);
        const int c = pool.back();
        pool.pop_back();
        return ChampId(c);  // ([roster16] was int8)
    };
    int players[kMaxTeams] = {};
    for (Player& p : players_) {
        if (!p.connected || !p.joined || !p.slot.plays || p.spectator) continue;
        const int t = std::clamp<int>(p.slot.team, 0, kMaxTeams - 1);
        ++players[t];
        if (p.slot.champ < 0) {
            p.slot.champ = take();
            p.redraws = std::uint8_t(m[MK::PickRerolls]);
            if (std::uniform_int_distribution<int>(0, 99)(rng) < m[MK::PickThirdPct])
                if (const ChampId c = take(); c >= 0) bench_[std::size_t(t)].push_back(c);  // (a "blessing": one more)
        }
    }
    for (int t = 0; t < kMaxTeams; ++t)
        while (int(bench_[std::size_t(t)].size()) < players[t] * (m[MK::PickOffers] - 1))
            if (const ChampId c = take(); c >= 0) bench_[std::size_t(t)].push_back(c);
            else break;
}

}  // namespace em::net
