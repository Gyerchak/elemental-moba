#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_set>
#include <unordered_map>
#include <vector>

namespace em::games {
namespace fs = std::filesystem;
struct Version {
    std::string id, name, description, map = "elemental_world", preset = "normal", packs;
    int systems = 0;
    int features = -1;
    std::string parts;
    std::string season = "1", patch, base;
    std::vector<fs::path> layers;  // resolved version directories, oldest first
};
struct Game {
    std::string id, name, description, default_version;
    std::vector<Version> versions;
    bool editions = false;
    bool summoner_df = false;
};
enum class Route { Menu, Practice, Host, Server, Join, Hollow };
struct Launch {
    std::string game, version;
    Route route = Route::Menu;
};
// Display metadata only. The registered kit ID continues to select all assets.
enum class BodySource { Base, Earlier, Shared, Fallback, Unconfirmed, Adapted };
struct Edition {
    std::string family;
    BodySource body = BodySource::Unconfirmed;
};
struct Profile {
    Game game;
    Version version;
    // One installed source, with the selected version's explicitly shared packs only.
    fs::path pack_source;
    std::vector<std::string> inherited_packs;
    std::uint64_t session = 0;  // Local cache lifetime only, independent of the network fingerprint.
    std::unordered_set<std::string> old;
    std::unordered_map<std::string, Edition> editions;
    [[nodiscard]] const Edition* edition(const std::string& id) const {
        const auto it=editions.find(id);
        return it==editions.end() ? nullptr : &it->second;
    }
    std::string fingerprint;
    bool enabled() const { return !game.id.empty(); }
};

// A game folder has its own versions, authoring directories, packs, replays and preferences.
// Switch only between sessions, after the previous renderer and server have shut down.
const Profile& active();
const fs::path& home();
fs::path library();
fs::path pack_dir(std::string_view name);
// IDs are local to one versions directory. A frozen copy may contain its own inherited/ tree.
std::string resolve(const fs::path& root, std::string_view id, Version& out);
std::vector<Version> catalog(const fs::path& root, bool official);
std::size_t step_version(const std::vector<Version>& versions, std::size_t index, int delta, bool season);
std::vector<Game> list();
std::string activate(std::string_view id, std::string_view version = {});
std::string create(std::string_view name, const Version& initial, std::string& id);
std::string add_version(const Game& game, const Version& from, std::string_view name, std::string& id);
// Empty Game::id targets the main game's versions folder.
std::string add_patch(const Game& game, const Version& from, std::string_view name, std::string& id);
std::string configure(const Game& game, const Version& version);
std::string select_default(const Game& game, std::string_view version);
// Lobby block switches cannot replace a game's roster, shop, team or spell restrictions.
bool editable_block(int index);
bool valid_blocks(std::uint64_t before, std::uint64_t after, bool strict);
bool league_part(std::string_view id);
bool valid_parts(std::string_view parts, bool strict);
bool valid_id(std::string_view id);
}  // namespace em::games
