// [U-698] Resource packs as data: manifests, pack data, pack game loadouts, model variants (see packs.hpp, docs/making-a-pack.md).
#include "game/packs.hpp"
#include "game/own_games.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>

#include "core/json.hpp"
#include "game/champions/custom.hpp"  // [U-734] expand_saved_skills
#include "game/match/game_rules.hpp"
#include "game/match/maps.hpp"

namespace em {

namespace fs = std::filesystem;

namespace {
std::string trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return std::string(s);
}
std::string read_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), {});
}
// pack.txt: "key = value" lines (name, description, kind, author, loadout = <a game loadout line>), or the old two lines (name, then
// the description)
struct PackTxt {
    std::string name, desc, kind;
    std::vector<std::string> loadouts;
    bool lobby = false;  // [U-768] "lobby = on": one of every new lobby's packs
};
PackTxt read_pack_txt(const fs::path& dir) {
    PackTxt t;
    std::ifstream in(dir / "pack.txt");
    std::vector<std::string> plain;
    for (std::string line; std::getline(in, line);) {
        if (const auto h = line.find('#'); h == 0) continue;
        line = trim(line);
        if (line.empty()) continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) {
            plain.push_back(line);
            continue;
        }
        const std::string k = trim(std::string_view(line).substr(0, eq)), v = trim(std::string_view(line).substr(eq + 1));
        if (k == "name") t.name = v;
        else if (k == "description" || k == "desc") t.desc = v;
        else if (k == "kind") t.kind = v;
        else if (k == "loadout") t.loadouts.push_back(v);
        else if (k == "lobby") t.lobby = v == "on" || v == "1" || v == "yes";  // [U-768]
    }
    if (t.name.empty() && !plain.empty()) t.name = plain[0];  // (the old format: the name, then the description)
    if (t.desc.empty() && plain.size() > 1) t.desc = plain[1];
    return t;
}
GameLoadout loadout_of(const Json* j, const std::string& pack) {
    GameLoadout g{.name = std::string(str(j, "name")), .desc = std::string(str(j, "desc")), .version = std::string(str(j, "version")),
                  .map = std::string(str(j, "map")), .packs = std::string(str(j, "packs")), .mode = std::string(str(j, "mode")),
                  .parts = std::string(str(j, "parts"))};  // ([U-742] the setup parts)
    g.systems = std::uint8_t(std::clamp(int(num(j, "systems")), 0, 3));
    g.features = std::uint16_t(std::clamp(int(num(j, "features")), 0, 127));
    if (g.packs.empty()) g.packs = pack;  // (its own pack comes with it)
    return g;
}

// [U-784] JSON can carry a variant priority list directly. Keep the leading
// zeroes in string suffixes and pass validation to the normal map rule parser.
std::string json_rule_value(std::string_view key, const Json& value) {
    if (std::holds_alternative<double>(value.v)) return std::format("{:g}", value.num());
    if (std::holds_alternative<bool>(value.v)) return value.boolean() ? "1" : "0";
    if (!key.starts_with("variant.") || !value.size()) return std::string(value.str());
    std::string order;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const Json& entry = *value.at(i);
        if (i) order += ", ";
        if (std::holds_alternative<double>(entry.v)) {
            const double n = entry.num();
            if (!(n >= 0 && n <= 999) || n != int(n)) return {};
            order += std::format("{:02}", int(n));
        } else {
            if (entry.str().empty()) return {};
            order += entry.str();
        }
    }
    return order;
}
}  // namespace

