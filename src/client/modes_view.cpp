// [U-695] The League mode blocks on the screen (the snapshot's NetMode: server_match.cpp): every team's score / Spirit Pool / place,
// the bout and its phase (and "ready" in the shop phase), the omen, the capture points, and my own part — the offer to pick (charms,
// the Elemental Forge's stats or items, the Avatar Scroll's ultimates) with its redraws, my charms, Tide Shells and the brawlers to
// hire, Pup Treats, a Spirit Pledge, Ablaze, the Mantle. The orders go back as CmdKind::ModeAct. (The wire carried it all; nothing
// drew it, so a player could not pick a charm.)
#include <algorithm>
#include <format>

#include "client/game_view.hpp"
#include "client/locale.hpp"
#include "game/content.hpp"
#include "game/match/maps.hpp"

namespace em {

using namespace gfx;

namespace {
std::string team_label(int t) { return t == 0 ? tr("Fire") : t == 1 ? tr("Earth") : trf("Team {}", t + 1); }
constexpr const char* kOmens[] = {"", "Closing Flame", "Hill of Spirits", "Escort the Boat", "Training Dummy"};
const SkillDef* ultimate_of(const ChampionDef& c) {  // (as the Avatar Scroll's offers: lol_arena.cpp)
    for (const SkillDef* s : {&c.t, &c.y, &c.r, &c.e, &c.w})
        if (s->ultimate) return s;
    return nullptr;
}
}  // namespace

void GameView::draw_mode_hud(NetClient& net, Ui& ui) {
    const Snapshot& cur = net.cur;
    if (!cur.has_mode) return;
    const net::NetMode& m = cur.mode;
    const float W = view_.sw, H = view_.sh;
    const int my = team_index(Team(net.my_team));
    const int teams = std::clamp<int>(m.teams, 2, kMaxTeams);
    // ---- the teams (only when something of theirs counts: a score, a race, bouts)
    const bool scores = m.win == 1 || m.score_target > 0, pools = m.phase > 0;
    float y = 118;
    if (scores || pools) {
        std::vector<std::pair<std::string, Rgba>> chips;
        for (int t = 0; t < teams; ++t) {
            std::string s = team_label(t);
            if (scores) s += m.score_target > 0 ? std::format(" {}/{}", m.score[t], m.score_target) : std::format(" {}", m.score[t]);
            if (pools) s += m.place[t] ? std::format(" · {} ({}.)", tr("out"), int(m.place[t])) : std::format(" · {} {}", tr("Spirit Pool"), std::max<int>(0, m.health[t]));
            chips.push_back({t == my ? "[" + s + "]" : s, team_colour(int(team_of_index(t)))});
        }
        float w = 0;
        for (const auto& c : chips) w += text_w(c.first) + 16;
        float x = W / 2 - w / 2;
        fill_rect(r_, x - 4, y, w + 8, 20, {12, 14, 22, 200});
        for (const auto& [s, col] : chips) text(r_, x + 4, y + 4, s, col), x += text_w(s) + 16;
        y += 22;
    }
    // ---- the bout, the omen, the capture points
    std::string line;
    if (m.phase) {
        static constexpr const char* kPhase[] = {"", "Shop phase", "Fight!", "After the fight"};
        line = std::format("{} — {} {} s", trf("Bout {}", int(m.round)), tr(kPhase[std::min<int>(m.phase, 3)]), (m.phase_left_ms + 999) / 1000);
    }
    if (m.event && m.event < std::size(kOmens)) line += (line.empty() ? "" : "   ") + std::format("{} {} s", trf("Omen: {}", tr(kOmens[m.event])), (m.event_left_ms + 999) / 1000);
    else if (m.event_next && m.event_next < std::size(kOmens)) line += (line.empty() ? "" : "   ") + trf("An omen in {} s: {}", (m.event_in_ms + 999) / 1000, tr(kOmens[m.event_next]));
    if (!line.empty()) {
        const float w = text_w(line) + 20;
        fill_rect(r_, W / 2 - w / 2, y, w, 20, {12, 14, 22, 200});
        text(r_, W / 2 - w / 2 + 10, y + 4, line, {255, 225, 160});
        y += 22;
    }
    if (m.phase == 1 && !net.spectator) {  // the shop phase: ready (it ends sooner when everyone is)
        if (button(r_, ui, W / 2 - 80, y, 160, 22, m.ready ? tr("Ready for the fight") : tr("Ready"), m.ready, !m.ready))
            net.send_cmd({.kind = CmdKind::ModeAct, .slot = std::uint8_t(ModeAct::Ready)});
        if (hover(ui, W / 2 - 80, y, 160, 22)) mouse_on_hud_ = true;
        y += 26;
    }
    if (!cur.points.empty()) {  // every capture point: its owner's colour, the progress toward a team, seconds still sealed
        const float pw = 64, x0 = W / 2 - float(cur.points.size()) * pw / 2;
        for (std::size_t i = 0; i < cur.points.size(); ++i) {
            const net::NetModePoint& p = cur.points[i];
            const float x = x0 + float(i) * pw;
            fill_rect(r_, x + 2, y, pw - 4, 20, {12, 14, 22, 200});
            fill_circle(r_, x + 12, y + 10, 7, p.owner == 2 ? Rgba{150, 150, 150, 255} : team_colour(p.owner), 14);
            const std::string s = p.sealed_s ? std::format("{} s", int(p.sealed_s)) : p.pct ? std::format("{}%", int(p.pct)) : std::string("—");
            text(r_, x + 22, y + 5, s, p.pct && p.toward != 2 ? team_colour(p.toward) : Rgba{220, 220, 220, 255});
        }
        y += 22;
    }
    // ---- my part: charms, shells, treats, a pledge, ablaze, the Mantle
    std::string mine;
    for (const std::uint8_t c : m.charms)
        if (c < augments().size()) mine += (mine.empty() ? tr("Charms:") + " " : std::string(", ")) + tr(augments()[c].name);
    if (m.treats) mine += (mine.empty() ? "" : "   ") + trf("Pup Treats: {}", int(m.treats));
    if (m.shells || m.brawler[2]) mine += (mine.empty() ? "" : "   ") + trf("Tide Shells: {} (brawlers {}, attack {}, health {})", m.shells, int(m.brawler[2]), int(m.brawler[0]), int(m.brawler[1]));
    if (m.quest) {
        std::string what = tr("a Spirit Seal");
        for (const net::NetUnit& u : cur.units)
            if (u.id == m.quest_unit && u.name_id < std::size(net::kMobNames)) what = tr(net::kMobNames[u.name_id]);
        mine += (mine.empty() ? "" : "   ") + (m.quest == 1 ? trf("Spirit Pledge: take {}", what) : trf("Spirit Pledge: hold {}", what));
    }
    if (m.ablaze) mine += (mine.empty() ? "" : "   ") + tr("Ablaze!");
    if (m.mantle) mine += (mine.empty() ? "" : "   ") + tr("Mantle of the Avatar");
    if (!mine.empty()) {
        const std::string s = fit_text(mine, W - 900);
        const float w = text_w(s) + 20;
        fill_rect(r_, W / 2 - w / 2, y, w, 20, {12, 14, 22, 200});
        text(r_, W / 2 - w / 2 + 10, y + 4, s, {200, 230, 255});
        y += 22;
    }
    if ((m.shells || m.brawler[2]) && !net.spectator) {  // hire / upgrade the team's brawlers (Black Market Brawlers)
        static constexpr const char* kHire[] = {"Hire a brawler", "Brawlers: attack", "Brawlers: health"};
        for (int a = 0; a < 3; ++a) {
            const float bx = W / 2 - 240 + float(a) * 162;
            if (button(r_, ui, bx, y, 156, 22, tr(kHire[a])))
                net.send_cmd({.kind = CmdKind::ModeAct, .slot = std::uint8_t(ModeAct::Hire), .item = std::int16_t(a)});
            if (hover(ui, bx, y, 156, 22)) mouse_on_hud_ = true;
        }
    }
    // ---- the offer to pick: a card each (a click takes it), a redraw under each
    if (!m.offer_kind || !m.offer_n || net.spectator) return;
    static constexpr const char* kTitle[] = {"", "Choose a charm", "Elemental Forge: choose a stat", "Elemental Forge: choose an item", "Avatar Scroll: choose an ultimate"};
    const int n = std::min<int>(m.offer_n, 6);
    const float cw = 220, ch = 128, gap = 12, total = float(n) * cw + float(n - 1) * gap, x0 = W / 2 - total / 2, y0 = H * 0.32f;
    fill_rect(r_, x0 - 12, y0 - 40, total + 24, ch + 84, {8, 10, 18, 225});
    rect(r_, x0 - 12, y0 - 40, total + 24, ch + 84, {200, 170, 90, 255});
    if (hover(ui, x0 - 12, y0 - 40, total + 24, ch + 84)) mouse_on_hud_ = true;
    const std::string head = std::format("{} — {} s   {}", tr(kTitle[std::min<int>(m.offer_kind, 4)]), (m.offer_left_ms + 999) / 1000, trf("Redraws left: {}", int(m.rerolls)));
    text(r_, W / 2 - text_w(head, 1.5f) / 2, y0 - 32, head, {255, 225, 150}, 1.5f);
    static constexpr Rgba kRarity[] = {{205, 160, 110, 255}, {110, 220, 150, 255}, {190, 150, 255, 255}};  // clay, jade, spirit-glass
    for (int i = 0; i < n; ++i) {
        const float x = x0 + float(i) * (cw + gap);
        const std::int16_t what = m.offer[i];
        std::string name, desc;
        Rgba col{230, 230, 240, 255};
        if (m.offer_kind == 1 && what >= 0 && std::size_t(what) < augments().size()) {
            const AugmentDef& a = augments()[std::size_t(what)];
            name = tr(a.name), desc = tr(a.desc), col = kRarity[std::min<int>(a.rarity, 2)];
        } else if (m.offer_kind == 2 && what >= 0 && std::size_t(what) < forge_stats().size()) {
            name = tr(forge_stats()[std::size_t(what)].name);
        } else if (m.offer_kind == 3 && what >= 0 && std::size_t(what) < kItems.size()) {
            name = tr(kItems[std::size_t(what)].name), desc = tr(kItems[std::size_t(what)].info);
        } else if (m.offer_kind == 4 && what >= 0 && std::size_t(what) < champions().size()) {
            const ChampionDef& c = champions()[std::size_t(what)];
            const SkillDef* u = ultimate_of(c);
            name = u ? tr(u->name) : tr(c.name), desc = std::format("{} — {}", tr(c.name), u ? tr(u->desc) : std::string());
        }
        const bool hov = hover(ui, x, y0, cw, ch);
        fill_rect(r_, x, y0, cw, ch, hov ? Rgba{40, 38, 30, 255} : Rgba{22, 22, 32, 255});
        rect(r_, x, y0, cw, ch, col);
        text(r_, x + 8, y0 + 8, fit_text(name, cw - 16, 1.25f), col, 1.25f);
        float ly = y0 + 30;
        for (const std::string& l : wrap_lines(desc, cw - 16)) {
            if (ly > y0 + ch - 14) break;
            text(r_, x + 8, ly, l, {200, 200, 210}), ly += 13;
        }
        if (hov && ui.clicked) ui.clicked = false, net.send_cmd({.kind = CmdKind::ModeAct, .slot = std::uint8_t(ModeAct::Pick), .item = std::int16_t(i)});
        if (m.offer_kind != 2 && m.rerolls > 0 && button(r_, ui, x + cw / 2 - 50, y0 + ch + 6, 100, 22, tr("Redraw")))
            net.send_cmd({.kind = CmdKind::ModeAct, .slot = std::uint8_t(ModeAct::Redraw), .item = std::int16_t(i)});
    }
}

}  // namespace em
