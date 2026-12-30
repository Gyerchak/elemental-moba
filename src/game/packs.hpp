#pragma once
// [U-698] RESOURCE PACKS AS DATA (docs/making-a-pack.md). A pack folder (resourcepacks/<pack>/, a version's versions/<name>/pack/) may have
//   manifest.json   written by tools/pack_index.py: every asset (id, kind, path, size, hash, its numbered variants), the data files, the
//                   pack's own game loadouts. The game finds files through it (no disk search) and checks it when it reads it: a file
//                   missing or of another size = the manifest is old, the pack is searched on the disk instead (and the log says why).
//   data/*.txt      version lines (any line of a version.txt, [patch …] blocks too) …
//   data/*.json     … or the same as JSON: {"lines": ["rule.crit_damage = 200", …] or {"key": "value", …},
//                   "patches": [{"name", "desc", "when": {"map", "mode", "systems", "champion"}, "lines": […]}]}
// A pack's data counts only while it is one of the LOBBY's packs (the server reads its own files and sends the text to every player):
// it joins the level Version after the version's own lines — the first pack's lines come last, so the first pack wins.
// MODEL VARIANTS: files named <id>_01, <id>_02 … next to <id> (models, textures, sounds). The game key "variant.<id> = 02, 01, base"
// (any level: version, map, mode, rules, a patch — e.g. a patch with when.systems = dota) is the order to try; no key = <id> itself.
#include "game/content.hpp"  // [U-769] ChampionDef (pack_base_champion)
#include <optional>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "game/match/pipeline.hpp"

namespace em {

// Manifest paths and runtime asset names use forward slashes on every host.
[[nodiscard]] constexpr bool safe_pack_path(std::string_view path) {
    return !path.empty() && path.front()!='/' && path.back()!='/' && !path.contains('\\') &&
           !path.contains(':') && !path.contains(char(0)) && path!=".." && !path.starts_with("../") &&
           !path.contains("/../") && !path.ends_with("/..");
}

struct PackAsset {
    std::string id, kind, path;          // id = the path without the extension (and without a variant's _NN): "models3d/aang"
    std::uint64_t size = 0;
    std::string hash;                    // BLAKE2b-64 of the bytes, 16 hex digits (tools/pack_index.py --check compares them)
    std::vector<std::string> variants;   // its numbered variants found: "01", "02" …
};
struct PackManifest {
    std::string dir;                      // its folder
    std::string pack, name, desc, kind;   // the folder's name; pack.txt name / description / kind
    std::vector<PackAsset> assets;
    std::unordered_set<std::string> paths;  // every listed file (the variants too): what the game asks for
    std::vector<std::string> data;        // its data files (relative paths)
    std::vector<GameLoadout> loadouts;    // its own entries for the Game loadout tab
    bool ok = false;                      // read, and every file there with its size
    std::string problem;                  // why not
};
// read <dir>/manifest.json (check_files: each file is there with its size). ok = false with no manifest too (problem "").
[[nodiscard]] PackManifest read_pack_manifest(const std::string& dir, bool check_files = true);
[[nodiscard]] const PackManifest* pack_manifest(const std::string& dir);  // cached per folder (read and checked once); nullptr = none / old
[[nodiscard]] std::vector<std::string> pack_folders();                      // resourcepacks/* (sorted)
[[nodiscard]] std::vector<std::string> split_pack_list(std::string_view packs);  // "a, b" → {a, b} (no "default", no twice)
// [U-768] the packs whose pack.txt says "lobby = on", as a list ("a, b"): a new lobby starts with them (a server with no packs set)
[[nodiscard]] std::string default_lobby_packs();
// the version lines of these packs' data files (JSON turned into lines), the first pack's last; "" = none. error: a bad JSON file
[[nodiscard]] std::string pack_data_text(const std::vector<std::string>& packs, std::string* error = nullptr);
// the lobby's packs' data (the server: its own files; a client: the server's text). The version is applied again with it; a line
// the version refuses drops all of it (the reason: pack_data_error)
void set_pack_data(const std::string& text);
[[nodiscard]] const std::string& pack_data();
[[nodiscard]] const std::string& pack_data_error();
// [U-719] the champions these packs CARRY: resourcepacks/<pack>/champions_data/*.champ (the first pack's first, each pack's files by
// name) as (the file name "<pack>-<file>", its text). They play only while their pack is one of the lobby's packs: the server
// registers them after the own champions and sends them to every player like those (Msg::CustomChampions)
[[nodiscard]] std::vector<std::pair<std::string, std::string>> pack_champion_files(const std::vector<std::string>& packs);
// [U-769] the champions these packs carry join the roster now (the offline lists, the makers, sim_run, the tools: no champion is built
// in): one whose name is in the roster already (an own file, an earlier pack's) stays out. Returns how many joined; *refused: how many
// files did not (each logged with why: champion_refused)
// Single-file diagnostics stop at that exact source and register it once, in roster order.
int join_pack_champions(const std::vector<std::string>& packs, int* refused = nullptr, std::string_view before_source = {});
// [U-769] a champion of the packs a new lobby starts with (default_lobby_packs), read from its file: the base of a .champ file whose
// base is not in the roster yet (own files are read before the packs' champions join). nullopt = no such champion / its file is bad
[[nodiscard]] std::optional<ChampionDef> pack_base_champion(std::string_view name);
// the game loadouts the manifests of resourcepacks/* add (the Game loadout tab: after Elemental-Moba and the 3v3 preset)
[[nodiscard]] std::vector<GameLoadout> pack_game_loadouts();
// the order of variants the levels ask for this asset: "models3d/aang" or its file name "aang" ("01", "02", "base"); empty = none
[[nodiscard]] std::vector<std::string> variant_order(std::string_view id);

}  // namespace em
