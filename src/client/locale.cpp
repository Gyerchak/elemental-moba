// Languages. See locale.hpp.
#include "client/locale.hpp"
#include "game/own_games.hpp"
#include "game/versions.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <span>
#include <unordered_map>
#include <unordered_set>

namespace em::loc {

namespace {
std::string g_code = "en";
// [U-744] Most lookups repeat every frame. Probe with the caller's view and
// allocate only when a new message or untranslated string needs storage.
struct TextHash {
    using is_transparent = void;
    std::size_t operator()(std::string_view text) const noexcept { return std::hash<std::string_view>{}(text); }
};
using Table = std::unordered_map<std::string, std::string, TextHash, std::equal_to<>>;
Table g_table, g_feed, g_server, g_rules;
std::unordered_set<std::string, TextHash, std::equal_to<>> g_misses;  // keeps English refs alive
}  // namespace

std::string version_label(const games::Version& v) {
    if (v.patch.empty()) return v.name;
    return trf("Patch {}",v.patch) + "  ·  " + tr("Base version") + " " + v.base;
}

void load(const std::string& code) {
    g_code = games::valid_id(code) ? code : "en";
    g_table.clear();
    g_feed.clear(), g_server.clear(), g_rules.clear();  // also when reloading the same language
    const auto read = [](const std::filesystem::path& path) {
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        // [U-508] a "=" inside the English key is written \\= ("C \\= all=C = wszystko")
        std::size_t eq = line.find('=');
        while (eq != std::string::npos && eq > 0 && line[eq - 1] == '\\') eq = line.find('=', eq + 1);
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        for (std::size_t p = key.find("\\="); p != std::string::npos; p = key.find("\\=", p)) key.erase(p, 1);
        g_table[key] = line.substr(eq + 1);
    }
    };
    const auto file = std::filesystem::path("lang") / (g_code + ".txt");
    const auto& active=games::active();
    if (active.enabled()) read(games::home() / file);
    if (!active.pack_source.empty()) {
        std::error_code ec;
        const auto shared=active.pack_source / file;
        if (!std::filesystem::is_symlink(shared.parent_path(),ec) && !std::filesystem::is_symlink(shared,ec) &&
            std::filesystem::is_regular_file(shared,ec)) read(shared);
    }
    read(file);
    games::Version version;
    if (games::resolve("versions",active.enabled() ? active.version.id : current_version(),version).empty()) {
        std::error_code ec;
        for (const auto& layer : version.layers)
            if (!std::filesystem::is_symlink(layer / file,ec)) read(layer / file);
    }
}

const std::string& tr(std::string_view english) {
    if (auto it = g_table.find(english); it != g_table.end()) return it->second;
    if (auto it = g_misses.find(english); it != g_misses.end()) return *it;
    const auto it = g_misses.emplace(english).first;
    if (g_code != "en")
        if (const char* log = std::getenv("EM_TR_MISSES")) std::ofstream(log, std::ios::app) << *it << '\n';
    return *it;
}

std::string tr_numbers(std::string_view english) {
    if (auto it = g_table.find(english); it != g_table.end()) return it->second;
    if (g_table.empty() || english.find_first_of("0123456789") == std::string_view::npos) return std::string(english);
    std::string key;
    std::vector<std::string> nums;
    for (std::size_t i = 0; i < english.size();) {
        if (english[i] >= '0' && english[i] <= '9') {
            std::size_t j = i;
            while (j < english.size() && ((english[j] >= '0' && english[j] <= '9') || english[j] == '.')) ++j;
            nums.emplace_back(english.substr(i, j - i));
            key += "{}";
            i = j;
        } else {
            key += english[i++];
        }
    }
    auto it = g_table.find(key);
    if (it == g_table.end()) return std::string(english);
    std::string out;
    std::size_t n = 0;
    const std::string& t = it->second;
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (t[i] == '{' && i + 1 < t.size() && t[i + 1] == '}' && n < nums.size()) out += nums[n++], ++i;
        else out += t[i];
    }
    return out;
}

