#include "game/creator_sets.hpp"

#include "game/champions/custom.hpp"
#include "game/match/map_file.hpp"
#include "game/packs.hpp"
#include "net/dev_private.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>

namespace em::creator {
namespace {
namespace fs = std::filesystem;
constexpr std::string_view prefixes[] = {"", "", "item.", "setup.", "unit."};
fs::path root() { return games::home() / "custom_makers" / "sets"; }

bool directory(const fs::path& path) {
    std::error_code ec;
    return fs::is_directory(fs::symlink_status(path, ec));
}
bool ensure(const fs::path& path) {
    std::error_code ec;
    return directory(path) || fs::create_directory(path, ec);
}
bool valid_name(std::string_view s) {
    return games::valid_id(s) && s.find_first_of("*?<>|\"") == s.npos && s.front() != ' ' && s.back() != ' ' && s.back() != '.';
}
std::string read(const fs::path& path) {
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(path, ec)) || fs::file_size(path, ec) > 16'000'000) return {};
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
bool write(const fs::path& path, const std::string& data) {
#if defined(__cpp_lib_ios_noreplace)
    std::ofstream out(path, std::ios::binary | std::ios::noreplace);
    out << data;
    out.close();
    return bool(out);
#else
    // Older Android libc++ lacks ios::noreplace.
    auto* out = std::fopen(path.string().c_str(),"wbx");
    if (!out) return false;
    const auto size = std::fwrite(data.data(),1,data.size(),out);
    return std::fclose(out) == 0 && size == data.size();
#endif
}
std::string trim(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r");
    return first == s.npos ? "" : std::string(s.substr(first, s.find_last_not_of(" \t\r") - first + 1));
}

// Match VersionDoc's top-level lines. Conditional patches remain with the source.
void version_entries(Kind kind, const fs::path& dir, std::map<std::string,std::string>& groups) {
    std::istringstream input(read(dir / "version.txt"));
    const auto prefix = prefixes[int(kind)];
    bool patch = false;
    for (std::string line; std::getline(input, line);) {
        line = trim(line.substr(0, line.find('#')));
        if (line == "[version]") patch = false;
        else if (line.starts_with("[patch") && line.ends_with(']')) patch = true;
        const auto eq = line.find('=');
        if (patch || !line.starts_with(prefix) || eq == line.npos) continue;
        const auto key = trim(line.substr(0,eq));
        const auto end = key.rfind('.');
        if (end <= prefix.size() || end + 1 == key.size()) continue;
        groups[key.substr(prefix.size(),end-prefix.size())] += line + '\n';
    }
}
void files(Kind kind, const fs::path& dir, std::map<std::string,std::string>& groups) {
    if (!directory(dir)) return;
    if (kind != Kind::Champion && kind != Kind::Map) return version_entries(kind,dir,groups);
    const auto ext = kind == Kind::Map ? ".emap" : ".champ";
    std::error_code ec;
    for (fs::directory_iterator it(dir,ec), end; !ec && it != end; it.increment(ec)) {
        const auto& file = it->path();
        const auto name = file.filename().string();
        if (file.extension() != ext || !valid_name(name) || groups.contains(name) || net::dev_is_private(name)) continue;
        if (auto data = read(file); !data.empty()) groups.emplace(name,std::move(data));
    }
}
bool library_exists() { return directory(root().parent_path()) && directory(root()); }

// Keep unrelated fields and conditional patches when forking. Replacing a
// relative change (e.g. +20%) must not apply it a second time.
std::string merge_lines(std::string original, const std::string& changes) {
    std::unordered_set<std::string> keys;
    std::istringstream input(changes);
    for (std::string line; std::getline(input,line);) keys.insert(trim(line.substr(0,line.find('='))));
    std::istringstream source(original);
    std::string output;
    bool patch = false;
    for (std::string line; std::getline(source,line);) {
        const auto syntax = trim(line.substr(0,line.find('#')));
        if (syntax == "[version]") patch = false;
        else if (syntax.starts_with("[patch") && syntax.ends_with(']')) patch = true;
        if (patch || !keys.contains(trim(syntax.substr(0,syntax.find('='))))) output += line + '\n';
    }
    if (patch) output += "[version]\n";
    return output + changes;
}

bool load(const fs::path& dir, Set& set, std::map<std::string,std::string>& entries) {
    if (!directory(dir) || !valid_name(dir.filename().string())) return false;
    const auto type = read(dir / "set.cfg");
    for (int i = 0; i < int(std::size(labels)); ++i) {
        if (type != labels[i]) continue;
        files(Kind(i),dir,entries);
        set = {Kind(i),dir.filename().string(),int(entries.size())};
        return set.count > 0;
    }
    return false;
}
}  // namespace

std::vector<Entry> sources(Kind kind, std::string_view version) {
    std::map<std::string,std::string> groups;
    if (kind == Kind::Champion) {
        files(kind,"custom_champions",groups);
        if (directory("custom_makers")) files(kind,"custom_makers/champions",groups);
    } else if (kind == Kind::Map) files(kind,"custom_maps",groups);
    else if (directory("versions") && games::valid_id(version)) files(kind,fs::path("versions") / version,groups);
    std::vector<Entry> result;
    for (auto& [name,data] : groups) result.push_back({name,std::move(data)});
    return result;
}