PackManifest read_pack_manifest(const std::string& dir, bool check_files) {
    PackManifest m;
    m.dir = dir, m.pack = fs::path(dir).filename().string();
    if (m.pack == "pack") m.pack = fs::path(dir).parent_path().filename().string();  // (a version's own: versions/<name>/pack)
    const PackTxt t = read_pack_txt(dir);
    m.name = t.name, m.desc = t.desc, m.kind = t.kind;
    std::error_code ec;
    if (!fs::exists(fs::path(dir) / "manifest.json", ec)) return m;
    const JsonPtr root = parse_json(read_file(fs::path(dir) / "manifest.json"));
    if (!root || !root->get("assets")) return m.problem = "manifest.json is not readable JSON", m;
    if (const std::string_view n = str(root.get(), "name"); !n.empty()) m.name = std::string(n);
    if (const std::string_view d = str(root.get(), "description"); !d.empty()) m.desc = std::string(d);
    if (const std::string_view k = str(root.get(), "kind"); !k.empty()) m.kind = std::string(k);
    auto check = [&](std::string_view path, double size) {
        if (!safe_pack_path(path)) {
            m.problem="invalid manifest path";
            return;
        }
        m.paths.insert(std::string(path));
        if (!check_files || !m.problem.empty()) return;
        std::error_code e;
        const auto real = fs::file_size(fs::path(dir) / path, e);
        if (e) m.problem = std::format("{} is missing", path);
        else if (real != std::uint64_t(size)) m.problem = std::format("{} has another size ({} bytes, the manifest says {})", path, real, std::uint64_t(size));
    };
    const Json* assets = root->get("assets");
    std::vector<std::string> numbered_data;
    for (std::size_t i = 0; i < assets->size(); ++i) {
        const Json* a = assets->at(i);
        PackAsset pa{.id = std::string(str(a, "id")), .kind = std::string(str(a, "kind")), .path = std::string(str(a, "path")),
                     .size = std::uint64_t(num(a, "size")), .hash = std::string(str(a, "hash"))};
        if (!pa.path.empty()) check(pa.path, num(a, "size"));
        if (const Json* vs = a->get("variants"))
            for (std::size_t k = 0; k < vs->size(); ++k) {
                const Json* v = vs->at(k);
                pa.variants.emplace_back(str(v, "variant"));
                check(str(v, "path"), num(v, "size"));
                // Older indexes grouped rules_01.json as a variant and left it out of data.
                if (pa.kind == "data") numbered_data.emplace_back(str(v, "path"));
            }
        m.assets.push_back(std::move(pa));
    }
    if (const Json* d = root->get("data"))
        for (std::size_t i = 0; i < d->size(); ++i) m.data.emplace_back(d->at(i)->str());  // (checked as assets of the kind "data")
    if (!numbered_data.empty()) {
        m.data.insert(m.data.end(), numbered_data.begin(), numbered_data.end());
        std::ranges::sort(m.data);
        m.data.erase(std::ranges::unique(m.data).begin(), m.data.end());
    }
    if (const Json* l = root->get("loadouts"))
        for (std::size_t i = 0; i < l->size(); ++i) {
            const Json* entry = l->at(i);
            GameLoadout g = loadout_of(entry, m.pack);
            if (g.name.empty()) continue;
            // Indexes written before U-784 omitted the ninth field.
            if (!entry->get("parts"))
                for (const auto& line : t.loadouts)
                    if (GameLoadout old; parse_game_loadout(line, old) && old.name == g.name) {
                        g.parts = std::move(old.parts);
                        break;
                    }
            m.loadouts.push_back(std::move(g));
        }
    if (check_files && m.problem.empty()) {  // a file added after the manifest was written would stay hidden: the manifest is old then
        for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string rel = fs::relative(it->path(), dir, ec).generic_string();
            if (rel == "manifest.json" || rel == "pack.txt" || rel.starts_with("README") || rel.starts_with(".") || m.paths.contains(rel)) continue;
            m.problem = std::format("{} is not in the manifest", rel);
            break;
        }
    }
    m.ok = m.problem.empty();
    return m;
}

const PackManifest* pack_manifest(const std::string& dir) {
    static std::mutex mu;
    static std::map<std::string, std::unique_ptr<PackManifest>> cache;
    std::scoped_lock lock(mu);
    // An OwnGames session can reuse a previous session's relative version
    // directory or an edited pack with the same ID. Switch only between sessions.
    static std::uint64_t session=0;
    if (session!=games::active().session) {
        cache.clear();
        session=games::active().session;
    }
    auto [it, fresh] = cache.try_emplace(dir);
    if (fresh) {
        it->second = std::make_unique<PackManifest>(read_pack_manifest(dir));
        if (!it->second->problem.empty())  // (said once: the pack is searched on the disk)
            std::fprintf(stderr, "resource pack %s: the manifest is old (%s): searched on the disk — run tools/pack_index.py %s\n", dir.c_str(),
                         it->second->problem.c_str(), dir.c_str());
    }
    return it->second->ok ? it->second.get() : nullptr;
}

std::vector<std::string> split_pack_list(std::string_view packs) {
    std::vector<std::string> out;
    while (!packs.empty()) {
        const std::size_t c = packs.find(',');
        if (std::string w = trim(packs.substr(0, c)); !w.empty() && w != "default" && std::ranges::find(out, w) == out.end()) out.push_back(std::move(w));
        packs = c == std::string_view::npos ? std::string_view{} : packs.substr(c + 1);
    }
    return out;
}