namespace {
// [U-508] a line built from one of these English patterns, translated: every {} = what stands between the fixed words (each
// piece translated on its own: names stay, map / mode names change). false = no pattern fits
bool by_pattern(std::string_view line, std::span<const std::string_view> patterns, std::string& out) {
    for (std::string_view pat : patterns) {
        const auto key = g_table.find(pat);
        if (key == g_table.end()) continue;
        std::vector<std::string> args;
        std::size_t at = 0, from = 0;
        bool ok = true;
        for (std::size_t brace = pat.find("{}"); ok && brace != std::string_view::npos; brace = pat.find("{}", from)) {
            const std::string_view before = pat.substr(from, brace - from);
            if (!args.empty() || !before.empty()) {
                const std::size_t hit = line.find(before, at);
                if (hit == std::string_view::npos || (args.empty() && hit != 0)) { ok = false; break; }
                if (!args.empty()) args.back() = std::string(line.substr(at, hit - at));
                at = hit + before.size();
            }
            args.emplace_back();
            from = brace + 2;
        }
        if (!ok || args.empty()) continue;
        const std::string_view tail = pat.substr(from);
        if (line.size() < at + tail.size() || line.substr(line.size() - tail.size()) != tail) continue;
        args.back() = std::string(line.substr(at, line.size() - tail.size() - at));
        std::string built;
        std::size_t n = 0;
        const std::string& t = key->second;
        for (std::size_t i = 0; i < t.size(); ++i) {
            if (t[i] == '{' && i + 1 < t.size() && t[i + 1] == '}' && n < args.size()) built += tr(args[n++]), ++i;
            else built += t[i];
        }
        out = std::move(built);
        return true;
    }
    return false;
}
}  // namespace

// [U-508] the server sends match events as finished English text with names inside. The longest patterns come first.
const std::string& tr_feed(std::string_view line) {
    static constexpr std::string_view kPatterns[] = {
        "{} took a Wisp Bloom", "{} took a Life Bloom",
        "{} kept their Spirit Pledge: Mark of Resolve (+{} % damage)",
        "Spirit Pledge: {} must take {}, {} must hold it",
        "{} took the Great Spirit Core: Tempest Ward",
        "{} lost the Mantle of the Avatar",
        "{} ascended: the Mantle of the Avatar",
        "{} opens a spirit gate", "{} killed the courier of {}",
        "{} opens a chakra: {}", "{} quenches {} enemy skills", "{} quenches {} enemy skill",
        // [cmp-lol] [U-689] the epic objectives' feed lines with names / numbers inside ("{} calls the Spirit Charger" before "{} calls the {}")
        "The {} claim the Spoils of a turret: {} gold", "The {} claim the Spoils: {} gold", "The {} slay the {} (Drake Slayer {})",
        "{} burns in the Elder's judgement", "{} lives again on borrowed life", "{}'s Spirit Charger breaks a turret", "{} takes the Spirit Eye",
        "{} steals the {}!", "{} calls the Spirit Charger",
        // [U-690] (sec-smite) the Smite section (before "{} slew {}": they are longer)
        "The {} complete a Moon Shrine ritual (+20 moon shards, {} / 75)", "The {} claim the Siege Golem: it marches with their next wave",
        "The Ashen Oni's war cry: the next {} minions are empowered", "The {} carry the Primal Cinder Beast's dread ({} / 3)",
        "The Elder Cinder's fury weakens the {}'s front structures", "Moon-Spirit Phase {}: the Moon Shrines open", "A {} marches with the {} wave",
        "The {} receive {} ({} s)", "The {} raises an Ash Effigy", "The {} slew the {}", "{} takes the fallen {}", "The {} leaves the field",
        "The {} capture a site", "The {} appears",
        "{} drives {} back to the Spirit World — assists: {} (shutdown {} g)", "{} drives {} back to the Spirit World — assists: {}",  // [avl-b6]
        "{} drives {} back to the Spirit World (shutdown {} g)", "{} drives {} back to the Spirit World", "{} returns to the Spirit World",
        "{} slew {} — assists: {} (shutdown {} g)", "{} slew {} — assists: {}", "{} slew {} (shutdown {} g)", "{} slew {}",
        "{} awakens as a {}bender! (Stance key: switch the whole set between the elements)",
        "The Lion Turtle blesses the {} (stack {})", "The Face Stealer took a face from {}!", "Group bending: {} grows (x{})",
        "{} disconnected (bot takes over)", "{} cheats death (Spirit Flask)", "{} enters the Avatar State!", "{} redirected the lightning!",
        "{} denied a minion", "{} sends the {} back", "{} reconnected", "{} calls the {}", "{} died",
        "{} burned in their own lava", "{} burned in the lava of an ally ({})",  // [U-658]
        "{}'s combustion backfired!", "{} was blown up by their own combustion", "{} was blown up by the combustion of an ally ({})",  // [U-672]
        "{} steals {} from {}", "{} takes the {}'s extra life", "{} uses the extra life", "{}: multicast x{}",  // [U-614] dota
        "{} takes the {} rune", "{} bottles the {} rune", "{} uses up the {}", "{} drops the {}", "A tier {} neutral item drops for {}",  // [U-657]
        // [U-695] the Dota-like section's map objects and drops (sec-dota)
        "{} closes an enemy Eye of Wan Shi Tong", "{} opens an Eye of Wan Shi Tong", "{} takes a tier {} neutral item", "The Spirit Idol gives {} the Avatar Shard",
        "The Ancient Colossus falls ({}. time)", "{} plants the Nation Banner", "{} takes a Watchtower Camp", "{} buys the team's courier", "{} takes the {}",
        "{} finished the {}", "{}'s {} became {}", "{}'s {} grows: {}", "{} gains {}", "{} finished gleaning",  // [sec-roles] [U-687] League roles
        "{} takes {}'s bending of {}!", "{} gives {} back the bending of {}",  // [avl-b2] [U-719] E2 bending loss
        "A turret plate broke: {} gold",  // [U-742] the turret part's plates
    };
    auto& cache = g_feed;
    if (auto it = cache.find(line); it != cache.end()) return it->second;
    const std::string whole(line);
    std::string out = whole;
    if (auto it = g_table.find(whole); it != g_table.end()) out = it->second;
    else if (!g_table.empty()) by_pattern(line, kPatterns, out);
    return cache.try_emplace(whole, std::move(out)).first->second;
}

