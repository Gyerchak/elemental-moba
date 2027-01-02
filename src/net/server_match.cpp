#include "net/innate_markers.hpp"
// [X-01][X-10][U-179][U-211] Match side of the server: start, snapshots (only numbers and results —
// the client draws everything), terrain diffs, final statistics and the way back to the lobby.
#include <cstdio>
#include <SDL3/SDL.h>
#include "game/match/dota_rules.hpp"
#include "game/mobs/mob_looks.hpp"
#include "game/mobs/monsters.hpp"  // [U-750] kMonsters (big monsters)
#include "core/modifiers.hpp"
#include "net/server.hpp"
#include "game/mechanics/growth.hpp"
#include "game/versions.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/skills/summoners.hpp"
#include "game/match/map_file.hpp"
#include "game/match/maps.hpp"
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]

#include <enet/enet.h>
#undef near  // (Windows headers define these words)
#undef far

#include <algorithm>
#include <random>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <format>
#include <thread>

namespace em::net {


namespace {
std::uint64_t status_bits(const StatusSet& s) {  // [U-612] up to 64 kinds (NetUnit status + status_hi + [fin-bending] status_top)
    static_assert(int(StatusKind::Count) <= 64 && int(StatusKind::Count) <= kModWireBase);
    std::uint64_t b = 0;
    for (int i = 0; i < s.size(); ++i) b |= std::uint64_t(1) << int(s[i].kind);
    return b;
}
}  // namespace

void Server::start_match() {
    // [U-784] Include manual starts, pick deadlines and bot-only practice. Check before resetting anyone's state.
    if (!hollow_fits(cfg_.preset, nullptr)) return;
    const bool trios = hollow_trios(cfg_.preset);
    if (trios && mode_team_count() != 2) {
        send_chat(Chat::System, "server", "3v3: Set the number of teams to two before starting.", nullptr, nullptr);
        return;
    }
    if (champions().empty()) {  // [U-769] nobody could play (no pack of the lobby carries a champion, no own one): the lobby stays
        send_chat(Chat::System, "server", "No champions: add a champion pack (Game loadout, 3 Resource packs)", nullptr, nullptr);
        return;
    }
    for (Player& p : players_) p.new_match();  // [U-572] (and what was sent of the last match)
    left_picks_.clear();                        // [U-636] (who left the lobby before the match does not come back to it)
    MatchConfig mc;
    mc.tick_hz = cfg_.tick_hz;
    mc.practice = cfg_.practice || cfg_.practice_tools;  // [U-571] the world lets the practice tools work (it was refusing them on a practice-tools server)
    mc.soft_cap = cfg_.soft_cap;
    mc.start_ms = cfg_.start_ms;
    mc.first_wave_ms = cfg_.first_wave_ms;
    mc.ruleset = cfg_.ruleset;  // [U-416]
    mc.features = cfg_.features;  // [U-478]
    mc.map = std::uint8_t(cfg_.map);  // [U-420]
    mc.mode = cfg_.mode;              // [U-454]
    mc.preset = cfg_.preset, mc.blocks = cfg_.blocks;  // [U-691] [sec-modes]
    mc.seed = std::uint32_t(std::chrono::steady_clock::now().time_since_epoch().count() | 1);
    world_ = std::make_unique<World>(mc);
    replay_ = {};  // [X-19]
    replay_.config = mc;
    if (cfg_.record_replays) {
        replay_.numbers = version_snapshot();
        if (!is_builtin_map_id(cur_map().id)) replay_.map = doc_to_blob(doc_of(cur_map()));
        replay_.rules = cfg_.rules;
        replay_.parts = cfg_.parts;
        track_ = {};
        track_last_.clear();
        track_at_ = 0;
    }
    replay_saved_ = false;
    match_stem_.clear();  // [U-587]
    world_->profile = true;  // [U-469] the watchdog below names the slow part
    // [U-276] skill-based matchmaking: humans are split into two teams of equal strength (snake draft by MMR)
    if (cfg_.ranked && cfg_.matchmaking && !cfg_.practice && mode_team_count() == 2) {  // (the rating is a two-team thing: ranking.cpp)
        std::vector<std::pair<int, Player*>> hs;
        for (Player& p : players_)
            if (p.connected && p.joined && p.slot.plays && !p.spectator) {  // (only who plays: a watcher took a place in the snake)
                const Rating* rt = ratings_.get(p.slot.name, p.secret);
                hs.push_back({rt ? rt->mmr : 1200, &p});
            }
        if (hs.size() >= 2) {
            std::ranges::sort(hs, std::greater{}, &std::pair<int, Player*>::first);
            for (std::size_t i = 0; i < hs.size(); ++i) hs[i].second->slot.team = std::int8_t((i % 4 == 0 || i % 4 == 3) ? 0 : 1);
        }
    }
    // [U-09] 5v5 default: fill each team up to 5 with bots [X-21] ([U-695] every team of the match: match.teams)
    const int nteams = world_->modes.teams;
    int count[kMaxTeams] = {};
    std::vector<bool> taken(champions().size(), false);  // [U-08] a character only once per game
    for (std::size_t c = 0; c < taken.size(); ++c) taken[c] = champion_banned(int(c));  // [U-181] bans
    // [U-449][U-454] a random order of the free champions: bots (and All Random players) get different ones every match
    std::vector<int> random_pool;
    for (int c = 0; c < int(taken.size()); ++c) random_pool.push_back(c);
    std::shuffle(random_pool.begin(), random_pool.end(), std::mt19937{std::random_device{}()});
    auto next_random = [&] {
        for (int c : random_pool)
            if (!taken[std::size_t(c)]) return c;
        return int(world_->random() % taken.size());
    };
    // [sec-roles] [U-687] League positions: in each team the first choice when nobody holds it, else the second, else what is left (Fill);
    // bots take the rest in the fill order (top, jungle, mid, bot, support)
    std::vector<std::uint8_t> pos(players_.size(), 255);
    std::array<std::array<bool, 5>, kMaxTeams> held{};
    const bool positions = world_->positions_on();
    const auto plays = [&](const Player& p) { return p.connected && p.joined && p.slot.plays && !p.spectator; };
    const auto free_pos = [&](int team) -> std::uint8_t {
        for (const lol::Position f : lol::kFillOrder)
            if (!held[std::size_t(team)][std::size_t(f)]) return held[std::size_t(team)][std::size_t(f)] = true, std::uint8_t(f);
        return std::uint8_t(lol::Position::Top);
    };
    if (positions)
        for (int pass = 0; pass < 3; ++pass)
            for (std::size_t i = 0; i < players_.size(); ++i) {
                const Player& p = players_[i];
                if (!plays(p) || pos[i] != 255) continue;
                const int team = std::clamp<int>(p.slot.team, 0, nteams - 1);
                const std::uint8_t want = pass == 0 ? p.slot.position : p.slot.position2;
                if (pass == 2) pos[i] = free_pos(team);
                else if (want < 5 && !held[std::size_t(team)][want]) held[std::size_t(team)][want] = true, pos[i] = want;
            }
    // [U-691] [sec-modes] the mode's champion select: one soul (each team plays the champion most of it voted for) / mirror pond (both
    // teams: the most voted of everyone); random (everyone a random one)
    const int pmode = pick_mode();
    std::array<int, kMaxTeams> forced;
    forced.fill(-1);
    if (pmode == 3 || pmode == 4) {
        std::array<std::vector<int>, kMaxTeams> votes;
        for (const Player& p : players_)
            if (p.connected && p.joined && p.slot.plays && !p.spectator && p.slot.champ >= 0)
                for (int t = 0; t < nteams; ++t)  // (mirror pond: every vote counts for every team)
                    if (pmode == 4 || t == std::clamp<int>(p.slot.team, 0, nteams - 1)) votes[std::size_t(t)].push_back(p.slot.champ);
        for (int t = 0; t < nteams; ++t) {
            int best = -1, bn = 0;
            for (const int c : votes[std::size_t(t)])
                if (const int n = int(std::ranges::count(votes[std::size_t(t)], c)); n > bn) bn = n, best = c;
            forced[std::size_t(t)] = best >= 0 ? best : next_random();
        }
        if (const int f0 = forced[0]; pmode == 4) std::ranges::fill(forced, f0);
    }
    for (Player& p : players_) {
        if (!p.connected || !p.joined || !p.slot.plays || p.spectator) continue;  // [U-423] waiting players stay in the lobby (a server-list
                                                                                  // ping / version download and a watcher never get a champion)
        const int team = std::clamp<int>(p.slot.team, 0, nteams - 1);
        // [U-454] ([U-690] (sec-smite) random champions with rerolls: the one drawn in the lobby; none yet: one now; [sec-modes] pick.mode 1)
        int champ = cfg_.mode == std::uint8_t(GameMode::AllRandom) || pmode == 1 || (rule_value(RuleKey::RandomGod) > 0 && p.slot.champ < 0) ? next_random() : p.slot.champ;
        p.rerolls = 0;
        if (forced[std::size_t(team)] >= 0) champ = forced[std::size_t(team)];  // [sec-modes] one soul / mirror pond
        else if (champ < 0 || taken[std::size_t(champ)])
            for (int c = 0; c < int(taken.size()); ++c)
                if (!taken[std::size_t(c)]) {
                    champ = c;
                    break;
                }
        taken[std::size_t(champ)] = true;
        p.check_skin(champ);
        Loadout lo = p.slot.loadout;
        if (champ != p.slot.champ) lo.aspects = bot_aspects(champ);  // [U-680] [fin-aspects] (picked for another champion: a pair that fits this one)
        p.unit = world_->add_champion(team_of_index(team), champ, p.slot.q, p.slot.f, p.slot.g, cfg_.players_are_bots, p.slot.id,
                                      p.slot.name, lo);
        const std::uint8_t my_pos = pos[std::size_t(&p - players_.data())];
        if (Unit* u = world_->find(p.unit); u && my_pos != 255) world_->lol_set_position(*u, my_pos);  // [sec-roles] [U-687]
        if (Unit* u = world_->find(p.unit)) u->botm.level = cfg_.bot_level;  // [U-752] (the bot that plays for it when it leaves)
        replay_note_champion({std::uint8_t(team), std::uint8_t(cfg_.players_are_bots), champ, p.slot.q, p.slot.f, p.slot.g, p.slot.id, p.slot.name, lo, my_pos, cfg_.bot_level, {}, p.skin_key});  // [X-19]
        ++count[team];
    }
    const int map_size = mode_on(MB::Match) && mode_rules()[MK::TeamSize] > 0 ? mode_rules()[MK::TeamSize] : cur_map().team_size;  // [sec-modes] match.team_size
    // [U-753] Let the learner take their time against just the waves and structures.
    const int per_team = cfg_.map == kTutorialMap ? 0 : trios ? kHollowSeats : std::max(map_size, *std::max_element(count, count + nteams));  // [U-420] 5 v 5, 3 v 3 …
    // [U-752] Fill gaps in the team's own picks. Ties follow the shuffled pool [U-449].
    const auto draft_bot = [&](int team, BotLevel level, std::uint8_t position) {
        if (forced[std::size_t(team)] >= 0) return forced[std::size_t(team)];
        if (!(bot_level(level).can & kBotCounter) || pmode != 0 || cfg_.mode == std::uint8_t(GameMode::AllRandom) ||
            rule_value(RuleKey::RandomGod) > 0) return next_random();
        const auto has = [&](Role role) {
            return std::ranges::any_of(replay_.champions, [&](const ReplayChampion& c) {
                return c.team == team && champions()[std::size_t(c.champ)].role == role;
            });
        };
        const bool front = has(Role::Tank) || has(Role::Fighter);
        const bool carry = has(Role::Marksman) || has(Role::Mage);
        int best = -1, best_score = -1;
        for (const int c : random_pool) {
            if (taken[std::size_t(c)]) continue;
            const Role role = champions()[std::size_t(c)].role;
            int score = has(role) ? 0 : 1;
            if (!front && (role == Role::Tank || role == Role::Fighter)) score += 4;
            if (!carry && (role == Role::Marksman || role == Role::Mage)) score += 3;
            if (per_team >= 4 && !has(Role::Support) && role == Role::Support) score += 2;
            using P = lol::Position;
            const auto pos = P(position);
            if ((pos == P::Top && (role == Role::Tank || role == Role::Fighter)) ||
                (pos == P::Jungle && (role == Role::Fighter || role == Role::Assassin)) ||
                (pos == P::Mid && (role == Role::Mage || role == Role::Assassin)) ||
                (pos == P::Bot && role == Role::Marksman) || (pos == P::Support && role == Role::Support)) score += 6;
            if (score > best_score) best = c, best_score = score;
        }
        return best >= 0 ? best : next_random();
    };
    for (int team = 0; team < nteams; ++team)
        for (int seat = 0; count[team] < per_team; ++count[team], ++seat) {
            const BotLevel level = bot_levels_[std::size_t(team)][std::size_t(std::min(seat, kMaxBotSeats - 1))];
            const std::uint8_t bot_pos = positions ? free_pos(team) : 255;
            const int champ = draft_bot(team, level, bot_pos);
            taken[std::size_t(champ)] = true;
            const std::string bot_name = std::format("Bot {} ({})", champions()[std::size_t(champ)].name, kBotLevelNames[std::size_t(level)]);
            const Loadout bot_lo = bot_loadout(champ);
            const std::uint32_t id = world_->add_champion(team_of_index(team), champ, -1, -1, -1, true, -1, bot_name, bot_lo);
            if (Unit* u = world_->find(id); u && bot_pos != 255) world_->lol_set_position(*u, bot_pos);
            if (Unit* u = world_->find(id)) u->botm.level = level;
            replay_note_champion({std::uint8_t(team), 1, champ, -1, -1, -1, -1, bot_name, bot_lo, bot_pos, level, {}, {}});  // [X-19]
        }
    replay_.rng = world_->rng;  // [X-19] the replay continues from here
    // [cmp-lol] a test hook (screenshots of the later game without a person): EM_SKIP_MIN=<minutes> plays the match that long at once, every
    // champion by its bot (the server loop does it in pieces, so the network keeps going; a replay of such a match is not valid)
    skip_to_ms_ = 0, skip_humans_.clear();
    if (const char* e = SDL_getenv("EM_SKIP_MIN"); e && std::atof(e) > 0) {
        skip_to_ms_ = std::int64_t(std::atof(e) * 60'000);
        for (Unit& u : world_->units)
            if (u.kind == UnitKind::Champion && !u.bot) u.bot = true, skip_humans_.push_back(u.id);
    }
    in_match = true;
    feed_sent_ = 0;
    over_ms_ = -1, end_msgs_.clear();
    begin_loading();  // [U-721]
    for (Player& p : players_)
        if (p.connected && p.joined && (p.unit || p.spectator)) send_match_start(p);  // [U-423] (waiting players have no unit)
    send_skins();
    if (cfg_.allow_own_emotes) send_own_emotes();  // [U-414] a server option, separate from skins
    send_lobby();
}

// [U-721] the world waits on the loading screen until every player has loaded; [U-722] no pause from the last match
void Server::begin_loading() {
    ballot_ = {};
    begin_review();
    loading_ = true, load_dirty_ = false, load_from_ms_ = wall_ms(), hold_snap_ms_ = 0;
    const auto env_ms = [](const char* name, int fallback) {
        if (const char* raw = SDL_getenv(name)) {  // test runs may use fractions of a second
            char* end = nullptr;
            const double s = std::strtod(raw, &end);
            if (end != raw && !*end && std::isfinite(s)) return int(std::clamp(s, 0.0, double(kLoadLimitS)) * 1000);
        }
        return std::clamp(fallback, 0, kLoadLimitS) * 1000;
    };
    load_max_ms_ = env_ms("EM_LOAD_MAX_S", std::max(1, cfg_.load_max_s));
    load_min_ms_ = std::min(load_max_ms_, env_ms("EM_LOAD_MIN_S", cfg_.load_min_s));
    pause_ = {};
    for (Player& p : players_) p.load_back = false, p.pause_again_ms = 0, p.unpause_vote = false;
}

// [U-721] every frame of the loading: everyone loaded (and the shortest time over) → the match runs; the longest time over with
// somebody still loading → the game is disbanded; else the progress goes out (at most 10 times a second, at least once a second)
void Server::step_loading() {
    const std::int64_t t = wall_ms(), since = t - load_from_ms_;
    std::vector<std::string> late;
    bool held_start = false;
    for (const Player& p : players_) {
        if (!must_load(p)) continue;
        if (!p.connected || p.load_pct < 100) late.push_back(p.slot.name);
        held_start |= p.load_hold;
    }
    // [U-788] Only voluntary breaks expire. A missing player still disbands the match.
    if (late.empty() && since >= load_min_ms_ && (!held_start || since >= load_max_ms_)) {
        close_vote();
        for (Player& p : players_) p.load_hold = false;
        loading_ = false;
        send_load_state(LoadPhase::Started);
        if (SDL_getenv("EM_NET_LOG")) std::fprintf(stderr, "[%lld] everyone loaded in %.1f s: the match starts\n", static_cast<long long>(t % 1'000'000), double(since) / 1000.0);
        return;
    }
    if (since >= load_max_ms_) {
        std::string names;
        for (const std::string& n : late) names += (names.empty() ? "" : ", ") + n;
        send_chat(Chat::System, "server", std::format("Not loaded in {} s: {} — the game was disbanded", load_max_ms_ / 1000, names), nullptr, nullptr);
        send_load_state(LoadPhase::Disbanded, late);
        world_.reset();  // (nothing was played: no replay, no statistics)
        back_to_lobby();
        return;
    }
    if ((load_dirty_ && t - load_sent_ms_ >= 100) || t - load_sent_ms_ >= 1'000) send_load_state(LoadPhase::Loading);
}

void Server::send_load_state(LoadPhase phase, const std::vector<std::string>& late, Player* only) {
    Writer w;
    w.put(Msg::LoadState);
    w.put(phase);
    w.put<std::uint32_t>(std::uint32_t(std::clamp<std::int64_t>(wall_ms() - load_from_ms_, 0, load_max_ms_)));
    w.put<std::uint16_t>(std::uint16_t(load_min_ms_ / 1000)), w.put<std::uint16_t>(std::uint16_t(load_max_ms_ / 1000));
    w.put<std::uint8_t>(phase == LoadPhase::Loading && cfg_.load_pauses && !replaying_);
    std::vector<const Player*> list;  // the players' champions (a champion not in it is a bot's: ready)
    for (const Player& p : players_)
        if (p.unit && !p.spectator) list.push_back(&p);
    w.put<std::uint8_t>(std::uint8_t(std::min<std::size_t>(list.size(), 255)));
    for (std::size_t i = 0; i < list.size() && i < 255; ++i) {
        const Player& p = *list[i];
        w.put(p.unit);
        w.put<std::uint8_t>(p.connected ? p.load_pct : 0);
        w.put<std::uint8_t>(phase == LoadPhase::Loading && p.load_hold);
    }
    if (phase == LoadPhase::Disbanded) {
        w.put<std::uint8_t>(std::uint8_t(std::min<std::size_t>(late.size(), 255)));
        for (std::size_t i = 0; i < late.size() && i < 255; ++i) w.str(late[i]);
    }
    if (only) return send(only->peer, w, true);
    broadcast(w, true);
    load_sent_ms_ = wall_ms(), load_dirty_ = false;
}

void Server::send_match_start(Player& p) {
    Writer w;
    w.put(Msg::MatchStart);
    w.put(p.unit);
    const Unit* me = world_->find(p.unit);
    w.put<std::uint8_t>(me ? std::uint8_t(me->team) : p.spec_team);
    w.put<std::uint32_t>(cfg_.tick_hz);
    w.put<std::int64_t>(cfg_.start_ms);
    w.put<std::uint8_t>(cfg_.practice);
    // champion roster of this match: id, team, champ, name, specials
    std::vector<const Unit*> champs;
    for (const Unit& u : world_->units)
        if (u.kind == UnitKind::Champion) champs.push_back(&u);
    w.put<std::uint8_t>(std::uint8_t(champs.size()));
    for (const Unit* u : champs) {
        w.put(u->id);
        w.put<std::uint8_t>(std::uint8_t(u->team));
        w.put<ChampId>(u->champ);  // [roster16] (int16)
        w.put(u->q_pick);
        w.put(u->f_pick);
        w.put(u->g_pick);
        w.str(u->name);
        w.put<std::uint8_t>(participants_.contains(u->id));
    }
    w.str(participants_.empty() ? std::string_view{} : std::string_view(match_stem_));
    for (const Unit* u : champs) w.put(u->loadout);  // [U-586] everyone's loadout, in the same order (at the end: older clients stop before it)
    send(p.peer, w, true);
    send_all_cells(p);
    send_load_state(loading_ ? LoadPhase::Loading : LoadPhase::Started, {}, &p);  // [U-721] (a match running already: in as soon as I have loaded)
    if (pause_.phase != PausePhase::Running) send_pause_state();                // [U-722]
}

void Server::send_all_cells(Player& p) {  // reconnect / late start: every cell that differs from the start map
    Grid fresh = map_grid(cur_map());  // [U-420]
    prepare_match_grid(fresh);
    Writer w;
    w.put(Msg::Cells);
    std::vector<CellChange> diff;
    for (int y = 0; y < kGridSize; ++y)
        for (int x = 0; x < kGridSize; ++x)
            if (fresh.at(x, y) != world_->grid.at(x, y)) diff.push_back({std::int16_t(x), std::int16_t(y), world_->grid.at(x, y).raw()});
    w.put<std::uint32_t>(std::uint32_t(diff.size()));
    for (const CellChange& c : diff) w.put(c);
    send(p.peer, w, true);
}

// Release hints have three bits for the appearance. Use the same key
// for the copied basic's flight and hit, retaining its original slot.
static constexpr std::uint8_t kCopiedLook = 7;


// [U-667] one effect as the server sends it (the snapshot; em_view3d --fx-record writes the same records for the 3D effects)
NetFx net_fx(const World& W, const Effect& e) {
    NetFx n{};
    n.vchamp = -1;  // environmental effects have no champion or passive
    const FxScript sc = W.script_of(e);  // [U-726] its shape script (game/fx_script.hpp)
    n.id = e.id;
    n.seed = e.seed;
    n.kind = std::uint8_t(e.kind);
    n.team = std::uint8_t(e.team);
    n.sub = std::uint8_t(e.sub);
    n.flow = std::uint8_t(e.flow);
    n.x = e.ux();
    n.y = e.uy();
    n.radius = std::int16_t(e.radius);
    n.width = std::int16_t(e.width);
    n.length = std::int16_t(e.length);
    n.dx = std::int16_t(std::clamp(e.dir.x, -32'767, 32'767));
    n.dy = std::int16_t(std::clamp(e.dir.y, -32'767, 32'767));
    n.feeds = std::uint8_t(e.feeds);
    n.combo = std::uint8_t(e.mix_fx);  // [U-640] the generic effect of its last meeting (MixFx)
    n.armed = (e.kind != FxKind::Burst && e.kind != FxKind::Dropped && e.kind != FxKind::Field) || W.now_ms >= e.arm_ms;  // [U-614] a thing still in the air: not landed
    n.ally = e.ally;
    n.geo = e.geo, n.szone = e.sweet_zone, n.ssize = e.sweet_size, n.inner = std::int16_t(e.inner);  // [U-461][U-462]
    n.spct = std::uint8_t(std::clamp<int>(e.sweet >= 0 ? e.sweet : e.def ? e.def->sweet_pct : 0, 0, 255));
    if (!n.spct && e.def && e.def->cc_sweet_only) n.spct = 1; // wire visibility only, server damage stays unchanged
    if (e.def) {  // [U-459]
        const SkillDef::Visual v = e.stage ? stage_look(*e.def, e.stage - 1u) : e.def->vis;  // [U-763] its cast's own look
        n.vstage = e.copied ? kCopiedLook : e.stage;
        n.vcol = v.colour, n.vfill = v.fill, n.vglow = v.glow, n.vtrail = v.trail, n.vflash = v.flash, n.vpart = v.particles, n.vmark_ms = v.mark_ms;
        n.sfrom = e.def->sweet_from;  // [U-510]
        n.pad4 = e.heat, n.pad3 = e.sweet_heat;  // [U-523]
        n.vpad = std::uint8_t(std::int8_t(std::clamp(e.def->twist / 3, -120, 120)));  // [U-561] the ground turns: degrees a second / 3
        n.life = std::uint8_t(sc.life * 255 / 1'000);  // [U-726] how far its life is (its flight, a falling thing's landing, its time)
        // Keep telegraph timing on the hitbox clock. The active picture's first
        // frame belongs to the arming instant, even for stationary delayed fields.
        if ((e.kind == FxKind::Burst || e.kind == FxKind::Field) && e.arm_ms > e.born_ms && e.end_ms > e.arm_ms) {
            const auto duration = e.end_ms - e.arm_ms;
            const auto active = std::clamp<std::int64_t>(W.now_ms-e.arm_ms,0,duration);
            n.life = std::uint8_t(255 * active / duration);
        }
        n.keyq = std::uint8_t(sc.q * 255 / 1'000);    // [U-726] the phase of its keys: the look script runs on the hitbox's clock
        if (const Unit* ow = W.find(e.owner); ow && ow->kind == UnitKind::Champion && ow->champ >= 0) {
            const ChampionDef& cd = champions()[std::size_t(ow->champ)];
            const SkillDef* const list[] = {&cd.p, &cd.w, &cd.e, &cd.r, &cd.t, &cd.y, &cd.q_own, &cd.f_own, &cd.g_own};
            for (std::uint8_t q = 0; q < 9; ++q)
                if (list[q] == e.def || (list[q]->name == e.def->name && !e.def->name.empty())) n.vchamp = std::int16_t(ow->champ), n.vslot = q;
            for (std::uint8_t q = 0; q < cd.parts.size(); ++q)  // [U-734] a skill's part: vslot 10 … 13
                if (&cd.parts[q] == e.def) n.vchamp = std::int16_t(ow->champ), n.vslot = std::uint8_t(10 + q);
            for (std::uint8_t q = 0; q < cd.evolved.size() + cd.evolved_more.size(); ++q)  // [U-734] an evolution: vslot 14 … 17, then 18 … 25
                if ((q < 4 ? &cd.evolved[q] : &cd.evolved_more[q - 4u]) == e.def) n.vchamp = std::int16_t(ow->champ), n.vslot = std::uint8_t(14 + q);
            // Preserve a projectile's source even after the caster changes back.
            for (std::uint8_t q = 0; q < cd.form.size(); ++q)
                if (&cd.form[q] == e.def) n.vchamp = std::int16_t(ow->champ), n.vslot = std::uint8_t(26 + q);
        }
    }
    if (!e.def && e.kind == FxKind::Burst && W.now_ms < e.arm_ms)  // [U-638] a map hazard on its way (an eruption's rock): how far, 0 … 255
        n.life = std::uint8_t(sc.life * 255 / 1'000);
    if (e.kind == FxKind::Auto && !e.def)  // [U-684] a champion's autoattack: whose it is (vslot 9 = the autoattack), the client draws its look
        if (const Unit* ow = W.find(e.owner); ow && ow->kind == UnitKind::Champion && ow->champ >= 0) n.vchamp = std::int16_t(ow->champ), n.vslot = 9;
    if ((e.kind == FxKind::Auto || e.kind == FxKind::TowerShot) && !e.def)  // [U-541] what a monster, minion or tower throws has its own colour and trail
        if (const Unit* ow = W.find(e.owner); ow && ow->kind != UnitKind::Champion) {
            std::string id = ow->kind == UnitKind::Minion && ow->mtype == MinionType::Siege ? std::string("minion_siege") : ow->name;
            for (char& c : id) c = c == ' ' ? '_' : char(std::tolower(static_cast<unsigned char>(c)));
            const std::uint32_t own = mob_colour(id);
            n.vcol = own ? own : ow->team == Team::FireNation ? 0xff7a30u : 0x60c070u;
            n.vtrail = 4, n.vglow = 70;
        }
    return n;
}

void Server::send_snapshot(Player& p) {
    const World& W = *world_;
    update_control(p);
    const Unit* me = W.find(p.unit);
    if (!p.selection.empty() && p.selection.front() != p.unit && control_source(p, p.selection.front())) {
        const auto* active = W.find(p.selection.front());
        if (active && active->champ >= 0) me = active;
    }
    static const Unit kNobody = [] {  // [X-20] a spectator: nobody's numbers, the chosen team's vision
        Unit u;
        u.champ = 0;
        return u;
    }();
    if (!me && !p.spectator) return;
    const auto build_t0 = std::chrono::steady_clock::now();  // [U-748] (EM_NET_STATS: the time one snapshot takes to build)
    const Team team = me ? me->team : Team(p.spec_team);
    if (!me) me = &kNobody;
    Writer w;
    w.buf.reserve(4'096);  // [U-748]
    std::array<Writer, kSnapParts> sp;  // [U-748] the slow parts (protocol.hpp kSnapParts), sent last as changes
    std::size_t sec_at = 0;  // [U-572] (EM_NET_STATS: the size of each part)
    static std::array<std::size_t, 16> sec_sum{};
    int sec_i = 0;
    const auto sec = [&] { sec_sum[std::size_t(sec_i++)] += w.buf.size() - sec_at, sec_at = w.buf.size(); };
    w.put(Msg::Snapshot);
    w.put<std::uint64_t>(W.tick);
    w.put<std::int64_t>(W.now_ms);
    w.put<std::int32_t>(W.team_kills[0]);
    w.put<std::int32_t>(W.team_kills[1]);
    // units the team can see [X-10][U-140] ([U-748] built once per team and round of snapshots)
    SnapCache* cache = nullptr;
    for (SnapCache& c : snap_cache_)
        if (c.tick == W.tick && c.team == team && c.spectator == p.spectator) cache = &c;
    const bool fresh = !cache;
    if (fresh) cache = &snap_cache_.emplace_back(SnapCache{W.tick, team, p.spectator, {}, {}});
    std::vector<NetUnit>& us = cache->units;
    struct Dasher { std::uint32_t owner; const SkillDef* source; };
    std::vector<Dasher> dashers;  // [U-486] units dragged by their own dash right now
    if (fresh) {
        for (const Effect& e : W.fx)
            if (!e.dead && e.dash) dashers.push_back({e.owner, e.def});
        // A self-grapple switches from projectile to pull on contact. Its
        // travel belongs to the caster only, never the displaced target.
        for (const Tether& t : W.tethers) {
            if (!t.to_anchor || !t.def || (t.def->grapple != 1 && t.def->grapple != 3) || t.until_ms <= W.now_ms) continue;
            const auto* actor = W.find(t.src);
            if (actor && actor->pulled) dashers.push_back({t.src, t.def});
        }
    }
    for (const Unit& u : fresh ? std::span<const Unit>(W.units) : std::span<const Unit>()) {
        const bool flying_body = !u.alive && W.kicked(u.id) && (u.team == team || W.vis(team).at_units(u.ux(), u.uy()));  // [U-614] a kicked body is seen flying
        if (!u.alive && u.kind != UnitKind::Champion && !u.is_structure() && u.kind != UnitKind::Inhibitor && !flying_body) continue;
        if (!u.alive && u.team != team && u.kind == UnitKind::Champion && !flying_body) continue;
        std::uint8_t ghost = 0;  // [sec-vision] [U-688] unseen, but its shimmer (1) / silhouette (2) goes to this team
        if (u.alive && !W.visible_to(team, u) && !(ghost = W.ghost_to(team, u))) continue;
        NetUnit n{};
        n.id = u.id;
        n.kind = std::uint8_t(u.clone ? UnitKind::Champion : u.kind);  // [U-614] a clone looks like a champion to everyone
        n.team = std::uint8_t(u.team);
        n.champ = u.look_champ >= 0 && (u.look_all || u.team != team) ? u.look_champ : u.champ;  // [U-614] a disguise / a taken form
        n.mtype = std::uint8_t(u.mtype);
        n.body = std::uint8_t(unit_body_index(u));
        n.alive = u.alive;
        if (u.alive && !ghost) {
            const AttackFrame frame = u.attack_motion.snapshot(W.now_ms, u.take_at ? u.take_at : u.windup_end_ms);
            n.attack_phase = frame.phase;
            n.attack_span = frame.span;
        }
        n.x = u.ux();
        n.y = u.uy();
        n.fx = std::int16_t(std::clamp(u.face.x, -32'767, 32'767));
        n.fy = std::int16_t(std::clamp(u.face.y, -32'767, 32'767));
        n.walk = std::uint16_t(u.walk_phase & 0xffff);
        n.size_pct = std::uint16_t(W.size_pct(u));
        n.move_body = std::uint8_t(unit_move_body_index(u)), n.move_pct = std::uint16_t(W.move_pct(u));  // [U-761]
        n.model_pct = std::uint16_t(W.model_pct(u));
        n.pad_model = u.surf_until > W.now_ms ? 1 : 0;  // [U-556] on Ice Surf: drawn a little raised
        if (u.still == kStillSpirit)  // [U-710] a fountain spirit's body: 2 + its next autoattack's element (kSpiritElements) while awake
            for (const FountainSpirit& s : W.spirits)
                if (s.body == u.id) n.pad_model = std::uint16_t(s.size > 0 ? 2 + s.element : 0);
        if (!ghost && !n.pad_model) {
            if (u.world_object == Innate::Effigy || (u.effigy_pose && u.team != team))
                n.pad_model = std::uint16_t(InnateMarker::Mimic);
            else if (u.world_object == Innate::SunDisc) n.pad_model = std::uint16_t(InnateMarker::Guard);
            else if (u.world_object == Innate::IceThrall) n.pad_model = std::uint16_t(InnateMarker::Spirit);
            else if (u.innate() == Innate::Arsenal && u.casting && u.cast.slot == std::uint8_t(Slot::Q))
                n.pad_model = std::uint16_t(kWeaponCast | (1 + int(u.arsenal.main)));
        }
        n.sight = std::uint16_t(u.st.has(StatusKind::Blind) ? u.sight * (100 - u.st.value(StatusKind::Blind)) / 100 : u.sight);
        n.hp = u.hp;
        n.hp_max = u.kind == UnitKind::Champion ? u.stats.health.total() : u.stats.health.total();
        n.res = u.res;  // resource bars are visible for everyone (like mana in LoL)
        n.res_max = u.res_max;
        n.level = std::uint16_t(u.level);
        std::uint64_t sb = status_bits(u.st);
        if (u.kind == UnitKind::Champion && W.lol_silenced(u))
            sb |= std::uint64_t(1) << int(StatusKind::Silence);
        n.status = std::uint32_t(sb), n.status_hi = std::uint16_t(sb >> 32), n.status_top = std::uint16_t(sb >> 48);
        const bool showing_copy = !u.cast.combo && u.cast.slot == std::uint8_t(Slot::R) &&
                                  u.delivery(u.cast.slot) != u.skill[u.cast.slot];
        const auto motion_key = showing_copy ? u.last_basic : u.cast.slot;
        n.casting = u.casting ? std::uint8_t(motion_key + 1) : 0;
        for (std::uint8_t k = 1; k < std::size(kMobNames); ++k)
            if (u.name == kMobNames[k]) n.name_id = k;
        n.shield = 0;
        for (int k = 0; k < u.st.size(); ++k)
            if (u.st[k].kind == StatusKind::Shield) n.shield += u.st[k].value / 100;
        n.shield_sub = u.shield_sub;
        n.riding = u.riding;
        n.atk = std::int16_t(std::min(32'000, u.stats.attack.total() / 100));
        n.def = std::int16_t(std::min(32'000, u.stats.defence.total() / 100));
        n.edef = std::int16_t(std::min(32'000, u.stats.elemental_defence.total() / 100));
        n.range = std::int16_t(std::min(32'000, u.attack_range));
        n.cc_kind = 255;  // [U-193] the CC that lasts longest right now
        std::int64_t cc_left = 0;
        for (int k = 0; k < u.st.size(); ++k)
            if (is_cc(u.st[k].kind) && u.st[k].until_ms - W.now_ms > cc_left) {
                cc_left = u.st[k].until_ms - W.now_ms;
                n.cc_kind = std::uint8_t(u.st[k].kind);
            }
        n.cc_left_cs = std::uint16_t(std::min<std::int64_t>(65'000, cc_left / 10));
        n.emote = u.emote;
        // [U-486] which animation fits: stage, form, dash. [U-508] while casting: the cast being cast = the casts used so far
        // (u.cast_stage is only set when a cast finishes), unless the window of the last one ran out
        n.cast_stage = 0;
        if (!u.casting && u.alive && u.kind == UnitKind::Champion && !ghost) {
            std::int64_t last = -1;
            for (std::size_t i = std::size_t(Slot::Q); i <= std::size_t(Slot::R); ++i) {
                const auto at = u.ab[i].last_cast_ms;
                if (!newer_action(at, last, i == u.cast.slot)) continue;
                last = at;
                n.cast_stage = std::uint8_t(kLastAction | i);
            }
            // Only a home recall has a negative teleport target. Keep the
            // old recall representation so older recordings still play.
            if (u.st.has(StatusKind::Channel) && (u.order.kind != OrderKind::Recall || u.tp_x >= 0))
                n.cast_stage = kOtherChannel;
            if (last >= 0 && W.now_ms - last < InstantCast::window_ms && !u.st.has(StatusKind::Channel) &&
                !u.cast.combo && n.cast_stage == (kLastAction | u.cast.slot) &&
                u.cast.slot < u.skill.size() && u.skill[u.cast.slot]) {
                // Reuse idle width only on the allied, actual champion.
                if (u.team == team && !u.clone && n.champ == u.champ && u.audio_release_ms == last)
                    n.cast_width = std::int16_t(-int(u.audio_source));
                // cast_stage was recorded before the final recast reset its counter.
                const auto* skill = u.skill[u.cast.slot];
                const bool staged = skill->casts > 1 || (skill->snapback_ms && u.cast_stage);
                const int stage = showing_copy ? kCopiedLook : staged ? int(u.cast_stage) + 1 : 0;
                if (W.cast_time(u, Slot(u.cast.slot)) == 0)
                    n.cast_ms = InstantCast::pack(W.now_ms - last, stage);
                else n.cast_ms = InstantCast::finished(W.now_ms - last, stage);
            }
            if (showing_copy && n.cast_stage == (kLastAction | u.cast.slot))
                n.cast_stage = std::uint8_t(kLastAction | motion_key);
            // Only signal a boosted gait to viewers already seeing the unit.
            if (W.homeguard_pct(u) > 0) n.cast_ms |= kHomeguard;
            const auto base = u.stats.move_speed.base;
            if (base > 0 && std::int64_t(W.move_speed_sub(u)) * W.cfg.tick_hz * 100 >= std::int64_t(base) * kSub * 120 / 100)
                n.cast_ms |= kFastRun;
        }
        if (u.casting && u.cast.slot < u.ab.size())
            if (const auto& mc = u.ab[u.cast.slot].mc; mc.casts_used > 0 && W.now_ms <= mc.window_end_ms) n.cast_stage = std::uint8_t(std::min<int>(mc.casts_used, 127));
        if (u.casting && u.cast.slot < u.skill.size() && u.skill[u.cast.slot] && u.skill[u.cast.slot]->casts > 1)  // [U-763] any key's skill (a Q
            n.cast_stage |= kCastMulti;                                                                                // option, a form's …)
        if (u.casting && u.cast.slot < u.skill.size() && u.skill[u.cast.slot]) {  // [U-726] the size and time of the cast being cast
            ResolvedAbility r = W.resolved(u, Slot(u.cast.slot));
            // u.cast_stage is the last completed swing. The preview needs the
            // upcoming stage, including its own range, width and blast radius.
            const auto& skill = *u.skill[motion_key];
            const auto stage = std::size_t(n.cast_stage & ~kCastMulti);
            W.cast_sized(u, skill, stage, r);
            if (skill.beam_length > 0) r.range = skill.beam_length;
            const auto* part = cast_stage_of(skill, stage);
            const auto geo = part && part->geo != Geo::Auto ? part->geo : skill.geo;
            if ((part ? part->kind : skill.kind) == SkillKind::Burst && geo == Geo::Circle && !skill.trap_ms) {
                // A point blast may land short of its maximum range.
                r.range = std::min<std::int64_t>(r.range, isqrt(dist2(u.ux(), u.uy(), u.cast.x, u.cast.y)));
            }
            n.cast_range = std::int16_t(std::clamp<std::int64_t>(r.range, 0, 32'000)), n.cast_width = std::int16_t(std::clamp<std::int64_t>(r.width, 0, 32'000));
            n.cast_radius = std::int16_t(std::clamp<std::int64_t>(r.radius, 0, 32'000)), n.cast_ms = std::uint16_t(std::clamp<std::int64_t>(W.cast_time(u, Slot(u.cast.slot)), 0, 60'000));
        }
        const auto dash = std::ranges::find(dashers, u.id, &Dasher::owner);
        n.anim_flags = std::uint8_t((u.transform_until > W.now_ms || u.form_on ? 1 : 0) | (dash != dashers.end() ? 2 : 0) |
                                    (u.st.has(StatusKind::Haste) ? 4 : 0) | (u.emp_hits && u.emp_until > W.now_ms ? u.emp_def && u.emp_def->drop_ms > 0 ? 32 : 8 : 0) |
                                    (u.duelist_era() && (u.duel.sweep_until > W.now_ms ||
                                     (u.windup_end_ms > W.now_ms && (u.duelist_era() < 813 ? u.duel.hits == 2 : u.proc_ready_ms <= W.now_ms))) ? 8 : 0) |
                                    ((u.esk_n && u.esk_until > W.now_ms) || (u.champ >= 0 && champions()[std::size_t(u.champ)].own.at_full == 1 && u.res_max > 0 && u.res >= u.res_max) ? 16 : 0)  // 16 skills,
                                    // 32 = they are held things (thrown up by the hits)
                                    | (u.magic_until > W.now_ms ? 64 : 0)  // [U-396] 64 = a magic stance is on (its skills / autos are magic)
                                    | (u.project_until > W.now_ms ? 128 : 0));  // [avl-b2] [U-719] E1 128 = a projected spirit (its body sits elsewhere)
        if (!u.casting && u.alive && u.kind == UnitKind::Champion && !ghost)
            n.cast_range = motion_source(n, u.skill, dash != dashers.end() ? dash->source : nullptr,
                                         u.emp_hits && u.emp_until > W.now_ms ? u.emp_def : nullptr);
        if (u.kind == UnitKind::Minion && u.order.kind == OrderKind::Attack) n.target = u.order.target;  // [U-232]
        {  // [sec-vision] [U-688] what this team may know of its hiding, its ward, its sweeper
            // (the foes: every team but mine, not "the other one of two")
            if (u.camo_until > W.now_ms && !u.st.has(StatusKind::Invisible) && u.team == team) n.vis |= kVisCamo, n.camo_r = std::int16_t(std::min(u.camo_r, 32'000));
            if (u.team == team && W.stealthed(u) && u.kind == UnitKind::Champion) {
                const std::int64_t r = u.camo_until > W.now_ms && !u.st.has(StatusKind::Invisible) ? u.camo_r : 0;
                for (const Unit& o : W.units)
                    if (o.alive && o.team != team && o.team != Team::Neutral && o.kind == UnitKind::Champion) {
                        const std::int64_t d2 = dist2(o.ux(), o.uy(), u.ux(), u.uy());
                        if (r > 0 && d2 <= r * r) n.vis |= kVisSpotted;
                        else if (d2 <= (r + kCamoNearCue) * (r + kCamoNearCue)) n.vis |= kVisNear;
                    }
                for (int t = 0; t < W.modes.teams; ++t)
                    if (team_of_index(t) != team && W.visible_to(team_of_index(t), u)) {
                        n.vis |= kVisExposed;
                        break;
                    }
            }
            if (u.disabled_until > W.now_ms) n.vis |= kVisDisabled;
            if (u.arm_until > W.now_ms) n.vis |= kVisArming;
            if (u.ward_id) n.ward = u.ward_id, n.ward_left_s = std::uint16_t(std::clamp<std::int64_t>((u.expire_ms - W.now_ms + 999) / 1'000, 0, 0xffff));
            // No cues across fog, enemy, decoy or disguise boundaries.
            if (!ghost && u.team == team && u.alive && !u.ward_id && !u.clone &&
                u.kind == UnitKind::Champion && n.champ == u.champ && u.champ >= 0)
                n.ward_left_s = ExtraCues::encode(u.extra_cue_ms, W.now_ms);
            if (u.sweep_until > W.now_ms) n.sweep_r = std::int16_t(std::min(u.tsight, 32'000));
            if (ghost) {  // only where it is: no numbers, no name, nothing to click (the client keeps it apart)
                n.vis = ghost == 1 ? kVisShimmer : kVisObscured;
                n.hp = n.hp_max = n.res = n.res_max = 0, n.level = 0, n.status = 0, n.status_hi = n.status_top = 0, n.shield = 0;
                n.atk = n.def = n.edef = n.range = 0, n.cc_kind = 255, n.cc_left_cs = 0, n.casting = 0, n.emote = 255, n.target = 0;
                n.cast_range = n.cast_width = n.cast_radius = 0, n.cast_ms = 0;  // [U-726]
            }
        }
        us.push_back(n);
    }
    // [U-572] the units, the scoreboard and my panel go as changes against the last snapshot the client got
    const Player::SentUnits* base = nullptr;
    if (p.acked)
        for (const auto& s : p.sent)
            if (s.tick == p.acked) base = &s;
    std::vector<std::uint8_t> pk;
    if (fresh) std::ranges::sort(us, {}, &NetUnit::id);
    // Team cache is immutable from here on. Personal marks follow visibility
    // filtering and are also stored in this recipient's acknowledged history.
    std::vector<NetUnit> marked;
    const auto innate = me->innate();
    if (!p.spectator && (innate == Innate::SunDisc || innate == Innate::Grove || innate == Innate::Arsenal)) {
        for (std::size_t i = 0; i < us.size(); ++i) {
            const auto& n = us[i];
            if (n.vis & (kVisObscured | kVisShimmer)) continue;
            if (innate == Innate::SunDisc && (n.alive || n.kind != std::uint8_t(UnitKind::Turret))) continue;
            if (innate == Innate::Grove && (!n.alive || n.kind != std::uint8_t(UnitKind::Monster))) continue;
            if (innate == Innate::Arsenal && (!n.alive || n.team == std::uint8_t(team))) continue;
            const auto* actor = W.find(n.id);
            if (!actor) continue;
            auto tag = n.pad_model;
            if (innate == Innate::SunDisc && W.sun_disc_site(*me, *actor)) tag = std::uint16_t(InnateMarker::Ruin);
            if (innate == Innate::Grove && actor->grove_owner == me->id)
                tag = std::uint16_t(actor->grove_ready_ms > W.now_ms ? InnateMarker::Grove : InnateMarker::Ripe);
            if (innate == Innate::Arsenal)
                tag = weapon_tags(tag, actor->rifle_owner == me->id && actor->rifle_until > W.now_ms,
                                  actor->gravity_owner == me->id && actor->gravity_until > W.now_ms);
            if (tag == n.pad_model) continue;
            if (marked.empty()) marked = us;
            marked[i].pad_model = tag;
        }
    }
    const auto& personal_units = marked.empty() ? us : marked;
    {
        w.put<std::uint64_t>(base ? base->tick : 0);
        w.put<std::uint16_t>(std::uint16_t(us.size()));
        std::size_t bi = 0;
        std::uint32_t prev = 0;
        for (const NetUnit& n : personal_units) {
            if (!base) {
                w.put(n);
                continue;
            }
            while (bi < base->units.size() && base->units[bi].id < n.id) ++bi;
            w.var(n.id - prev), prev = n.id;  // [U-748] the ids go up: the step from the last one (1 byte, was 4)
            if (bi < base->units.size() && base->units[bi].id == n.id) {
                pk.clear();
                xor_pack(n, base->units[bi], pk);
                if (pk.empty()) {  // [U-748] the same as in the base: 1 byte
                    w.put<std::uint8_t>(2);
                    continue;
                }
                w.put<std::uint8_t>(1);
                w.put<std::uint8_t>(std::uint8_t(pk.size()));  // (at most 2 + 2 × size: below 255 for every record used here)
                w.bytes(pk);
            } else {
                w.put<std::uint8_t>(0);
                w.put(n);
            }
        }
    }
    sec();
    // effects in normal vision [U-141]
    std::vector<NetFx> fs;
    std::vector<NetFxPoly> fpolys;  // [U-510]
    for (const Effect& e : W.fx) {
        if (e.dead || !W.visible_to(team, e)) continue;
        if (e.visual_only && e.def && e.def->infection_ms && e.target) {
            const auto* carrier = W.find(e.target);
            if (!carrier || !W.visible_to(team, *carrier)) continue;
        }
        if (e.kind == FxKind::Steam && e.radius <= 1) continue;
        const NetFx n = net_fx(W, e);
        if (e.def && e.geo == std::uint8_t(Geo::Custom)) {  // [U-510]
            NetFxPoly fp{};
            fp.id = e.id, fp.n = e.def->npoly;
            for (std::size_t q = 0; q < e.def->npoly && q < std::size(fp.pts); ++q) fp.pts[q] = e.def->poly[q];
            fpolys.push_back(fp);
        }
        fs.push_back(n);
    }
    // Return indicators are cosmetic. Keep them out of the hit, block and collision lists.
    for (const ReturnPad& p : W.return_pads) {
        const Unit* owner = W.find(p.owner);
        if (!owner || !owner->alive || W.now_ms >= p.until_ms) continue;
        Effect indicator{};
        indicator.owner = p.owner;
        indicator.team = owner->team;
        indicator.id = indicator.seed = p.id;
        indicator.def = p.def;
        indicator.kind = FxKind::Field;
        indicator.geo = std::uint8_t(Geo::Circle);
        indicator.x = p.x;
        indicator.y = p.y;
        indicator.radius = indicator.base_radius = 100;
        indicator.stage = p.copied ? 6 : 5;
        indicator.born_ms = p.until_ms - p.def->snapback_ms;
        indicator.end_ms = p.until_ms;
        if (W.visible_to(team, indicator)) fs.push_back(net_fx(W, indicator));
    }
    w.put<std::uint16_t>(std::uint16_t(fs.size()));
    for (const NetFx& n : fs) w.put(n);
    w.put<std::uint16_t>(std::uint16_t(fpolys.size()));
    for (const NetFxPoly& n : fpolys) w.put(n);
    {  // [U-456] chains this team can see (either end visible)
        std::vector<NetTether> ts;
        for (const Tether& t : W.tethers) {
            const Unit* s = W.find(t.src);
            const Unit* d = W.find(t.dst);
            if (!s || !d || (!W.visible_to(team, *s) && !W.visible_to(team, *d))) continue;
            ts.push_back({s->ux(), s->uy(), t.to_anchor ? t.ax : d->ux(), t.to_anchor ? t.ay : d->uy(), t.ax, t.ay, std::int16_t(t.radius), std::uint8_t(s->team),
                          std::uint8_t(t.def ? t.def->sub : SubElement::Physical), std::int32_t(t.until_ms - W.now_ms),
                          t.def ? t.def->tether_ms : 1});
        }
        w.put<std::uint16_t>(std::uint16_t(ts.size()));
        for (const NetTether& n : ts) w.put(n);
    }
    sec();
    // lights: team-neutral layer, every team gets all [U-116][U-117] ([U-748] part 0: only what changed since the base; they
    // change at 16 Hz — [U-280] used to send them whole after each rebuild)
    {
        const std::size_t nl = std::min<std::size_t>(W.lights.size(), 4'000);
        sp[0].put<std::uint16_t>(std::uint16_t(nl));
        for (std::size_t i = 0; i < nl; ++i) sp[0].put(NetLight{W.lights[i].x, W.lights[i].y, std::int16_t(W.lights[i].radius), W.lights[i].strength, 0});
    }
    // new sense waves for my team (Wind only for its airbender) [U-141..U-143]
    std::vector<NetWave> ws;
    for (const WaveOut& v : W.waves)
        if (v.ms > p.waves_sent_ms && v.team == team && (v.only_for == 0 || v.only_for == p.unit))
            ws.push_back({std::uint8_t(v.w.kind), 0, std::int16_t(std::clamp(v.w.dx, -32'767, 32'767)),
                          std::int16_t(std::clamp(v.w.dy, -32'767, 32'767)), v.w.x, v.w.y, v.ms});
    p.waves_sent_ms = W.now_ms;
    w.put<std::uint16_t>(std::uint16_t(ws.size()));
    for (const NetWave& n : ws) w.put(n);
    // damage I can see (or did / took) → floating numbers [X-103]
    std::vector<NetHit> hs;
    // [U-738] a killing hit goes again for 0.25 s (a snapshot is unreliable: a lost one lost the death; the client takes each once)
    for (const HitEvent& h : W.hits) {
        if (h.ms <= p.hits_sent_ms && !((h.flags & kHitKill) && W.now_ms - h.ms <= 250)) continue;
        if (h.src != p.unit && h.dst != p.unit && !W.hit_seen(team, h)) continue;
        std::uint8_t source_slot = 0;
        if (h.ability && !h.is_auto && !(h.flags & (kHitDot | kHitMix))) {
            const auto* source = W.find(h.src);
            if (source && (source->team == team || W.visible_to(team,*source))) source_slot = h.ability;
        }
        hs.push_back({h.src, h.dst, h.amount, h.is_auto, h.sub, hit_detail(h.flags,h.popup,source_slot), h.ms});
    }
    p.hits_sent_ms = W.now_ms;
    w.put<std::uint16_t>(std::uint16_t(std::min<std::size_t>(hs.size(), 400)));
    for (std::size_t i = 0; i < std::min<std::size_t>(hs.size(), 400); ++i) w.put(hs[i]);
    sec();
    // [U-203] paths of my allied champions (only cells, max 8 points)
    std::vector<NetPath> ps;
    for (const Unit& u : W.units)
        if (u.alive && u.kind == UnitKind::Champion && u.team == team && u.path_i < u.path.size()) {
            NetPath np{};
            np.unit = u.id;
            for (std::size_t k = u.path_i; k < u.path.size() && np.n < 8; ++k, ++np.n) {
                np.pts[np.n][0] = u.path[k].first;
                np.pts[np.n][1] = u.path[k].second;
            }
            ps.push_back(np);
        }
    sp[1].put<std::uint8_t>(std::uint8_t(ps.size()));  // [U-748] part 1
    for (const NetPath& np : ps) sp[1].put(np);
    // [U-235] my team's falcons + ghosts of the reports being replayed now
    std::vector<NetFalcon> fl;
    std::vector<NetGhost> gh;
    for (const FalconRun& f : W.falcons) {
        if (f.team != team) continue;
        fl.push_back({f.x, f.y, f.state, {}});
        if (f.state != 3 || f.frames.empty()) continue;
        const std::int64_t t = W.now_ms - f.replay_from;
        const GhostFrame* best = &f.frames.front();
        for (const GhostFrame& fr : f.frames)
            if (fr.t <= t) best = &fr;
        for (const GhostUnit& g : best->units)
            if (gh.size() < 120) gh.push_back({g.id, g.champ, g.team, g.kind, g.x, g.y});
    }
    sp[1].put<std::uint8_t>(std::uint8_t(std::min<std::size_t>(fl.size(), 40)));
    for (std::size_t i = 0; i < std::min<std::size_t>(fl.size(), 40); ++i) sp[1].put(fl[i]);
    sp[1].put<std::uint8_t>(std::uint8_t(gh.size()));
    for (const NetGhost& g : gh) sp[1].put(g);
    // [U-241] clouds (everyone sees them); [U-603] then the marked ground my team has seen (kind Marked, pad = its element)
    {
        std::vector<NetCloud> cs;
        for (std::size_t i = 0; i < std::min<std::size_t>(W.clouds.size(), 400); ++i)
            cs.push_back(NetCloud{W.clouds[i].x, W.clouds[i].y, std::int16_t(W.clouds[i].radius), std::uint8_t(W.clouds[i].kind), 0});
        for (const GroundMark& g : W.ground_marks) {
            if (!((g.seen >> team_slot(team)) & 1) || cs.size() >= 500) continue;
            // A moving weak point must never track a hidden champion through fog.
            if (g.on) {
                const auto* target = W.find(g.on);
                if (!target || !W.visible_to(team, *target)) continue;
            }
            const auto style = std::uint8_t(std::uint8_t(g.sub) | (g.on ? 0x80 : 0));
            cs.push_back(NetCloud{g.x, g.y, std::int16_t(g.radius), std::uint8_t(CloudKind::Marked), style});
        }
        sp[2].put<std::uint16_t>(std::uint16_t(cs.size()));  // [U-748] part 2
        for (const NetCloud& c : cs) sp[2].put(c);
    }
    // [U-288] damaged wall pieces the team can see (cracks on the client)
    {
        std::vector<NetWallHp> wh;
        const VisionMap& vm = W.vis(team);  // (a watcher: the team it watches, not its lobby team)
        for (const auto& [key, wc] : W.walls) {
            if (wc.hp >= wc.max || wh.size() >= 300) continue;
            const int x = int(key % kGridSize), y = int(key / kGridSize);
            if (!vm.cell(x, y)) continue;
            wh.push_back({std::int16_t(x), std::int16_t(y), std::uint8_t(std::clamp(wc.hp * 100 / std::max(1, wc.max), 1, 99)), 0});
        }
        // [U-487] the client reads: count + walls, THEN count + segments — written in that order (the counts used to come
        // first, then segments, then walls: with damaged walls and no segment in sight everything after was read
        // 2 bytes off → garbage items / scores / pings → the crash at ~6 min and screen glitches)
        sp[3].put<std::uint16_t>(std::uint16_t(wh.size()));  // [U-748] part 3 (the falling pieces below stay in the snapshot)
        for (const NetWallHp& n : wh) sp[3].put(n);
        // [U-443] the segments my team made, or that it sees (any of their cells)
        std::vector<NetWallSeg> sg;
        for (const auto& [id, s] : W.segs) {
            bool seen = s.team == team;
            for (std::size_t k = 0; !seen && k < s.cells.size(); ++k) seen = vm.cell(int(s.cells[k] % kGridSize), int(s.cells[k] / kGridSize));
            if (!seen || sg.size() >= 300 || s.until_ms + 1'000 < W.now_ms || s.cells.empty()) continue;
            if (W.grid.at(int(s.cells[0] % kGridSize), int(s.cells[0] / kGridSize)).wall() == Wall::None) continue;  // fallen
            sg.push_back({s.x, s.y, std::int16_t(s.along.x), std::int16_t(s.along.y), std::int16_t(kWallSegLen), s.thick, s.level, s.kind,
                          std::uint8_t(std::clamp(s.hp * 100 / std::max(1, s.max), 0, 100)), std::uint8_t(s.drawn)});
        }
        sp[3].put<std::uint16_t>(std::uint16_t(sg.size()));
        for (const NetWallSeg& n : sg) sp[3].put(n);
        std::vector<NetWallBreak> wb;  // [U-341] pieces that fell in the last second, where the team sees
        for (const WallBreak& b : W.wall_breaks)
            if (vm.cell(b.x, b.y) && wb.size() < 200) wb.push_back({b.x, b.y, b.dx, b.dy, b.kind, {}, b.ms});
        w.put<std::uint16_t>(std::uint16_t(wb.size()));
        for (const NetWallBreak& n : wb) w.put(n);
    }
    // [U-246] pings of my team (the last 5 s; the client shows each once)
    std::vector<NetPing> pg;
    for (const PingEvent& pe : W.pings)
        if (pe.team == team) pg.push_back({std::uint8_t(pe.kind), {}, pe.from, pe.x, pe.y, pe.ms});
    w.put<std::uint8_t>(std::uint8_t(std::min<std::size_t>(pg.size(), 60)));
    for (std::size_t i = 0; i < std::min<std::size_t>(pg.size(), 60); ++i) w.put(pg[i]);
    sec();
    // scoreboard (everyone, public info) ([U-748] built once per team and round)
    std::vector<NetScore>& sc = cache->scores;
    for (const Unit& u : fresh ? std::span<const Unit>(W.units) : std::span<const Unit>())
        if (u.kind == UnitKind::Champion) {
            NetScore s{};
            s.id = u.id;
            s.kills = std::uint16_t(u.kills);
            s.deaths = std::uint16_t(u.deaths);
            s.assists = std::uint16_t(u.assists);
            s.cs = std::uint16_t(u.cs);
            s.level = std::uint16_t(u.level);
            s.alive = u.alive;
            s.respawn_ms = u.alive ? 0 : std::int32_t(u.respawn_ms - W.now_ms);
            for (int i = 0; i < kItemSlots; ++i) s.items[i] = u.items[std::size_t(i)];
            for (int i = 0; i < kSkillSlots; ++i) {  // [U-289] nine skill slots
                s.rank[i] = u.ab[std::size_t(i)].rank;
                s.cd_left[i] = -1;
                if (u.skill[std::size_t(i)]) {
                    const ResolvedAbility ra = W.resolved(u, Slot(i));
                    s.cd_total[i] = std::int32_t(ra.cooldown_ms);
                    s.dmg[i] = std::int32_t(ra.damage);
                    if (u.team == team) s.cd_left[i] = std::int32_t(std::max<std::int64_t>(0, u.ab[std::size_t(i)].cd_end_ms - W.now_ms));
                }
            }
            s.attack = std::int16_t(u.stats.attack.total() / 100);
            s.ep = std::int16_t((league_combat() ? u.stats.ability_power : u.stats.elemental_power.total()) / 100);
            s.def = std::int16_t(u.stats.defence.total() / 100);
            s.edef = std::int16_t(u.stats.elemental_defence.total() / 100);
            s.ms = std::int16_t(u.stats.move_speed.total() / 100);
            s.as100x = std::int16_t(100'000 / std::max(1, W.attack_period_ms(u)));
            s.range = std::int16_t(u.attack_range);
            s.size = std::int16_t(W.size_pct(u));
            s.bounty = std::int16_t(u.bounty);  // [U-413]
            s.vscore = std::uint16_t(std::min<std::int64_t>(u.vision_ms / 6'000, 0xffff));  // [sec-vision] [U-688] (× 10)
            s.gold = p.spectator || u.team == team ? std::int32_t(u.stat_gold) : -1;  // [U-584]
            s.xp_pct = std::uint8_t(std::clamp<std::int64_t>((u.xp - total_xp_to(std::uint32_t(u.level))) * 100 / std::max<std::int64_t>(1, xp_to_next(std::uint32_t(u.level))), 0, 99));  // [U-585]
            sc.push_back(s);
        }
    w.put<std::uint8_t>(std::uint8_t(sc.size()));
    const bool score_delta = base && base->scores.size() == sc.size() &&
                             std::ranges::equal(sc, base->scores, {}, &NetScore::id, &NetScore::id);  // [U-572] the same champions: changes only
    w.put<std::uint8_t>(score_delta ? 1 : 0);
    for (std::size_t i = 0; i < sc.size(); ++i) {
        if (!score_delta) {
            w.put(sc[i]);
            continue;
        }
        pk.clear();
        xor_pack(sc[i], base->scores[i], pk);
        w.put<std::uint16_t>(std::uint16_t(pk.size()));
        w.bytes(pk);
    }
    sec();
    {  // [U-407] companions: of my team always, the others where my team sees
        std::vector<NetCompanion> cs;
        const VisionMap& vm = W.vis(team);
        for (const Companion& c : W.companions) {
            const Unit* o = W.find(c.owner);
            const bool mine = o && o->team == team;
            if (!mine && !vm.cell(c.x / kCellUnits, c.y / kCellUnits)) continue;
            if (cs.size() < 40) cs.push_back({c.owner, c.x, c.y, std::uint8_t(c.kind), std::uint8_t(c.carrying), {}});
        }
        for (const auto& owner : W.units) {
            if (owner.kind != UnitKind::Champion || !owner.alive || !owner.skill[0] ||
                !owner.skill[0]->companion_shot || !W.visible_to(team, owner) || cs.size() >= 40) continue;
            const auto* host = W.now_ms < owner.companion_until ? W.find(owner.companion_host) : nullptr;
            if (!host || !host->alive) host = &owner;
            if (!W.visible_to(team, *host)) continue;
            const auto dx = host->face.x || host->face.y ? -host->face.y : 0;
            const auto dy = host->face.x || host->face.y ? host->face.x : kOne;
            const auto attacking = std::ranges::any_of(W.fx, [&](const Effect& shot) {
                return !shot.dead && shot.owner == owner.id && shot.def == owner.skill[0] && shot.kind == FxKind::Bolt;
            });
            cs.push_back({owner.id | kCompanionSource, host->ux()+(dx*40-dy*92)/kOne, host->uy()+(dy*40+dx*92)/kOne,
                          kSkillCompanion, 0, {std::uint8_t(attacking), 0}});
        }
        sp[4].put<std::uint8_t>(std::uint8_t(cs.size()));  // [U-748] part 4
        for (const NetCompanion& c : cs) sp[4].put(c);
    }
    {  // [U-365] camp timers
        std::vector<NetCamp> cp;
        for (const Unit& u : W.units)
            if ((u.kind == UnitKind::Monster || u.kind == UnitKind::Boss) && cp.size() < 250 && (u.alive || W.respawn_at(u) >= 0)) {  // ([U-695] waiting: no timer)
                // [U-695] Smite-like (OB8 [S2MAP]): a camp's respawn timer only for a team that saw it cleared (the other sees nothing there)
                if (!u.alive && u.smite_camp && allows(Mech::SmiteCamps) && team != Team::Neutral && !((u.death_seen >> team_slot(team)) & 1)) continue;
                // [U-689] [sec-epic] an objective: its kind, bounties, when it leaves ([U-750] shown while Tab is held); gone for good / not placed yet: none
                if (u.obj && (u.team != Team::Neutral || (!u.alive && u.respawn_ms <= 0) || (u.obj == 1 + int(ObjKind::Atakhan) && W.obj_.atakhan_side == 255))) continue;
                NetCamp c{std::int16_t(u.home_x / kSub / kCellUnits), std::int16_t(u.home_y / kSub / kCellUnits), World::mob_name_id(u),
                          std::uint8_t(u.obj ? 1 + u.obj : u.kind == UnitKind::Boss),
                          std::uint16_t(u.alive ? 0 : std::clamp<std::int64_t>((W.respawn_at(u) - W.now_ms + 999) / 1000, 1, 65'000)), u.obj_form, 0, 0};
                if (u.obj) {
                    const ObjKind ok = ObjKind(u.obj - 1);
                    // This form is a combat tell. Its public timer must not reveal a fight in fog.
                    if (ok == ObjKind::Vilemaw && c.form) {
                        if (!u.alive || !W.visible_to(team, u)) c.form = 0;
                        else {
                            // This objective never uses the departure countdown.
                            // Encode the actual warning radius and phase for its animation.
                            const auto duration = std::max<std::int64_t>(1, W.ek(EpicKey::VilemawWebWindup));
                            const auto left = std::clamp<std::int64_t>(u.obj_next_ms - W.now_ms, 0, duration);
                            c.form = std::uint8_t(255 - left * 254 / duration);
                            c.extra_s = std::uint16_t(W.ek(EpicKey::VilemawPitRange));
                        }
                    }
                    c.flags = kCampObjective | (W.obj_bounty(Team::FireNation, ok) ? kCampBountyFire : 0) | (W.obj_bounty(Team::EarthNation, ok) ? kCampBountyEarth : 0);
                    const std::int64_t leaves = ok == ObjKind::Grubs ? W.ek(EpicKey::GrubsDespawn) : ok == ObjKind::Herald ? W.ek(EpicKey::HeraldDespawn) : 0;
                    if (u.alive && leaves > W.now_ms) c.flags |= kCampLeaves, c.extra_s = std::uint16_t(std::min<std::int64_t>(65'000, (leaves - W.now_ms) / 1000));
                    if (!u.alive && u.respawn_ms - W.now_ms <= 30'000) c.flags |= kCampComing;
                } else if (u.kind == UnitKind::Boss) {
                    c.flags = kCampBig;  // [U-750] Tab lists every big monster's timer
                } else if (u.mob >= 0 && std::size_t(u.mob) < kMonsters.size()) {
                    const MonsterDef& md = kMonsters[std::size_t(u.mob)];
                    if (md.size >= MonsterSize::Great || md.buff != JungleBuff::None || md.team_reward != TeamReward::None) c.flags = kCampBig;
                }
                cp.push_back(c);
            }
        sp[4].put<std::uint8_t>(std::uint8_t(cp.size()));
        for (const NetCamp& c : cp) sp[4].put(c);
        // [U-689] [sec-epic] the objectives' public state (like League's timers and Tab: everybody sees it)
        NetObjectives o{};
        const World::ObjState& S = W.obj_;
        o.on = S.on, o.next_drake = S.elder_phase ? 255 : S.next_kind, o.rift = S.rift, o.soul_team = 255, o.soul = 255;
        o.baron_form = S.baron_form, o.atakhan_form = S.atakhan_form, o.atakhan_side = S.atakhan_side;
        for (int t = 0; t < 2; ++t) {
            const World::ObjTeam& T = S.team[std::size_t(t)];
            for (int k = 0; k < 6; ++k) o.drakes[t][k] = T.drakes[std::size_t(k)];
            if (T.soul != kNoKind) o.soul_team = std::uint8_t(t), o.soul = T.soul;
            o.drake_total[t] = T.drake_total, o.grubs[t] = T.grubs, o.heralds[t] = T.heralds, o.barons[t] = T.barons, o.elders[t] = T.elders;
            o.crown[t] = T.crown, o.hunger[t] = T.hunger, o.bounty[t] = T.bounty, o.petals[t] = std::int16_t(std::min(T.petals, 30'000));
            for (int k = 0; k < 5; ++k)
                o.bounty_gold[t][k] = std::uint16_t(W.obj_bounty(Team(t), std::array{ObjKind::Drake, ObjKind::Elder, ObjKind::Baron, ObjKind::Herald, ObjKind::Grubs}[std::size_t(k)]));
            for (const Unit& c : W.units)
                if (c.kind == UnitKind::Champion && int(c.team) == t && c.alive) {
                    o.baron_left_s[t] = std::max<std::uint16_t>(o.baron_left_s[t], std::uint16_t(std::clamp<std::int64_t>((c.baron_until - W.now_ms) / 1000, 0, 65'000)));
                    o.elder_left_s[t] = std::max<std::uint16_t>(o.elder_left_s[t], std::uint16_t(std::clamp<std::int64_t>((c.elder_until - W.now_ms) / 1000, 0, 65'000)));
                }
            o.aspect_left_s[t] = std::uint16_t(std::clamp<std::int64_t>((T.aspect_until - W.now_ms) / 1000, 0, 65'000));
        }
        o.slayer = std::uint8_t(W.ek(EpicKey::DrakeSlayer)), o.pool = std::uint8_t(W.ek(EpicKey::DrakePool)), o.soul_at = std::uint8_t(W.ek(EpicKey::DrakeSoulAt));
        for (std::size_t e = 0; e < epic_eras().size(); ++e)
            if (W.epic().era == epic_eras()[e].id) o.era = std::uint8_t(e);
        sp[4].put(o);
    }
    // me
    NetMe m{};
    m.unit = me->id;
    m.gold = me->gold;
    m.skill_points = me->skill_points;
    m.xp = me->xp;
    m.xp_this = me->xp - total_xp_to(std::uint32_t(me->level));
    m.xp_next = xp_to_next(std::uint32_t(me->level));
    for (int i = 0; i < kSkillSlots; ++i) {
        const AbilityRt& a = me->ab[std::size_t(i)];
        m.rank[i] = a.rank;
        m.cd_left_ms[i] = std::int32_t(std::max<std::int64_t>(0, a.cd_end_ms - W.now_ms));
        m.cd_total_ms[i] = me->skill[std::size_t(i)] ? std::int32_t(W.resolved(*me, Slot(i)).cooldown_ms) : 0;
        if (m.cd_left_ms[i]>0 && me->skill[i] && me->skill[i]->summoner==std::uint8_t(Summoner::Flash) &&
            rune_page::has(me->loadout.league,8306)) {
            const auto ready=std::max(me->inspiration_state.flash_ready,me->inspiration_state.flash_end);
            m.cd_left_ms[i]=std::min(m.cd_left_ms[i],int(std::max<std::int64_t>(0,ready-W.now_ms)));
            m.cd_total_ms[i]=20'000;
        }
        m.recast[i] = a.mc.casts_used;
        if (const SkillDef* md = me->skill[std::size_t(i)]; md && md->casts > 1 && a.mc.casts_used > 0 && a.mc.casts_used < md->casts &&
                                                             W.now_ms <= a.mc.window_end_ms) {  // [U-458] the next cast is open:
            m.recast_left_ms[i] = std::int32_t(a.mc.window_end_ms - W.now_ms);                   // its window, no cooldown sweep
            m.recast_total_ms[i] = md->recast_ms;
            m.cd_left_ms[i] = 0;
        } else if (md && md->casts > 1 && a.mc.casts_used > 0 && W.now_ms > a.mc.window_end_ms) {
            m.recast[i] = 0;  // (the window ran out: the skill now only waits for its cooldown)
        }
        if (const auto* md = me->skill[i]; md && md->volley_rounds && md->volley_cancel_ms) {
            if (const auto* v = W.active_volley(*me, *md)) {
                m.recast[i] = 1;
                m.recast_left_ms[i] = std::int32_t(v->end - W.now_ms);
                m.recast_total_ms[i] = std::int32_t(v->end - v->start);
                m.cd_left_ms[i] = std::int32_t(std::max<std::int64_t>(0, v->start + md->volley_cancel_ms - W.now_ms));
            }
        }
        if (const SkillDef* d = me->skill[i]; d && d->recovery_field) {
            if (const auto* field = W.active_recovery(*me,*d); field && !field->discharge && W.now_ms < field->end_ms) {
                m.recast[i] = 1;
                m.recast_left_ms[i] = std::int32_t(field->end_ms-W.now_ms);
                m.recast_total_ms[i] = std::int32_t(field->end_ms-field->arm_ms);
                m.cd_left_ms[i] = std::int32_t(std::max<std::int64_t>(0,field->arm_ms+500-W.now_ms));
            }
        }
        if (i == 0 && me->skill[0] && me->skill[0]->proc && me->skill[0]->proc_cd_ms > 0) {  // [U-457] the passive's own cooldown
            m.cd_left_ms[0] = std::int32_t(std::max<std::int64_t>(0, me->proc_ready_ms - W.now_ms));
            m.cd_total_ms[0] = me->skill[0]->proc_cd_ms;
        }
        {  // [U-433]
            const SkillDef* cd = me->skill[std::size_t(i)];
            const int stock = cd ? skill_charges(*cd,a.rank) : 0;
            m.charges[i] = stock ? std::uint8_t(std::max(0,stock-a.charges_used)) : 255;
            m.charge_total_ms[i] = cd ? W.duel_recharge(*me, std::size_t(i), *cd) : 0;
            m.charge_left_ms[i] = cd && cd->charges && a.charges_used > 0 ? std::int32_t(std::max<std::int64_t>(0, a.charge_next_ms - W.now_ms)) : 0;
            if (cd && cd->charges && cd->charge_ms == 0 && a.charges_used >= stock) m.cd_left_ms[i] = 0, m.charge_left_ms[i] = 0;  // [U-614] it waits for charge_on, not for time
        }
        if (me->skill[std::size_t(i)]) {
            const ResolvedAbility ra = W.resolved(*me, Slot(i));
            m.s_range[i] = std::int32_t(ra.range);
            m.s_width[i] = std::int32_t(ra.width);
            m.s_radius[i] = std::int32_t(ra.radius);
            m.s_cost[i] = std::int32_t(ra.cost);
            m.s_dmg[i] = std::int32_t(ra.damage);
            m.s_cast_ms[i] = std::int32_t(ra.cast_time_ms);
            m.s_speed[i] = std::int32_t(ra.speed);
            m.s_length[i] = std::int32_t(ra.length);
            if (const auto* decoy = W.directed_decoy(*me, *me->skill[std::size_t(i)])) {
                m.recast[i] = 1;
                m.recast_total_ms[i] = decoy->summon_def->summon_ms;
                m.recast_left_ms[i] = int(decoy->expire_ms - W.now_ms);
                m.cd_left_ms[i] = m.s_cost[i] = m.s_cast_ms[i] = 0;
            }
            if (const auto* pad = W.return_pad(*me, Slot(i)); pad && pad->ready_ms) {
                m.recast[i] = 1;
                m.recast_total_ms[i] = pad->def->snapback_ms;
                m.recast_left_ms[i] = int(pad->until_ms - W.now_ms);
                m.cd_left_ms[i] = int(std::max<std::int64_t>(0, pad->ready_ms - W.now_ms));
                m.s_range[i] = m.s_width[i] = m.s_radius[i] = m.s_length[i] = 0;
                m.s_cost[i] = m.s_cast_ms[i] = m.s_dmg[i] = m.s_speed[i] = 0;
            }
        }
    }
    m.res = me->res;
    m.res_max = me->res_max;
    m.auto_attack = me->auto_attack;
    m.blade_edge = std::uint8_t(me->blade.edge);  // formerly padding, only sent to the controlling player
    m.own_comet = me->own_comet_until > W.now_ms ? me->own_comet_pct : 0;  // [avl-b4] [U-719] E9
    m.loadout = me->loadout;
    m.keystone_impact = std::int32_t(std::min<std::int64_t>(me->stat_keystone, 2'000'000'000));
    m.ep_raw = me->stats.elemental_power.total();
    m.attack_raw = me->stats.attack.total();
    m.bonus_attack_raw = me->stats.attack.bonus;
    m.cast_speed = me->stats.cast_speed;
    if (me->champ >= 0) {
        const SkyBoost sb = sky_boost(champions()[std::size_t(me->champ)].element, W.sky);
        m.power_pct = sb.power_pm();  // [U-370] sent in per-mille (the moon adds 0.5 % steps)
        m.jbuff = me->jbuff_until > W.now_ms ? me->jbuff : 0;  // [U-366]
        m.jbuff_ms = std::int32_t(std::max<std::int64_t>(0, me->jbuff_until - W.now_ms));
        m.water = me->water, m.water_max = me->water_max;  // [U-339]
        m.lion_stacks[0] = std::int16_t(W.lion_stacks[0]), m.lion_stacks[1] = std::int16_t(W.lion_stacks[1]);
        m.size_pct = sb.size_pct;
    }
    for (int k = 0; k < me->st.size() && m.nstatus < 20; ++k) {
        const Status& st = me->st[k];
        m.status[m.nstatus++] = {std::uint8_t(st.kind), 0, std::int16_t(std::clamp(st.value / (st.kind == StatusKind::Shield || is_dot(st.kind) ? 100 : 1), -32'000, 32'000)),
                                 std::int32_t(std::max<std::int64_t>(0, st.until_ms - W.now_ms))};
    }
    // [U-255] keystone / item / ability buffs that are not statuses
    auto extra = [&](ModKind k, std::int64_t until, std::int32_t value = 0) {
        if (until > W.now_ms && m.nstatus < 20)
            m.status[m.nstatus++] = {std::uint8_t(kModWireBase + std::uint8_t(k)), 0, std::int16_t(std::clamp(value, -32'000, 32'000)),
                                     std::int32_t(std::min<std::int64_t>(until - W.now_ms, 2'000'000'000))};
    };
    if (me->surge_count > 0) extra(ModKind::SurgeStacks, me->surge_ms + 3'000, me->surge_count);
    extra(ModKind::StoneheartCd, me->stoneheart_ready_ms);
    extra(ModKind::ChiRush, me->chirush_until);
    extra(ModKind::Lotus, me->lotus_until);
    extra(ModKind::Flask, me->flask_until);
    extra(ModKind::Untargetable, me->untargetable_until);
    extra(ModKind::WindSense, me->wind_sense_until);
    extra(ModKind::Bigger, me->tmp_size_until, me->tmp_size / 100);
    extra(ModKind::SkillStolen, me->stolen_until, me->stolen_slot);
    extra(ModKind::AvatarState, me->avatar_until);
    extra(ModKind::MagicStance, me->magic_until, me->magic_sub);
    for (const Unit::TimedStat& t : me->tstats) extra(t.value > 0 ? ModKind::StatUp : ModKind::StatDown, t.until, int(t.key));  // [U-614]
    if (me->champ >= 0 && champions()[std::size_t(me->champ)].modes > 1)  // [U-614] the autoattack mode, its ammo
        extra(ModKind::AutoMode, me->auto_mode_until ? me->auto_mode_until : W.now_ms + 1'000'000, me->auto_mode + 1);
    if (const AutoAttackDef& am = W.auto_def(*me); am.ammo > 0) extra(ModKind::Ammo, W.now_ms + 1'000'000, me->auto_ammo < 0 ? am.ammo : me->auto_ammo);
    if (const SkillDef* pp = me->skill[std::size_t(Slot::P)]; pp && pp->proc_every > 1 && me->hit_count > 0)
        extra(ModKind::HitCount, pp->proc_window_ms > 0 ? me->hit_count_ms + pp->proc_window_ms : W.now_ms + 1'000'000, me->hit_count);
    if (me->emp_hits) extra(ModKind::Empowered, me->emp_until, me->emp_hits);
    if (me->esk_n) extra(ModKind::SkillEmpowered, me->esk_until, me->esk_n);
    extra(ModKind::Overheated, me->overheat_until);
    if (me->champ >= 0)
        if (const ChampionDef::OwnResource& o = champions()[std::size_t(me->champ)].own;
            o.high_pct && me->res_max > 0 && me->overheat_until <= W.now_ms && std::int64_t(me->res) * 100 >= std::int64_t(me->res_max) * o.high_from)
            extra(ModKind::DangerZone, W.now_ms + 1'000'000, o.high_pct);
    if (me->champ >= 0 && champions()[std::size_t(me->champ)].own.at_full == 1 && me->res_max > 0 && me->res >= me->res_max)
        extra(ModKind::SkillEmpowered, W.now_ms + 1'000'000, 1);  // a full own bar: the next skill
    // [U-614] worker dota: a stolen skill (on which key; which skill: NetMe::lent), picking one, spell immunity, attached, an extra
    // life, Smite CC immunity
    if (me->steal_slot) extra(ModKind::StolenSkill, me->steal_until ? me->steal_until : W.now_ms + 1'000'000, me->steal_slot);
    extra(ModKind::StealPick, me->steal_pick_until);
    extra(ModKind::SpellImmune, me->immune_until);
    if (me->attached_to) extra(ModKind::Attached, me->attach_until ? me->attach_until : W.now_ms + 1'000'000);
    extra(ModKind::ExtraLife, me->aegis_until);
    extra(ModKind::CcImmune, me->cc_immune_until);
    if (me->cycle_def && me->cycle_from > 0)  // [U-614] League section: cards, style, grit, borrowed skills, disguise, saved
        extra(ModKind::Card, me->cycle_from + 6'000,
              me->card ? 10 + me->card : int((W.now_ms - me->cycle_from) / std::max(100, me->cycle_def->cycle_ms) % 3 + 1));
    if (me->style) extra(ModKind::Style, W.now_ms + 1'000'000, me->style);
    if (me->grit > 0) extra(ModKind::Grit, W.now_ms + 1'000'000, me->grit / 100);
    for (std::size_t sl = 0; sl < me->lent.size(); ++sl)
        if (me->lent[sl].on) extra(ModKind::Borrowed, me->lent[sl].until, int(sl));
    if (me->look_champ >= 0 && !me->look_all) extra(ModKind::Disguised, me->look_until);
    extra(ModKind::Saved, me->drain_until);
    if (W.obj_.on && me->team != Team::Neutral) {  // [U-689] [sec-epic] the objectives' buffs (no timer: shown while they hold)
        const World::ObjTeam& T = W.obj_.team[std::size_t(me->team) & 1];
        const std::int64_t always = W.now_ms + 1'000'000;
        if (T.drake_total) extra(ModKind::DrakeSlayer, always, T.drake_total);
        if (T.soul != kNoKind) extra(ModKind::DrakeSoul, always, T.soul);
        extra(ModKind::GloomHand, me->baron_until, me->baron_ad);
        extra(ModKind::DragonAspect, std::max(me->elder_until, T.aspect_until));
        if (T.grubs) extra(ModKind::TouchOfGloom, always, T.grubs);
        if (T.hunger) extra(ModKind::HungerOfGloom, always);
        if (T.petals) extra(ModKind::CrimsonPetals, always, T.petals);
        extra(ModKind::SpiritEye, me->eye_until);
        if (W.obj_recall_pct(*me) < 100) extra(ModKind::EmpoweredRecall, me->baron_until > W.now_ms ? me->baron_until : always);
        extra(ModKind::BorrowedLife, me->life_until);
        extra(ModKind::HeraldBuff, me->doom_until, me->doom_stacks);
        if (me->cinders) extra(ModKind::Cinders, always, me->cinders);
        // The mode can replace the team aura with a personal Crest.
        // Dead-at-kill teammates did not receive it, and extensions are individual.
        if (W.ek(EpicKey::VilemawAura)) extra(ModKind::MothersWrath, T.wrath_until);
        else if (mode_on(MB::Boss) && W.ek(EpicKey::VilemawOn))
            extra(ModKind::MothersWrath, me->crest_until);
    }
    for (const auto& [id, until] : me->sbuffs) extra(ModKind::SmiteBuff, until, id);  // [U-690] (sec-smite)
    if (me->burden) extra(ModKind::Burden, me->burden_until, me->burden_kind * 100 + me->burden);
    if (me->cycle_ready || me->cycle_mask)  // no timer: shown while it counts
        extra(ModKind::Cycle, W.now_ms + 1'000'000, me->cycle_ready ? 4 : std::popcount(unsigned(me->cycle_mask)));
    for (int i = 0; i < kItemSlots; ++i) {
        m.items[i] = me->items[std::size_t(i)];
        m.item_impact[i] = std::int32_t(std::min<std::int64_t>(me->item_impact[std::size_t(i)], 2'000'000'000));
        m.item_cd_ms[i] = std::int32_t(std::max<std::int64_t>(0, me->item_cd_ms[std::size_t(i)] - W.now_ms));
    }
    m.coins = me->coins;  // [U-614]
    for (int i = 0; i < kSkillSlots; ++i) {  // [U-614] a skill that is not mine on this key: borrowed (League) or stolen (skill stealing)
        const auto* pad = W.return_pad(*me, Slot(i));
        const SkillDef* on = pad ? pad->def : me->delivery(std::size_t(i));
        if (on != me->skill[std::size_t(i)]) {
            // GameView::skill_of uses this reference for aiming and target selection.
            m.lent[i] = std::int16_t(1 + skill_ref(on));
            continue;
        }
        // [final-net2] my evolved skill with my aspects on it is a kept copy that skill_ref finds by its name only (an evolved skill named
        // like the key's own one went as that one): the evolved skill itself goes, the client puts my aspects on it again (GameView::skill_of)
        if (W.evolve_step(*me, std::size_t(i)) == 1 && on && on == W.own_skill(*me, std::size_t(i)))  // ([U-734] a later evolution goes as it is)
            on = &champions()[std::size_t(me->champ)].evolved[std::size_t(i - int(Slot::Q))];
        m.lent[i] = std::int16_t(me->inspiration_state.swapped_slot==i || me->lent[std::size_t(i)].on || (me->steal_slot && me->steal_slot == i) || me->scepter_slot == i ||  // ([fin-sections] a scepter's skill too)
                                         ((me->evolved >> i) & 1)  // ([fin-kits] evolved)
                                     ? 1 + skill_ref(on) : 0);
    }
    for (int i = 0; i < kSkillSlots; ++i) m.upgrades[i] = me->upgrades[std::size_t(i)];
    m.cast_left_ms = me->casting ? std::int32_t(std::max<std::int64_t>(0, me->cast_end_ms - W.now_ms)) : 0;
    m.cast_total_ms = me->casting ? std::int32_t(W.resolved(*me, Slot(me->cast.slot)).cast_time_ms) : 0;
    if (const SkillDef* cd = me->casting && me->charge_from_ms > 0 ? me->skill[me->cast.slot] : nullptr; cd && cd->charge_up_ms > 0)
        m.cast_total_ms = cd->charge_up_ms;  // [U-614] the bar fills while it charges
    m.channel_left_ms = me->channel_end_ms ? std::int32_t(me->channel_end_ms - W.now_ms) : 0;
    m.respawn_ms = me->alive ? 0 : std::int32_t(me->respawn_ms - W.now_ms);
    m.wind_sense_ms = std::int32_t(std::max<std::int64_t>(0, me->wind_sense_until - W.now_ms));
    m.stolen_ms = std::int32_t(std::max<std::int64_t>(0, me->stolen_until - W.now_ms));
    m.stolen_slot = std::uint8_t(me->stolen_slot | (me->bending_lost ? 0x80 : 0));  // [avl-b2] [U-719] E2 bit 128: its bending was taken
    m.stance_b = me->duelist_era() && me->duelist_era() < 813 ? me->duel.price : me->stance_b;
    m.no_cd = me->no_cooldowns;
    m.can_shop = (W.in_shop(*me) || !me->alive || W.in_side_shop(*me) || W.mode_buy_anywhere()) && W.mode_buy_refused(*me).empty();  // ([sec-dota] [U-693] the old side shops; [sec-modes] shop.buy)
    m.attack_range = me->attack_range;
    m.move_speed = me->stats.move_speed.total() / 100;
    m.attack = me->stats.attack.total() / 100;
    m.ep = me->stats.elemental_power.total() / 100;
    m.def = me->stats.defence.total() / 100;
    m.edef = me->stats.elemental_defence.total() / 100;
    m.as100x = 100'000 / std::max(1, W.attack_period_ms(*me));
    m.haste = me->stats.elemental_haste / 100;
    m.tenacity = me->stats.tenacity / 100;
    m.model_size = W.size_pct(*me);
    m.crit_chance = me->stats.crit_chance, m.crit_damage = me->stats.crit_damage;  // [U-463][U-464][U-468]
    m.arcane_power = me->stats.arcane_power, m.martial_power = me->stats.martial_power, m.skill_amp = me->stats.skill_amp;
    m.vamp = me->stats.omnivamp + me->stats.champion_vamp + me->stats.spellvamp + me->stats.lifesteal;
    m.ap = me->stats.ability_power, m.mpen = me->stats.magic_pen, m.mpen_pct = me->stats.magic_pen_pct;  // [U-475][U-476]
    m.str = me->stats.strength, m.agi = me->stats.agility, m.intel = me->stats.intelligence;
    m.mres = me->stats.magic_resist, m.hp_regen = me->stats.hp_regen;
    m.eva = me->stats.evasion + me->stats.auto_evasion;  // [U-588] what an autoattack meets
    {  // [U-478]
        const std::size_t tm = team_slot(me->team);
        m.buyback_cost = W.buyback_cost(*me);
        m.buyback_left_ms = std::int32_t(std::max<std::int64_t>(0, me->buyback_ready_ms - W.now_ms));
        m.glyph_left_ms = W.glyph_n[tm] != 0 ? 0 : std::int32_t(std::max<std::int64_t>(0, W.glyph_ready[tm] - W.now_ms));  // ([sec-dota] a charge left: ready)
        m.glyph_active_ms = std::int32_t(std::max<std::int64_t>(0, W.glyph_until[tm] - W.now_ms));
        // [U-657] the stash and my courier
        static_assert(std::size(NetMe{}.stash) == std::size_t(kStashSlots));
        int coming = 0;
        for (std::size_t k = 0; k < me->stash.size(); ++k) m.stash[k] = me->stash[k], coming += me->stash[k] >= 0;
        for (const Courier& c : W.couriers)
            if (c.owner == me->id) {
                for (const std::int16_t it : c.carry) coming += it >= 0;
                m.courier_state = std::uint8_t(c.state == 0 ? 1 : c.state == 1 ? 2 : c.state == 2 ? 3 : 4);
                m.courier_burst_ms = std::int32_t(std::max<std::int64_t>(0, c.burst_ready - W.now_ms));
                if (c.state == 1) m.courier_left_ms = std::int32_t(isqrt(dist2(c.x, c.y, me->ux(), me->uy())) * 1'000 / (kCourierSpeed * (c.burst_until > W.now_ms ? 2 : 1)));
            }
        m.courier_n = std::uint8_t(coming);
        for (int i = 0; i < kItemSlots; ++i) m.item_charges[i] = me->item_charges[std::size_t(i)], m.item_state[i] = me->item_state[std::size_t(i)];
        for (int t = 0; t < 4; ++t) m.talents[t] = me->talents[std::size_t(t)];
        m.level = std::uint8_t(std::min(me->level, 255));
        m.neutral = me->neutral;
        m.heal_amp = me->stats.heal_amp;  // [U-481]
        m.elem_strength = me->stats.elemental_strength;  // [fin-bending] [U-314]
        m.pm_dealt = me->stats.post_mit_dealt, m.pm_taken = me->stats.post_mit_taken, m.pm_block = me->stats.post_mit_block;  // [U-764]
        m.shop_at = W.shop_places(*me);  // [U-745] the shop window asks the sim's own rules
        for (int i = 0; i < kItemSlots; ++i) m.sell_gold[i] = W.sell_value(*me, i);
        const bool undo = W.shop_log_ok(*me);
        m.undo_n = std::uint8_t(undo ? std::min<std::size_t>(me->shop_log.size(), 255) : 0);
        m.undo_gold = undo ? me->shop_log.back().gold_cost : 0;
        {  // [sec-roles] [U-687] League: position, trial, jungle, support quest, the role quest slot
            m.position = me->position, m.trial_done = me->trial_done, m.treats = me->treats, m.stored = me->stored, m.smite_stage = me->smite_stage;
            m.pet = me->pet, m.riches = me->riches, m.role_slot = W.lol_role_slot_takes(*me, ItemDef{}) || W.lol_role_slot_takes(*me, ItemDef{.group = ItemGroup::Special});
            m.trial = me->trial;
            m.trial_need = me->position < 5 && W.trials_on() ? lol::kTrials[me->position].need : 0;
            m.quest_gold = me->trials_gold, m.quest_need = 0;
            for (const std::int16_t it : me->items)
                if (it >= 0 && kItems[std::size_t(it)].riches) m.quest_need = kItems[std::size_t(it)].quest_gold;
            m.embers = me->embers, m.pad15 = 0;
        }
        for (std::size_t t = 0; t < 2; ++t) {  // [U-690] (sec-smite)
            m.smite_tickets[t] = std::int16_t(std::clamp(W.tickets[t], -32'000, 32'000));
            m.smite_points[t] = std::int16_t(std::clamp(W.capture_points[t], -32'000, 32'000));
            m.smite_shards[t] = std::int16_t(W.shards[t]);
            m.smite_siege[t] = std::int16_t(std::clamp(W.siege_points[t], 0, 32'000));
        }
        m.moon_phase = W.moon_phase, m.smite_era = W.smite_era();
        m.companion_left_ms = std::int32_t(std::max<std::int64_t>(0, me->companion_ready_ms - W.now_ms));  // [U-508]
        for (const Companion& c : W.companions)
            if (c.owner == me->id && !c.revive && !c.carrying) m.companion_coming = 1;
        m.self_heal = me->stats.self_heal, m.heal_shield_power = me->stats.heal_shield_power, m.buff_power = me->stats.buff_power;  // [U-484]
        m.heal_cut = me->stats.grievous_on_hit, m.regen_cut = me->stats.regen_cut_on_hit;  // [U-612]
        m.shield_break = me->stats.shield_break, m.shield_break_hit = me->stats.shield_break_on_hit;
        for (std::size_t k = 0; k < 4; ++k) m.cut_total[k] = std::int32_t(std::min<std::int64_t>(me->stat_cut[k], 2'000'000'000));
        // [sec-vision] [U-688] trinket recharges, my wards on the map (stealth wards, beacons) and how many may be
        for (int i = 0; i < kItemSlots; ++i) m.item_recharge_ms[i] = me->item_recharge[std::size_t(i)] ? std::int32_t(std::max<std::int64_t>(0, me->item_recharge[std::size_t(i)] - W.now_ms)) : 0;
        for (const Unit& o : W.units)
            if (const WardDef* wd = ward_def_of(o.ward_id); wd && o.alive && o.master == me->id && wd->group >= 1 && wd->group <= 2) {
                ++m.wards_out[wd->group - 1];
                m.wards_cap[wd->group - 1] = std::max(m.wards_cap[wd->group - 1], wd->limit);
            }
        for (const std::int16_t it : me->items)  // (the limit of the wards my items place, also with none out)
            if (const WardDef* wd = it >= 0 ? ward_def_of(kItems[std::size_t(it)].ward) : nullptr; wd && wd->group >= 1 && wd->group <= 2)
                m.wards_cap[wd->group - 1] = std::max(m.wards_cap[wd->group - 1], wd->limit);
        // [sec-dota] [U-692][U-693] Spirit Sight, the shard, the Attribute Bonus, the backpack, neutral offers, the courier's level
        m.scan_left_ms = W.scan_n[tm] != 0 ? 0 : std::int32_t(std::max<std::int64_t>(0, W.scan_ready[tm] - W.now_ms));
        m.scan_active_ms = std::int32_t(std::max<std::int64_t>(0, W.scan_until[tm] - W.now_ms));
        m.scan_x = W.scan_x[tm], m.scan_y = W.scan_y[tm], m.scan_radius = dota_rule(RuleKey::DotaScanRadius);
        m.scan_found = W.scan_found(me->team) ? 1 : 0;
        m.shard = me->shard ? 1 : 0;
        m.attr_bonus = dota_rule(RuleKey::DotaAttributeBonus) && allows(StatKey::Strength) ? me->attr_bonus : 255;
        m.backpack_from = std::uint8_t(W.backpack_from());
        m.stones = me->stones;
        for (std::size_t k = 0; k < 4; ++k) m.offer[k] = me->offer[k];
        for (int i = 0; i < kItemSlots; ++i) m.bag_ready_ms[i] = std::int32_t(std::max<std::int64_t>(0, me->bag_ready[std::size_t(i)] - W.now_ms));
        m.aegis_ms = me->aegis_until > W.now_ms ? std::int32_t(std::min<std::int64_t>(me->aegis_until - W.now_ms, 3'600'000)) : 0;
        for (const Courier& c : W.couriers)
            if (c.owner == me->id || (W.team_courier() && W.find(c.owner) && W.find(c.owner)->team == me->team)) {
                m.courier_level = std::uint8_t(std::min(255, W.courier_level(c)));
                m.courier_shield_ms = std::int32_t(std::max<std::int64_t>(0, c.shield_ready - W.now_ms));
                const std::int32_t fs = dota_rule(RuleKey::DotaCourierFlyS), fl = dota_rule(RuleKey::DotaCourierFlyLevel);
                m.courier_fly = allows(Mech::CourierLevels) && (fs > 0 ? W.now_ms >= fs * 1'000LL : fl > 0 && W.courier_level(c) >= fl) ? 1 : 0;
            }
    }
    // [U-333] my planned way, while its first point is the move I walk
    static_assert(std::size(NetMe{}.way) == kMaxWaypoints);
    if (me->order.kind == OrderKind::Move && !me->waypoints.empty() && me->waypoints.front() == std::pair{me->order.x, me->order.y})
        for (const auto& [x, y] : me->waypoints)
            if (m.way_n < kMaxWaypoints)
                m.way[m.way_n][0] = std::int16_t(std::clamp(x, 0, kMapUnits - 1)), m.way[m.way_n][1] = std::int16_t(std::clamp(y, 0, kMapUnits - 1)), ++m.way_n;
    m.uses = champions()[std::size_t(me->champ)].crits && allows(StatKey::CritChance) ? 1 : 0;  // ([U-591] crits allowed here)
    for (const SkillDef* k : me->skill)
        if (k) m.uses |= std::uint8_t((k->arcane ? 2 : k->sub == SubElement::Physical && k->dmg > 0 ? 4 : 0) | (k->ap ? 8 : 0));  // 8 = AP skills
    {  // [U-765] my autoattack's timer, and the units my next autoattack kills (the server allows the marker)
        const std::int32_t windup = W.attack_windup_ms(*me), period = W.attack_period_ms(*me);
        if (me->windup_end_ms > W.now_ms) m.windup_left_ms = std::int32_t(me->windup_end_ms - W.now_ms), m.windup_total_ms = windup;
        else if (me->attack_ready_ms > W.now_ms) m.recover_left_ms = std::int32_t(std::min<std::int64_t>(me->attack_ready_ms - W.now_ms, 60'000)), m.recover_total_ms = std::max(1, period - windup);
        if (last_hit_on() && me->alive)
            for (const Unit& o : W.units)
                if (o.alive && o.team != me->team && (o.kind == UnitKind::Minion || o.kind == UnitKind::Monster || o.kind == UnitKind::Boss) && m.last_hit_n < std::size(m.last_hit) &&
                    dist2(o.ux(), o.uy(), me->ux(), me->uy()) <= 1'500LL * 1'500 && W.targetable(o) && W.visible_to(me->team, o) && o.hp <= W.auto_damage_preview(*me, o))
                    m.last_hit[m.last_hit_n++] = o.id;
    }
    // The three counters occupy reserved bytes in protocol 47. Never send
    // private resources or timers on another player's world unit.
    m.innate_kind = std::uint8_t(me->innate());
    auto passive_value = [&](std::int64_t a, std::int64_t b = 0, std::int64_t c = 0) {
        set_innate_value(m.innate_value, a);
        set_innate_value(m.innate_extra, b);
        set_innate_value(m.innate_info, c);
    };
    const auto seconds = [&](std::int64_t until) { return std::max<std::int64_t>(0, until - W.now_ms + 999) / 1000; };
    switch (me->innate()) {
        case Innate::Arsenal: {
            const auto& a = me->arsenal;
            passive_value(a.ammo[a.main] | (int(a.main) << 8), a.ammo[a.off] | (int(a.off) << 8),
                          int(a.reserve[0]) | (int(a.reserve[1]) << 3) | (int(a.reserve[2]) << 6));
            break;
        }
        case Innate::Stardust: passive_value(me->stardust); break;
        case Innate::Scalemail: passive_value(me->scalemail); break;
        case Innate::RockSurf:
            passive_value(me->st.has(StatusKind::Break) ? 0 : me->rock_surf.charge_ms * growth::surf_pct(me->level) / 1000);
            break;
        case Innate::MartialPoise: passive_value(me->poise_until > W.now_ms); break;
        case Innate::TimeBank: passive_value(me->bank.half_xp); break;
        case Innate::DualPath:
            m.first_path = std::uint8_t(me->paths.first);
            passive_value(std::min(me->paths.melee, 255) | (std::min(me->paths.ranged, 255) << 8),
                          seconds(me->paths.other_at), me->paths.chosen);
            break;
        case Innate::Possession: passive_value(std::int64_t(me->spirits.size()), seconds(me->possession_until)); break;
        case Innate::Effigy: passive_value(me->effigy_pose); break;
        default: break;
    }
    if (innate_action(me->innate()) && me->skill[0]) m.cd_total_ms[0] = me->skill[0]->cd_ms;

    w.put<std::uint8_t>(base ? 1 : 0);  // [U-572]
    if (!base) w.put(m);
    else {
        pk.clear();
        xor_pack(m, base->me, pk);
        w.put<std::uint16_t>(std::uint16_t(pk.size()));
        w.bytes(pk);
    }
    sec();
    // my gold / XP rewards [U-159]
    std::vector<NetReward> rw;
    for (const RewardEvent& r : W.rewards)
        if (r.to == me->id && r.ms > p.rewards_sent_ms) rw.push_back({r.x, r.y, r.gold, r.xp, r.ms});
    p.rewards_sent_ms = W.now_ms;
    w.put<std::uint16_t>(std::uint16_t(rw.size()));
    for (const NetReward& r : rw) w.put(r);
    // [U-640] skills that met where my team sees (or that my team made): a label at the spot
    {
        std::vector<NetMix> mx;
        const VisionMap& vm = W.vis(team);
        for (const MixEvent& m : W.mix_events)
            if (m.ms > p.mixes_sent_ms && mx.size() < 60 && (m.team == team || vm.cell(m.x / kCellUnits, m.y / kCellUnits)))
                mx.push_back({m.x, m.y, m.ms, m.kind, m.rule, std::uint8_t(m.level), m.n, std::uint8_t(m.fx), 0, m.champ});
        p.mixes_sent_ms = W.now_ms;
        w.put<std::uint16_t>(std::uint16_t(mx.size()));
        for (const NetMix& m : mx) w.put(m);
    }
    {  // [U-657] things on the map my team sees (couriers of my team always)
        std::vector<NetPickup> pk2;
        const VisionMap& vm = W.vis(team);
        for (const Pickup& p : W.pickups)
            // ([sec-dota] [U-692] a neutral item dropped for my team: seen through the fog until taken (7.31))
            if ((vm.cell(p.x / kCellUnits, p.y / kCellUnits) || (p.kind == 1 && p.owner && W.find(p.owner) && W.find(p.owner)->team == team)) && pk2.size() < 300) {
                if (const Unit* o = p.kind == 4 ? W.find(p.owner) : nullptr; p.kind == 4 && (!o || o->team != team)) continue;  // [fin-kits] its team's only
                pk2.push_back({p.id, p.x, p.y, p.what, p.kind, p.charges});
            }
        // ([fin-sections] couriers are units now: their bodies go with the units, drawn by their model, courier)
        // [U-690] (sec-smite) the Smite section's sites (8: what = progress −1000 Fire … +1000 Earth, extra = owner 0 / 1 / 2 + 4 when open) and
        // base teleporters (9: extra = team): map places everybody sees
        for (std::size_t i = 0; i < W.sites_.size() && pk2.size() < 300; ++i) {
            const World::SmiteSite& s = W.sites_[i];
            pk2.push_back({std::uint32_t(900'000 + i), s.x, s.y, std::int16_t(s.prog), 8,
                           std::uint8_t((s.owner == Team::Neutral ? 0 : 1 + int(s.owner)) + (s.open ? 4 : 0))});
        }
        if (allows(Mech::SmiteTeleporters))
            for (std::size_t i = 0; i < W.teles_.size() && pk2.size() < 300; ++i)
                pk2.push_back({std::uint32_t(910'000 + i), W.teles_[i].x, W.teles_[i].y, 0, 9, std::uint8_t(W.teles_[i].team)});
        sp[5].put<std::uint16_t>(std::uint16_t(pk2.size()));  // [U-748] part 5
        for (const NetPickup& p : pk2) sp[5].put(p);
    }
    {  // [U-691][U-693] [sec-modes] the League mode blocks (a flag, then NetMode and the capture points)
        bool on = false;
        for (int b = 2; b < int(MB::Count); ++b) on |= mode_on(MB(b));  // (the economy and match rules alone send nothing)
        on |= mode_on(MB::Match) && mode_rules()[MK::Win] != 0;
        sp[5].put<std::uint8_t>(on);
        if (on) {
            const ModeRules& mr = mode_rules();
            const ModeState& ms = W.modes;
            NetMode nm{};
            nm.teams = std::uint8_t(ms.teams), nm.phase = ms.phase, nm.round = std::uint8_t(std::min(ms.round, 255)), nm.event = ms.event;
            nm.event_next = ms.event_next, nm.win = std::uint8_t(mode_on(MB::Match) ? mr[MK::Win] : 0);
            nm.phase_left_ms = std::int32_t(std::clamp<std::int64_t>(ms.phase_end - W.now_ms, 0, 1'000'000'000));
            nm.event_left_ms = std::int32_t(std::clamp<std::int64_t>(ms.event_end_ms - W.now_ms, 0, 1'000'000'000));
            nm.event_in_ms = std::int32_t(ms.event_next ? std::clamp<std::int64_t>(ms.event_next_ms - W.now_ms, 0, 1'000'000'000) : 0);
            for (int t = 0; t < kMaxTeams; ++t)
                nm.score[t] = ms.team[std::size_t(t)].score, nm.health[t] = std::int16_t(std::clamp(ms.team[std::size_t(t)].health, -32'000, 32'000)),
                nm.place[t] = ms.team[std::size_t(t)].place;
            const std::size_t ring = me->round_team >= 0 ? std::size_t(me->round_team) : 0;
            if (ring < ms.rings.size() && W.now_ms >= ms.rings[ring].start - 10'000 && (!ms.phase || ms.phase == 2))
                nm.ring_x = ms.rings[ring].x, nm.ring_y = ms.rings[ring].y, nm.ring_r = ms.rings[ring].r;
            // ([U-695] the treats only where frost pups live: every League match gives them, the HUD showed them everywhere)
            const bool pups = std::ranges::any_of(ms.objs, [](const ModeObj& o) { return o.kind == ModeObjKind::Pup; });
            nm.offer_kind = me->offer_kind, nm.offer_n = me->offer_n, nm.rerolls = me->rerolls, nm.treats = pups ? me->pup_treats : 0, nm.mantle = me->mantle;
            for (std::size_t i = 0; i < 6; ++i) nm.offer[i] = me->mode_offer[i];
            nm.offer_left_ms = std::int32_t(std::clamp<std::int64_t>(me->offer_until - W.now_ms, 0, 1'000'000'000));
            nm.shells = me->shells, nm.ablaze = me->ablaze, nm.ready = me->ready;
            if (const int ti = team_index(team); ti >= 0)
                for (std::size_t k = 0; k < 3; ++k) nm.brawler[k] = ms.team[std::size_t(ti)].brawler[k];
            for (std::size_t i = 0; i < 8; ++i) nm.charms[i] = i < me->charms.size() ? me->charms[i] : 255;
            for (std::size_t i = 0; i < 4; ++i) nm.forged[i] = i < me->forged.size() ? me->forged[i] : -1;
            if (const int ti = team_index(team); ti >= 0) {
                const TeamMode& tm = ms.team[std::size_t(ti)];
                const int q = tm.quest_take >= 0 ? tm.quest_take : tm.quest_hold;
                if (q >= 0 && std::size_t(q) < ms.objs.size()) nm.quest = tm.quest_take >= 0 ? 1 : 2, nm.quest_unit = ms.objs[std::size_t(q)].unit;
            }
            nm.score_target = mode_on(MB::Score) && mr[MK::ScoreRace] ? mr[MK::ScoreTarget] : 0;
            nm.claim_x = ms.claim_open_until > W.now_ms ? ms.claim_x : -1, nm.claim_y = ms.claim_y;
            std::vector<NetModePoint> pts;
            for (const ModeObj& o : ms.objs)
                if (o.kind == ModeObjKind::Point || o.kind == ModeObjKind::Altar)
                    if (const Unit* p = W.find(o.unit); p && pts.size() < 16)
                        pts.push_back({p->id, o.x, o.y, std::uint8_t(p->team), std::uint8_t(o.toward), std::uint8_t(std::clamp(o.progress / 10'000, 0, 100)),
                                       std::uint8_t(std::clamp<std::int64_t>((o.sealed_until - W.now_ms + 999) / 1'000, 0, 255))});
            nm.npoints = std::uint8_t(pts.size());
            sp[5].put(nm);
            for (const NetModePoint& p : pts) sp[5].put(p);
        }
    }
    sec();
    // [U-748] the slow parts, each as its change against the base's same part (protocol.hpp kSnapParts)
    static std::array<std::size_t, kSnapParts> part_raw{};
    std::vector<std::uint8_t> padded;
    for (std::size_t k = 0; k < kSnapParts; ++k) {
        const std::vector<std::uint8_t>& now = sp[k].buf;
        const std::vector<std::uint8_t>* old = base ? &base->parts[k] : nullptr;
        part_raw[k] += now.size();
        w.var(std::uint32_t(now.size()));
        if (old && *old == now) {
            w.put<std::uint8_t>(2);
            continue;
        }
        if (old) {
            padded.assign(old->begin(), old->begin() + std::ptrdiff_t(std::min(old->size(), now.size())));
            padded.resize(now.size(), 0);
            pk.clear();
            xor_pack_bytes(now.data(), padded.data(), now.size(), pk);
            if (pk.size() < now.size()) {
                w.put<std::uint8_t>(1);
                w.var(std::uint32_t(pk.size()));
                w.bytes(pk);
                continue;
            }
        }
        w.put<std::uint8_t>(0);
        w.bytes(now);
    }
    {  // [U-572] what this snapshot was: the base for the next ones once the client confirms it
        auto& slot = p.sent[std::size_t(W.tick / std::uint64_t(std::max(1, cfg_.snap_div))) % kSnapBases];
        slot.tick = W.tick, slot.units = personal_units, slot.scores = sc, slot.me = m;
        for (std::size_t k = 0; k < kSnapParts; ++k) slot.parts[k] = std::move(sp[k].buf);
    }
    sec();
    w.put<std::uint16_t>(std::uint16_t(std::clamp(tick_cs.load(), 0, 65'535)));  // [U-330] the server's own time per tick (0.01 ms)
    w.put<std::uint32_t>(kSnapshotEnd);  // [U-487] the client checks it: a snapshot read out of step is dropped
    sec();
    const double build_us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - build_t0).count();
    send(p.peer, w, false);
    if (SDL_getenv("EM_NET_STATS")) {  // [U-572] (a test: how big the snapshots are as the match goes on)
        static std::size_t n = 0, sum = 0, big = 0;
        static std::int64_t next = 10'000;
        static double build_sum = 0;  // [U-748] the time to build them; the bytes enet really sent (compressed, every packet) per second
        static std::uint32_t wire0 = 0;
        static auto wire_t0 = std::chrono::steady_clock::now();
        ++n, sum += w.buf.size(), big = std::max(big, w.buf.size()), build_sum += build_us;
        if (W.now_ms + 10'000 < next) next = W.now_ms + 10'000;  // (the next match: its clock starts at 0 again)
        if (W.now_ms >= next) {
            const double secs = std::max(1e-3, std::chrono::duration<double>(std::chrono::steady_clock::now() - wire_t0).count());
            std::fprintf(stderr, "net %llds snapshots %zu avg %zu B max %zu B rtt %u ms fx %zu units %zu build %.1f us wire %.1f KB/s\n", (long long)(W.now_ms / 1000), n,
                         sum / std::max<std::size_t>(1, n), big, p.peer ? p.peer->roundTripTime : 0u, W.fx.size(), W.units.size(), build_sum / double(std::max<std::size_t>(1, n)),
                         double(host_->totalSentData - wire0) / 1024.0 / secs);
            wire0 = host_->totalSentData, wire_t0 = std::chrono::steady_clock::now(), build_sum = 0;
            static constexpr const char* kSec[] = {"head+units", "fx+chains", "waves+hits", "breaks+pings", "score", "me", "rewards+mixes", "slow parts", "end"};  // (one name per sec())
            for (std::size_t i = 0; i < std::size(kSec); ++i) std::fprintf(stderr, "   %s %zu", kSec[i], sec_sum[i] / std::max<std::size_t>(1, n));
            static constexpr const char* kPart[] = {"lights", "paths", "clouds", "walls", "comp+camps+obj", "pickups+mode"};  // [U-748] their whole sizes
            std::fprintf(stderr, "\n   slow parts whole:");
            for (std::size_t k = 0; k < kSnapParts; ++k) std::fprintf(stderr, " %s %zu", kPart[k], part_raw[k] / std::max<std::size_t>(1, n));
            std::fprintf(stderr, "\n");
            sec_sum = {}, part_raw = {};
            n = sum = big = 0, next = W.now_ms + 10'000;
        }
    }
    if (me->fail_ms > p.fail_sent_ms) {  // why my last order did nothing [X-103]
        p.fail_sent_ms = me->fail_ms;
        Writer n;
        n.put(Msg::Notice);
        n.str(me->fail);
        send(p.peer, n, true);
    }
}

// ---------------------------------------------------------------- skins [U-200]
// Every uploaded skin goes to every player who allows other players' skins (Minecraft-like).
void Server::send_skins(const Player* only) {
    const auto send_appearance = [&](std::uint32_t unit, std::span<const std::uint8_t> bmp,
                                     const SkinToken& skin, const Player* from) {
        const Unit* u = world_->find(unit);
        if (!u || u->kind != UnitKind::Champion || skin.kit != skin_kit_name(u->champ) ||
            (bmp.empty() && skin.key.empty())) return;
        Writer w;
        w.put(Msg::SkinData);
        w.put(unit);
        w.put<std::uint32_t>(std::uint32_t(bmp.size()));
        w.bytes(bmp);
        write_skin_token(w, skin);
        for (Player& to : players_)
            if (to.connected && to.joined && (to.allow_skins || &to == from) && (!only || &to == only)) send(to.peer, w, true);
    };
    if (replaying_) {
        for (const ReplayChampion& c : replay_.champions)
            if (!c.skin_key.empty()) send_appearance(c.playback_unit, {}, {c.champion, c.skin_key}, nullptr);
        return;
    }
    for (const Player& from : players_)
        if (from.joined && from.unit)
            send_appearance(from.unit, from.skin, {from.skin_kit, from.skin_key}, &from);
}

// [U-414] every player's own emotes go to everybody (each client decides if it shows them: Options)
void Server::send_own_emotes(const Player* only) {
    for (const Player& from : players_) {
        if (!from.connected || !from.joined || !from.unit) continue;
        for (std::uint8_t i = 0; i < kOwnEmotes; ++i) {
            const auto& [png, wav] = from.emotes[i];
            if (png.empty()) continue;
            Writer w;
            w.put(Msg::EmoteData);
            w.put(from.unit);
            w.put(i);
            w.put<std::uint32_t>(std::uint32_t(png.size()));
            for (std::uint8_t b : png) w.put(b);
            w.put<std::uint32_t>(std::uint32_t(wav.size()));
            for (std::uint8_t b : wav) w.put(b);
            for (Player& to : players_)
                if (to.connected && to.joined && (!only || &to == only)) send(to.peer, w, true);
        }
    }
}

// ---------------------------------------------------------------- end of the match [U-179]
void Server::finish_match() {
    if (over_ms_ < 0 && !replaying_) {
        last_match_ms_ = world_->now_ms;
        replay_note(4, 0, {}, std::uint64_t(world_->winner));
    }
    save_replay();  // [X-19]
    if (over_ms_ < 0) {
        over_ms_ = world_->now_ms;
        Writer w;
        w.put(Msg::GameOver);
        w.put<std::uint8_t>(std::uint8_t(world_->winner));
        broadcast(w, true);
        end_msgs_.push_back(w);  // [U-755]
        // [U-276] ranking: every human player's MMR + LP (bots count as 1200; practice / unranked: nothing)
        std::vector<Ratings::Result> rated;
        const bool ranked = cfg_.ranked && !cfg_.practice && world_->modes.teams == 2 && (world_->winner == Team::FireNation || world_->winner == Team::EarthNation);
        if (ranked) {
            for (const Unit& u : world_->units) {
                if (u.kind != UnitKind::Champion) continue;
                Ratings::Result res{u.name, 0, int(u.team), true, u.id};
                for (const Player& p : players_)
                    if (p.unit == u.id && p.joined && !cfg_.players_are_bots) res = {p.slot.name, p.secret, int(u.team), false, u.id};
                rated.push_back(res);
            }
            ratings_.apply(rated, int(world_->winner));
        }
        {  // [U-371] the graphs ([U-755] with a last point at the end of the match: the stats of the final table)
            world_->sample_timeline();
            Writer tl;
            tl.put(Msg::Timeline);
            put_timeline(tl);
            broadcast(tl, true);
            end_msgs_.push_back(tl);
        }
        Writer f;
        f.put(Msg::FinalStats);
        std::vector<FinalRow> rows;
        for (const Unit& u : world_->units)
            if (u.kind == UnitKind::Champion) {
                FinalRow r{};
                r.unit = u.id;
                r.team = std::uint8_t(u.team);
                r.champ = u.champ;
                r.keystone = u.loadout.keystone;
                r.level = std::uint16_t(u.level);
                r.kills = std::uint16_t(u.kills);
                r.deaths = std::uint16_t(u.deaths);
                r.assists = std::uint16_t(u.assists);
                r.cs = std::uint16_t(u.cs);
                r.vscore = std::uint16_t(std::min<std::int64_t>(u.vision_ms / 6'000, 0xffff));  // [sec-vision] [U-688] (× 10)
                r.gold = std::int32_t(u.stat_gold);
                r.dmg_champs = std::int32_t(u.stat_dmg_champs);
                r.dmg_taken = std::int32_t(u.stat_dmg_taken);
                r.dealt_pre = std::int32_t(u.stat_dealt_pre), r.taken_pre = std::int32_t(u.stat_taken_pre);
                r.highest_hit = u.stat_high_hit, r.highest_auto = u.stat_high_auto;  // [U-371]
                r.dmg_minions = std::int32_t(u.stat_dmg_minions), r.dmg_monsters = std::int32_t(u.stat_dmg_monsters);
                r.healing = std::int32_t(u.stat_healing);
                r.shielding = std::int32_t(u.stat_shielding);
                r.keystone_impact = std::int32_t(u.stat_keystone);
                r.ks_best = std::int32_t(std::min<std::int64_t>(u.stat_ks_best, 2'000'000'000)), r.ks_uses = u.stat_ks_uses;  // [U-587]
                r.ks_gold = std::int32_t(u.stat_ks_gold), r.ks_xp = std::int32_t(u.stat_ks_xp);
                r.q = u.q_pick, r.f = u.f_pick, r.g = u.g_pick, r.loadout = u.loadout;
                for (int i = 0; i < kItemSlots; ++i) r.items[i] = u.items[std::size_t(i)];
                r.lp_after = -1;
                for (const auto& rr : rated)
                    if (rr.unit == u.id && !rr.bot && rr.lp_delta != 0) {
                        r.lp_delta = std::int16_t(rr.lp_delta);
                        if (const Rating* rt = ratings_.get(rr.name, rr.secret)) r.lp_after = rt->lp;
                    }
                rows.push_back(r);
            }
        f.put<std::uint8_t>(std::uint8_t(rows.size()));
        for (const FinalRow& r : rows) f.put(r);
        broadcast(f, true);
        end_msgs_.push_back(f);
        if (cfg_.map == kTutorialMap) return;  // [U-753] no lesson in public histories or replay lists
        save_history(rows);  // [U-587]
        send_match_files();
        return;
    }
    // 5 seconds for everyone to see the result, then everyone is back in the lobby
    if (++over_ticks_ < std::int64_t(cfg_.tick_hz) * 5) return;
    over_ticks_ = 0;
    world_.reset();
    back_to_lobby();
}

void Server::back_to_lobby() {
    in_match = false;
    loading_ = false, pause_ = {};  // [U-721][U-722]
    for (Player& p : players_) {
        p.unit = 0;
        p.slot.ready = false;
        p.slot.ban = -1;
        p.slot.plays = !cfg_.queue_mode && !p.spectator;  // [U-423] queue mode: queue again for the next match (a watcher keeps watching)
        if (!p.connected) p = Player{};
    }
    phase_ = cfg_.bans ? DraftPhase::Banning : DraftPhase::Picking;
    send_lobby();
}

// ---------------------------------------------------------------- [U-722] the pause
// Dota 2's public-match rules (researched 2026-11-27: hotspawn.com and hawk.live pause guides; cybersport.ru 2021-12-15 for the early
// lock): any player pauses, each once per pause_cooldown_s (5 min) of match time; with everyone connected it stops after a 3 s
// countdown, with somebody disconnected at once; the pausing team (and a team with a player disconnected) may unpause at once, the
// other team after 5 s — after 30 s when the pausing side has a player disconnected (the reconnect pause); unpausing counts 3 s down.
// Ours on top: a team's pauses last at most pause_team_s in all (as tournaments do; 0 = no limit), everyone's /unpause together
// resumes at once (the vote). Matchmaking (queue servers): no pause in the first 3 min after the first wave (Dota since 2021-12).
// Practice: no limits and no countdowns (Dota has none against bots).
namespace {
constexpr std::int64_t kPauseCountdownMs = 3'000, kUnpauseWaitMs = 5'000, kUnpauseWaitDcMs = 30'000, kPauseLockMs = 180'000;
}  // namespace

void Server::pause_command(Player& p, bool want, bool approved) {
    const Unit* me = world_->find(p.unit);
    const auto tell = [&](const std::string& s) { send_chat(Chat::System, "server", s, nullptr, &p); };
    if (!me || p.spectator || replaying_) return tell("only the players can pause");
    if (loading_) return tell("the match has not started yet");
    if (world_->over) return tell("the match is over");
    const std::int64_t now = wall_ms();
    const bool practice = cfg_.practice;
    if (want) {
        if (pause_.phase == PausePhase::Pausing || pause_.phase == PausePhase::Paused) return tell("the game is already paused");
        if (!cfg_.pauses) return tell("pausing is off on this server");
        if (!practice) {
            if (cfg_.queue_mode && world_->now_ms < cfg_.first_wave_ms + kPauseLockMs)
                return tell(std::format("no pause in the first {} min after the first wave", kPauseLockMs / 60'000));
            if (world_->now_ms < p.pause_again_ms) return tell(std::format("you can pause again in {} s", (p.pause_again_ms - world_->now_ms + 999) / 1000));
            if (cfg_.pause_team_s > 0 && pause_.used_ms[team_slot(me->team)] >= std::int64_t(cfg_.pause_team_s) * 1000) return tell("your team has no pause time left");
        }
        if (!approved && cfg_.pause_mode != 0) return start_vote(p, Proposal::Pause, cfg_.pause_mode);
        p.pause_again_ms = world_->now_ms + std::int64_t(cfg_.pause_cooldown_s) * 1000;
        pause_.by = int(&p - players_.data()), pause_.team = me->team;
        for (Player& o : players_) o.unpause_vote = false;
        const bool someone_out = std::ranges::any_of(players_, [](const Player& o) { return o.unit && !o.spectator && (!o.connected || o.load_back); });
        const bool at_once = practice || someone_out || pause_.phase == PausePhase::Resuming;  // (resuming: it still stands still)
        pause_.phase = at_once ? PausePhase::Paused : PausePhase::Pausing;
        pause_.until_ms = now + kPauseCountdownMs;
        pause_.from_ms = pause_.counted_ms = now;
        send_chat(Chat::System, "server", at_once ? std::format("{} paused the game", p.slot.name) : std::format("{} pauses the game in {} s", p.slot.name, kPauseCountdownMs / 1000),
                  nullptr, nullptr);
        return send_pause_state();
    }
    if (pause_.phase == PausePhase::Running || pause_.phase == PausePhase::Resuming) return tell("the game is not paused");
    if (pause_.phase == PausePhase::Pausing) {  // still counting down: only its own team calls it off
        if (me->team != pause_.team) return tell("the game is about to pause");
        pause_.phase = PausePhase::Running;
        send_chat(Chat::System, "server", std::format("{} called the pause off", p.slot.name), nullptr, nullptr);
        return send_pause_state();
    }
    p.unpause_vote = true;
    int votes = 0, voters = 0;  // (every player of the match: a disconnected one too, so the vote of all needs everyone back)
    for (const Player& o : players_)
        if (o.unit && !o.spectator) ++voters, votes += o.unpause_vote && o.connected ? 1 : 0;
    if (const std::int64_t wait = unpause_wait_ms(p); wait > 0 && votes < voters) {
        send_chat(Chat::System, "server", std::format("{} votes to unpause ({} / {})", p.slot.name, votes, voters), nullptr, nullptr);
        tell(std::format("your team can unpause in {} s", (wait + 999) / 1000));
        return send_pause_state();
    }
    resume(votes >= voters && voters > 1 ? std::string("everyone voted to unpause") : std::format("{} unpaused the game", p.slot.name));
}

std::int64_t Server::unpause_wait_ms(const Player& p) const {
    const Unit* me = world_ ? world_->find(p.unit) : nullptr;
    if (!me || p.spectator) return -1;
    if (cfg_.practice) return 0;
    bool mine_out = false, theirs_out = false;  // a player of my team / of another team disconnected (or still loading again)
    for (const Player& o : players_)
        if (o.unit && !o.spectator && (!o.connected || o.load_back))
            if (const Unit* u = world_->find(o.unit)) (u->team == me->team ? mine_out : theirs_out) = true;
    if (me->team == pause_.team || mine_out) return 0;
    return std::max<std::int64_t>(0, (theirs_out ? kUnpauseWaitDcMs : kUnpauseWaitMs) - (wall_ms() - pause_.from_ms));
}

void Server::resume(std::string_view why) {
    pause_.phase = cfg_.practice ? PausePhase::Running : PausePhase::Resuming;
    pause_.until_ms = wall_ms() + kPauseCountdownMs;
    send_chat(Chat::System, "server", why, nullptr, nullptr);
    send_pause_state();
}

// every loop while not running: the countdowns, the team's pause time (it resumes by itself when used up), the banner's numbers each second
void Server::step_pause() {
    const std::int64_t now = wall_ms();
    bool changed = false;
    if (pause_.phase == PausePhase::Pausing && now >= pause_.until_ms) pause_.phase = PausePhase::Paused, pause_.from_ms = pause_.counted_ms = now, changed = true;
    if (pause_.phase == PausePhase::Paused) {
        std::int64_t& used = pause_.used_ms[team_slot(pause_.team)];
        used += now - pause_.counted_ms;
        pause_.counted_ms = now;
        if (!cfg_.practice && cfg_.pause_team_s > 0 && used >= std::int64_t(cfg_.pause_team_s) * 1000) return resume("the pausing team has no pause time left");
    }
    if (pause_.phase == PausePhase::Resuming && now >= pause_.until_ms) pause_.phase = PausePhase::Running, changed = true;
    if (changed || now - pause_.sent_ms >= 1'000) send_pause_state();
}

void Server::send_pause_state() {
    const std::int64_t now = wall_ms();
    pause_.sent_ms = now;
    int votes = 0, voters = 0;
    for (const Player& o : players_)
        if (o.unit && !o.spectator) ++voters, votes += o.unpause_vote && o.connected ? 1 : 0;
    if (SDL_getenv("EM_NET_LOG"))  // (a test: every pause state with the match time, which must stand still while paused)
        std::fprintf(stderr, "[%lld] pause phase %d, match time %lld ms, votes %d / %d\n", static_cast<long long>(now % 1'000'000), int(pause_.phase),
                     static_cast<long long>(world_ ? world_->now_ms : 0), votes, voters);
    const std::string by = pause_.by >= 0 ? players_[std::size_t(pause_.by)].slot.name : std::string();
    const bool counting = pause_.phase == PausePhase::Pausing || pause_.phase == PausePhase::Resuming;
    const bool still = pause_.phase == PausePhase::Paused || pause_.phase == PausePhase::Resuming;
    for (Player& p : players_) {
        if (!p.connected || !p.joined) continue;
        const Unit* me = world_ ? world_->find(p.unit) : nullptr;
        if (p.spectator) me = nullptr;
        NetPause n;
        n.phase = pause_.phase;
        n.by_team = std::uint8_t(pause_.team);
        n.votes = std::uint8_t(votes), n.voters = std::uint8_t(voters);
        n.countdown_ms = counting ? std::int32_t(std::max<std::int64_t>(0, pause_.until_ms - now)) : 0;
        n.paused_ms = still ? std::int32_t(now - pause_.from_ms) : 0;
        n.my_unpause_ms = std::int32_t(unpause_wait_ms(p));
        n.team_left_ms = me && cfg_.pause_team_s > 0 && !cfg_.practice
                             ? std::int32_t(std::max<std::int64_t>(0, std::int64_t(cfg_.pause_team_s) * 1000 - pause_.used_ms[team_slot(me->team)]))
                             : -1;
        n.my_pause_ms = !cfg_.pauses || !me ? -1 : cfg_.practice ? 0 : std::int32_t(std::max<std::int64_t>(0, p.pause_again_ms - (world_ ? world_->now_ms : 0)));
        Writer w;
        w.put(Msg::PauseState);
        w.put(n);
        w.str(by);
        send(p.peer, w, true);
    }
}

}  // namespace em::net