std::vector<std::string> pack_folders() {
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator("resourcepacks", ec))
        if (e.is_directory()) out.push_back(e.path().filename().string());
    if (games::active().enabled()) {
        for (const auto& id : games::active().inherited_packs)
            if (std::ranges::find(out,id)==out.end()) out.push_back(id);
        for (const auto& entry : fs::directory_iterator(games::home() / "resourcepacks", ec)) {
            const auto id = entry.path().filename().string();
            if (entry.is_directory(ec) && std::ranges::find(out, id) == out.end()) out.push_back(id);
        }
    }
    std::ranges::sort(out);
    return out;
}

std::string default_lobby_packs() {  // [U-768]
    if (const auto& p = games::active(); p.enabled() && !p.version.packs.empty())
        return p.version.packs == "none" ? std::string{} : p.version.packs;
    std::string out;
    for (const std::string& p : pack_folders())
        if (read_pack_txt(games::pack_dir(p)).lobby) out += (out.empty() ? "" : ", ") + p;
    return out;
}

std::string pack_data_text(const std::vector<std::string>& packs, std::string* error) {
    std::string out;
    for (auto p = packs.rbegin(); p != packs.rend(); ++p) {  // the first pack's lines last: it wins
        if (p->empty() || p->find_first_of("/\\") != std::string::npos || *p == "." || *p == "..") continue;
        const fs::path dir = games::pack_dir(*p);
        std::vector<std::string> files;
        if (const PackManifest* m = pack_manifest(dir.string())) files = m->data;
        else {  // (no manifest: the data folder as it is)
            std::error_code ec;
            for (auto it = fs::recursive_directory_iterator(dir / "data", ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                const auto name = it->path().filename().string();
                if (name.starts_with(".") || name == "__pycache__") {
                    it.disable_recursion_pending();
                    continue;
                }
                if (it->is_regular_file(ec) && !name.starts_with("README")) files.push_back(it->path().lexically_relative(dir).generic_string());
            }
            std::ranges::sort(files);
        }
        for (const std::string& f : files) {
            const fs::path path(f);
            if (!f.starts_with("data/") || !safe_pack_path(f) || path.lexically_normal() != path || !path.has_filename()) continue;
            std::string ext = path.extension().string();
            std::ranges::transform(ext, ext.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
            if (ext != ".txt" && ext != ".json") continue;
            const std::string text = read_file(dir / f);
            out += std::format("[version]\n# ---- pack {}: {}\n", *p, f);  // ("[version]": a patch of the file before ends here)
            if (ext != ".json") {
                out += text + "\n";
                continue;
            }
            const JsonPtr j = parse_json(text);
            if (!j) {
                if (error && error->empty()) *error = std::format("pack {}: {} is not readable JSON", *p, f);
                continue;
            }
            auto lines = [&](const Json* l) {  // a list of "key = value" texts, or an object key → value
                if (!l) return;
                if (const auto* o = std::get_if<std::map<std::string, JsonPtr, std::less<>>>(&l->v)) {
                    for (const auto& [k, v] : *o) out += std::format("{} = {}\n", k, json_rule_value(k, *v));
                    return;
                }
                for (std::size_t i = 0; i < l->size(); ++i) out += std::string(l->at(i)->str()) + "\n";
            };
            lines(j->get("lines"));
            if (const Json* ps = j->get("patches"))
                for (std::size_t i = 0; i < ps->size(); ++i) {
                    const Json* pt = ps->at(i);
                    out += std::format("[patch {}]\n", str(pt, "name").empty() ? std::format("{} {}", *p, i + 1) : std::string(str(pt, "name")));
                    if (!str(pt, "desc").empty()) out += std::format("desc = {}\n", str(pt, "desc"));
                    if (const Json* w = pt->get("when"))
                        for (const char* k : {"map", "mode", "systems", "champion"})
                            if (!str(w, k).empty()) out += std::format("when.{} = {}\n", k, str(w, k));
                    lines(pt->get("lines"));
                }
        }
    }
    return out;
}

static std::vector<std::pair<std::string, std::string>> collect_champions(const std::vector<std::string>& packs, std::string_view before_source);

int join_pack_champions(const std::vector<std::string>& packs, int* refused, std::string_view before_source) {  // [U-769]
    int n = 0, bad = 0;
    for (const auto& [file, text] : collect_champions(packs, before_source)) {
        ChampionDef d;
        std::string why = parse_champion_text(text, d);
        if (why.empty() && std::ranges::any_of(champions(), [&](const ChampionDef& c) { return c.name == d.name; })) continue;
        if (why.empty() && register_champion(d, &why) >= 0) ++n;
        else (void)champion_refused(why.empty() || d.name.empty() ? file : std::format("{} ({})", d.name, file), why), ++bad;
    }
    if (refused) *refused = bad;
    return n;
}

std::optional<ChampionDef> pack_base_champion(std::string_view name) {  // [U-769]
    static int depth = 0;  // (a pack file whose own base is another pack file: a few steps at most, never a loop)
    if (depth >= 4) return std::nullopt;
    for (const auto& [file, text] : pack_champion_files(split_pack_list(default_lobby_packs()))) {
        bool named = false;  // (its "name = …" line first: only that file is read in full)
        for (std::size_t at = 0; at < text.size() && !named;) {
            const std::size_t end = std::min(text.find('\n', at), text.size());
            std::string_view line = std::string_view(text).substr(at, end - at);
            if (const std::size_t hash = line.find('#'); hash != std::string_view::npos) line = line.substr(0, hash);
            if (const std::size_t eq = line.find('='); eq != std::string_view::npos && trim(line.substr(0, eq)) == "name") named = trim(line.substr(eq + 1)) == name;
            at = end + 1;
        }
        if (!named) continue;
        ChampionDef d;
        ++depth;
        const std::string why = parse_champion_text(text, d);
        --depth;
        if (why.empty()) return d;
    }
    return std::nullopt;
}

std::vector<std::pair<std::string, std::string>> pack_champion_files(const std::vector<std::string>& packs) {  // [U-719]
    return collect_champions(packs, {});
}

static std::vector<std::pair<std::string, std::string>> collect_champions(const std::vector<std::string>& packs, std::string_view before_source) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const std::string& p : packs) {
        if (p.find_first_of("/\\") != std::string::npos || p.find("..") != std::string::npos) continue;  // (a folder of resourcepacks/ only)
        const fs::path dir = games::pack_dir(p);
        std::vector<std::string> files;
        if (const PackManifest* m = pack_manifest(dir.string())) {
            for (const std::string& f : m->paths)
                if (f.starts_with("champions_data/") && f.ends_with(".champ") && f.find('/', 15) == std::string::npos) files.push_back(f.substr(15));
        } else {  // (no manifest: the folder as it is)
            std::error_code ec;
            for (const auto& e : fs::directory_iterator(dir / "champions_data", ec))
                if (e.is_regular_file() && e.path().extension() == ".champ") files.push_back(e.path().filename().string());
        }
        std::ranges::sort(files);
        for (const std::string& f : files) {
            const auto path = dir / "champions_data" / f;
            std::error_code ec;
            if (!before_source.empty() && fs::equivalent(path, before_source, ec)) return out;
            std::string name = p + "-" + f;  // (the file name the players save it under: letters, digits, _ - . only)
            std::ranges::replace_if(name, [](char c) { return !(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.'); }, '_');
            out.push_back({std::move(name), expand_saved_skills(read_file(path))});  // ([U-734] its saved skills written out)
        }
    }
    return out;
}

std::vector<GameLoadout> pack_game_loadouts() {
    std::vector<GameLoadout> out;
    for (const std::string& p : pack_folders()) {
        const std::string dir = games::pack_dir(p).string();
        if (const PackManifest* m = pack_manifest(dir); m && !m->loadouts.empty()) {
            out.insert(out.end(), m->loadouts.begin(), m->loadouts.end());
            continue;
        }
        for (const std::string& l : read_pack_txt(dir).loadouts)  // (no manifest: pack.txt's own lines)
            if (GameLoadout g; parse_game_loadout(l, g)) {
                g.own = false;
                if (g.packs.empty()) g.packs = p;
                out.push_back(std::move(g));
            }
    }
    return out;
}

std::vector<std::string> variant_order(std::string_view id) {
    struct Cache {
        unsigned gen = 0;
        const MapDef* map = nullptr;
        std::vector<std::pair<std::string, std::vector<std::string>>> keys;
    };
    static Cache c;
    if (c.gen != rules_gen() || c.map != &cur_map()) {
        c.gen = rules_gen(), c.map = &cur_map(), c.keys.clear();
        for (const auto& [k, v] : cur_rules().variants) {
            std::vector<std::string> order;
            for (std::string_view s = v; !s.empty();) {
                const std::size_t cm = s.find(',');
                if (std::string w = trim(s.substr(0, cm)); !w.empty()) order.push_back(std::move(w));
                s = cm == std::string_view::npos ? std::string_view{} : s.substr(cm + 1);
            }
            c.keys.push_back({k, std::move(order)});
        }
    }
    if (c.keys.empty()) return {};
    for (const auto& [k, o] : c.keys)  // the whole id first, then the file's name alone
        if (k == id) return o;
    const std::string_view stem = id.substr(id.rfind('/') == std::string_view::npos ? 0 : id.rfind('/') + 1);
    for (const auto& [k, o] : c.keys)
        if (k == stem) return o;
    return {};
}

}  // namespace em