// [fin-net][U-103][U-182] the server's own chat lines and refusals (English with names / numbers inside); else as tr_numbers
const std::string& tr_server(std::string_view line) {
    static constexpr std::string_view kPatterns[] = {
        "Setup parts: {}", "Map: {} — mode: {} — systems: {} — features: {}", "Match found: {} — {} ({} players). Pick your champions!",
        "Match found: {} — {}. Accept it within {} s!", "this server does not allow {} players", "server runs version {}",
        "too many logins from your address — try again in {} min", "{} sent you a friend request", "{} is already your friend",
        "{} is not online here", "{} owns the lobby now", "friend request sent to {}", "Pick your champion: {} s", "{} registered",
        "{} joined", "to {}",
        "only a {} may buy this",  // [sec-roles] [U-687]
        "{} already has the Avatar Shard",  // [U-695]
        "Not loaded in {} s: {} — the game was disbanded",  // [U-721]
        "{} pauses the game in {} s", "{} votes to unpause ({} / {})", "{} called the pause off", "{} unpaused the game", "{} paused the game",  // [U-722]
        "Champion {} did not join: {}",  // [roster16] (game/content.hpp champion_refused)
        "{} shared {} development files",  // [U-735]
    };
    auto& cache = g_server;
    if (auto it = cache.find(line); it != cache.end()) return it->second;
    const std::string whole(line);
    std::string out;
    if (auto it = g_table.find(whole); it != g_table.end()) out = it->second;
    else if (g_table.empty() || !by_pattern(line, kPatterns, out)) {
        out = tr_numbers(line);
        // [fin-lang] "<skill or item name>: <reason>" (the server's refusals): the name and the reason each on their own
        if (out == whole)
            if (const std::size_t colon = whole.find(": "); colon != std::string::npos && colon > 0)
                if (std::string rest = tr_numbers(std::string_view(whole).substr(colon + 2)); rest != whole.substr(colon + 2))
                    out = tr(std::string_view(whole).substr(0, colon)) + ": " + rest;
    }
    return cache.try_emplace(whole, std::move(out)).first->second;
}

