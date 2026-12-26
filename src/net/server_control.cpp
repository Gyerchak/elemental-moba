#include "net/server.hpp"

#include <algorithm>

namespace em::net {

// Return the champion whose kit this player can command. No client-supplied ownership.
std::uint32_t Server::control_source(const Player& p, std::uint32_t id) const {
    if (!world_ || !id || !p.unit || p.spectator || !p.connected || !p.joined || replaying_) return 0;
    if (p.unit == id) return id;
    if (!allows(Mech::UnitControl)) return 0;
    const auto* me = world_->find(p.unit);
    const auto* actor = world_->find(id);
    if (!me || !actor || !actor->alive || actor->team != me->team) return 0;
    if (actor->mobile_summon()) {
        if (actor->expire_ms <= world_->now_ms) return 0;
        actor = world_->find(actor->master);
        if (!actor || !actor->alive || actor->team != me->team) return 0;
    }
    if (actor->kind != UnitKind::Champion || actor->master) return 0;
    if (actor->id == me->id) return me->id;
    const auto seat = std::ranges::find(players_, actor->id, &Player::unit);
    return seat != players_.end() && !seat->connected && !seat->spectator ? actor->id : 0;
}

void Server::on_selection(Player& p, Reader& r) {
    if (!world_ || replaying_ || !p.unit || p.spectator || !allows(Mech::UnitControl)) return;
    const auto n = r.get<std::uint8_t>();
    if (!n || n > 32) return;
    std::vector<std::uint32_t> list;
    for (unsigned i = 0; i < n; ++i) {
        const auto id = r.get<std::uint32_t>();
        if (r.bad() || !control_source(p, id) || std::ranges::find(list, id) != list.end()) return;
        list.push_back(id);
    }
    p.selection = std::move(list);
    update_control(p, true);
}

void Server::update_control(Player& p, bool force) {
    if (!p.unit || p.spectator || replaying_ || !allows(Mech::UnitControl)) return;
    if (!force && p.control_sent >= 0 && world_->now_ms - p.control_sent < 125) return;
    p.control_sent = world_->now_ms;
    std::map<std::uint32_t, std::uint32_t> list{{p.unit, p.unit}};
    for (const auto& u : world_->units) {
        if (list.size() >= 128) break;
        if (u.id == p.unit || (!u.mobile_summon() && u.kind != UnitKind::Champion)) continue;
        if (const auto source = control_source(p, u.id)) list.emplace(u.id, source);
    }
    const auto old_count = p.selection.size();
    std::erase_if(p.selection, [&](auto id) { return !list.contains(id); });
    if (!force && p.controllers == list && old_count == p.selection.size()) return;
    if (p.selection.empty()) p.selection.push_back(p.unit);
    p.controllers = std::move(list);
    Writer w;
    w.put(Msg::Control);
    w.put<std::uint8_t>(std::uint8_t(p.controllers.size()));
    for (const auto& [id, source] : p.controllers) w.put(id), w.put(source);
    w.put<std::uint8_t>(std::uint8_t(p.selection.size()));
    for (const auto id : p.selection) w.put(id);
    const auto* active = world_->find(p.selection.front());
    w.put(active && active->champ >= 0 ? active->id : p.unit);
    send(p.peer, w, true);
}

void Server::issue_order(Player& p, const Cmd& c) {
    const bool group = c.kind == CmdKind::Move || c.kind == CmdKind::Attack || c.kind == CmdKind::AttackMove || c.kind == CmdKind::Stop;
    const bool focused = c.kind == CmdKind::Cast || c.kind == CmdKind::DrawPoint || c.kind == CmdKind::Steer ||
                         c.kind == CmdKind::CancelCast || c.kind == CmdKind::AttackWall || c.kind == CmdKind::Stance;
    if (p.selection.empty() || !allows(Mech::UnitControl)) {
        replay_note(0, p.unit, c);
        return world_->command(p.unit, c);
    }
    // Shopping, levelling, item use and practice controls are never delegated.
    if (!group && !focused) {
        if (p.selection.front() == p.unit || c.kind == CmdKind::Ping || c.kind == CmdKind::Emote) {
            replay_note(0, p.unit, c);
            world_->command(p.unit, c);
        }
        return;
    }
    for (auto id : p.selection) {
        if (control_source(p, id)) {
            if (id != p.unit) {
                if (auto* u = world_->find(id); u && u->kind == UnitKind::Champion) {
                    u->controlled_until = world_->now_ms + 15'000;
                    replay_note(5, id);
                }
            }
            replay_note(0, id, c);
            world_->command(id, c);
        }
        if (!group) break;
    }
}

}  // namespace em::net
