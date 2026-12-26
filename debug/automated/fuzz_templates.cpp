// [U-592] Template fuzzer: own champions made of random `@` skill templates, 10 per match, bots + random commands,
// every rule set (0 … 3) and "everything allowed" (4). Each match runs in a child process (a crash, a sanitizer stop or a
// hang is caught and the seed printed). Checks: slow ticks, positions, HP, gold, stuck states, endless effects, cooldowns.
// Usage: fuzz_templates [matches] [minutes] [first seed] [mode 0..4, -1 = all]   (replay one: fuzz_templates 1 3 <seed> <mode>)
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <deque>
#include <format>
#include <limits>
#include <map>
#include <print>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "core/ward_rules.hpp"
#include "game/champions/custom.hpp"
#include "game/packs.hpp"  // [U-769] the bases
#include "game/match/game_rules.hpp"
#include "game/world.hpp"

using namespace em;

namespace {

std::uint64_t g_tick = 0;
std::vector<std::uint64_t> g_hashes;  // World::state_hash() every 256 ticks (EM_FUZZ_TWICE=1: the match runs twice, they must match)
void on_alarm(int) {  // a tick that never ends: an endless loop
    char buf[96];
    const int n = std::snprintf(buf, sizeof buf, "  FAIL hang: one tick took over 20 s (tick %llu)\n", (unsigned long long)g_tick);
    std::fflush(stdout);
    (void)!write(2, buf, std::size_t(n));
    _exit(3);
}

struct Report {
    std::map<std::string, int> fails;  // kind → count (each kind printed in full once)
    void fail(const std::string& kind, const std::string& detail) {
        if (fails[kind]++ == 0) std::println("  FAIL {}: {}", kind, detail);
    }
};

// [U-778] These bodies use a sentinel instead of a countdown. A long finite
// timer still fails, as do targetable objects such as couriers and banners.
constexpr auto kForever = std::numeric_limits<std::int64_t>::max() / 4;

bool untargetable_by_design(const Unit& u) {
    if (u.kind != UnitKind::Minion || u.untargetable_until != kForever) return false;
    switch (u.still) {
        case 1:  // shrine until vulnerable (dota.cpp)
        case 4:  // Eye of Wan Shi Tong (dota_world.cpp)
        case 5:  // Watchtower Camp
        case 6:  // Spirit Lotus Pond
            return true;
        case 8: return u.courier_of && !u.collide;  // jungle hatchling following its owner (lol_jungle.cpp)
        case kStillSpirit: return !u.collide;  // fountain guardian (fountains.cpp)
        default: break;
    }
    const WardDef* ward = ward_def_of(u.ward_id);
    return u.ward && ward && ward->spot_only && !u.collide;  // sight only, e.g. Far Glimpse
}

bool lifetime_invisibility(const Unit& u, const Status& s) {
    if (s.kind != StatusKind::Invisible || s.value != 0) return false;
    if (u.kind == UnitKind::Champion) {
        // step_stealth gives a passive (e.g. @spirit_walk) self invisibility
        // until reveal. Cast skills have a finite window, as does smoke.
        return s.source == u.id && s.until_ms == kForever && !u.stealth_end && u.stealth_def &&
               u.stealth_def->kind == SkillKind::Passive && u.stealth_def->stealth == 1;
    }
    if (u.kind != UnitKind::Minion || !u.master || s.source != u.master || s.until_ms != u.expire_ms) return false;
    const WardDef* ward = ward_def_of(u.ward_id);
    return (u.ward && ward && ward->stealth) || (u.summon_def && u.summon_def->summon_ai == 2);
}

const char* kSlots[] = {"p", "q", "w", "e", "r", "t", "y", "f", "g"};

int run_match(std::uint32_t seed, int minutes, int mode) {
    static const double slow_ms = std::getenv("EM_FUZZ_SLOW_MS") ? std::atof(std::getenv("EM_FUZZ_SLOW_MS")) : 50;  // (sanitizer builds: higher)
    std::mt19937 rng(seed * 2654435761u + std::uint32_t(mode));
    auto pick = [&](int n) { return n <= 0 ? 0 : int(rng() % std::uint32_t(n)); };
    reset_custom_champions();
    AllowList all;  // mode 4: every section on
    if (mode == 4) all.section.fill(1);
    set_version_allow(all);

    const auto tmpl = skill_template_list();
    // [U-769] the bases: the default lobby packs' champions (EM_PACKS=<pack, pack> another list; none = the neutral values)
    const char* pk = std::getenv("EM_PACKS");
    const int bases = join_pack_champions(split_pack_list(pk ? std::string(pk) : default_lobby_packs()));
    std::vector<int> champs;
    std::vector<std::string> kits;
    static std::deque<std::string> keep;
    for (int i = 0; i < 10; ++i) {
        std::string kit;
        ChampionDef c;
        for (int tries = 0;; ++tries) {  // a kit with two click-targeted skills is refused (a rule): roll again
            std::string text = bases > 0 ? std::format("base = {}\nname = Fuzz {}\n", champions()[std::size_t(pick(bases))].name, i)
                                         : std::format("name = Fuzz {}\n", i);
            kit.clear();
            for (const char* s : kSlots) {
                if (rng() % 4 == 0 && std::string_view(s) != "w") continue;  // some keys keep the base champion's skill
                const auto& t = tmpl[std::size_t(pick(int(tmpl.size())))];
                text += std::format("{} = {}\n", s, t.first);
                kit += std::format(" {}={}", s, t.first);
            }
            keep.push_back(text);
            c = ChampionDef{};
            const std::string err = parse_champion_text(keep.back(), c);
            if (err.empty()) break;
            if (err.find("click-targeted") == std::string::npos || tries > 50) {
                std::println("  FAIL parse: seed {} mode {} champion {}: {} [{}]", seed, mode, i, err, kit);
                return 1;
            }
        }
        const int idx = register_champion(c);
        if (idx < 0) {
            std::println("  (champion {} not registered:{})", i, kit);
            if (bases <= 0) return std::println("  FAIL: seed {} mode {}: no champion to play (no pack champion)", seed, mode), 1;
            champs.push_back(pick(bases));
            kits.push_back("pack");
            continue;
        }
        champs.push_back(idx);
        kits.push_back(kit);
    }
    MatchConfig cfg;
    cfg.seed = seed;
    cfg.ruleset = std::uint8_t(mode < 4 ? mode : 0);
    cfg.features = 0xFFFF;
    World w(cfg);
    w.profile = true;
    std::array<double, World::kProfParts> prof_total{};
    std::vector<std::uint32_t> ids;
    for (int i = 0; i < 10; ++i) {
        const int c = champs[std::size_t(i)];
        std::vector<int> qs;
        for (int q = 0; q < int(q_options().size()); ++q)
            if (q_allowed(c, q)) qs.push_back(q);
        // its own Q / F / G (the templates on q / f / g) when it has them, else random ones
        const ChampionDef& def = champions()[std::size_t(c)];
        int q = qs.empty() ? -1 : qs[std::size_t(pick(int(qs.size())))], f = pick(int(specials().size())), g = pick(int(specials().size()));
        for (int k = 0; k < int(q_options().size()); ++k)
            if (def.q_own.kind != SkillKind::None && q_options()[std::size_t(k)].name == def.q_own.name && q_allowed(c, k)) q = k;
        for (int k = 0; k < int(specials().size()); ++k) {
            if (def.f_own.kind != SkillKind::None && specials()[std::size_t(k)].name == def.f_own.name && special_allowed(k, def)) f = k;
            if (def.g_own.kind != SkillKind::None && specials()[std::size_t(k)].name == def.g_own.name && special_allowed(k, def) && k != f) g = k;
        }
        ids.push_back(w.add_champion(i < 5 ? Team::FireNation : Team::EarthNation, c, q, f, g, true, -1, ""));
        // most start at a higher level with every skill learned as far as it goes
        Unit& u = *w.find(ids.back());
        if (rng() % 4) w.give_xp(u, total_xp_to(std::uint32_t(3 + pick(16))) - u.xp);
        for (int r = 0; r < 30; ++r) w.command(u.id, Cmd{.kind = CmdKind::LevelUp, .slot = std::uint8_t(1 + r % 6)});
    }
    std::println("seed {} mode {}:", seed, mode);
    for (int i = 0; i < 10; ++i) std::println("  champion {} ({}):{}", i, champions()[std::size_t(w.find(ids[std::size_t(i)])->champ)].name, kits[std::size_t(i)]);
    std::fflush(stdout);
    // items: the whole list (rich at the start, bought in the shop)
    for (std::uint32_t id : ids) {
        Unit& u = *w.find(id);
        u.gold = 60'000;
        for (int k = 0; k < 8; ++k) w.command(id, Cmd{.kind = CmdKind::Buy, .item = std::int16_t(pick(int(kItems.size())))});
        u.gold = std::max(u.gold, 2'000);
    }

    Report rep;
    std::signal(SIGALRM, on_alarm);
    const std::int64_t end_ms = std::int64_t(minutes) * 60'000;
    const std::int32_t map_units = kGridSize * kCellUnits;
    std::map<std::uint32_t, std::int64_t> fx_born;         // effect id → first seen
    std::vector<std::pair<std::int64_t, std::int32_t>> still(ids.size(), {0, -1});  // champions: since when at this spot
    std::vector<std::int32_t> last_x(ids.size(), 0), last_y(ids.size(), 0);
    std::size_t max_fx = 0, max_units = 0, max_clouds = 0, max_marks = 0, max_tethers = 0;
    double worst_ms = 0;
    std::map<std::uint32_t, std::array<std::int64_t, std::size_t(Slot::Count)>> last_cd;
    std::map<std::string, int> casts;
    for (std::uint32_t id : ids)
        for (const SkillDef* sk : w.find(id)->skill)
            if (sk && sk->name.starts_with("@")) casts[std::string(sk->name)] += 0;
    while (!w.over && w.now_ms < end_ms) {
        // random commands: every champion now and then
        if (w.tick % 8 == 0)
            for (std::size_t i = 0; i < ids.size(); ++i) {
                if (rng() % 6) continue;
                // a target: mostly a unit close to me (enemies first), sometimes any unit on the map
                const Unit* me = w.find(ids[i]);
                const Unit* t = &w.units[std::size_t(pick(int(w.units.size())))];
                if (me && rng() % 4)
                    for (int k = 0; k < 12; ++k) {
                        const Unit& o = w.units[std::size_t(pick(int(w.units.size())))];
                        if (o.alive && dist2(o.ux(), o.uy(), me->ux(), me->uy()) < 1'200LL * 1'200 && (o.team != me->team || k > 8)) {
                            t = &o;
                            break;
                        }
                    }
                Cmd c;
                c.target = t->id;
                c.x = t->ux() + pick(600) - 300, c.y = t->uy() + pick(600) - 300;
                switch (pick(12)) {
                    case 0: case 1: case 2: case 3: c.kind = CmdKind::Cast, c.slot = std::uint8_t(1 + pick(8)), c.item = std::int16_t(pick(4) - 1); break;
                    case 4: c.kind = CmdKind::Move; break;
                    case 5: c.kind = CmdKind::Attack; break;
                    case 6: c.kind = CmdKind::LevelUp, c.slot = std::uint8_t(pick(9)); break;
                    case 7: c.kind = CmdKind::UseItem, c.slot = std::uint8_t(pick(kItemSlots)); break;
                    case 8: c.kind = CmdKind::Buy, c.item = std::int16_t(pick(int(kItems.size()))); break;
                    case 9: c.kind = pick(2) ? CmdKind::Steer : CmdKind::DrawPoint, c.slot = std::uint8_t(1 + pick(8)), c.item = std::int16_t(pick(2)); break;
                    case 10: c.kind = pick(3) ? CmdKind::AttackMove : CmdKind::Sell, c.slot = std::uint8_t(pick(kItemSlots)); break;
                    default: c.kind = pick(2) ? CmdKind::Stance : CmdKind::CancelCast; break;
                }
                w.command(ids[i], c);
            }
        g_tick = w.tick;
        if (w.tick % 256 == 0) g_hashes.push_back(w.state_hash());
        alarm(20);
        const auto s0 = std::chrono::steady_clock::now();
        w.step();
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s0).count();
        worst_ms = std::max(worst_ms, ms);
        std::string parts;
        for (int k = 0; k < World::kProfParts; ++k) {
            prof_total[std::size_t(k)] += w.prof_ms[std::size_t(k)];
            if (w.prof_ms[std::size_t(k)] > 5) parts += std::format(" {} {:.0f}", World::kProfNames[k], w.prof_ms[std::size_t(k)]);
        }
        if (ms > slow_ms && w.tick > 2)
            rep.fail("slow tick", std::format("seed {} mode {} tick {} took {:.0f} ms (units {} fx {}):{}", seed, mode, w.tick, ms, w.units.size(), w.fx.size(), parts));
        max_fx = std::max(max_fx, w.fx.size()), max_units = std::max(max_units, w.units.size()), max_clouds = std::max(max_clouds, w.clouds.size());
        max_marks = std::max(max_marks, w.ground_marks.size()), max_tethers = std::max(max_tethers, w.tethers.size());
        if (w.tick % 16) continue;
        const std::int64_t now = w.now_ms;
        for (const Unit& u : w.units) {
            const std::string who = std::format("{} (id {}, kind {})", u.name, u.id, int(u.kind));
            if (u.alive && (u.ux() < -64 || u.uy() < -64 || u.ux() > map_units + 64 || u.uy() > map_units + 64))
                rep.fail("off map", std::format("seed {} mode {} t {} s: {} at {},{}", seed, mode, now / 1000, who, u.ux(), u.uy()));
            if (u.alive && u.hp > u.stats.health.total())
                rep.fail("hp above max", std::format("seed {} mode {} t {} s: {} hp {} max {}", seed, mode, now / 1000, who, u.hp, u.stats.health.total()));
            if (u.alive && u.hp <= 0 && u.kind == UnitKind::Champion)
                rep.fail("alive at 0 hp", std::format("seed {} mode {} t {} s: {} hp {}", seed, mode, now / 1000, who, u.hp));
            if (u.stats.health.total() <= 0 && u.alive)
                rep.fail("max hp not positive", std::format("seed {} mode {} t {} s: {} max {}", seed, mode, now / 1000, who, u.stats.health.total()));
            if (u.gold < 0) rep.fail("negative gold", std::format("seed {} mode {} t {} s: {} gold {}", seed, mode, now / 1000, who, u.gold));
            if (u.stats.move_speed.total() < 0 || stat_value(u.stats, StatKey::AttackSpeed) <= 0 || u.res < 0 || u.res > std::max(u.res_max, 0) + 1)
                rep.fail("bad stat", std::format("seed {} mode {} t {} s: {} ms {} as {} res {}/{}", seed, mode, now / 1000, who,
                                                 u.stats.move_speed.total(), stat_value(u.stats, StatKey::AttackSpeed), u.res, u.res_max));
            for (int k = 0; k < u.st.size(); ++k)
                if (const Status& s = u.st[k]; u.alive && s.until_ms > now + 120'000 && !lifetime_invisibility(u, s))
                    rep.fail(std::format("endless status {}", int(s.kind)),
                             std::format("seed {} mode {} t {} s: {} status {} until {} s", seed, mode, now / 1000, who, int(s.kind), s.until_ms / 1000));
            if (u.alive && u.untargetable_until > now + 60'000 && !untargetable_by_design(u))
                rep.fail("endless untargetable", std::format("seed {} mode {} t {} s: {} until {} s", seed, mode, now / 1000, who, u.untargetable_until / 1000));
            if (u.kind == UnitKind::Champion)
                for (std::size_t s = 0; s < u.ab.size(); ++s)
                    if (u.ab[s].cd_end_ms > now + 400'000)
                        rep.fail("endless cooldown", std::format("seed {} mode {} t {} s: {} slot {} ready at {} s", seed, mode, now / 1000, who, s, u.ab[s].cd_end_ms / 1000));
            if (!u.alive && u.kind == UnitKind::Champion && (u.casting || u.channel_end_ms > now))
                rep.fail("dead acting", std::format("seed {} mode {} t {} s: {} casting {} channel {}", seed, mode, now / 1000, who, u.casting, u.channel_end_ms > now));
        }
        // coverage: a cooldown that started again = a cast of that key's skill
        for (std::uint32_t id : ids)
            if (const Unit* u = w.find(id))
                for (std::size_t sl = 1; sl < u->ab.size(); ++sl)
                    if (std::int64_t& seen = last_cd[id][sl]; u->ab[sl].cd_end_ms != seen) {
                        if (u->ab[sl].cd_end_ms > seen && u->skill[sl] && u->skill[sl]->name.starts_with("@")) ++casts[std::string(u->skill[sl]->name)];
                        seen = u->ab[sl].cd_end_ms;
                    }
        // champions that stand still a whole minute (alive, not in the base) while being ordered around
        for (std::size_t i = 0; i < ids.size(); ++i) {
            const Unit* u = w.find(ids[i]);
            if (!u || !u->alive || w.in_base(*u) || std::abs(u->ux() - last_x[i]) > 8 || std::abs(u->uy() - last_y[i]) > 8) {
                still[i] = {now, 0};
                if (u) last_x[i] = u->ux(), last_y[i] = u->uy();
                continue;
            }
            if (now - still[i].first > 60'000 && still[i].second == 0) {
                still[i].second = 1;
                std::string sts;
                for (int k = 0; k < int(StatusKind::Count); ++k)
                    if (u->st.has(StatusKind(k))) sts += std::format(" {}", k);
                rep.fail("stuck champion", std::format("seed {} mode {} t {} s: {} at {},{} for 60 s, casting {} pulled {} statuses{}", seed, mode, now / 1000, u->name,
                                                       u->ux(), u->uy(), u->casting, u->pulled, sts));
            }
        }
        // effects that never end
        if (w.tick % 128 == 0) {
            std::map<std::uint32_t, std::int64_t> next;
            for (const Effect& e : w.fx) {
                const auto it = fx_born.find(e.id);
                const std::int64_t born = it == fx_born.end() ? now : it->second;
                next[e.id] = born;
                if (now - born > 240'000)
                    rep.fail("endless effect", std::format("seed {} mode {} t {} s: effect {} kind {} skill '{}' lives {} s", seed, mode, now / 1000, e.id, int(e.kind),
                                                           e.def ? e.def->name : "-", (now - born) / 1000));
            }
            fx_born = std::move(next);
        }
    }
    alarm(0);
    if (max_fx > 4'000 || max_units > 800 || max_clouds > 600 || max_marks > 400 || max_tethers > 200)
        rep.fail("growth", std::format("seed {} mode {}: max fx {} units {} clouds {} marks {} tethers {}", seed, mode, max_fx, max_units, max_clouds, max_marks, max_tethers));
    std::string never;
    for (const auto& [name, n] : casts) never += n ? "" : " " + name;
    std::println("  cast {} templates, never cast:{}", std::ranges::count_if(casts, [](const auto& c) { return c.second > 0; }), never);
    std::string avg;
    for (int k = 0; k < World::kProfParts; ++k) avg += std::format(" {} {:.3f}", World::kProfNames[k], prof_total[std::size_t(k)] / double(std::max<std::uint64_t>(1, w.tick)));
    std::println("  done: {:.1f} min, worst tick {:.1f} ms, max fx {} units {} clouds {}, problems {}; ms per tick:{}", w.now_ms / 60'000.0, worst_ms, max_fx,
                 max_units, max_clouds, rep.fails.size(), avg);
    return rep.fails.empty() ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);  // a crashing child still shows what it printed
    const int matches = argc > 1 ? std::atoi(argv[1]) : 20;
    const int minutes = argc > 2 ? std::atoi(argv[2]) : 3;
    const std::uint32_t first = argc > 3 ? std::uint32_t(std::atoi(argv[3])) : 1;
    const int mode = argc > 4 ? std::atoi(argv[4]) : -1;
    int bad = 0;
    for (int m = 0; m < matches; ++m) {
        const std::uint32_t seed = first + std::uint32_t(m);
        const int md = mode >= 0 ? mode : int(seed % 5);
        std::fflush(stdout);
        const pid_t pid = fork();
        if (pid < 0) {
            std::perror("fork");
            return 1;
        }
        if (pid == 0) {
            int r = run_match(seed, minutes, md);
            if (std::getenv("EM_FUZZ_TWICE")) {  // determinism: the same seed again in the same process
                const std::vector<std::uint64_t> first_run = std::exchange(g_hashes, {});
                r |= run_match(seed, minutes, md);
                for (std::size_t i = 0; i < std::min(first_run.size(), g_hashes.size()); ++i)
                    if (first_run[i] != g_hashes[i]) {
                        std::println("  FAIL determinism: seed {} mode {}: the second run differs from tick {}", seed, md, i * 256);
                        r = 1;
                        break;
                    }
                if (first_run.size() != g_hashes.size()) std::println("  FAIL determinism: seed {} mode {}: lengths {} / {}", seed, md, first_run.size(), g_hashes.size()), r = 1;
            }
            std::fflush(stdout);
            std::exit(r);  // (exit, not _exit: a profiling build writes its data at exit)
        }
        int status = 0;
        while (waitpid(pid, &status, 0) < 0) {
            if (errno == EINTR) continue;
            std::perror("waitpid");
            return 1;
        }
        if (WIFSIGNALED(status)) std::println("  FAIL crash: seed {} mode {} died by signal {} ({})", seed, md, WTERMSIG(status), strsignal(WTERMSIG(status)));
        else if (WEXITSTATUS(status) > 1) std::println("  FAIL exit {}: seed {} mode {} (sanitizer / hang)", WEXITSTATUS(status), seed, md);
        bad += status != 0;
    }
    std::println("matches {} with problems {}", matches, bad);
    return bad ? 1 : 0;
}