// [fin-lang] see locale.hpp
std::string fold(std::string_view s) {
    // Two-byte letters of Polish, upper and lower case, in the order of kBase.
    static constexpr std::string_view kPl[] = {"ą", "ć", "ę", "ł", "ń", "ó", "ś", "ź", "ż"}, kUp[] = {"Ą", "Ć", "Ę", "Ł", "Ń", "Ó", "Ś", "Ź", "Ż"};
    static constexpr char kBase[] = "acelnoszz";
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        // [U-778] ASCII and continuation bytes never match the Polish table.
        const auto c = static_cast<unsigned char>(s[i]);
        if (c >= 0xC3 && c <= 0xC5) {
            const auto pair = s.substr(i, 2);
            std::size_t k = 0;
            while (k < std::size(kPl) && pair != kPl[k] && pair != kUp[k]) ++k;
            if (k < std::size(kPl)) {
                out += kBase[k];
                i += 2;
                continue;
            }
        }
        out += c < 0x80 ? char(std::tolower(c)) : char(c);
        ++i;
    }
    return out;
}

// [fin-lang] see locale.hpp
std::string tr_rank(std::string_view line) {
    const std::size_t sp = line.find(' ');
    if (sp == std::string_view::npos) return std::string(line);
    const auto it = g_table.find("tier " + std::string(line.substr(0, sp)));
    return it == g_table.end() ? std::string(line) : it->second + std::string(line.substr(sp));
}

// [fin-lang] see locale.hpp
std::vector<std::string> tr_rule_cells(std::string_view line) {
    const std::string whole(line);
    std::string squeezed;
    for (char c : whole)
        if (c != ' ' || squeezed.empty() || squeezed.back() != ' ') squeezed += c;
    if (const std::string out = tr_numbers(squeezed); out != squeezed) return {out};
    std::vector<std::string> cells;
    for (std::size_t i = 0; i < whole.size();) {
        if (whole[i] == ' ') { ++i; continue; }
        std::size_t j = i;
        while (j < whole.size() && !(whole[j] == ' ' && j + 1 < whole.size() && whole[j + 1] == ' ')) ++j;
        cells.push_back(tr_numbers(whole.substr(i, j - i)));
        i = j;
    }
    return cells.empty() ? std::vector<std::string>{whole} : cells;
}

// [fin-lang] see locale.hpp
const std::string& tr_rule(std::string_view line) {
    auto& cache = g_rules;
    if (auto it = cache.find(line); it != cache.end()) return it->second;
    const std::string whole(line);
    std::string squeezed;  // one space between words: a key does not depend on the padding of a table
    for (char c : whole)
        if (c != ' ' || squeezed.empty() || squeezed.back() != ' ') squeezed += c;
    std::string out = tr_numbers(squeezed);
    if (out == squeezed) {  // by cells: runs of two spaces or more keep their place
        out.clear();
        for (std::size_t i = 0; i < whole.size();) {
            std::size_t j = i;
            if (whole[i] == ' ') {
                while (j < whole.size() && whole[j] == ' ') ++j;
                out.append(whole, i, j - i);
            } else {
                while (j < whole.size() && !(whole[j] == ' ' && j + 1 < whole.size() && whole[j + 1] == ' ')) ++j;
                const std::string cell = whole.substr(i, j - i);
                out += tr_numbers(cell);
            }
            i = j;
        }
    }
    return cache.try_emplace(whole, std::move(out)).first->second;
}

std::vector<std::string> languages() {
    std::vector<std::string> out{"en"};
    std::error_code ec;
    std::vector<std::filesystem::path> folders{games::home() / "lang","lang"};
    const auto& source=games::active().pack_source;
    if (!source.empty() && !std::filesystem::is_symlink(source / "lang",ec)) folders.push_back(source / "lang");
    for (const auto& folder : folders)
    for (const auto& e : std::filesystem::directory_iterator(folder, ec))
        if (e.path().extension() == ".txt" && !e.is_symlink(ec) && e.is_regular_file(ec)) {
            const std::string c = e.path().stem().string();
            if (std::ranges::find(out, c) == out.end()) out.push_back(c);
        }
    return out;
}

const std::string& current() { return g_code; }

}  // namespace em::loc
