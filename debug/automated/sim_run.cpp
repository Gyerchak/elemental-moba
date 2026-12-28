// Headless bot-vs-bot match: proves the sim runs to a winner [X-21]. Usage: sim_run [minutes] [seed] [--profile] [--hash N]
// ([U-752] [--bots <level>[:<level>…]] the bots' levels per team (one: all teams), e.g. --bots expert:beginner; [--skills] every
// champion's casts per skill and the skills it never cast)
// (env: EM_RULESET, EM_FEATURES, EM_MAP, EM_CUSTOM, EM_VERSION, [U-719] EM_PACKS + EM_PACK_FIRST, [final-sim] EM_SWAP = the teams change sides)
// [U-769] no champion is built in: the packs are EM_PACKS (none set: the default lobby packs, as a server; "none" = no packs)
#include "core/progression.hpp"
#include "game/versions.hpp"
#include <chrono>
#include <ctime>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <array>
#include <format>
#include <print>
#include <string_view>
#include <vector>

#include "game/world.hpp"
#include "game/match/maps.hpp"
#include "game/match/pipeline.hpp"  // [U-712] set_server_rules
#include "game/champions/custom.hpp"
#include "game/match/map_file.hpp"
#include "game/packs.hpp"  // [U-719] EM_PACKS
#include "game/loadout/aspects.hpp"  // [final-sim] bot_loadout
#include <map>
#include <filesystem>
#include <fstream>
#include <iterator>