std::string save(Kind kind, std::string_view name, const std::vector<Entry>& entries) {
    if (!valid_name(name)) return "Enter a valid set name.";
    std::map<std::string,std::string> data;
    for (const auto& entry : entries) {
        if (!entry.selected) continue;
        if (kind == Kind::Champion || kind == Kind::Map) {
            if (!valid_name(entry.name) || net::dev_is_private(entry.name) ||
                fs::path(entry.name).extension() != (kind == Kind::Map ? ".emap" : ".champ")) return "Check the selected files.";
            data[entry.name] = kind == Kind::Champion ? expand_saved_skills(entry.data) : entry.data;
        } else data["version.txt"] += entry.data;
    }
    if (data.empty()) return "Select at least one entry.";
    if (!ensure(root().parent_path()) || !ensure(root())) return "Cannot create the sets folder.";
    const auto dir = root() / name;
    std::error_code ec;
    if (!fs::create_directory(dir,ec)) return "Choose another set name.";
    for (const auto& [file,contents] : data)
        if (!write(dir / file,contents)) return "Cannot save the set.";
    if (!write(dir / "set.cfg",labels[int(kind)])) return "Cannot save the set.";
    return {};
}

std::vector<Set> list() {
    std::vector<Set> result;
    if (!library_exists()) return result;
    std::error_code ec;
    for (fs::directory_iterator it(root(),ec), end; !ec && it != end; it.increment(ec)) {
        Set set;
        std::map<std::string,std::string> entries;
        if (load(it->path(),set,entries)) result.push_back(std::move(set));
    }
    std::ranges::sort(result, {}, &Set::name);
    return result;
}

std::string compose(const std::vector<Set>& sets, std::string_view name, const games::Game* base,
                    const games::Version* from, games::Launch& result, bool patch) {
    if (!library_exists()) return "Cannot open the sets folder.";
    if (base && (!from || !games::valid_id(base->id) || !games::valid_id(from->id))) return "Choose a game and version.";
    std::map<std::pair<Kind,std::string>,std::string> merged;
    for (const auto& source : sets) {
        if (!source.selected) continue;
        Set set;
        std::map<std::string,std::string> entries;
        if (!valid_name(source.name) || !load(root() / source.name,set,entries) || set.kind != source.kind || set.count != source.count)
            return "A set changed. Refresh and try again.";
        for (auto& [entry,data] : entries) {
            auto& target = merged[{set.kind,entry}];
            if (!target.empty() && target != data) return "Two sets change the same entry. Select only one.";
            target = std::move(data);
        }
    }
    if (merged.empty()) return "Select at least one entry.";
    std::string lines;
    auto version = from ? *from : games::Version{};
    version.patch=patch && base ? std::string(name) : "";
    const auto existing = base ? games::library() / base->id : fs::path{};
    if (base && (!directory(existing) || !directory(existing / "versions"))) return "Cannot open the game folder.";
    bool maps = false, champions = false;
    std::unordered_set<std::string> map_ids;
    std::vector<ChampionDef> roster;
    for (const auto& [key,data] : merged) {
        const auto& [kind,file] = key;
        if (kind == Kind::Map) {
            MapDoc map;
            if (!doc_from_blob(data,map).empty() || map.id.empty()) return "Check the selected files.";
            if (!map_ids.insert(map.id).second) return "Two sets change the same entry. Select only one.";
            if (!maps) {
                version.map = map.id;
                version.preset = "normal";
                maps = true;
            }
            if (base) {
                const auto path = existing / "custom_maps" / file;
                std::error_code ec;
                if (!ensure(path.parent_path())) return "Cannot open the game folder.";
                if (fs::exists(fs::symlink_status(path,ec)) && read(path) != data) return "This game has a different map with that filename.";
            }
        } else if (kind == Kind::Champion) {
            ChampionDef champion;
            if (const auto why = parse_champion_text(data,champion,roster); !why.empty()) return file + " · " + why;
            if (std::ranges::find(roster,champion.name,&ChampionDef::name) != roster.end())
                return "Two sets change the same entry. Select only one.";
            roster.push_back(std::move(champion));
            champions = true;
        } else lines += data;
    }
    games::Launch launch;
    if (base) {
        launch.game = base->id;
        const auto fork=patch ? games::add_patch : games::add_version;
        if (auto error = fork(*base,*from,name,launch.version); !error.empty()) return error;
        version.name = name;
    } else {
        if (auto error = games::create(name,version,launch.game); !error.empty()) return error;
        launch.version = version.name = "v1";
    }
    version.id = launch.version;
    const auto game = games::library() / launch.game;
    fs::path dir;
    constexpr auto failed = "Game created but some content could not be saved.";
    if (champions) {
        std::error_code ec;
        if (!ensure(game / "resourcepacks")) return failed;
        int index = 0;
        do {
            dir = game / "resourcepacks" / ("creator-" + std::to_string(++index));
        } while (fs::exists(dir,ec) || fs::exists(games::home() / "resourcepacks" / dir.filename(),ec));
        if (!fs::create_directory(dir,ec) || !ensure(dir / "champions_data")) return failed;
        const auto pack = dir.filename().string();
        if (version.packs.empty() && !games::active().enabled()) version.packs = default_lobby_packs();
        version.packs = pack + (version.packs.empty() || version.packs == "none" ? "" : "," + version.packs);
    }
    for (const auto& [key,data] : merged) {
        const auto& [kind,file] = key;
        if (kind == Kind::Champion && !write(dir / "champions_data" / file,data)) return failed;
        if (kind == Kind::Map) {
            const auto path = game / "custom_maps" / file;
            if (read(path) != data && !write(path,data)) return failed;
        }
    }
    if (!lines.empty()) {
        const auto path = game / "versions" / version.id / "version.txt";
        const auto temp = path.parent_path() / "version.writing";
        const auto original = read(path);
        if (original.empty() || !write(temp,merge_lines(original,lines))) return failed;
        std::error_code ec;
        fs::rename(temp,path,ec);
        if (ec) return failed;
    }
    games::Game target;
    target.id = launch.game;
    if (auto error = games::configure(target,version); !error.empty()) return error;
    result = std::move(launch);
    return {};
}
}  // namespace em::creator
