#include "game/own_games.hpp"
#include "game/versions.hpp"
#include "game/packs.hpp"
#include "game/champions/custom.hpp"
#include "game/match/modes.hpp"
#include "game/match/setup_parts.hpp"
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
// Validate the selected trees once, before exposing them to the normal pack
// readers. A sibling may export installed folders, never links or another game.
bool pack_tree(const fs::path& dir) {
    if (!directory(dir.parent_path()) || !directory(dir)) return false;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(dir,ec),end; !ec && it!=end; it.increment(ec)) {
        const auto status=it->symlink_status(ec);
        if (ec || (!fs::is_regular_file(status) && !fs::is_directory(status))) return false;
    }
    return !ec;
}
std::string bind_packs(Profile& next, const fs::path& path, const std::vector<Game>& installed) {
    const auto source=read(path / "game.cfg")["pack_source"];
    if (source.empty() || next.version.packs=="none" || next.version.packs.empty()) return {};
    if (source==next.game.id || std::ranges::find(installed,source,&Game::id)==installed.end())
        return "Choose another installed game as the pack source.";
    const auto root=library() / source;
    const auto exported=split_pack_list(read(root / "game.cfg")["share_packs"]);
    for (const auto& id : split_pack_list(next.version.packs)) {
        if (!valid_id(id) || id.contains("..")) return "Invalid resource pack name.";
        const auto local=path / "resourcepacks" / id;
        std::error_code ec;
        if (fs::is_symlink(local.parent_path(),ec) || fs::is_symlink(local,ec))
            return "Cannot use linked resource packs.";
        if (directory(local)) {
            if (!pack_tree(local)) return "Cannot read local pack safely: " + id;
            continue;
        }
        if (std::ranges::find(exported,id)==exported.end()) {
            if (!pack_tree(home() / "resourcepacks" / id)) return "Pack is missing or not shared: " + id;
            continue;
        }
        if (!pack_tree(root / "resourcepacks" / id)) return "Cannot read shared pack safely: " + id;
        next.pack_source=root;
        next.inherited_packs.push_back(id);
    }
    return {};
}
fs::path resolve_pack(const Profile& profile, std::string_view name) {
    const auto relative=fs::path("resourcepacks") / name;
    if (std::ranges::find(profile.inherited_packs,name)!=profile.inherited_packs.end())
        return profile.pack_source / relative;
    const auto local=library() / profile.game.id / relative;
    return directory(local) ? local : home() / relative;
}
// Fingerprint only the selected build's public gameplay data at activation.
// Never scan settings, player identities, moderation data, or recordings.
std::string fingerprint(const fs::path& path, const Profile& profile) {
    const auto& version=profile.version;
    std::uint64_t state = 1469598103934665603ull;
    const auto mix = [&](std::string_view s) {
        for (const unsigned char c : s) state = (state ^ c) * 1099511628211ull;
        state *= 1099511628211ull;
    };
    for (const auto& [key,v] : fields(version)) { mix(key); mix(v); }
    const auto include = [&](const fs::path& root, std::string_view ext, bool recursive=false) {
        if (!directory(root)) return;
        std::error_code ec;
        std::vector<fs::path> files;
        for (fs::recursive_directory_iterator it(root,ec),end; !ec && it != end; it.increment(ec)) {
            if (!recursive) it.disable_recursion_pending();
            const auto& f = it->path();
            if (regular(f) && (ext.empty() || f.extension() == ext)) files.push_back(f);
        }
        std::ranges::sort(files);
        for (const auto& file : files) {
            std::ifstream in(file, std::ios::binary);
            mix(file.lexically_relative(root).generic_string());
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
            const auto dir=resolve_pack(profile,id);
            if (!profile.pack_source.empty()) {
                mix(id);
                mix(dir.parent_path().parent_path()==profile.pack_source ? profile.pack_source.filename().string() : "");
                include(dir / "skills_data", ".skill");
            }
            include(dir / "champions_data", ".champ");
            include(dir / "data", ".txt", !profile.pack_source.empty());
            include(dir / "data", ".json", !profile.pack_source.empty());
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
bool version_id_ok(std::string_view id) {
    return valid_id(id) && id != "own_games" && id != kOfficialVersion && !id.contains('#') && trim(id) == id;
}
fs::path game_root(const Game& game) {
    if (game.id.empty()) return home() / "versions";
    if (!valid_id(game.id) || !directory(library()) || !directory(library() / game.id)) return {};
    return library() / game.id / "versions";
}
// Keep all balance lines, comments and conditional blocks intact when editing metadata.
bool edit_metadata(const fs::path& dir, Keys changes) {
    const auto file = dir / "version.txt", temp = dir / "metadata.writing";
    if (!regular(file)) return false;
    std::ifstream in(file);
    std::error_code ec;
    if (fs::exists(fs::symlink_status(temp,ec))) return false;
    std::ofstream out(temp);
    for (const auto& [key,value] : changes)
        if (!value.empty()) out << key << " = " << value << '\n';
    bool conditional = false;
    for (std::string line; std::getline(in,line);) {
        const auto syntax = trim(line.substr(0,line.find('#')));
        if (syntax == "[version]") conditional = false;
        if (syntax.starts_with("[patch") && syntax.ends_with(']')) conditional = true;
        if (!conditional && changes.contains(trim(syntax.substr(0,syntax.find('='))))) continue;
        out << line << '\n';
    }
    out.close();
    if (!out || !in.eof()) return false;
    in.close();
    fs::rename(temp,file,ec);
    return !ec;
}
bool snapshot(const Version& v, fs::path dest) {
    for (auto it=v.layers.rbegin(); it!=v.layers.rend(); ++it) {
        if (it!=v.layers.rbegin() && !unique_dir(dest)) return false;
        if (!copy_data(*it,dest)) return false;
        dest /= "inherited";
    }
    return true;
}
}  // namespace

const Profile& active() { return selected; }
const fs::path& home() {
    static const fs::path root = fs::current_path();
    return root;
}
fs::path library() { return home() / "versions" / "own_games"; }
bool editable_block(int index) {
    if (index < 0 || index >= int(MB::Count)) return false;
    const auto block = MB(index);
    return block != MB::Pick && block != MB::Match && block != MB::Economy && block != MB::Book && block != MB::Snowball;
}
bool valid_blocks(std::uint64_t before, std::uint64_t after, bool strict) {
    for (int i = 0; i < 32; ++i) {
        const auto mask = std::uint64_t(3) << (2 * i);
        if (!((before ^ after) & mask)) continue;
        // A strict game may turn preset mechanics off or restore them, never force a forbidden mechanic on.
        const auto state = (after & mask) >> (2 * i);
        if (!editable_block(i) || state > (strict ? 1u : 2u)) return false;
    }
    return true;
}
bool league_part(std::string_view id) {
    return id == "auto" || id == "unlimited" || id.starts_with("league_");
}
bool valid_parts(std::string_view parts, bool strict) {
    if (parts.size() > 300) return false;
    for (const auto& [key, id] : rule_line_pairs(parts)) {
        const int gi = game_key_index(key);
        if (gi < 0 || (strict && !league_part(id))) return false;
        const Part part = part_for_key(GK(gi));
        if (part == Part::Count || part_version_index(part, id) < 0) return false;
    }
    return true;
}
bool valid_id(std::string_view s) {
    return !s.empty() && s.size() <= 72 && s != "." && s != ".." && s.front() != '.' &&
           s.find_first_of("/\\:\t\r\n") == s.npos && s.find(char(0)) == s.npos;
}
fs::path pack_dir(std::string_view name) {
    if (!valid_id(name)) return fs::path("resourcepacks") / ".invalid";
    return selected.enabled() ? resolve_pack(selected,name) : fs::path("resourcepacks") / name;
}
std::string resolve(const fs::path& root, std::string_view id, Version& out) {
    Version version;
    version.id = version.name = id;
    if (id == kOfficialVersion) {
        version.description = "the official game";
        out = std::move(version);
        return {};
    }
    if (!directory(root)) return "Missing versions folder.";
    std::string current(id), season;
    fs::path dir;
    std::error_code ec;
    while (current != kOfficialVersion) {
        if (!version_id_ok(current)) return "Invalid version ID: " + current;
        if (version.layers.size() >= 32) return "Version chain exceeds 32 layers.";
        // A downloaded or copied chain is self-contained. Never look up a missing
        // ancestor of such a copy in the recipient's own games or local versions.
        if (dir.empty() || (dir.parent_path()==root && !fs::exists(fs::symlink_status(dir / "inherited",ec))))
            dir = root / current;
        else dir /= "inherited";
        if (std::ranges::contains(version.layers,dir)) return "Version cycle at " + current;
        if (!directory(dir) || !regular(dir / "version.txt")) return "Missing or unsafe version: " + current;
        for (const auto* child : {"match.cfg","lang","pack","patches","inherited"})
            if (fs::is_symlink(dir / child,ec)) return "Unsafe version link in " + current;
        std::ifstream file(dir / "version.txt");
        std::string base = kOfficialVersion, local_season, patch, description, title;
        bool conditional = false;
        for (std::string line; std::getline(file,line);) {
            line = trim(line.substr(0,line.find('#')));
            if (line=="[version]") conditional=false;
            if (line.starts_with("[patch") && line.ends_with(']')) conditional=true;
            const auto eq=line.find('=');
            if (conditional || eq==line.npos) continue;
            const auto key=trim(line.substr(0,eq));
            if (key=="base") base=trim(line.substr(eq+1));
            if (key=="title") title=trim(line.substr(eq+1));
            if (key=="season") local_season=trim(line.substr(eq+1));
            if (key=="patch") patch=trim(line.substr(eq+1));
            if (key=="description") description=trim(line.substr(eq+1));
        }
        if (!file.eof()) return "Cannot read version: " + current;
        if (version.layers.empty()) {
            if (!title.empty()) version.name=title;
            version.base=base;
            version.patch=patch;
            version.description=description;
        }
        if (season.empty()) season=local_season;
        version.layers.push_back(dir);
        current=base;
    }
    if (!season.empty()) version.season=season;
    std::ranges::reverse(version.layers);
    out=std::move(version);
    return {};
}

std::vector<Version> catalog(const fs::path& root, bool official) {
    std::vector<Version> versions;
    if (official) resolve(root,kOfficialVersion,versions.emplace_back());
    if (!directory(root)) return versions;
    std::error_code ec;
    for (fs::directory_iterator it(root,ec),end; !ec && it!=end; it.increment(ec)) {
        const auto id=it->path().filename().string();
        Version version;
        if (version_id_ok(id) && resolve(root,id,version).empty()) versions.push_back(std::move(version));
    }
    std::ranges::sort(versions,[](const Version& a,const Version& b) {
        if (a.season!=b.season) return a.season<b.season;
        if (a.layers.size()!=b.layers.size()) return a.layers.size()<b.layers.size();
        if (a.patch!=b.patch) return a.patch<b.patch;
        return a.id<b.id;
    });
    return versions;
}

std::size_t step_version(const std::vector<Version>& versions, std::size_t index, int delta, bool season) {
    if (index >= versions.size()) return 0;
    auto i=index;
    do {
        i=delta>0 ? (i+1)%versions.size() : (i+versions.size()-1)%versions.size();
        if ((versions[i].season!=versions[index].season)==season) {
            if (season) while (i && versions[i-1].season==versions[i].season) --i;
            return i;
        }
    } while (i!=index);
    return index;
}

std::vector<Game> list() {
    std::vector<Game> out;
    if (!directory(home() / "versions") || !directory(library())) return out;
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
        game.summoner_df = meta["summoner_keys"] == "DF";
        game.versions = catalog(dir / "versions",false);
        if (game.versions.empty()) continue;
        for (auto& version : game.versions) {
            apply_version_fields(meta,version);
            for (const auto& layer : version.layers) {
                if (layer == version.layers.back()) version.name=version.id;
                if (regular(layer / "match.cfg")) apply_version_fields(read(layer / "match.cfg"),version);
            }
        }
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
        if (auto why=bind_packs(next,path,library_games); !why.empty()) return why;
        next.fingerprint = fingerprint(path,next);
        if (g->editions) {
            const auto metadata=[&](const char* name) {
                const auto local=path / name;
                return regular(local) || next.pack_source.empty() ? local : next.pack_source / name;
            };
            if (const auto file=metadata("old.txt"); regular(file)) {
                std::ifstream old(file);
                for (std::string s; std::getline(old,s);) if (valid_id(trim(s))) next.old.insert(trim(s));
            }
            // IDs are the pack's own resource names. No display-name or
            // trailing-number heuristics: e.g. 8.12 and 8.13 can change rigs.
            const auto file = metadata("editions.tsv");
            if (regular(file)) {
                std::error_code error;
                if (fs::file_size(file,error)>2*1024*1024 || error) return "Cannot read edition index.";
                std::ifstream input(file);
                for (std::string line; std::getline(input,line);) {
                    if (line.empty() || line[0]=='#') continue;
                    const auto a=line.find('\t');
                    if (a==line.npos) continue;
                    const auto b=line.find('\t',a+1);
                    if (b==line.npos) continue;
                    const auto key=line.substr(0,a);
                    const auto family=line.substr(a+1,b-a-1);
                    const auto type=trim(line.substr(b+1));
                    if (!valid_id(key) || !valid_id(family)) continue;
                    const auto body=type=="base" ? BodySource::Base : type=="earlier-supplied" ? BodySource::Earlier :
                        type=="earlier-adapted" ? BodySource::Adapted :
                        type=="skill-only" ? BodySource::Shared : type=="earlier-missing" ? BodySource::Fallback :
                        BodySource::Unconfirmed;
                    next.editions.try_emplace(key,Edition{family,body});
                }
            }
        }
    }
    std::error_code ec;
    fs::current_path(path,ec);
    if (ec) return "Cannot open the game folder.";
    next.session=selected.session+1;
    selected = std::move(next);
    reload_saved_skills();
    return {};
}

std::string create(std::string_view name, const Version& initial, std::string& id) {
    id = slug(name);
    if (!valid_id(id) || name.find_first_of("\r\n") != name.npos || initial.season.find_first_of("#\r\n")!=initial.season.npos || trim(initial.season).empty()) return "Enter a game name.";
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
    if (!initial.id.empty() && initial.id != kOfficialVersion) {
        Version source;
        if (auto why=resolve("versions",initial.id,source); !why.empty()) return why;
        if (!snapshot(source,v1) || !edit_metadata(v1,{{"season",initial.season},{"patch",""}})) return "Cannot copy version data.";
    } else if (!save(v1 / "version.txt", {{"base",kOfficialVersion},{"season",initial.season}})) return "Cannot write version data.";
    if (!save(v1 / "match.cfg",{{"name","v1"}}) || !save(path / "game.cfg",game)) return "Cannot save the game.";
    return {};
}
namespace {
std::string fork_version(const Game& game, const Version& from, std::string_view name, std::string& id, bool patch) {
    id = slug(name);
    if (!version_id_ok(id) || name.find_first_of("#\r\n")!=name.npos) return "Enter a version name.";
    auto root=game_root(game);
    if (game.id.empty() && !directory(root) && !unique_dir(root)) return "Cannot create versions folder.";
    if (!directory(root) || (!game.id.empty() && from.id==kOfficialVersion)) return "Choose a game and version.";
    Version source;
    if (auto why=resolve(root,from.id,source); !why.empty()) return why;
    if (patch && source.layers.size()>=32) return "Version chain exceeds 32 layers.";
    const auto dest=root / id;
    if (!unique_dir(dest)) return "Choose another version name.";
    if (patch || source.layers.empty()) {
        Keys keys{{"base",source.id},{"season",source.season}};
        if (patch) keys["patch"]=trim(name);
        else if (game.id.empty()) keys["title"]=trim(name);
        if (!save(dest / "version.txt",keys)) return "Cannot save the version.";
    } else if (!snapshot(source,dest) || !edit_metadata(dest,{{"patch",""},{"title",game.id.empty() ? trim(name) : ""}}))
        return "Cannot copy version data.";
    if (!game.id.empty()) {
        auto keys=patch ? Keys{} : fields(from);
        keys["name"]=trim(name);
        if (!save(dest / "match.cfg",keys)) return "Cannot save the version.";
    }
    return {};
}
}  // namespace

std::string add_version(const Game& game, const Version& from, std::string_view name, std::string& id) {
    return fork_version(game,from,name,id,false);
}
std::string add_patch(const Game& game, const Version& from, std::string_view name, std::string& id) {
    return fork_version(game,from,name,id,true);
}
std::string configure(const Game& game, const Version& v) {
    const auto root=game_root(game);
    Version saved;
    if (!directory(root) || !version_id_ok(v.id) || !resolve(root,v.id,saved).empty()) return "Choose a game and version.";
    if (trim(v.season).empty() || v.season.find_first_of("#\r\n")!=v.season.npos ||
        v.patch.find_first_of("#\r\n")!=v.patch.npos) return "Check season and patch names.";
    Keys changes;
    if (v.season!=saved.season) changes["season"]=trim(v.season);
    if (v.patch!=saved.patch) changes["patch"]=trim(v.patch);
    if (game.id.empty() && v.patch.empty() && v.name!=saved.name) {
        if (v.name.find_first_of("#\r\n")!=v.name.npos) return "Enter a version name.";
        changes["title"]=trim(v.name);
    }
    if (game.id.empty() && v.description!=saved.description) {
        if (v.description.find_first_of("#\r\n")!=v.description.npos) return "Check description.";
        changes["description"]=trim(v.description);
    }
    if (!changes.empty() && !edit_metadata(root / v.id,changes)) return "Cannot save the version.";
    if (game.id.empty()) return {};
    const auto file = root / v.id / "match.cfg";
    auto values = read(file);
    Version parent;
    apply_version_fields(read(root.parent_path() / "game.cfg"),parent);
    for (const auto& layer : saved.layers)
        if (layer!=saved.layers.back() && regular(layer / "match.cfg")) apply_version_fields(read(layer / "match.cfg"),parent);
    const auto inherited=fields(parent);
    for (const auto& [key,value] : fields(v)) {
        if (!v.patch.empty() && key!="name" && value==inherited.at(key)) values.erase(key);
        else values[key]=value;
    }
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
