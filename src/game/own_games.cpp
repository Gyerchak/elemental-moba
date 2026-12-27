#include "game/own_games.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>
#include <system_error>

namespace em::games {
namespace {
Profile selected;
using Keys = std::map<std::string, std::string>;
std::string trim(std::string_view s) {
    auto begin = s.find_first_not_of(" \t\r\n");
    if (begin == s.npos) return {};
    return std::string(s.substr(begin, s.find_last_not_of(" \t\r\n") - begin + 1));
}
Keys read(const fs::path& path) {
    Keys k;
    std::ifstream in(path);
    for (std::string s; std::getline(in, s);) {
        const auto n = s.find('=');
        if (!s.empty() && s.front() != '#' && n != s.npos) k[trim(s.substr(0,n))] = trim(s.substr(n+1));
    }
    return k;
}
bool directory(const fs::path& p) {
    std::error_code ec;
    return !fs::is_symlink(p, ec) && fs::is_directory(p, ec);
}
bool regular(const fs::path& p) {
    std::error_code ec;
    return !fs::is_symlink(p, ec) && fs::is_regular_file(p, ec);
}
bool save(const fs::path& path, const Keys& keys) {
    if (!directory(path.parent_path())) return false;
    std::error_code ec;
    if (fs::is_symlink(path, ec)) return false;
    const auto temp = fs::path(path.string()+".writing");
    if (fs::is_symlink(temp, ec)) return false;
    std::ofstream out(temp, std::ios::trunc);
    for (const auto& [key, val] : keys) {
        if (key.find_first_of("\n\r=") != key.npos || val.find_first_of("\n\r") != val.npos) return false;
        out << key << '=' << val << '\n';
    }
    out.close();
    if (!out) return false;
    fs::rename(temp, path, ec);
    return !ec;
}
std::string slug(std::string_view s) {
    std::string out;
    for (unsigned char c : s) {
        if (c >= 128 || std::isalnum(c)) out += char(std::tolower(c));
        else if (!out.empty() && out.back() != '-') out += '-';
    }
    if (!out.empty() && out.back() == '-') out.pop_back();
    return out;
}
void apply_version_fields(const Keys& k, Version& v) {
    const auto pick = [&](const char* key, std::string& dst) { if (k.contains(key)) dst = k.at(key); };
    pick("name",v.name); pick("description",v.description);
    pick("map",v.map); pick("preset",v.preset); pick("packs",v.packs);
    pick("parts",v.parts);
    if (const auto i = k.find("features"); i != k.end()) {
        const auto& s = i->second;
        int n = -1;
        if (std::from_chars(s.data(), s.data() + s.size(), n).ec == std::errc{}) v.features = std::clamp(n,-1,65535);
    }
    if (const auto i = k.find("systems"); i != k.end()) {
        const auto& s = i->second;
        int n = 0;
        if (std::from_chars(s.data(), s.data() + s.size(), n).ec == std::errc{}) v.systems = std::clamp(n, 0, 3);
    }
}
Keys fields(const Version& v) {
    return {{"name",v.name},{"description",v.description},{"map",v.map},{"preset",v.preset},
            {"systems",std::to_string(v.systems)},{"packs",v.packs},{"parts",v.parts},{"features",std::to_string(v.features)}};
}
// Fingerprint only the selected build's public gameplay data at activation.
// Never scan settings, player identities, moderation data, or recordings.
std::string fingerprint(const fs::path& path, const Version& version) {
    std::uint64_t state = 1469598103934665603ull;
    const auto mix = [&](std::string_view s) {
        for (const unsigned char c : s) state = (state ^ c) * 1099511628211ull;
        state *= 1099511628211ull;
    };
    for (const auto& [key,v] : fields(version)) { mix(key); mix(v); }
    const auto include = [&](const fs::path& root, std::string_view ext) {
        if (!directory(root)) return;
        std::error_code ec;
        std::vector<fs::path> files;
        for (fs::directory_iterator it(root,ec),end; !ec && it != end; it.increment(ec)) {
            const auto& f = it->path();
            if (regular(f) && (ext.empty() || f.extension() == ext)) files.push_back(f);
        }
        std::ranges::sort(files);
        for (const auto& file : files) {
            std::ifstream in(file, std::ios::binary);
            mix(file.filename().string());
            mix(std::string(std::istreambuf_iterator<char>(in), {}));
        }
    };
    include(path / "custom_maps", ".emap");
    include(path / "custom_champions", ".champ");
    std::string_view packs = version.packs;
    while (!packs.empty()) {
        const auto comma = packs.find(',');
        const auto id = trim(packs.substr(0,comma));
        if (valid_id(id)) {
            fs::path dir = path / "resourcepacks" / id;
            if (!directory(dir)) dir = home() / "resourcepacks" / id;
            include(dir / "champions_data", ".champ");
            include(dir / "data", ".txt");
            include(dir / "data", ".json");
        }
        if (comma == packs.npos) break;
        packs.remove_prefix(comma+1);
    }
    return std::to_string(state);
}
bool unique_dir(const fs::path& p) {
    std::error_code ec;
    return fs::create_directory(p, ec);
}
bool copy_data(const fs::path& src, const fs::path& dest) {
    std::error_code ec;
    if (!directory(src) || !directory(dest)) return false;
    for (fs::recursive_directory_iterator it(src, ec), end; !ec && it != end; it.increment(ec)) {
        const auto& path = it->path();
        if (it->is_symlink(ec)) return false;
        const auto rel = path.lexically_relative(src);
        const auto top = *rel.begin();
        if (top != "version.txt" && top != "patches" && top != "pack" && top != "lang") {
            if (it->is_directory(ec)) it.disable_recursion_pending();
            continue;
        }
        if (it->is_directory(ec)) fs::create_directory(dest / rel, ec);
        else if (regular(path)) fs::copy_file(path, dest / rel, ec);
        if (ec) return false;
    }
    return !ec && regular(dest / "version.txt");
}
}  // namespace

const Profile& active() { return selected; }
const fs::path& home() {
    static const fs::path root = fs::current_path();
    return root;
}
fs::path library() { return home() / "versions" / "own_games"; }
bool valid_id(std::string_view s) {
    return !s.empty() && s.size() <= 72 && s != "." && s != ".." && s.front() != '.' &&
           s.find_first_of("/\\:\t\r\n") == s.npos && s.find(char(0)) == s.npos;
}
fs::path pack_dir(std::string_view name) {
    const auto local = fs::path("resourcepacks") / name;
    if (selected.enabled() && valid_id(name)) {
        if (directory(local)) return fs::current_path() / local;
        return home() / local;
    }
    return local;
}
std::vector<Game> list() {
    std::vector<Game> out;
    if (!directory(library())) return out;
    std::error_code ec;
    for (fs::directory_iterator it(library(), ec), end; !ec && it != end; it.increment(ec)) {
        const auto& dir = it->path();
        const auto id = dir.filename().string();
        if (!valid_id(id) || !directory(dir) || !regular(dir / "game.cfg") || !directory(dir / "versions")) continue;
        auto meta = read(dir / "game.cfg");
        Game game;
        game.id = id;
        game.name = meta["name"].empty() ? id : meta["name"];
        game.description = meta["description"];
        game.default_version = meta["default_version"];
        game.editions = meta["editions"] == "1";
        std::error_code error;
        for (fs::directory_iterator v(dir / "versions", error); !error && v != end; v.increment(error)) {
            const auto& folder = v->path();
            Version version;
            version.id = folder.filename().string();
            if (!valid_id(version.id) || !directory(folder) || !regular(folder / "version.txt")) continue;
            apply_version_fields(meta, version);
            version.name = version.id;
            if (regular(folder / "match.cfg")) apply_version_fields(read(folder / "match.cfg"),version);
            game.versions.push_back(std::move(version));
        }
        if (game.versions.empty()) continue;
        std::ranges::sort(game.versions, {}, &Version::id);
        if (std::ranges::find(game.versions,game.default_version,&Version::id) == game.versions.end())
            game.default_version = game.versions.front().id;
        out.push_back(std::move(game));
    }
    std::ranges::sort(out, {}, &Game::name);
    return out;
}

std::string activate(std::string_view id, std::string_view version) {
    Profile next;
    fs::path path = home();
    if (!id.empty()) {
        const auto library_games = list();
        const auto g = std::ranges::find(library_games,id,&Game::id);
        if (g == library_games.end()) return "This game is not installed.";
        const auto v = std::ranges::find(g->versions, version.empty() ? std::string_view(g->default_version) : version, &Version::id);
        if (v == g->versions.end()) return "This version is not installed.";
        path = library() / g->id;
        next.game = *g;
        next.version = *v;
        next.fingerprint = fingerprint(path,*v);
        if (g->editions) {
            std::ifstream old(path / "old.txt");
            for (std::string s; std::getline(old,s);) if (valid_id(trim(s))) next.old.insert(trim(s));
        }
    }
    std::error_code ec;
    fs::current_path(path,ec);
    if (ec) return "Cannot open the game folder.";
    selected = std::move(next);
    return {};
}

std::string create(std::string_view name, const Version& initial, std::string& id) {
    id = slug(name);
    if (!valid_id(id) || name.find_first_of("\r\n") != name.npos) return "Enter a game name.";
    std::error_code ec;
    fs::create_directories(library(),ec);
    if (ec || !directory(library())) return "Cannot create the games folder.";
    const auto path = library() / id;
    if (!unique_dir(path)) return "Choose another game name.";
    for (const char* dir : {"versions","versions/v1","resourcepacks","custom_champions","custom_maps","lang"})
        if (!unique_dir(path / dir)) return "Cannot create the game folders.";
    auto game = fields(initial);
    game["name"] = trim(name);
    game["default_version"] = "v1";
    const auto v1 = path / "versions/v1";
    if (!initial.id.empty() && initial.id != "official-0.1" && valid_id(initial.id) && regular(fs::path("versions") / initial.id / "version.txt")) {
        if (!copy_data(fs::path("versions") / initial.id, v1)) return "Cannot copy version data.";
    } else if (!save(v1 / "version.txt", {{"base","official-0.1"}})) return "Cannot write version data.";
    if (!save(v1 / "match.cfg",{{"name","v1"}}) || !save(path / "game.cfg",game)) return "Cannot save the game.";
    return {};
}
std::string add_version(const Game& game, const Version& from, std::string_view name, std::string& id) {
    id = slug(name);
    if (!valid_id(id) || id == "official-0.1" || !valid_id(game.id) || !valid_id(from.id)) return "Enter a version name.";
    const auto root = library() / game.id / "versions";
    if (!directory(root) || !unique_dir(root / id)) return "Choose another version name.";
    if (!copy_data(root / from.id, root / id)) return "Cannot copy version data.";
    auto next = from;
    next.name = trim(name);
    if (!save(root / id / "match.cfg", fields(next))) return "Cannot save the version.";
    return {};
}
std::string configure(const Game& game, const Version& v) {
    if (!valid_id(game.id) || !valid_id(v.id)) return "Choose a game and version.";
    const auto file = library() / game.id / "versions" / v.id / "match.cfg";
    auto values = read(file);
    for (const auto& [k,value] : fields(v)) values[k] = value;
    return save(file,values) ? "" : "Cannot save the version.";
}
std::string select_default(const Game& game, std::string_view version) {
    if (!valid_id(game.id) || std::ranges::find(game.versions,version,&Version::id) == game.versions.end()) return "Choose a game and version.";
    const auto path = library() / game.id / "game.cfg";
    auto meta = read(path);
    meta["default_version"] = version;
    return save(path,meta) ? "" : "Cannot save the game.";
}
}  // namespace em::games
