// Own champions. See custom_champions.hpp.
#include "client/custom_champions.hpp"

#include <algorithm>
#include <charconv>
#include <deque>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>

#include "game/champions/custom.hpp"
#include "game/packs.hpp"  // [U-769] join_pack_champions
#include "game/content.hpp"
#include "net/dev_private.hpp"

namespace em {

namespace fs = std::filesystem;

namespace {
std::string read_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), {});
}
std::string parse(const fs::path& path, ChampionDef& out) {
    std::error_code ec;
    if (!fs::exists(path, ec)) return "cannot read the file";
    return parse_champion_text(read_file(path), out);
}
std::vector<std::pair<std::string, std::string>> g_refused;  // [roster16] (file, why) of the last load_custom_champions
std::vector<std::pair<std::string, std::string>> g_loaded;
}  // namespace

const std::vector<std::pair<std::string, std::string>>& loaded_champion_files() { return g_loaded; }

std::vector<CustomChampionFile> scan_custom_champions() {
    std::vector<CustomChampionFile> out;
    std::error_code ec;
    for (const std::string_view dir : kChampionDirs)  // [U-734] and custom_makers/champions/ (a name in both: the first folder's)
        for (const auto& e : fs::directory_iterator(dir, ec)) {
            if (e.path().extension() != ".champ" || !e.is_regular_file(ec) ||
                std::ranges::any_of(out, [&](const CustomChampionFile& o) { return o.file == e.path().filename().string(); })) continue;
            CustomChampionFile f;
            f.file = e.path().filename().string();
            f.local_only = net::dev_is_private(f.file);
            ChampionDef d;
            f.error = parse(e.path(), d);
            f.ok = f.error.empty();
            if (f.ok) f.name = std::string(d.name);
            for (const auto& [file, why] : g_refused)  // [roster16]
                if (file == f.file) f.refused = why;
            out.push_back(std::move(f));
        }
    std::ranges::sort(out, {}, &CustomChampionFile::file);
    return out;
}

int load_custom_champions(const std::vector<std::string>& enabled) {
    g_loaded.clear();
    g_refused.clear();
    for (const std::string& file : enabled) {
        if (file.find_first_of("/\\") != std::string::npos || !file.ends_with(".champ") ||
            std::ranges::any_of(g_loaded, [&](const auto& entry) { return entry.first == file; })) continue;
        const auto path = champion_file_path(file);
        const auto text = path.empty() ? std::string{} : read_file(path);
        ChampionDef d;
        std::string why = text.empty() ? "cannot read the file" : parse_champion_text(text, d);
        if (why.empty() && register_champion(d, &why) >= 0) {
            g_loaded.emplace_back(file, expand_saved_skills(text));
        } else {
            (void)champion_refused(file, why);
            g_refused.emplace_back(file, std::move(why));
        }
    }
    return int(g_loaded.size()) + join_pack_champions(split_pack_list(default_lobby_packs()));
}

}  // namespace em
