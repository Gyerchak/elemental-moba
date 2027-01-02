// Resource packs. See resources.hpp.
#include "client/resources.hpp"
#include "client/champion_audio.hpp"
#include "client/locale.hpp"
#include "game/match/maps.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unordered_set>

#include "game/content.hpp"
#include "game/versions.hpp"
#include "game/own_games.hpp"
#include "game/packs.hpp"  // [U-698] manifests, variants
#include "game/match/game_rules.hpp"

namespace em {

namespace fs = std::filesystem;

Resources::~Resources() { release_images(); }

void Resources::release_images() {
    for (auto& [path, f] : decoding_)  // [U-721] (pictures still being decoded)
        if (SDL_Surface* s = f.get()) SDL_DestroySurface(s);
    for (auto& [k, t] : textures_)
        if (t) SDL_DestroyTexture(t);
    decoding_.clear();
    textures_.clear();
    network_images_.clear();
}

// Only the installed converter runs. A game supplies data and a working directory,
// never an executable or script. Empty installations need no interpreter.
static std::vector<std::string> import_skins(const std::vector<std::string>& packs) {
    std::error_code ec;
    fs::create_directory("custom_skins", ec);
    const auto populated = [&](const fs::path& dir) {
        return !fs::is_symlink(dir, ec) && fs::is_directory(dir, ec) && !fs::is_empty(dir, ec) && !ec;
    };
    if (!populated("custom_skins") && !populated(games::home() / "custom_skins")) return {};
    const auto script = (games::home() / "tools/import_skins.py").string();
    if (!fs::is_regular_file(script, ec)) {
        SDL_Log("custom_skins: missing %s", script.c_str());
        return {};
    }
    std::string ids;
    for (const auto& champ : champions()) ids += Resources::slug(champ.name) + ",";
    const auto home = games::home().string();
    // Resolve only absolute PATH entries so Windows never tries python.exe
    // in the currently selected game directory.
#ifdef _WIN32
    constexpr char separator = ';';
    constexpr auto interpreter = "python.exe";
#else
    constexpr char separator = ':';
    constexpr auto interpreter = "python3";
#endif
    std::string python;
    if (const char* path = SDL_getenv("PATH")) {
        std::string_view dirs(path);
        while (!dirs.empty()) {
            const auto end = dirs.find(separator);
            const fs::path candidate = fs::path(dirs.substr(0, end)) / interpreter;
            if (candidate.is_absolute() && fs::is_regular_file(candidate, ec)) {
                python = candidate.string();
                break;
            }
            if (end == dirs.npos) break;
            dirs.remove_prefix(end + 1);
        }
    }
    if (python.empty()) {
        SDL_Log("custom_skins: Python 3 unavailable on PATH");
        return {};
    }
    std::vector<const char*> args{python.c_str(), "-I", script.c_str(), home.c_str(), ids.c_str()};
    for (const auto& p : packs) args.push_back(p.c_str());
    args.push_back(nullptr);
    SDL_Process* child = SDL_CreateProcess(args.data(), false);
    if (!child) {
        SDL_Log("custom_skins: Python 3 unavailable (%s)", SDL_GetError());
        return {};
    }
    int status = -1;
    const auto start = SDL_GetTicks();
    while (!SDL_WaitProcess(child, false, &status)) {
        if (SDL_GetTicks() - start > 45000) {
            SDL_KillProcess(child, true);
            SDL_Log("custom_skins: import timed out");
            break;
        }
        SDL_PumpEvents();
        SDL_Delay(10);
    }
    SDL_DestroyProcess(child);
    std::vector<std::string> out;
    if (status != 0) {
        SDL_Log("custom_skins: converter failed, see .skin_cache/report.txt");
        return out;
    }
    const fs::path cache = ".skin_cache";
    if (fs::is_symlink(cache, ec) || fs::is_symlink(cache / "index.txt", ec) ||
        fs::file_size(cache / "index.txt", ec) > 8192) return {};
    std::ifstream index(cache / "index.txt");
    for (std::string key; std::getline(index, key);)
        if (key.size() == 64 && key.find_first_not_of("0123456789abcdef") == key.npos &&
            !fs::is_symlink(cache / key, ec) && fs::is_directory(cache / key, ec))
            out.push_back((cache / key).string());
    return out;
}

void Resources::init(SDL_Renderer* r, std::string packs) {
    r_ = r;
    order_ = split_packs(packs);
    // A game can split its assets across more packs after a player has
    // saved the old defaults. Only upgrade that exact order, in memory.
    // Keep explicit overrides, custom orders and unrelated games intact.
    if (const auto& game = games::active(); game.enabled() && !order_.empty() &&
        !game.version.packs.empty() && game.version.packs != "none") {
        constexpr auto legacy = "legacy-packs.txt";
        std::error_code ec;
        if (fs::is_regular_file(fs::symlink_status(legacy, ec)) && fs::file_size(legacy, ec) <= 4096) {
            std::ifstream in(legacy);
            std::string line;
            if (std::getline(in, line)) {
                if (line.ends_with('\r')) line.pop_back();
                if (order_ == split_packs(line)) order_ = split_packs(game.version.packs);
            }
        }
    }
    bank_.reset();
    refresh_packs_ = 0;
    imported_.clear();
    found_dirs_.clear();
    imported_ = import_skins(search_dirs());
    found_dirs_.clear();
}

void Resources::set_lobby_packs(const std::string& packs) {  // [U-698]
    if (packs == lobby_text_) return;
    lobby_text_ = packs;
    lobby_ = split_packs(packs);
    found_dirs_.clear();
}

std::vector<std::pair<std::string, std::string>> Resources::sources() const {  // [U-698]
    std::map<std::string, std::string> first;
    for (const std::string& d : search_dirs()) {
        if (const PackManifest* m = pack_manifest(d)) {
            for (const std::string& p : m->paths) first.try_emplace(p, d);
            continue;
        }
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(d, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
            if (it->is_regular_file(ec))
                if (const std::string rel = fs::relative(it->path(), d, ec).generic_string(); rel != "manifest.json" && rel != "pack.txt" && !rel.starts_with("README"))
                    first.try_emplace(rel, d);
    }
    return {first.begin(), first.end()};
}

std::vector<std::string> Resources::split_packs(const std::string& packs) {
    std::vector<std::string> out;
    std::string w;
    for (char c : packs + ",") {
        if (c == ',') {
            while (!w.empty() && w.back() == ' ') w.pop_back();
            if (!w.empty() && w != "default" && std::ranges::find(out, w) == out.end()) out.push_back(w);
            w.clear();
        } else if (!(c == ' ' && w.empty())) {
            w += c;
        }
    }
    return out;
}

// [U-478] where files are searched, strongest first: my packs in my order → [U-698] the lobby's packs → the game version's own pack
// (versions/<name>/pack) → the pack the version links → the map's pack [U-420] → default
const std::vector<std::string>& Resources::search_dirs() const {
    // [U-778] Version and map changes bump rules_gen. Reuse the whole search
    // order between changes, including the version pack directory check.
    const auto now = SDL_GetTicks();
    const unsigned gen = rules_gen();
    if (!found_dirs_.empty() && gen == found_gen_ && now - found_ms_ <= 5'000) return found_dirs_;

    found_ms_ = now;
    found_gen_ = gen;
    found_.clear();
    images_.clear();
    resolved_sounds_.clear();
    skins_.clear();
    aliases_loaded_ = false;
    aliases_.clear();
    auto& d = found_dirs_;
    d.clear();
    for (const std::string& p : order_) d.push_back(games::pack_dir(p).string());
    d.insert(d.end(), imported_.begin(), imported_.end());
    for (const std::string& p : lobby_)  // [U-698] the lobby's packs (the ones I have), after mine
        if (std::ranges::find(order_, p) == order_.end()) d.push_back(games::pack_dir(p).string());
    for (const std::string& v : version_pack_dirs()) d.push_back(v);
    if (!version_linked_pack().empty()) d.push_back(games::pack_dir(version_linked_pack()).string());
    d.push_back(games::pack_dir(cur_map().pack).string());
    d.push_back(games::pack_dir("default").string());
    pack_key_.clear();
    for (const auto& dir : d) pack_key_.append(dir).push_back(';');
    return d;
}

std::string Resources::pack() const {
    (void)search_dirs();
    return pack_key_;
}

std::string Resources::champion_id(int champ) {
    if (champ < 0 || champ >= int(champions().size())) return "unknown";
    return slug(champions()[std::size_t(champ)].name);
}

std::string Resources::skin_label(std::string_view sk, int champion) {
    if (sk.empty()) return loc::tr("Base");
    // A numeric skin folder is meaningful only within its champion's pack.
    if (champion >= 0 && games::active().enabled()) {
        const auto key = "skin." + champion_id(champion) + "." + std::string(sk);
        const auto& label = loc::tr(key);
        if (label != key) return label;
    }
    // [fanmodels] a skin folder's name as words: "dragon_of_the_west" → "Dragon of the West"
    std::string nice;
    bool start = true;
    for (std::size_t i = 0; i < sk.size(); ++i) {
        const char ch = sk[i] == '_' || sk[i] == '-' ? ' ' : sk[i];
        if (ch == ' ') { nice += ' ', start = true; continue; }
        const std::size_t end = sk.find_first_of("_-", i);
        const std::string_view word = std::string_view(sk).substr(i, (end == std::string::npos ? sk.size() : end) - i);
        const bool small = !nice.empty() && (word == "of" || word == "the" || word == "and" || word == "in" || word == "a");
        nice += start && !small && ch >= 'a' && ch <= 'z' ? char(ch - 'a' + 'A') : ch;
        start = false;
    }
    return loc::tr(nice);
}

// [U-779] Search metadata belongs to the pack. It never grants access to
// a missing, banned or disabled champion, and does not change roster IDs.
bool Resources::matches_champion(int champ, std::string_view query) const {
    if (champ < 0 || champ >= int(champions().size())) return false;
    if (query.empty()) return true;
    const auto& c = champions()[std::size_t(champ)];
    const auto match = [&](std::string_view text) {
        return !text.empty() && (loc::fold(text).contains(query) || loc::fold(loc::tr(text)).contains(query));
    };
    if (match(c.name) || match(role_name(c.role)) || match(element_name(c.element))) return true;
    const auto& dirs = search_dirs();
    if (!aliases_loaded_) {
        aliases_loaded_ = true;
        for (const auto& dir : dirs) {
            if (!in_pack(dir, "champions/search.txt")) continue;
            std::ifstream in(fs::path(dir) / "champions/search.txt");
            for (std::string row; std::getline(in, row);) {
                const auto eq = row.find('=');
                if (row.empty() || row.front() == '#' || eq == std::string::npos) continue;
                auto id = row.substr(0, eq);
                id.erase(0, id.find_first_not_of(" \t"));
                id.erase(id.find_last_not_of(" \t") + 1);
                if (!id.empty()) aliases_.try_emplace(std::move(id), loc::fold(row.substr(eq + 1)));
            }
        }
    }
    const auto alias = aliases_.find(champion_id(champ));
    if (alias != aliases_.end() && alias->second.contains(query)) return true;
    // A player may remember the name of a move instead of its owner.
    for (const auto* skill : {&c.p, &c.w, &c.e, &c.r, &c.t, &c.y})
        if (match(skill->name)) return true;
    return false;
}

// [U-698] is this file in this pack folder? Its manifest knows (no disk search); a folder without one (or with an old one) is searched
bool Resources::in_pack(const std::string& dir, const std::string& relative) {
    if (!safe_pack_path(relative)) return false;
    if (dir.starts_with(".skin_cache")) {
        if (!relative.starts_with("models3d/") && !relative.starts_with("champions/")) return false;
        if (!relative.contains("__") && !relative.contains("/skins/")) return false;
    }
    if (const PackManifest* m = pack_manifest(dir)) return m->paths.contains(relative);
    std::error_code ec;
    return fs::exists(fs::path(dir) / relative, ec);
}

// [U-698] the names to try for a file: its variants in the order the levels ask for (variant.<id>: version, mode, rules, a patch), then
// the file itself
std::vector<std::string> Resources::variant_names(const std::string& relative) {
    const std::size_t dot = relative.rfind('.'), slash = relative.rfind('/');
    const bool has_ext = dot != std::string::npos && (slash == std::string::npos || dot > slash);
    const std::string stem = has_ext ? relative.substr(0, dot) : relative, ext = has_ext ? relative.substr(dot) : std::string();
    std::vector<std::string> names;
    for (const std::string& v : variant_order(stem)) names.push_back(v == "base" ? relative : stem + "_" + v + ext);
    if (std::ranges::find(names, relative) == names.end()) names.push_back(relative);
    return names;
}

const std::string& Resources::find(const std::string& relative) const {
    const auto& dirs = search_dirs();
    auto [it, fresh] = found_.try_emplace(relative);
    std::string& out = it->second;
    if (!fresh) return out;
    for (const std::string& name : variant_names(relative))  // [U-698] a variant first, when the levels ask for one
        for (const std::string& p : dirs)  // [U-478] the first pack that has the file wins
            if (in_pack(p, name)) return out = (fs::path(p) / name).string();
    return out;
}

std::string Resources::model_file(const std::string& id, bool far_mesh) const {
    std::string near_path = file("models3d/" + id + ".glb");
    if (near_path.empty()) near_path = file("champions/" + id.substr(0, id.find("__")) + "/" + id + ".glb");
    if (!far_mesh || near_path.empty()) return near_path;

    // [U-781] Resolving the two names independently could change the outfit
    // to the next pack's default while zooming out. Only accept siblings.
    const fs::path selected(near_path);
    const auto stem = selected.stem().string();
    const auto sibling = [&](const std::string& name) {
        std::error_code ec;
        const auto path = selected.parent_path() / (name + ".glb");
        return fs::is_regular_file(path, ec) ? path.string() : std::string{};
    };
    auto lod = sibling(stem + "_lod");
    // Older packs use the level variant suffix after "_lod".
    if (lod.empty() && stem.starts_with(id + "_")) lod = sibling(id + "_lod" + stem.substr(id.size()));
    return lod;
}

std::vector<std::string> Resources::packs() const {
    // [U-778] Settings and setup ask every frame, even when idle.
    const auto now = SDL_GetTicks();
    if (now < refresh_packs_) return installed_;
    refresh_packs_ = now + 1'000;
    auto& out = installed_;
    out.clear();
    for (auto id : pack_folders()) {
        if (!id.starts_with("map_") && !id.starts_with("_")) out.push_back(std::move(id));  // [U-420]
    }
    std::ranges::sort(out);
    return out;
}

std::vector<std::string> Resources::skins_of(int champ) const {
    const auto& dirs = search_dirs();
    const std::string id = champion_id(champ);
    auto [entry, fresh] = skins_.try_emplace(id);
    auto& out = entry->second;
    if (!fresh) return out;

    const std::string glb = id + "__";
    for (const std::string& p : dirs) {
        const auto dir = fs::path(p) / "champions" / id;
        std::error_code ec;
        for (fs::directory_iterator it(dir / "skins", ec); !ec && it != fs::directory_iterator(); it.increment(ec))
            if (it->is_directory(ec)) out.push_back(it->path().filename().string());
        // [U-667] a skin that is only a 3D model: models3d/<champion>__<skin>.glb, or the champion's own folder
        for (const fs::path& d : {fs::path(p) / "models3d", dir})
            for (fs::directory_iterator it(d, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
                const auto n = it->path().filename().string();
                if (!n.starts_with(glb) || !n.ends_with(".glb") || n.size() <= glb.size() + 4) continue;
                // [U-778] The matching far model of a skin is not a second skin.
                if (n.ends_with("_lod.glb") && fs::is_regular_file(d / (n.substr(0, n.size() - 8) + ".glb"), ec)) continue;
                out.push_back(n.substr(glb.size(), n.size() - glb.size() - 4));
            }
    }
    std::ranges::sort(out);
    out.erase(std::ranges::unique(out).begin(), out.end());
    return out;
}

SDL_Texture* Resources::load_texture(const std::string& path) {
    if (path.empty()) return nullptr;
    if (auto it = textures_.find(path); it != textures_.end()) return it->second;
    const auto decode = [](const std::string& p) { return p.ends_with(".png") ? SDL_LoadPNG(p.c_str()) : SDL_LoadBMP(p.c_str()); };  // [U-257] PNG or BMP
    SDL_Surface* s = nullptr;
    if (auto d = decoding_.find(path); d != decoding_.end()) {  // [U-721] on its way: taken when ready (at once when not async any more)
        if (async_ && (budget_ == 0 || d->second.wait_for(std::chrono::seconds(0)) != std::future_status::ready)) return nullptr;
        if (async_ && budget_ > 0) --budget_;  // (a few made into textures a frame)
        s = d->second.get();
        decoding_.erase(d);
    } else if (async_) {
        decoding_.emplace(path, std::async(std::launch::async, decode, path));
        return nullptr;
    } else {
        if (budget_ == 0) return nullptr;  // [U-636] (read in a later frame)
        if (budget_ > 0) --budget_;
        s = decode(path);
    }
    SDL_Texture* t = nullptr;
    if (s) {
        t = SDL_CreateTextureFromSurface(r_, s);
        SDL_DestroySurface(s);
        if (t) SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    }
    textures_[path] = t;  // remember failures too (no retry every frame)
    return t;
}

// [U-257] an image may be .png (preferred, smaller) or .bmp — whatever the name asks for, both are tried
const std::string& Resources::find_image(std::string_view stem) const {
    if (stem.ends_with(".bmp") || stem.ends_with(".png")) stem.remove_suffix(4);
    const auto& dirs = search_dirs();
    if (const auto it = images_.find(stem); it != images_.end()) return it->second;
    std::string& out = images_[std::string(stem)];
    for (const std::string& name : variant_names(std::string(stem))) {  // [U-698] variants (an image's id has no extension here)
        const auto png = name + ".png", bmp = name + ".bmp";
        for (const std::string& p : dirs) {  // [U-420][U-478] in pack order
            if (in_pack(p, png)) return out = (fs::path(p) / png).string();
            if (in_pack(p, bmp)) return out = (fs::path(p) / bmp).string();
        }
    }
    return out;
}

SDL_Texture* Resources::texture(const std::string& relative) { return load_texture(find_image(relative)); }

std::string Resources::slug(std::string_view name) {
    std::string id;
    id.reserve(name.size());
    for (char c : name) {
        if (c == '\'') continue;
        id += c == ' ' || c == '-' ? '_' : char(std::tolower(static_cast<unsigned char>(c)));
    }
    return id;
}
SDL_Texture* Resources::skill_icon(const SkillDef& skill) {
    // Spell labels can share a name with a champion ability (e.g. Stone Skin).
    const char* folder = skill.summoner ? "icons/summoners/" : "icons/skills/";
    return texture(folder + slug(skill.name) + ".png");
}
SDL_Texture* Resources::item_icon(std::string_view item_name) { return texture("icons/items/" + slug(item_name) + ".png"); }

// [U-775] A draft made from a starting kit can reuse its art even before its
// creator has made replacement pictures. Resolve only the active roster.
static SDL_Texture* portrait(Resources& res, int champ, const std::string& skin, const char* file) {
    const auto roster = champions();
    for (std::size_t steps = 0; steps < roster.size() && champ >= 0 && std::size_t(champ) < roster.size(); ++steps) {
        const auto base = "champions/" + Resources::champion_id(champ) + "/";
        if (steps == 0 && !skin.empty())
            if (SDL_Texture* t = res.texture(base + "skins/" + skin + "/" + file)) return t;
        if (SDL_Texture* t = res.texture(base + "base/" + file)) return t;
        const auto parent = roster[std::size_t(champ)].based_on;
        if (parent.empty()) break;
        const auto it = std::ranges::find(roster, parent, &ChampionDef::name);
        if (it == roster.end()) break;
        champ = int(it - roster.begin());
    }
    return nullptr;
}

SDL_Texture* Resources::champion_icon(int champ, const std::string& skin) { return portrait(*this, champ, skin, "icon.bmp"); }
SDL_Texture* Resources::champion_splash(int champ, const std::string& skin) { return portrait(*this, champ, skin, "splash.bmp"); }

SDL_Texture* Resources::texture_from_bmp(std::uint32_t key, const std::vector<std::uint8_t>& bytes) {
    // Unit IDs are reused, and an edit can change one pixel without
    // changing the BMP length. Retain one exact image per key.
    if (bytes.empty()) return nullptr;
    auto& image = network_images_[key];
    if (image.bytes == bytes) return image.texture.get();
    image.bytes = bytes;
    SDL_Texture* t = nullptr;
    const bool png = bytes.size() > 4 && bytes[0] == 0x89 && bytes[1] == 'P' && bytes[2] == 'N' && bytes[3] == 'G';
    if (SDL_IOStream* io = SDL_IOFromConstMem(bytes.data(), bytes.size()))
        if (SDL_Surface* s = png ? SDL_LoadPNG_IO(io, true) : SDL_LoadBMP_IO(io, true)) {
            t = SDL_CreateTextureFromSurface(r_, s);
            SDL_DestroySurface(s);
        }
    image.texture.reset(t);
    return t;
}

std::vector<std::uint8_t> Resources::skin_upload(int champ, const std::string& skin) const {
    if (skin.empty()) return {};
    const std::string f = find_image("champions/" + champion_id(champ) + "/skins/" + skin + "/splash.bmp");
    if (f.empty()) return {};
    // [fin-ui][U-98] the server takes a small BMP only, but packs keep their skin pictures as PNG (the default pack has no splash.bmp):
    // read the picture, shrink it to 256 px wide at most and save it as a BMP in memory. The same call on both sides gives the same bytes
    // (GameView::skin3d finds which of my skins a received picture is by comparing them).
    SDL_Surface* s = f.ends_with(".png") ? SDL_LoadPNG(f.c_str()) : SDL_LoadBMP(f.c_str());
    if (!s) return {};
    if (s->w > 256 || s->h > 480) {
        // Leave room for the BMP header even with a tall RGBA portrait.
        const double scale = std::min(256.0 / s->w, 480.0 / s->h);
        SDL_Surface* scaled = SDL_ScaleSurface(s, std::max(1, int(scale * s->w)), std::max(1, int(scale * s->h)), SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(s);
        if (!scaled) return {};
        s = scaled;
    }
    std::vector<std::uint8_t> b;
    if (SDL_IOStream* io = SDL_IOFromDynamicMem()) {
        if (SDL_SaveBMP_IO(s, io, false)) {
            const Sint64 n = SDL_GetIOSize(io);
            if (n > 0 && n <= 512 * 1024) {
                b.resize(std::size_t(n));
                SDL_SeekIO(io, 0, SDL_IO_SEEK_SET);
                SDL_ReadIO(io, b.data(), b.size());
            }
        }
        SDL_CloseIO(io);
    }
    SDL_DestroySurface(s);
    return b;
}

// [U-784] Resolve the variant first, then the pack, then the encoding. Cache
// misses as well as hits until the rules or the pack search order change.
const Sound* Resources::pack_sound(const std::string& stem) {
    const auto& dirs = search_dirs();
    auto [it, fresh] = resolved_sounds_.try_emplace(stem, nullptr);
    if (!fresh) return it->second;
    for (const auto& wav : variant_names(stem + ".wav")) {
        const auto ogg = wav.substr(0, wav.size() - 4) + ".ogg";
        for (const auto& dir : dirs)
            for (const auto* name : {&wav, &ogg})
                if (in_pack(dir, *name))
                    if (const auto* s = load_sound((fs::path(dir) / *name).string())) return it->second = s;
    }
    return nullptr;
}

const Sound* Resources::load_sound(const std::string& path) {
    if (path.empty()) return nullptr;
    if (auto it = sounds_.find(path); it != sounds_.end()) return it->second.get();
    return sounds_.emplace(path, decode_sound(path)).first->second.get();
}

std::unique_ptr<Sound> Resources::decode_sound(const std::string& path) {
    if (path.ends_with(".ogg")) return load_vorbis(path);
    std::unique_ptr<Sound> snd;
    SDL_AudioSpec spec{};
    Uint8* buf = nullptr;
    Uint32 len = 0;
    if (SDL_LoadWAV(path.c_str(), &spec, &buf, &len)) {
        const int channels = spec.channels > 1 ? 2 : 1;
        const SDL_AudioSpec want{SDL_AUDIO_S16, channels, 44'100};
        Uint8* out = nullptr;
        int out_len = 0;
        // The large looping beds are already in the mixer's format.
        // Avoid allocating and copying a second full song during conversion.
        const bool native = spec.channels == channels && spec.format == want.format && spec.freq == want.freq;
        if (native || SDL_ConvertAudioSamples(&spec, buf, int(len), &want, &out, &out_len)) {
            snd = std::make_unique<Sound>();
            snd->channels = channels;
            const auto* pcm = reinterpret_cast<const std::int16_t*>(native ? buf : out);
            snd->samples.assign(pcm, pcm + (native ? len : Uint32(out_len)) / sizeof(*pcm));
            SDL_free(out);
        }
        SDL_free(buf);
    }
    return snd;
}

namespace {
using namespace champion_audio;

// Canonicalize on use, never while indexing thousands of takes. Do not let a
// pack redirect either its index or an individual recording outside its root.
fs::path local_file(const fs::path& root, View relative, std::uintmax_t limit) {
    std::error_code ec;
    const auto file = fs::canonical(root / relative, ec);
    if (ec) return {};
    const auto rel = file.lexically_relative(root);
    if (rel.empty() || *rel.begin() == ".." || !fs::is_regular_file(file, ec) ||
        fs::file_size(file, ec) > limit || ec) return {};
    return file;
}

std::string cue_key(View id, View skin, View event, View channel) {
    return std::string(id).append("\t").append(skin.empty() ? "-" : skin).append("\t").append(event).append("\t").append(channel);
}
} // namespace

struct Resources::ChampionBank {
    struct Take { std::size_t root; std::string relative; };
    struct Group { std::vector<Take> takes; Rotation rotation; };
    std::string order;
    std::vector<fs::path> roots;
    std::vector<std::unordered_map<std::string, Group>> packs;
    std::unordered_map<std::string, std::shared_ptr<const Sound>> clips;
    std::size_t bytes = 0;
    std::unordered_set<std::string> lazy;

    void index(const std::string& dir) {
        std::error_code ec;
        const auto pack = fs::canonical(dir, ec);
        if (ec) return;
        const auto file = local_file(pack, "champion_audio.tsv", 32 * 1024 * 1024);
        if (file.empty()) return;
        std::ifstream input(file);
        if (!input) return;
        const auto base = roots.size();
        roots.push_back(pack / "sounds");
        auto game = fs::current_path(ec);
        const auto& profile=games::active();
        if (!profile.pack_source.empty() && pack.parent_path()==profile.pack_source / "resourcepacks" &&
            std::ranges::find(profile.inherited_packs,pack.filename().string())!=profile.inherited_packs.end())
            game=profile.pack_source;
        const auto rel = pack.lexically_relative(game);
        const bool local = !ec && !rel.empty() && *rel.begin() != ".." && games::active().enabled();
        roots.push_back(game / "library/audio");
        auto& table = packs.emplace_back();
        std::string line;
        for (int n = 0; n < 100'000 && std::getline(input, line); ++n) {
            const auto row = parse(line);
            if (!row) continue;
            const bool library = row.path.starts_with("library/audio/");
            if (library && !local) continue;
            if (!library) lazy.emplace(row.path);
            table[cue_key(row.champion, row.skin, row.event, row.channel)].takes.push_back(
                {base + library, std::string(row.path.substr(library ? 14 : 7))});
        }
        if (table.empty()) packs.pop_back();
    }

    std::shared_ptr<const Sound> resolve(Group& group) {
        // Remove failed candidates to avoid retrying broken packs each frame.
        while (!group.takes.empty()) {
            const auto index = group.rotation.next(group.takes.size());
            const auto& take = group.takes[index];
            const auto& root = roots[take.root];
            const auto key = (root / take.relative).string();
            if (auto it = clips.find(key); it != clips.end()) {
                return it->second;
            }
            const auto path = local_file(root, take.relative, 8 * 1024 * 1024);
            if (!path.empty()) {
                auto sound = decode_sound(path.string());
                if (sound && sound->frames() && sound->frames() <= 30 * 44'100) {
                    const auto cost = sound->samples.capacity() * sizeof(std::int16_t);
                    // Active mixer voices keep their clips alive across cache turnover.
                    if (bytes + cost > 64 * 1024 * 1024 || clips.size() >= 512) clips.clear(), bytes = 0;
                    bytes += cost;
                    return clips.emplace(key, std::move(sound)).first->second;
                }
            }
            group.takes.erase(group.takes.begin() + std::ptrdiff_t(index));
            group.rotation.cursor = index;
        }
        return {};
    }
};

bool Resources::champion_audio_enabled() {
    const auto& dirs = search_dirs();
    if (!bank_ || bank_->order != pack_key_) {
        bank_ = std::make_shared<ChampionBank>();
        bank_->order = pack_key_;
        for (const auto& dir : dirs) bank_->index(dir);
    }
    return !bank_->packs.empty();
}

Resources::ChampionTake Resources::champion_sound(int champion, View skin, View event, View channel, bool audible) {
    if (!champion_audio_enabled()) return {};
    const auto id = champion_id(champion);
    for (auto& table : bank_->packs) {
        ChampionTake take;
        take.mapped = lookup(skin, event, [&](View look, View key) {
            auto it = table.find(cue_key(id, look, key, channel));
            if (it == table.end() || it->second.takes.empty()) return false;
            if (!audible) return true;
            take.clip = bank_->resolve(it->second);
            return bool(take.clip);
        });
        if (take.mapped) return take;
    }
    return {};
}

// [U-414] a WAV received over the network (another player's own emote)
const Sound* Resources::sound_from_wav(std::uint32_t key, const std::vector<std::uint8_t>& bytes) {
    if (bytes.empty()) return nullptr;
    // (by the bytes too: unit ids start again every match and skins are mostly the same size — the next match showed the
    //  last match's picture of that id. A sample of ~4 000 bytes keeps it cheap: it runs every frame.)
    std::uint64_t h = 1469598103934665603ull;
    for (std::size_t i = 0, step = std::max<std::size_t>(1, bytes.size() / 4'096); i < bytes.size(); i += step) h = (h ^ bytes[i]) * 1099511628211ull;
    const std::string id = "net:" + std::to_string(key) + ":" + std::to_string(bytes.size()) + ":" + std::to_string(h);
    if (auto it = sounds_.find(id); it != sounds_.end()) return it->second.get();
    std::unique_ptr<Sound> snd;
    SDL_AudioSpec spec{};
    Uint8* buf = nullptr;
    Uint32 len = 0;
    if (SDL_IOStream* io = SDL_IOFromConstMem(bytes.data(), bytes.size()); io && SDL_LoadWAV_IO(io, true, &spec, &buf, &len)) {
        const SDL_AudioSpec want{SDL_AUDIO_S16, 1, 44'100};
        Uint8* out = nullptr;
        int out_len = 0;
        if (SDL_ConvertAudioSamples(&spec, buf, int(len), &want, &out, &out_len)) {
            snd = std::make_unique<Sound>();
            const auto* pcm = reinterpret_cast<const std::int16_t*>(out);
            snd->samples.assign(pcm, pcm + std::min(out_len / 2, 44'100 * 4));  // ≤ 4 s
            SDL_free(out);
        }
        SDL_free(buf);
    }
    const Sound* p = snd.get();
    sounds_[id] = std::move(snd);
    return p;
}

int Resources::preload_sounds(const std::vector<std::string>& champions) {  // [U-721]
    std::vector<std::string> rel{"music/match", "music/victory", "music/defeat"};
    const bool indexed = champion_audio_enabled();
    const auto take = [&](const std::string& r) {
        if (indexed && bank_->lazy.contains(r)) return;
        if (!r.starts_with("sounds/") || !(r.ends_with(".wav") || r.ends_with(".ogg"))) return;
        if (r.starts_with("sounds/champions/") && std::ranges::find(champions, r.substr(17, r.find('/', 17) - 17)) == champions.end()) return;
        rel.push_back(r.substr(0, r.size() - 4));
    };
    for (const std::string& d : search_dirs()) {
        if (const PackManifest* m = pack_manifest(d)) {
            for (const std::string& p : m->paths) take(p);
            continue;
        }
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(fs::path(d) / "sounds", ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
            if (it->is_regular_file(ec)) take(fs::relative(it->path(), d, ec).generic_string());
    }
    std::ranges::sort(rel);
    rel.erase(std::ranges::unique(rel).begin(), rel.end());
    to_preload_ = std::move(rel);
    return int(to_preload_.size());
}
int Resources::preload_sounds_step(double ms) {
    const Uint64 t0 = SDL_GetTicksNS();
    while (!to_preload_.empty() && double(SDL_GetTicksNS() - t0) / 1e6 < ms) {
        (void)pack_sound(to_preload_.back());
        to_preload_.pop_back();
    }
    return int(to_preload_.size());
}

const Sound* Resources::sound(const std::string& name) { return pack_sound("sounds/" + name); }
const Sound* Resources::music(const std::string& name) { return pack_sound("music/" + name); }

}  // namespace em
