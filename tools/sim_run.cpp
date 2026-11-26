// Headless bot-vs-bot match: proves the sim runs to a winner [X-21]. Usage: sim_run [minutes] [seed] [--profile] [--hash N]
// (env: EM_RULESET, EM_FEATURES, EM_MAP, EM_CUSTOM, EM_VERSION, [final-sim] EM_SWAP = the teams change sides)
#include "game/versions.hpp"
#include <chrono>
#include <ctime>
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <array>
#include <format>
#include <print>
#include <string_view>
#include <vector>

#include "game/world.hpp"
#include "game/match/maps.hpp"
#include "game/champions/custom.hpp"
#include "game/loadout/aspects.hpp"  // [final-sim] bot_loadout
#include <map>
#include <filesystem>
#include <fstream>
#include <iterator>

int main(int argc, char** argv) {
    using namespace em;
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
    cfg.features = default_features(cfg.map, cfg.ruleset);  // [U-695] (the rule set's defaults; EM_FEATURES sets them)
    if (const char* f = std::getenv("EM_FEATURES")) cfg.features = std::uint16_t(std::atoi(f));  // [U-657] Feature bits (127 = all)
    World w(cfg);
    bool profile = false;  // [U-287]
    int hash_every = 0;    // [U-592] --hash N: print World::state_hash() every N ticks (two runs of one seed must print the same)
    for (int a = 3; a < argc; ++a) {
        if (std::string_view(argv[a]) == "--profile") profile = true;
        if (std::string_view(argv[a]) == "--hash" && a + 1 < argc) hash_every = std::max(1, std::atoi(argv[++a]));
    }
    w.profile = profile;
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
    if (const char* v = std::getenv("EM_VERSION")) {  // [U-546] a game version plays
        if (const std::string e = apply_version(v); !e.empty()) std::println("version: {}", e);
    }
    if (std::getenv("EM_CUSTOM")) {
        std::error_code ec;
        std::vector<std::filesystem::path> files;  // [final-sim] in name order (the directory's order differs between machines)
        for (const auto& f : std::filesystem::directory_iterator("custom_champions", ec))
            if (f.path().extension() == ".champ") files.push_back(f.path());
        std::ranges::sort(files);
        for (const auto& f : files) {
            std::ifstream in(f, std::ios::binary);
            static std::vector<ChampionDef> keep;  // (register_champion keeps a pointer-stable copy? keep ours alive anyway)
            keep.reserve(64);
            keep.emplace_back();
            if (parse_champion_text(std::string((std::istreambuf_iterator<char>(in)), {}), keep.back()).empty()) own.push_back(register_champion(keep.back()));
        }
        std::println("own champions in this match: {}", own.size());
    }
    for (int i = 0; i < nt * ts; ++i) {
        const int champ = i < int(own.size()) ? own[std::size_t(i)] : i % int(champions().size());  // [final-sim] every own champion plays (both teams: up to 2 × team size)
        // [final-sim] EM_SWAP=1: the two teams' champions change sides (does a side win, or a team of champions?)
        const int ti = nt == 2 && std::getenv("EM_SWAP") ? 1 - i / ts : i / ts;
        w.add_champion(team_of_index(ti), champ, int(i % 2), -1, -1, true, -1, "", bot_loadout(champ));  // [final-sim] the server's bot loadout
    }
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
        std::int64_t first_altar = -1, first_boss = -1, first_turret = -1, first_inhib = -1, cs_10[2] = {};
    } obj;
    std::map<std::uint32_t, Team> altar_owner;
    std::map<std::uint32_t, bool> boss_alive, struct_alive;
    static constexpr const char* kTimeNames[] = {"dead", "home", "farm", "lane", "fight", "mode", "epic", "push", "help", "jungle"};
    std::array<std::int64_t, std::size(kTimeNames)> bot_time{};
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
                    ++(turret ? obj.turrets : obj.inhibs)[1 - int(u.team)];  // (counted for the team that took it)
                    std::int64_t& first = turret ? obj.first_turret : obj.first_inhib;
                    if (first < 0) first = w.now_ms;
                }
                it->second = u.alive;
            }
        }
        if (w.now_ms == 10 * 60'000)
            for (const Unit& u : w.units)
                if (u.kind == UnitKind::Champion && int(u.team) < 2) obj.cs_10[int(u.team)] += u.cs;
        if (w.tick % 16) return;
        for (const Unit& u : w.units) {
            if (u.kind != UnitKind::Champion || !u.bot || u.master) continue;
            int k = 0;
            if (!u.alive) k = 0;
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
        }
    };
    const auto t0 = std::chrono::steady_clock::now();
    std::size_t feed_seen = 0;
    // [U-573] bot quality: champion deaths near an enemy turret (dives), and the worst bots part of one tick
    std::vector<char> was_alive(w.units.size(), 1);
    int tower_deaths = 0, deaths = 0;
    double bots_max = 0;
    double minute_ms = 0;  // [U-572] the tick time of each minute: does the match get slower as it goes on?
    while (!w.over && w.now_ms < std::int64_t(minutes) * 60'000) {
        const auto s0 = std::chrono::steady_clock::now();
        const std::clock_t c0 = std::clock();
        w.step();
        const double cpu_ms = double(std::clock() - c0) * 1'000.0 / CLOCKS_PER_SEC;
        count_uses();
        if (cfg.preset) watch();  // [tune-3v3]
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
                for (const Unit& t : w.units)
                    if (t.alive && (t.kind == UnitKind::Turret || t.kind == UnitKind::Nexus) && t.team != u.team &&
                        dist2(t.ux(), t.uy(), u.ux(), u.uy()) < 900LL * 900) {
                        ++tower_deaths;
                        break;
                    }
            }
            was_alive[i] = u.alive;
        }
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
        std::println("  cs/min per team {:.1f}-{:.1f}  (to 10:00: {:.1f}-{:.1f})", cs[0] / mins, cs[1] / mins, obj.cs_10[0] / 10.0, obj.cs_10[1] / 10.0);
        std::int64_t all = 0;
        for (const std::int64_t t : bot_time) all += t;
        std::string tl;
        for (std::size_t k = 0; k < bot_time.size(); ++k) tl += std::format(" {} {:.0f}%", kTimeNames[k], 100.0 * double(bot_time[k]) / double(std::max<std::int64_t>(1, all)));
        std::println("  bot time:{}", tl);
    }
    for (const Unit& u : w.units)
        if (u.kind == UnitKind::Champion)
            std::println("  {:<15} {} lvl {:>2}  {}/{}/{}  cs {:>3}  gold {:>5}  items {}  F {} / G {}  aspects {:06b}", u.name,
                         u.team == Team::FireNation ? "Fire " : "Earth", u.level, u.kills, u.deaths, u.assists, u.cs, u.gold,
                         std::count_if(u.items.begin(), u.items.end(), [](auto i) { return i >= 0; }),
                         u.skill[std::size_t(Slot::F)] ? u.skill[std::size_t(Slot::F)]->name : "-", u.skill[std::size_t(Slot::G)] ? u.skill[std::size_t(Slot::G)]->name : "-",
                         u.loadout.aspects);  // [final-sim]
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
