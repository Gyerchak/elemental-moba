// [U-10][U-101][U-181][U-182][U-200][U-212][U-213] Lobby side of the server: who joins, picks and bans,
// chat channels, skins, and the answer to a server-list ping.
#include <random>
#include <cstdio>
#include <SDL3/SDL.h>
#include <enet/enet.h>
#undef near  // (Windows headers define these words)
#undef far

#include <algorithm>
#include <format>

#include "net/server.hpp"
#include "game/match/maps.hpp"
#include "game/versions.hpp"

namespace em::net {

// ---------------------------------------------------------------- message dispatch
void Server::receive(int pid, Reader& r) {
    Player& p = players_[std::size_t(pid)];
    const Msg m = r.get<Msg>();
    if (m == Msg::StatusQuery) return on_status_query(p);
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
    if (!p.joined) return;  // everything else needs a Hello first
    switch (m) {
        case Msg::Pick: on_pick(p, r); break;
        case Msg::Ban: on_ban(p, r); break;
        case Msg::Chat: on_chat(p, r); break;
        case Msg::SkinUpload: on_skin(p, r); break;
        case Msg::EmoteUpload: on_emote(p, r); break;  // [U-414]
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
            const std::uint8_t m = r.get<std::uint8_t>(), rs = r.get<std::uint8_t>(), md = r.get<std::uint8_t>();
            const std::uint16_t ft = r.get<std::uint16_t>();  // [U-478]
            if (r.bad() || world_ || cfg_.queue_mode || pid != owner_) break;
            const bool new_map = std::clamp<int>(m, 0, int(maps().size()) - 1) != cfg_.map;
            cfg_.map = std::clamp<int>(m, 0, int(maps().size()) - 1);
            cfg_.ruleset = std::uint8_t(std::min<int>(rs, int(RuleSet::Count) - 1));  // ([U-614] Smite-like)
            cfg_.mode = std::uint8_t(std::min<int>(md, int(GameMode::Count) - 1));  // [U-454]
            set_map(cfg_.map);
            cfg_.features = new_map ? cur_map().features : std::uint16_t(ft & ((1u << kFeatureCount) - 1));  // a new map: its defaults
            std::string fs;
            for (int f = 0; f < kFeatureCount; ++f)
                if (cfg_.features & (1u << f)) fs += (fs.empty() ? "" : ", ") + std::string(kFeatureNames[f]);
            send_chat(Chat::System, "server", std::format("Map: {} — mode: {} — systems: {} — features: {}", cur_map().name, kGameModeNames[cfg_.mode],
                                                          kRuleSetNames[cfg_.ruleset], fs.empty() ? "none" : fs), nullptr, nullptr);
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
            if (p.slot.accept) {  // [U-623] leaving the queue while a match waits for me = declining it
                if (!on) p.slot.accept = 0, p.slot.queued = false, check_accept(true);
                break;
            }
            p.slot.queued = on != 0;
            p.slot.q_map = std::uint8_t(std::min<int>(m, int(maps().size()) - 1));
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
        case Msg::Command: {
            if (!world_ || !p.unit) break;
            Cmd c = r.get<Cmd>();
            if (r.bad() || std::uint8_t(c.kind) > std::uint8_t(CmdKind::UpgradeSkill)) break;  // (an order this server does not know)
            c.lag_ms = 0;  // [X-03] what a client says here does not count: the server measures it
            if (c.kind == CmdKind::Cast && p.peer) c.lag_ms = std::uint8_t(std::min<std::uint32_t>(p.peer->roundTripTime / 2, 100));
            if (!cfg_.practice && !cfg_.practice_tools && (c.kind == CmdKind::CheatGold || c.kind == CmdKind::CheatLevel || c.kind == CmdKind::CheatNoCooldowns || c.kind == CmdKind::PracticeSize))
                break;  // [X-24]
            replay_note(0, p.unit, c);  // [X-19]
            world_->command(p.unit, c);
            break;
        }
        case Msg::Spectate: {  // [X-20]
            const std::uint8_t team = r.get<std::uint8_t>();
            const std::uint16_t speed = r.get<std::uint16_t>();
            if (r.bad() || !p.spectator) break;
            p.spec_team = std::uint8_t(team & 1);
            if (replaying_) replay_speed_pct_ = std::clamp<int>(speed, 0, 3200);  // ([U-549] fast to a moment)
            break;
        }
        default: break;
    }
}

// ---------------------------------------------------------------- server list ping [U-212]
void Server::on_status_query(Player& p) {
    int n = 0;
    for (const Player& o : players_) n += o.connected && o.joined;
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
    send(p.peer, w, true);
    enet_peer_disconnect_later(p.peer, 0);
}

// ---------------------------------------------------------------- joining
void Server::on_hello(int pid, Reader& r) {
    Player& p = players_[std::size_t(pid)];
    if (p.joined) return;  // [U-383] a second Hello never joins twice
    const std::uint16_t proto = r.get<std::uint16_t>();
    const std::string version = r.str();
    std::string name = r.str().substr(0, 24);
    // [U-383] nicknames: no control characters or the separators of the ranking file / settings; no cut UTF-8 sequence
    std::erase_if(name, [](char c) { return static_cast<unsigned char>(c) < 32 || c == '|' || c == '=' || c == '#'; });
    while (!name.empty() && (static_cast<unsigned char>(name.back()) & 0xC0) == 0x80) name.pop_back();
    if (!name.empty() && static_cast<unsigned char>(name.back()) >= 0xC0) name.pop_back();
    const std::uint64_t secret = r.get<std::uint64_t>();
    const std::uint8_t platform = r.get<std::uint8_t>();
    const bool allow_skins = r.get<std::uint8_t>() != 0;
    const std::string password = r.str();  // [U-374]
    const bool watching = r.get<std::uint8_t>() != 0 || !cfg_.replay_file.empty();  // [X-20]
    const std::string their_id = r.str();  // [U-375]
    auto reject = [&](std::string_view why) {
        Writer w;
        w.put(Msg::Reject);
        w.str(why);
        w.str(cfg_.version);
        w.str(version_id(cfg_.version)), w.str(cfg_.name);  // [U-525]
        send(p.peer, w, true);
        enet_peer_disconnect_later(p.peer, 0);
    };
    if (proto != kProtocol) return reject("protocol mismatch — update the game");
    if (!cfg_.password.empty() && password != cfg_.password && !(cfg_.host_secret != 0 && secret == cfg_.host_secret)) return reject("wrong password");  // [U-374]
    // [U-95] the client falls back to the server's version itself; we only refuse unknown ones
    (void)version;
    if (their_id != version_id(cfg_.version))  // [U-375][U-525] the content counts, not what a copy is called
        return reject(std::format("server runs version {}", cfg_.version));
    if (!(cfg_.allowed_platforms & platform))  // [U-213]
        return reject(std::format("this server does not allow {} players", platform_name(platform)));
    if (name.empty()) name = std::format("Player{}", pid);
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
        send(to.peer, w, true);
        send_custom_maps(to);      // [U-518]
        send_custom_champions(to);  // [U-277] before any lobby state that names champions
    };
    // [X-22] reconnect: same name, match running, slot free
    if (world_) {
        for (int i = 0; i < kMaxPlayers; ++i) {
            Player& old = players_[std::size_t(i)];
            if (i != pid && !old.connected && old.unit && old.slot.name == name && old.secret == secret) {  // [U-383] the same player only
                old.peer = p.peer;
                old.connected = true;
                old.joined = true;
                old.peer->data = reinterpret_cast<void*>(std::intptr_t(i));
                p = Player{};
                ++players;  // (drop() counted it out)
                if (Unit* u = world_->find(old.unit)) u->bot = false;
                replay_note(2, old.unit);  // [X-19]
                welcome(old, i);
                send_voice_info(old, i);  // [U-553] (drop() made the voice server forget it)
                send_match_start(old);
                send_skins(&old);  // (a new game process has none of them)
                if (cfg_.allow_own_emotes) send_own_emotes(&old);
                world_->add_feed(std::format("{} reconnected", name));
                return;
            }
        }
        if (watching && cfg_.allow_spectators) {  // [X-20] watch the running match
            p.joined = true, p.spectator = true, p.allow_skins = allow_skins, p.secret = secret;
            p.slot.id = std::uint8_t(pid), p.slot.name = name, p.slot.plays = false;
            ++players;
            welcome(p, pid);
            send_match_start(p);
            send_skins(&p);  // (the watcher came after they were sent)
            if (cfg_.allow_own_emotes) send_own_emotes(&p);
            return;
        }
        return reject("match already running");
    }
    if (!cfg_.allow_duplicate_names)  // [U-102]
        for (const Player& o : players_)
            if (o.connected && o.joined && &o != &p && o.slot.name == name) return reject("nickname already used");
    p.joined = true;
    p.allow_skins = allow_skins;
    p.secret = secret;
    if (cfg_.ranked && !cfg_.practice)  // [U-276]
        if (const Rating* rt = ratings_.get(name, secret)) p.slot.lp = rt->lp;
    p.slot.id = std::uint8_t(pid);
    p.slot.name = name;
    p.slot.platform = platform;
    p.slot.host = cfg_.host_secret != 0 && secret == cfg_.host_secret;
    // [U-422] owner: the host of a hosted lobby; on a dedicated server the first player (until handed over / left)
    if (p.slot.host || owner_ < 0 || !players_[std::size_t(owner_)].joined) owner_ = pid;
    p.slot.plays = !cfg_.queue_mode;  // [U-423] in queue mode nobody plays until their queue pops
    int n[2] = {};
    for (const Player& o : players_)
        if (o.connected && o.joined && &o != &p) ++n[std::clamp<int>(o.slot.team, 0, 1)];
    p.slot.team = std::int8_t(n[0] <= n[1] ? 0 : 1);
    p.slot.champ = -1;
    if (watching && cfg_.allow_spectators) p.spectator = true, p.slot.plays = false;  // [X-20]
    // [U-636] back in the lobby after a drop: my team and pick again (the champion only when nobody took it meanwhile and it is not banned)
    if (const auto lp = std::ranges::find_if(left_picks_, [&](const LeftPick& l) { return l.name == name && l.secret == secret; });
        lp != left_picks_.end() && !p.spectator) {
        const LobbySlot& o = lp->slot;
        p.slot.team = o.team;
        const bool held = std::ranges::any_of(players_, [&](const Player& q) { return &q != &p && q.connected && q.joined && q.slot.champ == o.champ; });
        if (o.champ >= 0 && !held && !champion_banned(o.champ) && phase_ == DraftPhase::Picking && (!cfg_.queue_mode || o.plays))
            p.slot.champ = o.champ, p.slot.q = o.q, p.slot.f = o.f, p.slot.g = o.g, p.slot.loadout = o.loadout, p.slot.plays = o.plays;
        left_picks_.erase(lp);
    }
    ++players;
    welcome(p, pid);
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

bool Server::champion_banned(int champ) const {
    for (const Player& o : players_)
        if (o.connected && o.joined && o.slot.ban == champ) return true;
    return false;
}

// ---------------------------------------------------------------- picks and bans [U-10][U-181]
void Server::on_pick(Player& p, Reader& r) {
    if (world_ || p.spectator) return;  // ([U-584] a watcher never takes a champion from the others)
    const std::int8_t team = r.get<std::int8_t>(), champ = r.get<std::int8_t>(), q = r.get<std::int8_t>(),
                      f = r.get<std::int8_t>(), g = r.get<std::int8_t>();
    const bool ready = r.get<std::uint8_t>() != 0;
    const Loadout lo = r.get<Loadout>();
    if (r.bad()) return;
    p.slot.team = std::int8_t(std::clamp<int>(team, 0, 1));
    voice_join(p, int(&p - players_.data()));  // [U-553] (the team may have changed)
    // [U-08] unique: nobody else may hold this champion; [U-181] banned ones are out
    bool free = champ >= 0 && champ < std::int8_t(champions().size()) && phase_ == DraftPhase::Picking && !champion_banned(champ);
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
        p.slot.q = q;  // checked against the champion when the match starts [U-178]
        p.slot.f = f;
        p.slot.g = g;
        p.slot.ready = ready;
        p.slot.loadout = validated(lo);  // [U-177][X-24]
    }
    lobby_dirty_ = true;  // [U-636]
}

