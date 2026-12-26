#include "net/server.hpp"

#include <algorithm>
#include <format>

namespace em::net {

void Server::start_vote(Player& p, Proposal type, int mode) {
    auto tell = [&](std::string_view text) { send_chat(Chat::System, "server", text, nullptr, &p); };
    if (!world_ || world_->over || replaying_ || !p.connected || !p.joined || p.spectator || !p.unit ||
        loading_ != (type == Proposal::Load)) return;
    const auto* actor = world_->find(p.unit);
    if (!actor || actor->team == Team::Neutral) return;
    if (ballot_.type != Proposal::None) {
        if (type == ballot_.type) return cast_vote(p, true);
        return tell("A vote is already open.");
    }
    const bool surrender = type == Proposal::Surrender || type == Proposal::Accept;
    if (surrender && (!cfg_.surrender || world_->modes.teams != 2)) return tell("Surrender is unavailable in this match.");
    auto& b = ballot_;
    b = {};
    b.proposer = p.unit;
    b.team = actor->team;
    b.type = type;
    b.name = p.slot.name;
    b.deadline = wall_ms() + 1000LL * std::clamp(cfg_.vote_seconds, 5, 120);
    if (loading_) b.deadline = std::min(b.deadline, load_from_ms_ + load_max_ms_);
    for (const auto& member : players_) {
        if (!member.unit || member.spectator || !member.joined || !member.connected) continue;
        const auto* u = world_->find(member.unit);
        if (!u || u->team == Team::Neutral) continue;
        const bool same_team = actor->team == u->team;
        if (type == Proposal::Accept ? same_team : (surrender || mode == 1) && !same_team) continue;
        b.votes.emplace(member.unit, member.unit == p.unit ? 1 : 0);
    }
    const int count = int(b.votes.size());
    b.needed = mode == 3 ? count : count / 2 + 1;
    if (type == Proposal::Surrender) b.needed = (count * std::clamp(cfg_.surrender_pct, 1, 100) + 99) / 100;
    if (type == Proposal::Accept) b.needed = cfg_.surrender_enemy_yes;
    ++ballot_serial_;
    if (b.needed > count || count == 0) {
        b = {};
        return tell("Too few opponents to accept the surrender.");
    }
    step_vote(true);
}

void Server::cast_vote(Player& p, bool yes) {
    if (!world_ || replaying_ || !p.connected || !p.joined || p.spectator || !p.unit) return;
    const auto it = ballot_.votes.find(p.unit);
    if (it == ballot_.votes.end() || it->second || wall_ms() >= ballot_.deadline) return;
    it->second = yes ? 1 : 2;
    step_vote(true);
}

void Server::close_vote() {
    if (ballot_.type == Proposal::None) return;
    Writer w;
    w.put(Msg::Ballot);
    w.put(NetBallot{});
    w.str("");
    broadcast(w, true);
    ballot_ = {};
}

void Server::step_vote(bool force) {
    auto& b = ballot_;
    const auto now = wall_ms();
    if (b.type == Proposal::None || (!force && now - b.sent < 250 && now < b.deadline)) return;
    if (world_->over || loading_ != (b.type == Proposal::Load)) return close_vote();
    const auto proposer = std::ranges::find(players_, b.proposer, &Player::unit);
    int yes = 0, no = 0;
    for (const auto& [id, choice] : b.votes) {
        yes += choice == 1;
        no += choice == 2;
    }
    const int total = int(b.votes.size());
    if (now >= b.deadline || total - no < b.needed || proposer == players_.end() || !proposer->connected || proposer->spectator) {
        for (auto& p : players_)
            if (p.connected && b.votes.contains(p.unit)) send_chat(Chat::System, "server", "Vote closed without approval.", nullptr, &p);
        return close_vote();
    }
    if (yes >= b.needed) {
        const auto type = b.type;
        const auto team = b.team;
        close_vote();
        if (type == Proposal::Load) {
            proposer->load_hold = true;
            load_dirty_ = true;
            return;
        }
        if (type == Proposal::Pause) return pause_command(*proposer, true, true);
        if (type == Proposal::Surrender && cfg_.surrender_enemy_yes > 0) {
            send_chat(Chat::System, "server", "Surrender offered. The opposing team may accept.", nullptr, nullptr);
            return start_vote(*proposer, Proposal::Accept);
        }
        pause_.phase = PausePhase::Running;
        send_pause_state();
        world_->winner = team_of_index(1 - team_index(team));
        world_->over = true;
        send_chat(Chat::System, "server", "Surrender accepted.", nullptr, nullptr);
        return;
    }
    if (!force && now - b.sent < 1000) return;
    b.sent = now;
    for (auto& p : players_) {
        const auto vote = b.votes.find(p.unit);
        if (!p.connected || p.spectator || vote == b.votes.end()) continue;
        Writer w;
        w.put(Msg::Ballot);
        w.put(NetBallot{ballot_serial_, b.type, std::uint8_t(yes), std::uint8_t(b.needed), std::uint8_t(total),
                        std::uint8_t(vote->second), std::uint8_t((b.deadline - now + 999) / 1000), std::uint8_t(no)});
        w.str(b.name);
        send(p.peer, w, true);
    }
}

}  // namespace em::net
