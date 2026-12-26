// Prints every champion, skill and item as TSV: kind \t id \t element \t name \t description.
// Used by tools/art/gen_art.py to build the ComfyUI prompt list (one icon / splash / texture per line).
#include "game/loadout/loadout.hpp"
#include "game/reference/interactions.hpp"
#include <string_view>
#include <cctype>
#include <format>
#include <print>
#include <utility>
#include <string>

#include "core/hitbox.hpp"
#include "core/items.hpp"
#include "game/content.hpp"
#include "game/skills/specials.hpp"
#include "game/skills/awaken_skills.hpp"
#include "game/skills/item_skills.hpp"
#include "game/champions/custom.hpp"
#include "game/champions/champ_names.hpp"
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]
#include "game/champions/talents.hpp"  // [U-732]
#include "game/versions.hpp"
#include "game/loadout/loadout.hpp"
#include "game/world.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <vector>

#include "game/packs.hpp"  // [roster16] --check-roster: the packs' champions
#include "game/champions/stat_systems.hpp"
#include "champ_export.hpp"  // [U-769] --flatten, --export

using namespace em;

namespace {
std::string slug(std::string_view s) {
    std::string id;
    for (char c : s) {
        if (c == '\'') continue;
        id += c == ' ' || c == '-' ? '_' : char(std::tolower(static_cast<unsigned char>(c)));
    }
    return id;
}
void skill(const SkillDef& d, Element e, std::string_view owner) {
    if (d.name.empty()) return;
    std::println("skill\t{}\t{}\t{}\t{}{}", slug(d.name), element_name(e), d.name, d.desc, owner);
}
void talent_rows(int idx) {  // [U-732] a champion's talent tree as the game plays it (its own talents and the made ones)
    const ChampionDef& c = champions()[std::size_t(idx)];
    for (int t = 0; t < kTalentTiers; ++t)
        for (int sd = 0; sd < 2; ++sd) {
            const TalentDef& tl = talent_tree(idx)[std::size_t(t)][std::size_t(sd)];
            const bool own = !c.talents[std::size_t(t)][std::size_t(sd)].empty();
            std::println("  talent{}.{} (level {}, {}){}{}{}", t + 1, sd ? "right" : "left", talent_level(t, idx), own ? "own" : "made",
                         tl.stat.key == StatKey::Count ? std::string() : std::format(" {} {:+g}{}", kStatKeyNames[int(tl.stat.key)], tl.stat.base / 100.0, tl.stat.pct ? "%" : ""),
                         tl.change.empty() ? std::string() : std::format(" [{}]", tl.change), tl.name.empty() ? std::string() : std::format(" \"{}\"", tl.name));
        }
}
std::string read_file(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), {});
}
// [U-769] the packs' champions join (no champion is built in); the packs: a list ("none": no pack), or (none given) the ones a new lobby
// starts with. Returns how many files did not join (each said on stderr)
int packs_join(const char* packs) {
    int refused = 0;
    join_pack_champions(split_pack_list(packs ? std::string(packs) : default_lobby_packs()), &refused);
    return refused;
}
// [U-769] --resolved: a champion as the game has it, every field under its .champ key, then what the game works out from it
void resolved(int idx) {
    const ChampionDef& c = champions()[std::size_t(idx)];
    std::println("\nchampion {}", c.name);
    for (const auto& [k, v] : champion_fields(c)) std::println("  {} = {}", k, v);
    const std::vector<ChampLine> none = skill_fields(SkillDef{});
    for (const auto& [slot, sk] : champion_skill_slots(c)) {
        const std::vector<ChampLine> all = skill_fields(*sk);
        if (std::ranges::equal(all, none, [](const ChampLine& a, const ChampLine& b) { return a.key == b.key && a.value == b.value; })) {
            std::println("  {}: none", slot);
            continue;
        }
        for (const auto& [f, v] : all) std::println("  {} = {}", skill_line_key(slot, f), v);
    }
    talent_rows(idx);
    std::println("  (auto look {}, default Q {}, bots' aspects {:06b})", kAutoLookNames[std::size_t(auto_look_of(c))], default_q(idx), bot_aspects(idx));
    for (int sys = 0; sys < int(StatSystem::Count); ++sys) {
        const StatProfile p = system_profile(c, StatSystem(sys));
        std::println("  ({} stats: hp {} {} attack {} {} ep {} defence {} {} {} {} speed {} {} move {} range {} attr {} {} {} {} {} {} {} turn {})", kStatSystemKeys[sys],
                     p.hp, p.hp_lvl, p.attack, p.attack_lvl, p.ep_lvl, p.def, p.def_lvl, p.edef, p.edef_lvl, p.as, p.as_lvl, p.ms, p.attack_range, p.attr, p.str,
                     p.str_lvl, p.agi, p.agi_lvl, p.intel, p.int_lvl, p.turn);
    }
}
}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "--resolved") {  // [U-769] --resolved [pack, pack]: every field of every champion as text
        const int refused = packs_join(argc > 2 ? argv[2] : nullptr);
        for (int i = 0; i < int(champions().size()); ++i) resolved(i);
        return refused ? 1 : 0;
    }
    if (argc > 3 && std::string_view(argv[1]) == "--flatten") {  // [U-769] --flatten <in.champ> <out.champ> [pack, pack]: the same champion without a base
        const std::string text = read_file(argv[2]);
        packs_join(argc > 4 ? argv[4] : nullptr);  // (its base is one of theirs, or a skill it copies)
        static ChampionDef want;
        if (const std::string err = parse_champion_text(text, want); !err.empty()) return std::println("ERROR {}: {}", argv[2], err), 1;
        std::string out;
        if (const std::string err = champ_export::flatten(text, want, reset_custom_champions, out); !err.empty()) return std::println("ERROR {}: {}", argv[2], err), 1;
        std::ofstream(argv[3], std::ios::binary) << out;
        std::println("ok {} -> {} ({} -> {} lines)", want.name, argv[3], std::ranges::count(text, '\n'), std::ranges::count(out, '\n'));
        return 0;
    }
    if (argc > 3 && std::string_view(argv[1]) == "--export") {  // [U-769] --export <champion | all> <folder> [pack, pack]: whole files
        packs_join(argc > 4 ? argv[4] : nullptr);
        const std::vector<ChampionDef> all(champions().begin(), champions().end());
        reset_custom_champions();
        int done = 0, bad = 0;
        for (const ChampionDef& c : all) {
            if (std::string_view(argv[2]) != "all" && c.name != argv[2]) continue;
            std::string out;
            const std::string err = champ_export::export_text(c, std::format("# {}: every number of the champion (dump_content --export)", c.name), out);
            if (!err.empty()) std::println("ERROR {}: {}", c.name, err), ++bad;
            else std::ofstream(std::filesystem::path(argv[3]) / (slug(c.name) + ".champ"), std::ios::binary) << out, ++done;
        }
        std::println("{} champions written to {}, {} with a problem", done, argv[3], bad);
        return bad || !done ? 1 : 0;
    }
    if (argc > 1 && std::string_view(argv[1]) == "--check-icons") {  // [U-663] every item (and neutral item) has its icon: icons/items/<slug>.png
        const std::string dir = std::string(argc > 2 ? argv[2] : "resourcepacks/default") + "/icons/items/";
        int missing = 0, n = 0;
        auto check = [&](const ItemDef& d) {
            const std::string f = dir + slug(d.icon.empty() ? d.name : d.icon) + ".png";
            ++n;
            if (!std::ifstream(f)) std::println("missing {} ({})", f, d.name), ++missing;
        };
        for (const ItemDef& d : kItems) check(d);
        for (const NeutralItem& d : neutral_items()) check(d.item);
        std::println("{} items, {} without an icon", n, missing);
        return missing ? 1 : 0;
    }
    if (argc > 1 && std::string_view(argv[1]) == "--stat-systems") {  // [U-698] → docs/stat-systems.md (the table + every champion)
        packs_join(nullptr);  // [U-769] (the champions of the packs a new lobby starts with)
        std::println("# Stat systems (generated by `./build/dump_content --stat-systems` from game/champions/stat_systems.hpp)\n");
        std::println("Every champion has its base stats in each stat system: ours (Elemental-Moba), League-like, Dota-like, Smite-like. The");
        std::println("game key `stats.system` (docs/game-setup.md) picks which are active: `auto` (the default) follows the lobby's systems.");
        std::println("Mixed systems: each stat type takes the system with the lowest priority among those on (0 = ours) — so systems mixed");
        std::println("with ours use the original numbers. Hand-written numbers (.champ `<system>.<key>` lines) win over the conversion.\n");
        std::println("## The stat types and their priority (0 = the original … 3 = least alike, — = the system has none)\n");
        std::println("| Type | {} | {} | {} | {} | Conversion (League / Smite: base % · per level %) | Why this order |", kStatSystemTitles[0], kStatSystemTitles[1],
                     kStatSystemTitles[2], kStatSystemTitles[3]);
        std::println("|---|---|---|---|---|---|---|");
        for (const StatTypeRow& r : kStatTypes) {
            auto cell = [&](int s) { return r.priority[std::size_t(s)] == kNone ? std::string("—") : std::format("{} {}", r.priority[std::size_t(s)], r.names[std::size_t(s)]); };
            std::println("| {} | {} | {} | {} | {} | League {}·{} %, Smite {}·{} % | {} |", r.title, cell(0), cell(1), cell(2), cell(3), r.base_pct[1], r.level_pct[1],
                         r.base_pct[3], r.level_pct[3], r.why);
        }
        const DotaConversion& d = kDotaConversion;
        std::println("\n**Dota-like conversion:** primary attribute by role (Tank / Fighter strength, Marksman / Assassin agility, Mage / Support");
        std::println("intelligence, an Avatar universal); attributes {:g} + {:g} a level (primary), {:g} + {:g} (the others); health = ours − {} × strength,",
                     d.primary / 100.0, d.primary_lvl / 100.0, d.other / 100.0, d.other_lvl / 100.0, d.hp_per_str);
        std::println("attack = ours − the primary, defence = ours − agility / {}, attack speed per level = ours − agility per level, move speed × 90 %.", d.armour_div);
        std::println("Level 1 keeps its totals; growth then comes from the attributes. A .champ that wrote its own attributes keeps its numbers.\n");
        std::println("\n## Every champion (hp + per level · attack + per level · defence · elemental defence · attack speed · move speed · range · attributes)\n");
        std::println("| Champion | System | HP | Attack | Def | E.def | AS | MS | Range | Str / Agi / Int (primary) |");
        std::println("|---|---|---|---|---|---|---|---|---|---|");
        for (const ChampionDef& c : champions())
            for (int s = 0; s < int(StatSystem::Count); ++s) {
                const StatProfile p = system_profile(c, StatSystem(s));
                std::println("| {} | {} | {:g} +{:g} | {:g} +{:g} | {:g} +{:g} | {:g} +{:g} | {:.2f} +{:g}% | {:g} | {} | {} |", s == 0 ? std::string(c.name) : std::string(),
                             kStatSystemKeys[s], p.hp / 100.0, p.hp_lvl / 100.0, p.attack / 100.0, p.attack_lvl / 100.0, p.def / 100.0, p.def_lvl / 100.0,
                             p.edef / 100.0, p.edef_lvl / 100.0, p.as / 100.0, p.as_lvl / 100.0, p.ms / 100.0, p.attack_range,
                             p.attr ? std::format("{:g}+{:g} / {:g}+{:g} / {:g}+{:g} ({})", p.str / 100.0, p.str_lvl / 100.0, p.agi / 100.0, p.agi_lvl / 100.0,
                                                  p.intel / 100.0, p.int_lvl / 100.0, p.attr) : std::string("—"));
            }
        return 0;
    }
    if (argc > 1 && std::string_view(argv[1]) == "--interactions") {  // [U-397] → docs/INTERACTIONS.md
        packs_join(nullptr);  // [U-769] (the champions' own combinations: the packs a new lobby starts with)
        std::println("# Interactions (generated by `./build/dump_content --interactions` from the game's tables)\n");
        for (const std::string& l : interaction_lines()) std::println("{}", l.starts_with("## ") ? "\n" + l + "\n" : "- " + l);
        return 0;
    }
    if (argc > 1 && (std::string_view(argv[1]) == "--audit" || std::string_view(argv[1]) == "--language-strings")) {
        // [U-744][U-756] Inspect what the loader actually registered, including secondary keys and forms.
        if (packs_join(nullptr) || champions().empty()) return 1;
        const bool strings = std::string_view(argv[1]) == "--language-strings";
        const auto emit = [](std::string_view text) {
            if (!text.empty()) std::println("{}", text);
        };
        auto row = [&](std::string_view owner, std::string_view slot, const SkillDef& d) {
            if (d.kind == SkillKind::None && d.name.empty()) return;
            if (strings) {
                emit(d.name), emit(d.desc), emit(d.passive_desc);
                return;
            }
            // Keep the original first 20 columns for older inspection tools.
            std::string zero_base;
            for (const auto& change : d.stat_changes)
                if (change.pct && change.value && (change.key == StatKey::MoveSpeedPct || change.key == StatKey::CastSpeed ||
                                                     change.key == StatKey::DamageDealt))
                    zero_base += std::string(kStatKeyNames[std::size_t(change.key)]) + " ";
            std::println("{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}",
                         owner, slot, d.name, int(d.kind), int(d.cc), d.cc_ms, d.cc_val, d.knock, int(d.pierce), int(d.ally),
                         d.dur_ms, d.casts, d.recast_ms, d.range, d.width, d.radius, d.speed, d.dmg, d.sweet_pct, d.desc,
                         kSkillKindNames[std::size_t(d.kind)], champ_names::kStatuses[std::size_t(d.cc)], zero_base,
                         d.wall_cc_ms, int(d.summoner), int(d.forge || d.disguise_ms > 0));
        };
        for (const ChampionDef& c : champions()) {
            for (auto [sl, d] : {std::pair{"p", &c.p}, {"q", &c.q_own}, {"w", &c.w}, {"e", &c.e}, {"r", &c.r}, {"t", &c.t},
                                 {"y", &c.y}, {"f", &c.f_own}, {"g", &c.g_own}}) row(c.name, sl, *d);
            for (const auto& d : c.form) row(c.name, "form", d);
            for (const auto& d : c.parts) row(c.name, "part", d);
            for (const auto& d : c.evolved) row(c.name, "evolved", d);
            for (const auto& d : c.evolved_more) row(c.name, "evolved", d);
            for (const auto& combo : c.combos) row(c.name, "combo", combo.skill);
            if (strings) {
                for (const auto& a : c.aspects) emit(a.name), emit(a.desc);
                for (const auto& tier : c.talents) for (const auto& t : tier) emit(t.name);
                emit(c.coin_name);
            }
        }
        for (const SkillDef& d : q_options()) row("(Q)", "q", d);
        for (const SkillDef& d : specials()) row("(special)", "f", d);
        for (const SkillDef& d : data::kItemSkills) row("(item)", "active", d);
        for (const SkillDef& d : data::kAwakenSkills) row("(awakening)", "skill", d);
        if (strings) {
            for (const ItemDef& item : kItems) emit(item.info);
            for (const auto& entry : skill_template_list()) emit(entry.second);
        }
        return 0;
    }
    if (argc > 2 && std::string_view(argv[1]) == "--check-version") {  // [U-478] apply a version, print its mods / items
        packs_join(nullptr);  // [U-769] (its champion lines are checked on them)
        int n = 0;
        const std::string err = apply_version(argv[2], &n);
        if (!err.empty()) {
            std::println("ERROR {}", err);
            return 1;
        }
        std::println("ok {} ({} changes), pack '{}', linked '{}', mod lol: {}", current_version(), n, version_pack_dir(), version_linked_pack(), mod_enabled("lol"));
        std::string tsys;  // [U-732] where the talent tree is on, and its levels
        for (std::uint8_t r = 0; r < 4; ++r)
            if (talents_in_system(r)) tsys += std::format(" {}", r);
        std::println("  talents in rule sets:{}; tiers at {} {} {} {}, late from {}, cost {}", tsys.empty() ? " none" : tsys, talent_level(0), talent_level(1),
                     talent_level(2), talent_level(3), talent_late_level(), talent_cost());
        for (const ItemDef& d : kItems)
            if (!d.mod.empty()) std::println("  mod item {} [{}] available: {}", d.name, d.mod, item_available(d, 0, 0));
        // [U-483] the setup tables as this version has them
        auto m = [](const StatMod& x) {
            return x.key == StatKey::Count ? std::string("-") : std::format("{}{:+g}{} {}", "", x.value / 100.0, x.pct ? "%" : "", kStatKeyNames[int(x.key)]);
        };
        for (const KeystoneDef& k : keystones())
            if (!k.name.empty()) std::println("  keystone {}  [{}]", k.name, m(k.mod));
        for (const SpecTree& t : spec_trees())
            if (!t.name.empty()) {
                std::string ns;
                for (const auto& tier : t.tiers)
                    for (const SpecNode& nd : tier) ns += nd.name.empty() ? std::string(" (none)") : std::format(" {}[{}]", nd.name, m(nd.mod));
                std::println("  tree {} ({}):{}", t.name, t.theme, ns);
            }
        for (int r = 0; r < 3; ++r) {
            std::string ns;
            for (const RuneDef& d : shards()[std::size_t(r)])
                if (!d.name.empty()) ns += std::format(" {}[{}]", d.name, m(d.mod));
            std::println("  shards {}:{}", kRuneSlotNames[r], ns);
        }
        std::string qs;
        for (const RuneDef& d : quints())
            if (!d.name.empty()) qs += std::format(" {}[{}]", d.name, m(d.mod));
        std::println("  quints:{}", qs);
        for (const MasteryTree& t : mastery_trees()) {
            std::string ns;
            for (const MasteryDef& d : t.tiers[0]) if (d.max_rank) ns += std::format(" {}x{}[{}]", d.name, d.max_rank, m(d.mod));
            ns += "  | tier 5:";
            for (const MasteryDef& d : t.tiers[4]) if (d.max_rank) ns += std::format(" {}x{}[{}]", d.name, d.max_rank, m(d.mod));
            std::println("  masteries {} tier 1:{}", t.name, ns);
        }
        return 0;
    }
    // [U-680] [fin-aspects] every champion's aspects (of the packs a new lobby starts with): each one fits (its skill, the variant / ultimate
    // rules) and really changes its skill; -v prints them; a version name after it checks them as that version has them
    auto aspect_rows = [](const ChampionDef& c) {
        for (int i = 0; i < kAspectOptions; ++i) {
            const AspectDef& a = c.aspects[std::size_t(i)];
            if (a.name.empty()) continue;
            const int sl = aspect_slot(a);
            std::println("  {} [{}] g{}{} {}: {}  <{}>", i + 1, sl >= 0 ? "PQWERTYFG"[sl] : '?', a.group, a.ultimate ? " ULT" : "", a.name, a.desc, a.change);
        }
    };
    if (argc > 1 && std::string_view(argv[1]) == "--check-aspects") {
        const bool verbose = argc > 2 && std::string_view(argv[2]) == "-v";
        packs_join(nullptr);  // [U-769]
        if (const int vi = verbose ? 3 : 2; argc > vi)
            if (const std::string err = apply_version(argv[vi], nullptr); !err.empty()) return std::println("ERROR version: {}", err), 1;
        int bad = 0, total = 0, ults = 0, champs = 0, exclusive = 0;
        for (int ci = 0; ci < int(champions().size()); ++ci) {
            const ChampionDef& c = champions()[std::size_t(ci)];
            int n = 0;
            for (int i = 0; i < kAspectOptions; ++i) {
                const AspectDef& a = c.aspects[std::size_t(i)];
                if (a.name.empty()) continue;
                ++n, ults += a.ultimate;
                for (int j = 0; j < i; ++j) exclusive += aspects_exclude(c, i, j);
                if (const std::string e = aspect_problem(c, i); !e.empty()) std::println("BAD {} / {}: {}", c.name, a.name, e), ++bad;
            }
            if (const std::string e = aspects_problem(c); !e.empty()) std::println("BAD {}: {}", c.name, e), ++bad;
            total += n, champs += n > 0;
            if (verbose) std::println("{} (bots pick {:06b}):", c.name, bot_aspects(ci)), aspect_rows(c);
        }
        std::println("{} champions with aspects, {} aspects, {} pairs that exclude each other, {} on ultimates; {} problems", champs, total, exclusive, ults, bad);
        return bad ? 1 : 0;
    }
    // Both local folders in filename order, followed by the lobby packs.
    if (argc > 1 && std::string_view(argv[1]) == "--check-roster") {
        std::vector<std::filesystem::path> own;
        std::error_code ec;
        for (const auto folder : kChampionDirs)
            for (const auto& e : std::filesystem::directory_iterator(folder, ec))
                if (e.path().extension() == ".champ" && e.is_regular_file(ec) &&
                    std::ranges::none_of(own, [&](const auto& p) { return p.filename() == e.path().filename(); })) own.push_back(e.path());
        std::ranges::sort(own, {}, &std::filesystem::path::filename);
        int joined[2] = {}, refused = 0;
        const auto add = [&](const std::string& file, const std::string& text, int part) {
            ChampionDef d;
            std::string why = parse_champion_text(text, d);
            if (why.empty() && register_champion(d, &why) >= 0) return void(++joined[part]);
            std::println("refused {}: {}", file, why);
            ++refused;
        };
        for (const auto& f : own) {
            std::ifstream in(f, std::ios::binary);
            add(f.filename().string(), std::string((std::istreambuf_iterator<char>(in)), {}), 0);
        }
        for (const auto& [file, text] : pack_champion_files(split_pack_list(argc > 2 ? argv[2] : default_lobby_packs()))) add(file, text, 1);  // ([U-769] none given: a new lobby's)
        // [U-732] every champion's talent tree (its own talents and the made ones) must work
        int bad_talents = 0, changes = 0;
        for (std::size_t i = 0; i < champions().size(); ++i)
            for (int t = 0; t < kTalentTiers; ++t)
                for (int sd = 0; sd < 2; ++sd) {
                    const TalentDef& tl = talent_tree(int(i))[std::size_t(t)][std::size_t(sd)];
                    changes += !tl.change.empty();
                    if (const std::string why = tl.empty() ? std::string("empty") : talent_problem(champions()[i], tl); !why.empty())
                        std::println("talent {} {}.{}: {}", champions()[i].name, t + 1, sd ? "right" : "left", why), ++bad_talents;
                }
        std::println("roster {} (cap {}): own {}, pack {}, refused {}; talents {} ({} change a skill), with a problem {}", champions().size(), kMaxChampions,
                     joined[0], joined[1], refused, champions().size() * 2 * kTalentTiers, changes, bad_talents);
        return refused || bad_talents ? 1 : 0;
    }
    if (argc > 2 && std::string_view(argv[1]) == "--check-champ") {  // [U-460] parse an own champion file, print what it became
        std::ifstream in(argv[2]);
        if (!in) return std::println("ERROR Cannot open {}", argv[2]), 1;
        // [U-779] The same pack file used to be registered twice. A different
        // file with a colliding name must still be refused.
        join_pack_champions(split_pack_list(default_lobby_packs()), nullptr, argv[2]);
        std::stringstream ss;
        ss << in.rdbuf();
        static ChampionDef c{};
        const std::string err = parse_champion_text(ss.str(), c);
        if (!err.empty()) {
            std::println("ERROR {}", err);
            return 1;
        }
        if (std::string why; register_champion(c, &why) < 0) {  // [roster16] the roster may still refuse it (the reason, never silently)
            std::println("ERROR {}", champion_refused(std::format("{} ({})", c.name, argv[2]), why));
            return 1;
        }
        std::println("ok {} (champion {})", c.name, champions().size() - 1);
        for (const SkillDef* d : {&c.p, &c.w, &c.e, &c.r, &c.t, &c.y}) {
            std::println("  {}: kind {} casts {} stages {}/{}/{} tether {} pull {} free {} vis {:06x}", d->name, int(d->kind), d->casts,
                         int(d->stages[0].kind), int(d->stages[1].kind), int(d->stages[2].kind), d->tether_ms, d->pull, d->free_cast,
                         d->vis.colour);
            for (std::size_t st = 0; d->casts > 1 && st < d->stage_vis.size(); ++st)  // [U-763] a cast's own look (its keys over the skill's)
                if (d->stage_vis_set[st]) {
                    const SkillDef::Visual v = stage_look(*d, st);
                    std::println("    cast {} look: colour {:06x} glow {} fill {} sparks {} mark {} ms sheet {}", st + 1, v.colour, v.glow, v.fill, v.particles, v.mark_ms,
                                 v.sheet.empty() ? "-" : v.sheet);
                }
            if (d->proc_ready_range) std::println("    + {} autoattack range while its proc is ready", d->proc_ready_range);  // [U-763]
            if (d->popup) std::println("    damage numbers: {}", kPopupNames[std::min<std::size_t>(d->popup, std::size(kPopupNames) - 1)]);  // [U-734]
        }
        for (std::size_t i = 0; i < c.parts.size(); ++i)  // [U-734] the parts of its skills: each phase and its time
            if (const SkillDef& pt = c.parts[i]; pt.kind != SkillKind::None)
                std::println("  part{} {}: kind {} on key {} at {} ms from {} dmg {} radius {} range {} popup {}", i + 1, pt.name, int(pt.kind),
                             "?PQWERTYFG"[std::min<int>(pt.part_key, 9)], pt.part_at_ms, pt.part_from ? "aim" : "caster", pt.dmg, pt.radius, pt.range,
                             kPopupNames[std::min<std::size_t>(pt.popup, std::size(kPopupNames) - 1)]);
        for (std::size_t i = 0; i < c.evolved_more.size(); ++i)  // [U-734] the later evolutions of Q W E R and when they come
            if (const SkillDef& ev = c.evolved_more[i]; ev.kind != SkillKind::None)
                std::println("  evolved{}.{} {}: kind {} at {} dmg {} cd {} ms", i % 2 + 2, "qwer"[i / 2], ev.name, int(ev.kind),
                             ev.evolve_level ? std::format("{} {}", ev.chakra ? "chakra" : "level", ev.evolve_level)
                             : ev.evolve_stat != StatKey::Count ? std::format("{} {}", kStatKeyNames[int(ev.evolve_stat)], ev.evolve_at)
                                                                : std::string("never"),
                             ev.dmg, ev.cd_ms);
        aspect_rows(c);  // [U-680] [fin-aspects]
        talent_rows(int(champions().size()) - 1);  // [U-732] (the roster's copy: its tree is kept by index)
        return 0;
    }
    packs_join(nullptr);  // [U-769] the content list: the champions of the packs a new lobby starts with (no champion is built in)
    for (const ChampionDef& c : champions()) {
        std::println("champion\t{}\t{}\t{}\t{} {}\t{:06x}\t{:06x}\t{}", slug(c.name), element_name(c.element), c.name, role_name(c.role),
                     c.body == &kBroadBody ? "broad" : c.body == &kSlimBody ? "slim" : "humanoid", c.colour, element_colour(c.element),
                     c.avatar ? "avatar" : "");
        for (const SkillDef* s : {&c.p, &c.w, &c.e, &c.r, &c.t, &c.y}) skill(*s, c.element, "");
    }
    for (int q = 0; q < int(q_options().size()); ++q) skill(q_options()[std::size_t(q)], q_option_element(q), "");
    for (const data::SpecialRow& r : data::kSpecialRows) skill(r.def, r.element, "");
    for (const ItemDef& i : kItems) std::println("item\t{}\tNone\t{}\t", slug(i.name), i.name);
    for (const NeutralItem& i : neutral_items()) std::println("item\t{}\tNone\t{}\t", slug(i.item.name), i.item.name);  // [U-663] (they need icons too)
    // [U-432] runes + masteries (icons for the setup editor)
    for (const auto& sec : classic_runes())
        for (const RuneDef& r : sec)
            if (!r.name.empty()) std::println("rune\t{}\tNone\t{}\t", slug(r.name), r.name);
    for (const RuneDef& r : quints())
        if (!r.name.empty()) std::println("rune\t{}\tNone\t{}\t", slug(r.name), r.name);
    for (const MasteryTree& t : mastery_trees())
        for (const auto& tier : t.tiers)
            for (const MasteryDef& m : tier)
                if (m.max_rank) std::println("mastery\t{}\tNone\t{}\t{}", slug(m.name), m.name, t.name);
    // [U-304] hitbox circles (forward, side, radius in game units) → tools/art builds models that match them
    for (const auto& [name, b] : {std::pair{"humanoid", &kHumanoidBody}, {"slim", &kSlimBody}, {"broad", &kBroadBody},
                                  {"minion", &kMinionBody}, {"beast", &kBeastBody}}) {
        std::string parts;
        for (int i = 0; i < b->n; ++i)
            parts += std::format("{}{},{},{}", i ? ";" : "", b->parts[std::size_t(i)].fwd, b->parts[std::size_t(i)].side, b->parts[std::size_t(i)].r);
        std::println("body\t{}\t\t\t{}", name, parts);
    }
}