int main(int argc, char** argv) {
    using namespace em;
    if (std::getenv("EM_CUSTOM_MAPS")) load_custom_maps();
    const int minutes = argc > 1 ? std::atoi(argv[1]) : 60;
    MatchConfig cfg;
    cfg.seed = argc > 2 ? std::uint32_t(std::atoi(argv[2])) : 1;
    if (const char* rs = std::getenv("EM_RULESET")) cfg.ruleset = std::uint8_t(std::atoi(rs));  // [U-416] 1 LoL-like, 2 Dota-like
    if (const char* mp = std::getenv("EM_MAP")) cfg.map = std::uint8_t(std::max(0, map_index(mp)));  // [U-420] e.g. twisted_grove
    if (const char* pr = std::getenv("EM_PRESET")) {  // [U-695] a League mode preset by its id (its own map unless EM_MAP says another)
        for (std::size_t i = 0; i < mode_presets().size(); ++i)
            if (mode_presets()[i].id == pr) {
                cfg.preset = std::uint8_t(i);
                if (!std::getenv("EM_MAP") && !mode_presets()[i].map.empty()) cfg.map = std::uint8_t(std::max(0, map_index(mode_presets()[i].map)));
            }
        if (!cfg.preset) std::println("unknown preset {}", pr);
    }
    // [U-712] the server's rule lines (before the world: its units take them), e.g. "hitbox.system core; turn.system dota"
    // ([U-732] and before the features: the game key talents changes them)
    if (const char* r = std::getenv("EM_RULES")) set_server_rules(r);
    // [U-769] the packs: EM_PACKS, else the default lobby packs (as a server without a list); "none" = no packs
    const char* pk_env = std::getenv("EM_PACKS");
    const std::string packs = !pk_env ? default_lobby_packs() : std::string_view(pk_env) == "none" ? std::string() : std::string(pk_env);
    set_pack_data(pack_data_text(split_pack_list(packs)));  // [U-719] the packs' data (rules)
    // The World constructor already places every tower and camp. Apply the
    // chosen version at the same point as the lobby, before taking defaults.
    if (const char* v = std::getenv("EM_VERSION"))
        if (const auto error = apply_version(v); !error.empty()) {
            std::println(stderr, "version {}: {}", v, error);
            return 1;
        }
    cfg.features = default_features(cfg.map, cfg.ruleset);
    if (const char* f = std::getenv("EM_FEATURES")) cfg.features = std::uint16_t(std::atoi(f));
    bool profile = false;  // [U-287]
    int hash_every = 0;    // [U-592] --hash N: print World::state_hash() every N ticks (two runs of one seed must print the same)
    std::vector<BotLevel> team_level;  // [U-752] --bots: per team (the last one for the teams after it)
    std::string_view drill;  // [U-752] --drill mid|pond|retreat|close|assist (debug/automated/bot_coverage.py)
    bool skills_report = false;        // [U-752] --skills
    for (int a = 3; a < argc; ++a) {
        if (std::string_view(argv[a]) == "--drill") {
            if (++a == argc) return std::println("expected mid, pond, retreat, close or assist"), 1;
            drill = argv[a];
            if (drill != "mid" && drill != "pond" && drill != "retreat" && drill != "close" && drill != "assist") return std::println("unknown drill {}", drill), 1;
            if (cfg.map || cfg.preset) return std::println("drills use the default map"), 1;
            cfg.start_ms = drill == "pond" ? 510'000 : 56 * 60'000;  // dim night at the pond, full moon otherwise
            skills_report = true;
        }
        if (std::string_view(argv[a]) == "--profile") profile = true;
        if (std::string_view(argv[a]) == "--hash" && a + 1 < argc) hash_every = std::max(1, std::atoi(argv[++a]));
        if (std::string_view(argv[a]) == "--skills") skills_report = true;
        if (std::string_view(argv[a]) == "--bots" && a + 1 < argc)
            for (std::string_view list = argv[++a]; !list.empty();) {
                const std::size_t cut = std::min(list.find(':'), list.size());
                const int l = bot_level_index(list.substr(0, cut));
                if (l < 0) return std::println("unknown bot level {} (intro, beginner, intermediate, expert, master)", list.substr(0, cut)), 1;
                team_level.push_back(BotLevel(l));
                list.remove_prefix(std::min(list.size(), cut + 1));
            }
    }
    World w(cfg);
    w.profile = profile;
    w.stuck_watch = true;  // [U-758]
    struct Slow {
        double ms;
        std::uint64_t tick;
        std::array<double, World::kProfParts> parts;
        double cpu = 0;  // [final-sim] the CPU time of the tick (wall time counts the moments other programs had the core)
        std::string who;  // [final-sim] the slowest unit step of the tick (only for slow ticks)
    };
    std::vector<Slow> slow;
    std::array<double, World::kProfParts> total{};
    // [U-420] 5 v 5, 3 v 3 … ([U-695] a mode's own team size and team count: match.team_size, match.teams)
    const int ts = mode_on(MB::Match) && mode_rules()[MK::TeamSize] > 0 ? mode_rules()[MK::TeamSize] : cur_map().team_size;
    const int nt = w.modes.teams;
    // [U-469] EM_CUSTOM=1: the own champions (custom_champions/*.champ) play too — the first players (Fire, then Earth)
    std::vector<int> own;
    if (std::getenv("EM_CUSTOM")) {
        std::error_code ec;
        std::vector<std::filesystem::path> files;  // [final-sim] in name order (the directory's order differs between machines)
        for (const auto& f : std::filesystem::directory_iterator("custom_champions", ec))
            if (f.path().extension() == ".champ") files.push_back(f.path());
        std::ranges::sort(files);
        for (const auto& f : files) {
            std::ifstream in(f, std::ios::binary);
            ChampionDef def;
            if (parse_champion_text(std::string((std::istreambuf_iterator<char>(in)), {}), def).empty())
                if (const int c = register_champion(def); c >= 0) own.push_back(c);  // ([roster16] a refused one (−1, logged) does not play)
        }
        std::println("own champions in this match: {}", own.size());
    }
    // [U-719] the champions the packs carry play too (after the own ones, as the server puts them); EM_PACK_FIRST=k
    // starts at the k-th of them (so other ones get the slots)
    if (!packs.empty()) {
        std::vector<int> carried;
        for (const auto& [file, text] : pack_champion_files(split_pack_list(packs))) {
            ChampionDef def;
            if (parse_champion_text(text, def).empty())
                if (const int c = register_champion(def); c >= 0) carried.push_back(c);
        }
        if (const char* k = std::getenv("EM_PACK_FIRST"); k && !carried.empty() && drill.empty())
            std::ranges::rotate(carried, carried.begin() + std::max(0, std::atoi(k)) % int(carried.size()));
        own.insert(own.end(), carried.begin(), carried.end());
        std::println("pack champions in this match: {}", carried.size());
    }
    if (champions().empty()) return std::println("no champions: no pack carries one (EM_PACKS) and no own one (EM_CUSTOM)"), 1;  // [U-769]
    // [U-752] Drills rotate local champions too, so no one always occupies the same seat.
    if (const char* k = std::getenv("EM_PACK_FIRST"); k && !own.empty() && !drill.empty())
        std::ranges::rotate(own, own.begin() + std::max(0, std::atoi(k)) % int(own.size()));
    if (!drill.empty() && (nt != 2 || ts != 5)) return std::println("drills require 5v5"), 1;
    for (int i = 0; i < nt * ts; ++i) {
        const int champ = i < int(own.size()) ? own[std::size_t(i)] : i % int(champions().size());  // [final-sim] every own champion plays (both teams: up to 2 × team size)
        // [final-sim] EM_SWAP=1: the two teams' champions change sides (does a side win, or a team of champions?)
        const int ti = nt == 2 && std::getenv("EM_SWAP") ? 1 - i / ts : i / ts;
        const std::uint32_t id = w.add_champion(team_of_index(ti), champ, int(i % 2), -1, -1, true, -1, "", bot_loadout(champ));  // [final-sim] the server's bot loadout
        if (Unit* u = w.find(id); u && !team_level.empty()) u->botm.level = team_level[std::size_t(std::min(ti, int(team_level.size()) - 1))];  // [U-752]
        // [U-752] Exercise real AI in a short high-level skirmish. No scripted orders or cooldown resets.
        if (Unit* u = w.find(id); u && !drill.empty()) {
            w.give_xp(*u, total_xp_to(18));
            const int side = ti ? 1 : -1;
            const bool back = drill == "assist" && i % ts < 2;
            const int offset = drill == "close" ? (i % ts - 2) * 260 : (i % ts - 2) * 135;
            const int gap = back ? 1'600 : drill == "close" ? 65 : drill == "retreat" ? 205 : 125;
            u->x = u->prev_x = ((drill == "pond" ? 100 * kCellUnits : kMapUnits / 2) + offset + side * gap) * kSub;
            u->y = u->prev_y = ((drill == "pond" ? 262 * kCellUnits : kMapUnits / 2) + offset - side * gap) * kSub;
            const int health = drill == "retreat" && ti == 0 ? 24 : drill == "close" && ti == 1 ? 50 : 90;
            u->hp = u->stats.health.total() * health / 100;
            u->res = u->res_max;
        }
    }
    // [U-752] Some ally and summoner spells skip last_cast_ms. Only count cooldowns on the cast key (others can be locked).
    struct Casts { std::array<int, kSkillSlots> n{}; std::array<std::int64_t, kSkillSlots> last{}, cd{}; };
    std::map<std::uint32_t, Casts> casts;
    auto count_casts = [&] {
        for (const Unit& u : w.units) {
            if (u.kind != UnitKind::Champion || u.master) continue;
            Casts& c = casts[u.id];
            for (std::size_t s = 0; s < std::size_t(kSkillSlots); ++s) {
                const std::int64_t last = u.ab[s].last_cast_ms, cd = u.ab[s].cd_end_ms;
                if (u.skill[s] && ((last != c.last[s] && last >= 0) || (u.cast.slot == s && cd > c.cd[s] && cd > w.now_ms && c.last[s] == last))) ++c.n[s];
                c.last[s] = last, c.cd[s] = cd;
            }
        }
    };
    // [final-sim] how often the bots use the newer mechanics (a cast = a key's cooldown started)
    struct Uses {
        int summon_casts = 0, summons = 0, scepter_casts = 0, new_special_casts = 0, special_casts = 0, summoner_casts = 0, evolved_casts = 0,
            aspect_casts = 0, shrine_wakes = 0, deployables = 0, courier_deaths = 0;
    } uses;
    static constexpr std::string_view kNewSpecials[] = {"Iron Armour", "Earth Tide", "Dust Sweep", "Air Jab", "Keen Hearing", "Ice Stomp",
                                                        "Nature Bending", "Energy Bending", "Flowing Flame", "Flame Spin", "Snow Gust"};
    std::map<std::uint32_t, std::array<std::int64_t, std::size_t(Slot::Count)>> cds;
    std::map<std::uint32_t, std::int64_t> shrine_until;
    std::map<std::uint32_t, bool> courier_alive;
    std::uint32_t seen_id = 0;
    auto count_uses = [&] {
        std::uint32_t top = seen_id;
        for (const Unit& u : w.units) {
            if (u.id > seen_id) {
                top = std::max(top, u.id);
                uses.summons += u.master && u.summon_def;
                uses.deployables += u.still == 3;
            }
            if (u.still == 1) {
                if (auto& was = shrine_until[u.id]; u.still_until > was) was = u.still_until, ++uses.shrine_wakes;
            } else if (u.still == 2) {
                if (auto [it, fresh] = courier_alive.try_emplace(u.id, u.alive); !fresh && it->second && !u.alive) ++uses.courier_deaths, it->second = false;
                else it->second = u.alive;
            }
            if (u.kind != UnitKind::Champion || u.master) continue;
            auto& cd = cds[u.id];
            const ChampionDef& c = champions()[std::size_t(u.champ)];
            for (std::size_t s = 0; s < cd.size(); ++s) {
                const std::int64_t now = u.ab[s].cd_end_ms;
                const SkillDef* d = u.skill[s];
                if (now > cd[s] && now > w.now_ms && d) {
                    uses.summon_casts += d->summon > 0 || d->summon_move;
                    uses.scepter_casts += u.scepter_slot == s;
                    if (s == std::size_t(Slot::F) || s == std::size_t(Slot::G)) {
                        ++uses.special_casts;
                        uses.summoner_casts += d->summoner != 0;
                        uses.new_special_casts += std::ranges::find(kNewSpecials, d->name) != std::end(kNewSpecials);
                    }
                    bool evolved = false;
                    for (const SkillDef& e : c.evolved) evolved |= d == &e;
                    uses.evolved_casts += evolved;
                    const SkillDef* own = s == std::size_t(Slot::W) ? &c.w : s == std::size_t(Slot::E) ? &c.e : s == std::size_t(Slot::R) ? &c.r
                                        : s == std::size_t(Slot::T) ? &c.t : s == std::size_t(Slot::Y) ? &c.y : nullptr;
                    uses.aspect_casts += own && d != own && !evolved && u.scepter_slot != s && aspect_skill(u.champ, int(s), u.loadout.aspects) == d;
                }
                cd[s] = now;
            }
        }
        seen_id = top;
    };
    // [tune-3v3] the objectives of a mode match (altars taken, the Web Mother, first turret / inhibitor) and where each bot's time goes
    // (sampled 8 times a second): dead, at home, the lane with enemy minions near (farming), the lane without, a fight, a mode goal
    // (altar / bloom), an epic monster, a push, defending / joining, the jungle
    struct Objectives {
        int altars[2] = {}, boss_kills[2] = {}, turrets[2] = {}, inhibs[2] = {};
        std::int64_t first_altar = -1, first_boss = -1, first_turret = -1, first_inhib = -1, cs_10[2] = {}, cs_90[2] = {};
    } obj;
    std::map<std::uint32_t, Team> altar_owner;
    std::map<std::uint32_t, bool> boss_alive, struct_alive, minion_alive;
    int minion_deaths[2] = {}, minion_near[2] = {};
    // the Crest (study T06): the most minions under it at once, minions feared, turrets taken by a team while it carries the Crest / not
    // (and how long each team carried it)
    int crest_max = 0, fears = 0, crest_turrets = 0, plain_turrets = 0;
    std::int64_t crest_ticks = 0, plain_ticks = 0;
    std::map<std::uint32_t, bool> feared;  // lane minions of the OTHER team that died (to 10:00) / with one of the team's champions near
    struct Attempt { std::int64_t at = -1; int near[2] = {}; int lowest = 100; };  // the Web Mother: a fight on her (from 97 % down) …
    Attempt web;
    std::string attempts;  // … and how each ended (killed / let go), with how many of each team were at her
    static constexpr const char* kTimeNames[] = {"dead", "home", "farm", "lane", "fight", "mode", "epic", "push", "help", "jungle", "stuck"};
    std::array<std::int64_t, std::size(kTimeNames)> bot_time{};
    std::int64_t minion_stuck = 0, minion_samples = 0;  // [U-714] lane minions whose move has not moved for over 2 s (narrow places)
    int minion_stuck_max = 0;
    std::map<std::uint32_t, std::array<std::int64_t, std::size(kTimeNames)>> early_time;  // each bot's, to 10:00
    const auto watch = [&] {
        for (const Unit& u : w.units) {
            if (u.name == "Spirit Altar") {
                auto [it, fresh] = altar_owner.try_emplace(u.id, u.team);
                if (!fresh && it->second != u.team && int(u.team) < 2) {
                    ++obj.altars[int(u.team)];
                    if (obj.first_altar < 0) obj.first_altar = w.now_ms;
                }
                it->second = u.team;
            }
            if (u.kind == UnitKind::Boss && u.obj) {
                const int pct = u.alive ? int(std::int64_t(u.hp) * 100 / std::max(1, u.stats.health.total())) : 0;
                if (u.alive && web.at < 0 && pct < 97) {
                    web = {w.now_ms, {0, 0}, pct};
                    for (const Unit& c : w.units)
                        if (c.kind == UnitKind::Champion && c.alive && int(c.team) < 2 && dist2(c.ux(), c.uy(), u.ux(), u.uy()) < 1'500LL * 1'500) ++web.near[int(c.team)];
                }
                if (web.at >= 0) {
                    web.lowest = std::min(web.lowest, pct);
                    if (!u.alive || pct >= 100) {
                        attempts += std::format(" {}:{:02}(F{} E{} low {}% {})", web.at / 60'000, web.at / 1'000 % 60, web.near[0], web.near[1], web.lowest,
                                                u.alive ? "let go" : "killed");
                        web.at = -1;
                    }
                }
                auto [it, fresh] = boss_alive.try_emplace(u.id, u.alive);
                if (!fresh && it->second && !u.alive) {
                    int best = -1;  // (the team that carries the buff now: its champions are ghosted)
                    for (const Unit& c : w.units)
                        if (c.kind == UnitKind::Champion && c.ghost_until > w.now_ms && int(c.team) < 2) best = int(c.team);
                    if (best >= 0) ++obj.boss_kills[best];
                    if (obj.first_boss < 0) obj.first_boss = w.now_ms;
                }
                it->second = u.alive;
            }
            if ((u.kind == UnitKind::Turret || u.kind == UnitKind::Inhibitor) && int(u.team) < 2) {
                auto [it, fresh] = struct_alive.try_emplace(u.id, u.alive);
                if (!fresh && it->second && !u.alive) {
                    const bool turret = u.kind == UnitKind::Turret;
                    if (turret) ++(w.modes.crest_until[std::size_t(1 - int(u.team))] > w.now_ms ? crest_turrets : plain_turrets);
                    ++(turret ? obj.turrets : obj.inhibs)[1 - int(u.team)];  // (counted for the team that took it)
                    std::int64_t& first = turret ? obj.first_turret : obj.first_inhib;
                    if (first < 0) first = w.now_ms;
                }
                it->second = u.alive;
            }
        }
        if (w.now_ms <= 10 * 60'000)
            for (const Unit& m : w.units) {
                if (m.kind != UnitKind::Minion || m.still || m.master || int(m.team) >= 2) continue;
                auto [it, fresh] = minion_alive.try_emplace(m.id, m.alive);
                if (!fresh && it->second && !m.alive) {
                    const int t = 1 - int(m.team);
                    ++minion_deaths[t];
                    for (const Unit& c : w.units)
                        if (c.kind == UnitKind::Champion && c.alive && int(c.team) == t && dist2(c.ux(), c.uy(), m.ux(), m.uy()) < 1'000LL * 1'000) {
                            ++minion_near[t];
                            break;
                        }
                }
                it->second = m.alive;
            }
        if (w.now_ms == 10 * 60'000 || w.now_ms == 90'000)  // (the study's measure: from 1:30 to 10:00)
            for (const Unit& u : w.units)
                if (u.kind == UnitKind::Champion && int(u.team) < 2) (w.now_ms == 90'000 ? obj.cs_90 : obj.cs_10)[int(u.team)] += u.cs;
        for (int t = 0; t < 2; ++t) ++(w.modes.crest_until[std::size_t(t)] > w.now_ms ? crest_ticks : plain_ticks);
        if (w.tick % 16) return;
        int buffed = 0;
        for (const Unit& m : w.units) {
            if (m.kind != UnitKind::Minion || m.still || m.master) continue;
            buffed += m.alive && m.crest_until > 0;
            const bool f = m.alive && m.st.has(StatusKind::Fear);
            auto [it, fresh] = feared.try_emplace(m.id, f);
            if (f && !it->second) ++fears;
            it->second = f;
        }
        crest_max = std::max(crest_max, buffed);
    };
    // [U-758] The movement summary is printed for default games too. Keep this sampler
    // independent of the preset-specific objective counters above.
    const auto watch_movement = [&] {
        if (w.tick % 16) return;
        {  // [U-714]
            int now = 0;
            for (const Unit& m : w.units)
                if (m.kind == UnitKind::Minion && m.alive && !m.still && !m.master) ++minion_samples, now += m.stuck_ms > 2'000;
            minion_stuck += now, minion_stuck_max = std::max(minion_stuck_max, now);
        }
        for (const Unit& u : w.units) {
            if (u.kind != UnitKind::Champion || !u.bot || u.master) continue;
            int k = 0;
            if (!u.alive) k = 0;
            else if (!u.moving && u.stuck_ms > 1'000 && (u.order.kind == OrderKind::Move || u.order.kind == OrderKind::AttackMove)) k = 10;  // (a move that does not move)
            else if (w.in_base(u)) k = 1;
            else if (u.botm.mode == 2) k = 4;
            else if (u.botm.goal == 6) k = 5;
            else if (u.botm.goal == 3) k = 6;
            else if (u.botm.goal == 4) k = 7;
            else if (u.botm.goal == 1 || u.botm.goal == 2) k = 8;
            else if (u.botm.goal == 5) k = 9;
            else {
                bool foes = false;
                for (const Unit& m : w.units)
                    foes |= m.alive && m.kind == UnitKind::Minion && !m.still && !m.master && m.team != u.team && m.team != Team::Neutral &&
                            dist2(m.ux(), m.uy(), u.ux(), u.uy()) < 1'000LL * 1'000;
                k = foes ? 2 : 3;
            }
            ++bot_time[std::size_t(k)];
            if (cfg.preset && w.now_ms <= 10 * 60'000) ++early_time[u.id][std::size_t(k)];
        }
    };
    const auto t0 = std::chrono::steady_clock::now();
    std::size_t feed_seen = 0;
    // [U-573] bot quality: champion deaths near an enemy turret (dives), and the worst bots part of one tick
    std::vector<char> was_alive(w.units.size(), 1);
    int tower_deaths = 0, deaths = 0;
    // [U-710] the fountains: champions killed by one (per team), the spirits' wakes, the first tick a fountain hit anyone
    int fountain_deaths[2] = {}, spirit_wakes = 0;
    std::uint64_t first_fountain_tick = 0;
    std::vector<std::int32_t> spirit_size;
    double bots_max = 0;
    double minute_ms = 0;  // [U-572] the tick time of each minute: does the match get slower as it goes on?
    const auto duration = drill.empty() ? std::int64_t(minutes) * 60'000 : 18'000;
    while (!w.over && w.now_ms < duration) {
        const auto s0 = std::chrono::steady_clock::now();
        const std::clock_t c0 = std::clock();
        w.step();
        const double cpu_ms = double(std::clock() - c0) * 1'000.0 / CLOCKS_PER_SEC;
        count_uses();
        count_casts();  // [U-752]
        if (cfg.preset) watch();  // [tune-3v3]
        watch_movement();
        if (const char* tr = std::getenv("EM_TRACE"); tr && w.tick % 256 == 0)  // [tune-3v3] EM_TRACE=<champion>: where it is and what it does, every 2 s
            for (const Unit& u : w.units)
                if (u.kind == UnitKind::Champion && u.name == tr) {
                    std::int64_t em = -1, am = -1;
                    for (const Unit& m : w.units)
                        if (m.alive && m.kind == UnitKind::Minion && !m.still && !m.master && m.team != Team::Neutral) {
                            const std::int64_t d = isqrt(dist2(m.ux(), m.uy(), u.ux(), u.uy()));
                            std::int64_t& b = m.team == u.team ? am : em;
                            if (b < 0 || d < b) b = d;
                        }
                    std::println("trace {:>4}s {} cell {} {} hp {} goal {} mode {} order {} to {} {} path {}/{}{} lane {}  nearest enemy minion {} allied {}", w.now_ms / 1000,
                                 u.alive ? "alive" : "dead ", u.ux() / kCellUnits, u.uy() / kCellUnits, u.hp / 100, int(u.botm.goal), int(u.botm.mode), int(u.order.kind),
                                 u.order.x / kCellUnits, u.order.y / kCellUnits, u.path_i, u.path.size(), u.path_pending ? " pending" : "", int(u.botm.lane), em, am);
                    if (std::getenv("EM_TRACE_MORE")) {
                        std::string st;
                        for (int i = 0; i < u.st.size(); ++i) st += std::format(" {}:{}", int(u.st[i].kind), u.st[i].value);
                        std::println("      channel {} speed {} can_move {} moving {} casting {} stuck {} statuses{}", u.channel_end_ms, u.stats.move_speed.total() / 100, u.st.can_move(),
                                     u.moving, u.casting, u.stuck_ms, st);
                        for (const Unit& o : w.units)
                            if (o.id != u.id && dist2(o.ux(), o.uy(), u.ux(), u.uy()) < 250LL * 250)
                                std::println("      near: {} (kind {} team {} alive {} still {} collide {}) at {} {}", o.name, int(o.kind), int(o.team), o.alive, int(o.still),
                                             int(o.collide), o.ux() - u.ux(), o.uy() - u.uy());
                        if (!u.path.empty()) {
                            std::string ps;
                            for (const auto& [px, py] : u.path) ps += std::format(" ({},{})", px, py);
                            std::println("      path:{}", ps);
                        }
                    }
                }
        if (hash_every && w.tick % std::uint64_t(hash_every) == 0) std::println("hash {} {:016x}", w.tick, w.state_hash());
        if (profile) {
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s0).count();
            for (int k = 0; k < World::kProfParts; ++k) total[std::size_t(k)] += w.prof_ms[std::size_t(k)];
            std::string who;
            if (cpu_ms > 3.0)
                if (const Unit* su = w.find(w.prof_unit))
                    who = std::format(" — slowest unit {} ({} ms; kind {} order {}{}{}), path cells {}", su->name, std::lround(w.prof_unit_ms * 10) / 10.0, int(su->kind),
                                      int(su->order.kind), su->alive ? "" : ", dead", su->casting ? ", casting" : "", w.prof_path_cells);
            slow.push_back({ms, w.tick, w.prof_ms, cpu_ms, std::move(who)});
            minute_ms += ms;
            if (slow.size() > 4'000) {  // keep the 20 slowest ([final-sim] by CPU time)
                std::ranges::sort(slow, std::greater{}, &Slow::cpu);
                slow.resize(20);
            }
        }
        for (; feed_seen < w.feed.size(); ++feed_seen) {}
        if (profile) bots_max = std::max(bots_max, w.prof_ms[1]);
        was_alive.resize(w.units.size(), 1);
        for (std::size_t i = 0; i < w.units.size(); ++i) {
            const Unit& u = w.units[i];
            if (u.kind != UnitKind::Champion) continue;
            if (was_alive[i] && !u.alive) {
                ++deaths;
                if (!u.taken.empty() && u.taken.back().tag.from == DmgFrom::Fountain && int(u.team) < 2) ++fountain_deaths[int(u.team)];  // [U-710]
                for (const Unit& t : w.units)
                    if (t.alive && (t.kind == UnitKind::Turret || t.kind == UnitKind::Nexus) && t.team != u.team &&
                        dist2(t.ux(), t.uy(), u.ux(), u.uy()) < 900LL * 900) {
                        ++tower_deaths;
                        break;
                    }
            }
            was_alive[i] = u.alive;
        }
        if (!first_fountain_tick)  // [U-710]
            for (const HitEvent& h : w.hits)
                if (h.flags & kHitFountain) first_fountain_tick = w.tick;
        spirit_size.resize(w.spirits.size());
        for (std::size_t i = 0; i < w.spirits.size(); ++i) spirit_wakes += spirit_size[i] == 0 && w.spirits[i].size > 0, spirit_size[i] = w.spirits[i].size;
        if (w.tick % (128 * 60) == 0) {
            int st[2] = {}, lvl[2] = {}, units = 0;
            for (const Unit& u : w.units) {
                ++units;
                if (int(u.team) >= 2) continue;  // ([U-695] the Fire and Earth columns only)
                if (u.alive && (u.kind == UnitKind::Turret || u.kind == UnitKind::Inhibitor)) ++st[int(u.team)];
                if (u.kind == UnitKind::Champion) lvl[int(u.team)] += u.level;
            }
            std::println("{:>3} min  kills {:>2}-{:<2}  structures {:>2}-{:<2}  avg lvl {:.1f}-{:.1f}  units {:>3}  fx {:>3}  tick {:.3f} ms  clouds {}  feed {}",
                         w.now_ms / 60'000, w.team_kills[0], w.team_kills[1], st[0], st[1], lvl[0] / double(ts), lvl[1] / double(ts),  // ([tune-3v3] the team size, not 5)
                         units, w.fx.size(), minute_ms / (128.0 * 60), w.clouds.size(), w.feed.size());
            minute_ms = 0;
        }
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::println("ticks {}  real {:.1f} s  → {:.0f} ticks/s ({}x real time at 128 Hz)", w.tick, secs, w.tick / secs,
                 int(w.tick / secs / 128));
    if (profile) {  // [U-287] where the time goes, and the worst ticks (budget at 128 Hz = 7.8 ms)
        std::ranges::sort(slow, std::greater{}, &Slow::cpu);
        std::println("average ms per tick by part:");
        for (int k = 0; k < World::kProfParts; ++k) std::println("  {:<10} {:.4f}", World::kProfNames[k], total[std::size_t(k)] / double(w.tick));
        std::println("slowest ticks (by CPU time; the parts are wall time):");
        for (std::size_t i = 0; i < slow.size() && i < 12; ++i) {
            std::string parts;
            for (int k = 0; k < World::kProfParts; ++k)
                if (slow[i].parts[std::size_t(k)] > 0.3) parts += std::format(" {} {:.1f}", World::kProfNames[k], slow[i].parts[std::size_t(k)]);
            std::println("  tick {:>7} ({:>5.1f} s)  cpu {:6.2f} ms  wall {:6.2f} ms:{}{}", slow[i].tick, double(slow[i].tick) / 128.0, slow[i].cpu, slow[i].ms, parts, slow[i].who);
        }
    }
    {  // [U-573] summary for comparing bot versions
        int cs = 0;
        for (const Unit& u : w.units) cs += u.kind == UnitKind::Champion ? u.cs : 0;
        const double mins = double(w.now_ms) / 60'000.0;
        std::println("summary: length {:.1f} min  deaths {}  under enemy towers {}  cs/min per champion {:.2f}  bots max {:.2f} ms",
                     mins, deaths, tower_deaths, cs / std::max(0.01, mins) / double(2 * ts), bots_max);
        std::int64_t all = 0;  // [U-714] stuck in narrow places: the bots' "a move that does not move" time, lane minions not moving for 2 s
        for (const std::int64_t t : bot_time) all += t;
        std::println("stuck: bots {:.2f} % of their time, lane minions {:.2f} % (most at once {})", 100.0 * double(bot_time.back()) / double(std::max<std::int64_t>(1, all)),
                     100.0 * double(minion_stuck) / double(std::max<std::int64_t>(1, minion_samples)), minion_stuck_max);
        // [U-758] World::measure_stuck: wanting to walk, not 24 units on in 0.5 s; what was one step ahead; the worst places
        const World::StuckStats& s = w.stuck;
        const double hz = 128.0;
        for (std::size_t k = 0; k < 4; ++k) {
            std::int64_t n = 0;
            std::string why;
            for (std::size_t c = 0; c < s.ticks[k].size(); ++c) {
                n += s.ticks[k][c];
                if (s.ticks[k][c]) why += std::format(" {} {:.0f}", World::kStuckWhyNames[c], double(s.ticks[k][c]) / hz);
            }
            std::println("stuck {:<9} {:6.2f} % of {:.0f} s walking: {:.0f} s ({} spells, longest {:.1f} s){}", World::kStuckWhoNames[k],
                         100.0 * double(n) / double(std::max<std::int64_t>(1, s.walking[k])), double(s.walking[k]) / hz, double(n) / hz, s.spells[k],
                         double(s.longest_ms[k]) / 1000.0, why);
        }
        std::vector<std::pair<std::int64_t, std::uint32_t>> worst;
        for (const auto& [sq, t] : s.where) {
            std::int64_t n = 0;
            for (const std::int64_t x : t) n += x;
            worst.push_back({n, sq});
        }
        std::ranges::sort(worst, std::greater{});
        std::string places;
        for (std::size_t i = 0; i < worst.size() && i < 8; ++i) {
            const auto& t = s.where.at(worst[i].second);
            const std::size_t top = std::size_t(std::ranges::max_element(t) - t.begin());
            places += std::format(" ({},{}) {:.0f} s {};", worst[i].second % 64 * 8 + 4, worst[i].second / 64 * 8 + 4, double(worst[i].first) / hz, World::kStuckWhyNames[top]);
        }
        std::println("stuck places (cells):{}", places);
    }
    {  // [final-sim]
        int chimes = 0, scepters = 0;
        for (const Unit& u : w.units) chimes += u.kind == UnitKind::Champion ? u.pickups : 0, scepters += u.kind == UnitKind::Champion && u.scepter;
        std::println("uses: summon casts {} (summons {})  scepter carriers {} casts {}  specials casts {} (new ones {}, summoner spells {})  evolved casts {}  "
                     "aspect skill casts {}  chimes {}  shrine wakes {}  deployables {}  couriers killed {}",
                     uses.summon_casts, uses.summons, scepters, uses.scepter_casts, uses.special_casts, uses.new_special_casts, uses.summoner_casts,
                     uses.evolved_casts, uses.aspect_casts, chimes, uses.shrine_wakes, uses.deployables, uses.courier_deaths);
    }
    {  // [U-695] the sections' systems used in this match (World::uses)
        const World::SectionUses& s = w.uses;
        std::println("section uses: runes {}  buybacks {}  courier calls {}  wards {}  camp stacks {}  map objects {}  colossus kills {}  idol kills {}  "
                     "glyphs {}  talents {}  neutral items {}  pots {}  smite bosses {}  smite buffs {}",
                     s.runes, s.buybacks, s.courier_calls, s.wards, s.stacks, s.map_objects, s.colossus, s.idols, s.glyphs, s.talents, s.neutral_items, s.pots,
                     s.smite_bosses, s.smite_buffs);
    }
    {  // [U-710]
        static constexpr const char* kKinds[] = {"none", "spirit", "League-like", "Dota-like", "Smite-like"};
        std::println("fountains: {}  spirit wakes {}  champions killed by a fountain {}-{}  first fountain hit at tick {}", kKinds[int(w.fountain_kind())],
                     spirit_wakes, fountain_deaths[0], fountain_deaths[1], first_fountain_tick);
    }
    {  // [U-752] per team: its bots' level, kills, deaths, CS and casts a minute per champion
        const double mins = std::max(0.01, double(w.now_ms) / 60'000.0);
        for (int t = 0; t < nt; ++t) {
            int n = 0, kills = 0, deaths_t = 0, cs = 0, cast_n = 0;
            BotLevel lv = kDefaultBotLevel;
            for (const Unit& u : w.units)
                if (u.kind == UnitKind::Champion && !u.master && team_index(u.team) == t) {
                    ++n, kills += u.kills, deaths_t += u.deaths, cs += u.cs, lv = u.botm.level;
                    for (const int k : casts[u.id].n) cast_n += k;
                }
            std::println("team {} {:<12} kills {:>3}  deaths {:>3}  cs/min {:.2f}  casts/min {:.2f}  (per champion)", t + 1, kBotLevelNames[int(lv)], kills, deaths_t,
                         cs / mins / std::max(1, n), cast_n / mins / std::max(1, n));
        }
    }
    if (skills_report)  // [U-752] every champion's casts per key, and what it never cast
        for (const Unit& u : w.units) {
            if (u.kind != UnitKind::Champion || u.master) continue;
            const Casts& c = casts[u.id];
            std::string row, never;
            for (std::size_t s = 1; s < std::size_t(kSkillSlots); ++s) {
                const SkillDef* d = u.skill[s];
                if (!d || d->kind == SkillKind::None) continue;
                static constexpr const char* kKeys = "PQWERTYFG";
                if (!drill.empty() && s < std::size_t(Slot::F) && d->kind != SkillKind::Passive)
                    std::println("drill\t{}\t{}\t{}\t{}\t{}\t{}\t{}", u.name, kKeys[s], d->name, kSkillKindNames[std::size_t(d->kind)],
                                 u.level, u.ab[s].rank, c.n[s]);
                row += std::format(" {}:{}", kKeys[s], c.n[s]);
                if (c.n[s] == 0 && d->kind != SkillKind::Passive) never += std::format(" {}={}({})", kKeys[s], d->name, kSkillKindNames[std::size_t(d->kind)]);
            }
            std::println("skills {:<16}{}{}", u.name, row, never.empty() ? "" : "  never:" + never);
        }
    std::println("result: {}", !w.over ? "no winner yet" : w.winner == Team::FireNation ? "FIRE NATION WINS" : w.winner == Team::EarthNation ? "EARTH NATION WINS"
                                                                                                         : std::format("TEAM {} WINS", team_index(w.winner) + 1));
    if (cfg.preset) {  // [U-695] the mode blocks' state at the end (per team: score, Spirit Pool, place, kills; the objects)
        std::println("preset {} on {}: {} teams, bout {} phase {}", mode_presets()[cfg.preset].id, cur_map().id, w.modes.teams, w.modes.round, int(w.modes.phase));
        for (int t = 0; t < w.modes.teams; ++t) {
            const TeamMode& m = w.modes.team[std::size_t(t)];
            int champs = 0, lvl = 0;
            for (const Unit& u : w.units) champs += u.kind == UnitKind::Champion && team_index(u.team) == t, lvl += u.kind == UnitKind::Champion && team_index(u.team) == t ? u.level : 0;
            std::println("  team {}: champions {} avg lvl {:.1f}  score {}  pool {}  place {}  kills {}  cs {}", t + 1, champs, lvl / std::max(1.0, double(champs)), m.score,
                         m.health, int(m.place), m.kills, m.cs);
        }
        int objs[std::size_t(ModeObjKind::Count)] = {};
        for (const ModeObj& o : w.modes.objs) ++objs[std::size_t(o.kind)];
        std::string list;
        for (std::size_t k = 0; k < std::size(objs); ++k)
            if (objs[k]) list += std::format(" {} {}", kObjKindKeys[k], objs[k]);
        std::println("  objects:{}", list);
        // [tune-3v3] the objectives (Fire-Earth), CS a minute per team (the whole match; and to 10:00), where the bots' time went
        const auto at = [](std::int64_t ms) { return ms < 0 ? std::string("-") : std::format("{}:{:02}", ms / 60'000, ms / 1'000 % 60); };
        int cs[2] = {};
        for (const Unit& u : w.units)
            if (u.kind == UnitKind::Champion && int(u.team) < 2) cs[int(u.team)] += u.cs;
        const double mins = std::max(0.01, double(w.now_ms) / 60'000.0);
        std::println("  objectives: altars {}-{}  boss kills {}-{}  turrets {}-{}  inhibitors {}-{}  first altar {} boss {} turret {} inhibitor {}",
                     obj.altars[0], obj.altars[1], obj.boss_kills[0], obj.boss_kills[1], obj.turrets[0], obj.turrets[1], obj.inhibs[0], obj.inhibs[1],
                     at(obj.first_altar), at(obj.first_boss), at(obj.first_turret), at(obj.first_inhib));
        std::println("  cs/min per team {:.1f}-{:.1f}  (1:30 to 10:00: {:.1f}-{:.1f})", cs[0] / mins, cs[1] / mins, (obj.cs_10[0] - obj.cs_90[0]) / 8.5,
                     (obj.cs_10[1] - obj.cs_90[1]) / 8.5);
        std::println("  web mother:{}", attempts.empty() ? std::string(" no fight") : attempts);
        std::println("  enemy lane minions died to 10:00 {}-{}, with a champion of the team near {}-{}", minion_deaths[0], minion_deaths[1], minion_near[0], minion_near[1]);
        const auto per_min = [&](int n, std::int64_t ticks) { return ticks ? n * 60.0 * 128.0 / double(ticks) : 0.0; };
        std::println("  crest: most minions buffed at once {}, minions feared {}; turrets a team-minute with it {:.2f} ({} in {:.1f} min), without {:.2f} ({} in {:.1f} min)",
                     crest_max, fears, per_min(crest_turrets, crest_ticks), crest_turrets, crest_ticks / 7'680.0, per_min(plain_turrets, plain_ticks), plain_turrets,
                     plain_ticks / 7'680.0);
        std::int64_t all = 0;
        for (const std::int64_t t : bot_time) all += t;
        std::string tl;
        for (std::size_t k = 0; k < bot_time.size(); ++k) tl += std::format(" {} {:.0f}%", kTimeNames[k], 100.0 * double(bot_time[k]) / double(std::max<std::int64_t>(1, all)));
        std::println("  bot time:{}", tl);
        for (const auto& [id, t] : early_time) {
            std::int64_t n = 0;
            for (const std::int64_t x : t) n += x;
            std::string row;
            for (std::size_t k = 0; k < t.size(); ++k) row += std::format(" {} {:.0f}%", kTimeNames[k], 100.0 * double(t[k]) / double(std::max<std::int64_t>(1, n)));
            const Unit* c = w.find(id);
            std::println("  to 10:00 {:<15} lane {}{}:{}", c ? c->name : "?", c ? int(c->botm.lane) : -1, c && c->position == 1 ? " (hunter)" : "", row);
        }
    }
    for (const Unit& u : w.units)
        if (u.kind == UnitKind::Champion)
            std::println("  {:<15} {} lvl {:>2}  {}/{}/{}  cs {:>3}  gold {:>5} (earned {:>5})  items {}  F {} / G {}  aspects {:06b}  to champions {} taken {} healed {}", u.name,
                         u.team == Team::FireNation ? "Fire " : "Earth", u.level, u.kills, u.deaths, u.assists, u.cs, u.gold, u.stat_gold,  // [leftovers] (earned = the post-game gold statistic)
                         std::count_if(u.items.begin(), u.items.end(), [](auto i) { return i >= 0; }),
                         u.skill[std::size_t(Slot::F)] ? u.skill[std::size_t(Slot::F)]->name : "-", u.skill[std::size_t(Slot::G)] ? u.skill[std::size_t(Slot::G)]->name : "-",
                         u.loadout.aspects, u.stat_dmg_champs, u.stat_dmg_taken, u.stat_healing);  // [final-sim] ([U-719] damage dealt and taken)
    if (w.feature(kFeatTalents))  // [U-732] each champion's talents, tier 1 … 4 (1 left, 2 right, 3 both)
        for (const Unit& u : w.units)
            if (u.kind == UnitKind::Champion)
                std::println("  talents {:<15} lvl {:>2}  {} {} {} {}", u.name, u.level, u.talents[0], u.talents[1], u.talents[2], u.talents[3]);
    int n = 0;
    const int feed_n = std::getenv("EM_FEED") ? 100'000 : 12;  // [U-695] EM_FEED=1: the whole kill feed
    for (auto it = w.feed.rbegin(); it != w.feed.rend() && n < feed_n; ++it, ++n) std::println("  feed {:>5}s {}", it->ms / 1000, it->text);
    if (std::getenv("EM_FEED"))  // ([U-699] and what everyone carries)
        for (const Unit& u : w.units)
            if (u.kind == UnitKind::Champion) {
                std::string items;
                for (const auto i : u.items)
                    if (i >= 0) items += std::format("{}, ", kItems[std::size_t(i)].name);
                std::println("  {:<15} items: {} at cell {} {} (order {}, lane {}, goal {})", u.name, items, u.ux() / kCellUnits, u.uy() / kCellUnits, int(u.order.kind),
                             int(u.botm.lane), int(u.botm.goal));
            }
}
