// [U-511] See server_config.hpp.
#include "net/server_config.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace em::net {

namespace {
// One table for reading and writing: a new setting is one line here.
template <class F>
void each_field(ServerConfig& c, F&& f) {
    f("name", c.name);
    f("motd", c.motd);
    f("password", c.password);
    f("bind_ip", c.bind_ip);
    f("voice_team", c.voice_team);
    f("voice_near", c.voice_near);
    f("voice_all", c.voice_all);
    f("voice_port", c.voice_port);
    f("public_ip", c.public_ip);
    f("version", c.version);
    f("own_game", c.own_game);
    f("port", c.port);
    f("tick_hz", c.tick_hz);
    f("snap_div", c.snap_div);
    f("soft_cap", c.soft_cap);
    f("start_ms", c.start_ms);
    f("first_wave_ms", c.first_wave_ms);
    f("practice", c.practice);
    f("practice_tools", c.practice_tools);
    f("allow_duplicate_names", c.allow_duplicate_names);
    f("registration", c.registration);
    f("allowed_platforms", c.allowed_platforms);
    f("bans", c.bans);
    f("pick_seconds", c.pick_seconds);
    f("ranked", c.ranked);
    f("matchmaking", c.matchmaking);
    f("force_server_textures", c.force_server_textures);
    f("allow_custom_champions", c.allow_custom_champions);
    f("features", c.features);
    f("ruleset", c.ruleset);
    f("rules", c.rules);                    // [U-698] the server's rule lines (level Rules), ';' between them
    f("packs", c.packs);                    // [U-698] the lobby's resource packs
    f("parts", c.parts);                    // [U-742] the lobby's setup parts ("turret league_s9; fountain dota_7.42")
    f("lobby_versions", c.lobby_versions);  // [U-698] the lobby owner may switch the game version
    f("mode", c.mode);
    f("map", c.map);
    f("queue_mode", c.queue_mode);
    f("queue_min", c.queue_min);
    f("match_accept", c.match_accept);  // [U-623]
    f("accept_seconds", c.accept_seconds);
    f("pick_timeout_ends", c.pick_timeout_ends);
    f("allow_own_emotes", c.allow_own_emotes);
    f("allow_spectators", c.allow_spectators);
    f("record_replays", c.record_replays);
    f("moderation", c.moderation);
    f("replay_max_count", c.replay_max_count);
    f("replay_max_hours", c.replay_max_hours);
    f("share_replays", c.share_replays);  // [U-771] the stored matches may be listed and downloaded by any client
    f("share_replays_kb", c.share_replays_kb);
    f("load_min_s", c.load_min_s);  // [U-721]
    f("load_max_s", c.load_max_s);
    f("load_pauses", c.load_pauses);
    f("load_pause_mode", c.load_pause_mode);
    f("pause_mode", c.pause_mode);
    f("surrender", c.surrender);
    f("surrender_pct", c.surrender_pct);
    f("surrender_enemy_yes", c.surrender_enemy_yes);
    f("vote_seconds", c.vote_seconds);
    f("pauses", c.pauses);  // [U-722]
    f("pause_cooldown_s", c.pause_cooldown_s);
    f("pause_team_s", c.pause_team_s);
    f("chat_system", c.chat_system);  // [U-737]
    f("dev_share", c.dev_share);  // [U-735] shared development data (server_data/shared_dev/) and its limits
    f("dev_share_file_kb", c.dev_share_file_kb);
    f("dev_share_upload_mb", c.dev_share_upload_mb);
    f("dev_share_total_mb", c.dev_share_total_mb);
    f("last_hit_marker", c.last_hit_marker);  // [U-765] the last-hit marker may be shown (each player's own setting too)
    f("bot_level", c.bot_level);  // [U-752] the bots' starting level (a name or 0 … 4)
}
void read_into(std::string& dst, const std::string& v) { dst = v; }
void read_into(bool& dst, const std::string& v) { dst = v == "1" || v == "yes" || v == "true"; }
void read_into(BotLevel& dst, const std::string& v) { dst = bot_level_index(v) >= 0 ? BotLevel(bot_level_index(v)) : kDefaultBotLevel; }  // [U-752]
std::string written(BotLevel v) { return kBotLevelNames[std::size_t(bot_level_clamped(int(v)))]; }
template <class N>
void read_into(N& dst, const std::string& v) { dst = static_cast<N>(std::atoll(v.c_str())); }
std::string written(const std::string& v) { return v; }
std::string written(bool v) { return v ? "1" : "0"; }
template <class N>
std::string written(N v) { return std::to_string(static_cast<long long>(v)); }
}  // namespace

bool load_server_cfg(ServerConfig& c, std::string* language, const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "language") {
            if (language) *language = v;
            continue;
        }
        if (k == "load_min_s") c.load_min_s = loading_seconds(v, c.load_min_s);
        else if (k == "load_max_s") c.load_max_s = loading_seconds(v, c.load_max_s);
        else each_field(c, [&](const char* key, auto& field) {
            if (k == key) read_into(field, v);
        });
    }
    c.load_max_s = std::max(1, c.load_max_s);
    c.load_min_s = std::min(c.load_min_s, c.load_max_s);
    c.load_pause_mode = std::clamp(c.load_pause_mode, 0, 3);
    c.pause_mode = std::clamp(c.pause_mode, 0, 3);
    c.surrender_pct = std::clamp(c.surrender_pct, 1, 100);
    c.surrender_enemy_yes = std::clamp(c.surrender_enemy_yes, 0, 32);
    c.vote_seconds = std::clamp(c.vote_seconds, 5, 120);
    c.port = std::uint16_t(std::clamp<int>(c.port, 1, 65'535));
    c.tick_hz = std::clamp<std::uint32_t>(c.tick_hz, 16, 256);
    c.snap_div = std::clamp(c.snap_div, 1, 16);
    c.accept_seconds = std::clamp(c.accept_seconds, 5, 60);  // [U-623]
    c.dev_share_file_kb = std::clamp(c.dev_share_file_kb, 1, 16'000);
    c.share_replays_kb = std::clamp(c.share_replays_kb, 1, 16'000);  // [U-771] (each file goes as one long text: 16 MB at most)  // [U-735] (a file goes as one long text: 16 MB at most)
    c.dev_share_upload_mb = std::clamp(c.dev_share_upload_mb, 1, 4'000);
    c.dev_share_total_mb = std::clamp(c.dev_share_total_mb, 1, 1'000'000);
    c.allowed_platforms = c.allowed_platforms ? c.allowed_platforms : std::uint8_t(kAllPlatforms);
    return true;
}

bool save_server_cfg(const ServerConfig& c, const std::string& language, const std::string& path) {
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp);
        if (!out) return false;
        out << "# Elemental MOBA server settings. Used by em_server and by elemental_moba --server.\n";
        if (!language.empty()) out << "language=" << language << "\n";
        ServerConfig& m = const_cast<ServerConfig&>(c);  // (each_field only reads here)
        each_field(m, [&](const char* key, auto& field) { out << key << "=" << written(field) << "\n"; });
        if (!out) return false;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    return !ec;
}

}  // namespace em::net