void Server::on_ban(Player& p, Reader& r) {
    const std::int8_t champ = r.get<std::int8_t>();
    if (r.bad() || world_ || phase_ != DraftPhase::Banning) return;
    if (champ >= -1 && champ < std::int8_t(champions().size())) p.slot.ban = champ;
    lobby_dirty_ = true;  // [U-636]
}

// ---------------------------------------------------------------- chat channels [U-182]
void Server::send_chat(Chat ch, std::string_view from, std::string_view text, const Player* team_of, const Player* to) {
    if (ch == Chat::System && SDL_getenv("EM_NET_LOG")) std::fprintf(stderr, "[%lld] %.*s\n", static_cast<long long>(wall_ms() % 1'000'000), int(text.size()), text.data());  // (a test: what the server says)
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

void Server::on_chat(Player& p, Reader& r) {
    const Chat ch = r.get<Chat>();
    const std::string target = r.str().substr(0, 24);
    const std::string text = r.str().substr(0, 200);
    if (r.bad() || text.empty()) return;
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

// ---------------------------------------------------------------- skins (Minecraft-like) [U-200]
void Server::on_skin(Player& p, Reader& r) {
    const std::uint32_t n = r.get<std::uint32_t>();
    constexpr std::uint32_t kMaxSkin = 512 * 1024;
    if (!r.bad() && n == 0 && !world_) {  // [U-636] none (the base look): the last one must not show on another champion
        p.skin.clear();
        p.slot.has_skin = false;
        send_lobby();
        return;
    }
    if (r.bad() || n < 2 || n > kMaxSkin) return;
    std::vector<std::uint8_t> bytes(n);
    for (auto& b : bytes) b = r.get<std::uint8_t>();
    if (r.bad() || bytes[0] != 'B' || bytes[1] != 'M' || n < 54) return;  // BMP only for now
    {  // [U-383] a small picture only: width / height ≤ 512, no compression tricks (a 500-byte "30 000 × 30 000" bomb)
        auto i32 = [&](std::size_t o) { return std::int32_t(bytes[o] | bytes[o + 1] << 8 | bytes[o + 2] << 16 | std::uint32_t(bytes[o + 3]) << 24); };
        const std::int32_t w = i32(18), h = i32(22), comp = i32(30);
        if (w <= 0 || w > 512 || h == 0 || h > 512 || h < -512 || (comp != 0 && comp != 3)) return;
    }
    p.skin = std::move(bytes);
    p.slot.has_skin = true;
    send_lobby();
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
        const int team_cap = 2 * maps()[a.slot.q_map].team_size;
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
    cfg_.map = same.front()->slot.q_map;
    cfg_.mode = std::uint8_t(std::min<int>(same.front()->slot.q_rules, int(GameMode::Count) - 1));  // [U-454] the queue is map + game mode
    set_map(cfg_.map);
    cfg_.features = cur_map().features;  // [U-478] a queue match: the map's default features
    std::shuffle(same.begin(), same.end(), std::mt19937{std::random_device{}()});  // random teams
    for (Player& p : players_) p.slot.plays = false;
    for (std::size_t i = 0; i < same.size(); ++i) {
        same[i]->slot.plays = true;
        same[i]->slot.queued = false;
        same[i]->slot.team = std::int8_t(i % 2);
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
    const bool enough = !group.empty() && int(group.size()) >= std::min(cfg_.queue_min, 2 * maps()[group.front()->slot.q_map].team_size);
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
    std::vector<const LobbySlot*> slots;
    for (std::size_t i = 0; i < players_.size(); ++i) {
        Player& p = players_[i];
        p.slot.host = int(i) == owner_;  // [U-422] the owner flag is the "host" flag of the lobby
        if (p.connected && p.joined) slots.push_back(&p.slot);
    }
    // [U-454] Blind Pick: before the match nobody sees the other team's picks → one message per player
    const bool blind = cfg_.mode == std::uint8_t(GameMode::BlindPick) && !world_;
    auto build = [&](int viewer_team) {
        Writer w;
        w.put(Msg::Lobby);
        w.put<std::uint8_t>(std::uint8_t(slots.size()));
        for (const LobbySlot* s : slots) {
            const bool hide = blind && viewer_team >= 0 && s->team != viewer_team;
            w.put(s->id);
            w.str(s->name);
            w.put(s->team);
            w.put(hide ? std::int8_t(-1) : s->champ);
            w.put(s->q);
            w.put(s->f);
            w.put(s->g);
            w.put<std::uint8_t>(s->ready);
            w.put<std::uint8_t>(s->bot);
            w.put<std::uint8_t>(s->host);
            w.put(hide ? std::int8_t(-1) : s->ban);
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
        return w;
    };
    if (!blind) {
        Writer w = build(-1);
        broadcast(w, true);
        return;
    }
    for (Player& p : players_)
        if (p.connected && p.joined) {
            Writer w = build(p.slot.team);
            send(p.peer, w, true);
        }
}

}  // namespace em::net
