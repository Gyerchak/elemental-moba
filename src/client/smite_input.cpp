// [U-690] (sec-smite) THE SMITE SECTION ON THE CLIENT: the Smite-like mouse control (an option of the Controls menu) and the section's
// match panel. The aimed autoattack itself is the server's (World::smite_aim_attack, mechanics/smite_rules.cpp, Mech::MouseAttack): the
// client sends the aim point and the assist level; the cameras behind the champion / first person already aim with the cross (U-552).
#include "game/match/pipeline.hpp"
#include <algorithm>
#include <cmath>
#include <format>

#include "client/game_view.hpp"
#include "client/innate_controls.hpp"
#include "client/locale.hpp"
#include "game/match/dota_rules.hpp"  // [U-695] the Dota-like era
#include "game/match/game_rules.hpp"
#include "game/mobs/smite_data.hpp"

namespace em {

using namespace gfx;

// left click (and holding it) = an autoattack where I aim; true: the click was used (nothing else gets it)
bool GameView::smite_mouse(NetClient& net, Ui& ui) {
    if (!set_.smite_click_attack || !allows(Mech::MouseAttack) || net.spectator || mouse_on_hud_ || pending_ >= 0 || attack_move_) return false;
    if (!cam_captured_ && !set_.smite_flat_aim) return false;
    const bool down = (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0;
    const double now = double(SDL_GetTicks()) / 1'000.0;
    if (!ui.clicked && !(down && set_.smite_hold_attack && now >= smite_next_s_)) return false;
    smite_next_s_ = now + 0.15;
    net.send_cmd({.kind = CmdKind::AimAttack, .slot = std::uint8_t(std::clamp(set_.smite_aim_assist, 0, 2)), .x = std::int32_t(view_.wx(ui.mx)),
                  .y = std::int32_t(view_.wy(ui.my))});
    ui.clicked = false;
    return true;
}

// the same pick as the server's (smite_aim_target), on what I see: an enemy near the aim line within my reach
bool GameView::smite_cross_hot(const NetClient& net) const {
    if (!set_.smite_click_attack || !allows(Mech::MouseAttack)) return false;
    const DrawUnit* me = me_unit();
    if (!me) return false;
    const float ax = aim_x_ - me->x, ay = aim_y_ - me->y, len = std::hypot(ax, ay);
    if (len < 1) return false;
    const float reach = float(net.cur.me.attack_range) * float(rule_value(RuleKey::AimReachPct)) / 10'000.f + 120.f;
    const float cone = set_.smite_aim_assist <= 0 ? 0.f : float(rule_value(RuleKey::AimConeDeg)) / 100.f * (set_.smite_aim_assist >= 2 ? 2.f : 1.f) * 0.0175f;
    for (const DrawUnit& du : draw_) {
        if (!innate_controls::pickable(du.u) || du.u.team == net.my_team || du.u.id == net.my_unit) continue;
        const float dx = du.x - me->x, dy = du.y - me->y, along = (dx * ax + dy * ay) / len, perp = std::abs(dx * ay - dy * ax) / len;
        const float body = float(body_reach(body_by_index(du.u.body), du.u.size_pct));
        if (along > 0 && along - body <= reach && perp <= along * cone + body) return true;
    }
    return false;
}

// the section's numbers at the top of the screen: tickets (Arena-like), capture points (Domination-like), moon shards and phase, siege points
void GameView::draw_smite_hud(NetClient& net) {
    const auto& me = net.cur.me;
    std::string line;
    const auto pair = [&](const char* what, const std::int16_t (&v)[2]) {
        line += std::format("{}{}: {} – {}", line.empty() ? "" : "   ", tr(what), v[0], v[1]);
    };
    if (allows(Mech::SmiteModes) && rule_value(RuleKey::Tickets) > 0) pair("Tickets", me.smite_tickets);
    if (allows(Mech::SmiteModes) && rule_value(RuleKey::CaptureSites) > 0) pair("Points", me.smite_points);
    if (allows(Mech::SmiteModes) && rule_value(RuleKey::SiegePoints) > 0) pair("Siege points", me.smite_siege);
    if (sky_enabled() && allows(Mech::MoonPhases) && me.moon_phase > 0)
        line += std::format("{}{} {} · {}: {} – {}", line.empty() ? "" : "   ", tr("Moon phase"), int(me.moon_phase), tr("Moon shards"), me.smite_shards[0], me.smite_shards[1]);
    if (allows(Mech::SmiteLegacy) && me.smite_era > 0 && me.smite_era < smite::kNow)
        line += std::format("{}{}: {}", line.empty() ? "" : "   ", tr("Era"), tr(smite::kEraNames[me.smite_era]));
    // [U-695] the Dota-like patch the match plays (rule dota.era, a version sets it), in the same strip
    if (const std::int32_t era = dota_rule(RuleKey::DotaEra); era > 0 && allowed().any_section(kSecDota))
        for (const DotaEraInfo& e : kDotaEras)
            if (e.era == era) line += std::format("{}{}: {}", line.empty() ? "" : "   ", tr("Era"), e.name);
    if (line.empty()) return;
    const float w = text_w(line) + 20, x = view_.sw / 2 - w / 2;
    fill_rect(r_, x, 92, w, 22, {12, 14, 22, 190});
    text(r_, x + 10, 96, line, {255, 225, 160});
}

}  // namespace em
