#pragma once
// [U-735] Sharing development data through a server (server.cfg dev_share, off by default): the makers' own files go into the
// server's collection and back, in the lobby while no match runs. One table of the kinds; the server's collection (its folder and
// index); the player's side (the own files, writing what came, moving replaced files to a backup folder instead of deleting them).
// The files travel over the game connection (Msg::DevShare / DevShareInfo, one reliable packet per file, like the version download).
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace em::net {

enum class DevKind : std::uint8_t { Champion, Skill, Type, Map, Version, Count };
struct DevKindInfo {
    const char* id;           // the collection's folder (shared_dev/<id>/) and the word shown
    const char* dirs[2];      // the player's folders (the first gets the files that come; nullptr = none)
    const char* ext;          // the one file ending this kind takes
    std::uint32_t max_bytes;  // per file (the kind's own limit; the server's dev_share_file_kb counts too)
};
// The makers' data: the champion maker's champions (custom_champions/ and custom_makers/champions/ are one list), saved skills and own
// types; the map maker's maps; the item / unit / loadout makers' game versions (versions/<name>/version.txt, named <name>.txt here)
inline constexpr DevKindInfo kDevKinds[] = {
    {"champions", {"custom_makers/champions", "custom_champions"}, ".champ", 64'000},
    {"skills", {"custom_makers/skills", nullptr}, ".skill", 64'000},
    {"types", {"custom_makers/types", nullptr}, ".type", 64'000},
    {"maps", {"custom_maps", nullptr}, ".emap", 16'000'000},
    {"versions", {"versions", nullptr}, ".txt", 4'000'000},
};
static_assert(std::size(kDevKinds) == std::size_t(DevKind::Count));
inline constexpr std::size_t kDevMaxFiles = 10'000;  // in the collection (the list goes out as a u16 count)

// What goes over the wire (Msg::DevShare client → server, Msg::DevShareInfo server → client), after the Msg byte
enum class DevOp : std::uint8_t {
    List,   // → nothing; ← u16 n + n × (u8 kind, str name, u32 size, u64 hash, str sender)
    Begin,  // → u16 files, u32 bytes: an upload starts (refused at once when it is over the limit)
    File,   // → / ← u8 kind, str name, (← str sender,) long_str bytes
    End,    // → the upload is over (← Done)
    Get,    // → u16 n + n × (u8 kind, str name): send me these (← each as File, then Done)
    Done,   // ← u8 op (Begin / End / Get), u8 DevRefuse, u16 files done, u16 files refused, u32 bytes
};
// why the server said no (Done); Ok = it worked (some files may still have been refused: the counts)
enum class DevRefuse : std::uint8_t { Ok, Off, Match, TooBig, Full, NoUpload };

// "" = a safe name for this kind (only letters, digits, space, _ - . ; no path, no "..", the kind's ending); else why not
[[nodiscard]] std::string dev_name_problem(DevKind k, std::string_view name);
[[nodiscard]] std::uint64_t dev_hash(std::string_view bytes);  // FNV-1a 64 (the same files = the same hash)

struct DevFile {
    DevKind kind = DevKind::Champion;
    std::string name;
    std::uint32_t size = 0;
    std::uint64_t hash = 0;
    std::string sender;        // the collection: who sent it (the player's name)
    std::int64_t time = 0;     // … when (unix seconds)
    std::filesystem::path path;  // the player's side: where it is
};

// ---- the server's side: <root>/<kind id>/<name> + <root>/index.txt (kind, name, size, hash, sender, time; tab-separated)
class DevCollection {
public:
    void open(const std::filesystem::path& root);  // reads the index (a file that is gone is left out)
    [[nodiscard]] const std::vector<DevFile>& files() const { return files_; }
    [[nodiscard]] std::uint64_t bytes() const;
    // keeps the file (a file of that name is replaced; its sender is the new one). "" = kept, else why not
    std::string store(DevKind k, const std::string& name, std::string_view bytes, const std::string& sender, std::uint32_t max_file, std::uint64_t max_total);
    [[nodiscard]] std::optional<std::string> read(DevKind k, std::string_view name) const;

private:
    std::filesystem::path root_;
    std::vector<DevFile> files_;
    void save_index() const;
};

// ---- the player's side (paths relative to the game folder)
// dev_share_private.txt (the game folder; one file name per line, # = a comment): my files that are never sent, moved or replaced
[[nodiscard]] bool dev_is_private(std::string_view name);
[[nodiscard]] std::vector<DevFile> dev_own_files();  // every own file of the known kinds (a name in two folders: the first folder's), not the private ones
[[nodiscard]] std::filesystem::path dev_new_path(DevKind k, std::string_view name);  // where a file that came goes (the kind's first folder)
[[nodiscard]] std::filesystem::path dev_backup_dir();  // sync_backup/<date>_<time> (made when the first file goes in)
bool dev_to_backup(const std::filesystem::path& file, const std::filesystem::path& backup);  // moved, its relative path kept
bool dev_write(const std::filesystem::path& file, std::string_view bytes);

}  // namespace em::net
