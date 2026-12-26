// Server-only match evidence. Never put reports, chat or player keys into the shared replay.
#include "net/server.hpp"
#include "game/match/maps.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <format>
#include <fstream>
#include <sstream>

namespace em::net {
namespace {
std::string field(std::string_view value) {
    std::string s(value);
    for (char& ch : s) if (static_cast<unsigned char>(ch) < 32 || ch == 127) ch = ' ';
    return s;
}
}
std::filesystem::path Server::review_dir() const {
    return std::filesystem::path("server_data") / "moderation" / std::to_string(cfg_.port);
}

std::string Server::player_key(std::uint64_t secret) const {
    // Use the same identity across reconnects and nickname changes. Don't log the login credential.
    const std::string text = std::format("moderation/{}/{}", cfg_.port, secret);
    const auto key = sha256({reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
    return to_hex(std::span(key).first(16));
}

std::string Server::banned(std::uint64_t secret) const {
    const auto key = player_key(secret);
    const auto now = std::time(nullptr);
    std::ifstream input(review_dir() / "bans.tsv");
    for (std::string line; std::getline(input, line);) {
        std::istringstream row(line);
        std::string id, reason;
        std::int64_t expiry;
        if (!(row >> id >> expiry) || id != key || (expiry && expiry <= now)) continue;
        std::getline(row >> std::ws, reason);
        const auto duration = expiry ? std::format("{} min left", (expiry - now + 59) / 60) : std::string("permanent");
        return std::format("Banned ({}): {}", duration, field(reason).substr(0, 240));
    }
    return {};
}

void Server::begin_review() {
    participants_.clear();
    last_match_ms_ = 0;
    if (!cfg_.moderation || replaying_ || cfg_.map == kTutorialMap) return;
    std::error_code ec;
    std::filesystem::create_directories(review_dir(), ec);
    if (ec) return;
    for (const auto& p : players_)
        if (p.joined && p.unit && !p.spectator) participants_[p.unit] = {player_key(p.secret), p.slot.name};
    for (const auto& [unit, person] : participants_) audit("player", person, std::to_string(unit));
}

bool Server::audit(std::string_view kind, const Participant& by, std::string_view text, std::uint32_t target) {
    if (participants_.empty() || !cfg_.moderation || replaying_) return false;
    const auto it = participants_.find(target);
    std::ofstream out(review_dir() / (match_stem() + ".tsv"), std::ios::app);
    if (!out) return false;
    const auto utc = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    out << utc << '\t' << (world_ ? world_->now_ms : last_match_ms_) << '\t' << kind << '\t'
        << by.id << '\t' << field(by.name) << '\t'
        << (it == participants_.end() ? "" : it->second.id) << '\t'
        << (it == participants_.end() ? "" : field(it->second.name)) << '\t' << field(text) << '\n';
    return bool(out.flush());
}

void Server::on_report(Player& p, Reader& r) {
    if (!cfg_.moderation || replaying_ || p.spectator || participants_.empty()) return;
    const auto match = r.str();
    const auto id = r.get<std::uint32_t>();
    const auto reason = r.str();
    if (r.bad() || match != match_stem_ || reason.size() > 400) return;
    const auto key = player_key(p.secret);
    const auto by = std::ranges::find_if(participants_, [&](const auto& entry) { return entry.second.id == key; });
    if (by == participants_.end() || !participants_.contains(id) || participants_.at(id).id == by->second.id) return;
    auto tell = [&](std::string_view msg) { send_chat(Chat::System, "server", msg, nullptr, &p); };
    if (by->second.reports >= 64) return tell("Report limit reached for this match.");
    if (!audit(reason.empty() ? "REPORT" : "DESCRIPTION", by->second, reason, id)) return tell("Report could not be saved.");
    ++by->second.reports;
    tell("Report saved for server review.");
}
}  // namespace em::net
