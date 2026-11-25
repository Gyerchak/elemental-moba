// [U-179][U-199] Loading screen with splash arts, and the post-game statistics.
#include "net/ranking.hpp"
#include <algorithm>
#include <format>
#include <map>

#include "client/app.hpp"
#include "client/locale.hpp"
#include "client/skill_text.hpp"

namespace em {

using namespace gfx;

namespace {
// [U-587] a player's loadout in one line: Q option · specials · keystone · tree (its nodes) · runes (· classic runes / masteries)
std::string loadout_line(const net::FinalRow& r) {
    auto skill = [](std::span<const SkillDef> list, int i) { return i >= 0 && i < int(list.size()) ? tr(list[std::size_t(i)].name) : std::string("-"); };
    const Loadout& lo = r.loadout;
    // [U-626] the keystone, tree, nodes and shards each with their icon
    const KeystoneDef* ks = lo.keystone >= 0 && lo.keystone < int(keystones().size()) ? &keystones()[std::size_t(lo.keystone)] : nullptr;
    std::string s = std::format("Q: {} · G: {} · H: {} · {}", skill(q_options(), r.q), skill(specials(), r.f), skill(specials(), r.g),
                                ks ? loadout_icon("keystones", ks->name, ks->mod.key) + loc::tr(ks->name) : loc::tr("no keystone"));
    if (lo.aspects) s += std::format(" · {}: {}", loc::tr("Aspects"), aspects_text(r.champ, lo.aspects));  // [U-680] [fin-aspects]  [final-look] (before the long tree / rune lists: the line was cut before it)
    if (lo.tree >= 0 && lo.tree < kMaxSpecTrees) {
        const auto& tree = spec_trees()[std::size_t(lo.tree)];
        std::string nodes;
        for (int t = 0; t < 3; ++t)
            if (lo.nodes[std::size_t(t)] >= 0) {
                const SpecNode& n = tree.tiers[std::size_t(t)][std::size_t(lo.nodes[std::size_t(t)])];
                nodes += (nodes.empty() ? "" : ", ") + loadout_icon("loadout", n.name, n.mod.key) + tr(n.name);
            }
        s += std::format(" · {}{} ({})", loadout_icon("loadout", tree.name, StatKey::Count), tr(tree.name), nodes.empty() ? "-" : nodes);
    }
    std::string runes;
    for (int sl = 0; sl < 3; ++sl)
        if (lo.runes[std::size_t(sl)] >= 0 && lo.runes[std::size_t(sl)] < kMaxShards) {
            const RuneDef& sh = shards()[std::size_t(sl)][std::size_t(lo.runes[std::size_t(sl)])];
            runes += (runes.empty() ? "" : ", ") + stat_icon(sh.mod.key) + tr(sh.name);
        }
    if (!runes.empty()) s += " · " + runes;
    int classic = 0, mastery = 0;
    for (const auto& sec : lo.classic)
        for (std::uint8_t n : sec) classic += n;
    for (std::uint8_t m : lo.masteries) mastery += m;
    if (classic || mastery) s += " · " + loc::trf("classic runes {}, mastery points {}", classic, mastery);
    return s;
}
}  // namespace

// [U-199] every champion's splash art (skin from the network if allowed, else my pack, else a placeholder)
void App::loading(double now_s) {
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(ren_, &w, &h);
    const float W = float(w), H = float(h);
    fill_rect(ren_, 0, 0, W, H, {8, 8, 14, 255});
    // [U-257] a loading picture behind the splashes (one of loading_1…5, chosen by the match start time)
    if (SDL_Texture* bg = res_.texture(std::format("screens/loading_{}.png", 1 + int(std::uint64_t(net_.start_ms / 1000) % 5)))) {
        float tw = 0, th = 0;
        SDL_GetTextureSize(bg, &tw, &th);
        const float sc = std::max(W / tw, H / th);
        const SDL_FRect d{(W - tw * sc) / 2, (H - th * sc) / 2, tw * sc, th * sc};
        SDL_SetTextureColorMod(bg, 90, 90, 100);
        SDL_RenderTexture(ren_, bg, nullptr, &d);
        SDL_SetTextureColorMod(bg, 255, 255, 255);
    }
    std::vector<const RosterEntry*> teams[2];
    for (const auto& [id, e] : net_.roster) teams[std::min<int>(e.team, 1)].push_back(&e);
    for (auto& t : teams) std::ranges::sort(t, {}, [](const RosterEntry* e) { return e->id; });
    // [U-586] hovering a player shows their loadout; holding the scoreboard key shows everyone's
    const bool all = SDL_GetKeyboardState(nullptr)[set_.keys[std::size_t(Action::Score)]];
    const RosterEntry* hovered = nullptr;
    float hover_x = 0, hover_y = 0, hover_w = 0;
    for (int team = 0; team < 2; ++team) {
        const float cw = std::min(220.f, (W - 40) / std::max<float>(1, float(teams[team].size())));
        for (std::size_t k = 0; k < teams[team].size(); ++k) {
            const RosterEntry& e = *teams[team][k];
            const float x = 20 + float(k) * cw, y = team == 0 ? H / 2 + 10 : 40, ch = H / 2 - 60;
            SDL_Texture* splash = nullptr;
            // [fin-ui][U-98] the same rules as the model in the match (groups, per champion, per server)
            const std::string_view cname = champions()[std::size_t(e.champ)].name;
            const std::string& mine = set_.prefs(cname).skin;
            const int policy = e.id == net_.my_unit ? 2 : set_.skin_policy(e.team == net_.my_team ? Settings::SkinWho::Ally : Settings::SkinWho::Enemy, e.name, cname);
            if (auto it = net_.skins.find(e.id); policy == 1 && it != net_.skins.end()) splash = res_.texture_from_bmp(e.id, it->second);  // [U-200]
            if (!splash) splash = res_.champion_splash(e.champ, policy == 2 ? mine : "");

            fill_rect(ren_, x, y, cw - 10, ch, {24, 24, 34, 255});
            if (splash) {
                const SDL_FRect d{x, y, cw - 10, ch};
                SDL_RenderTexture(ren_, splash, nullptr, &d);
            } else {
                view_->draw_icon(e.champ, x + (cw - 10) / 2 - 60, y + ch / 2 - 80, 120, false);
            }
            rect(ren_, x, y, cw - 10, ch, e.team == net_.my_team ? Rgba{90, 200, 110} : Rgba{220, 80, 70});
            fill_rect(ren_, x + 1, y + ch - 70, cw - 12, 69, {0, 0, 0, 150});  // (readable over any splash)
            view_->draw_special_icons(e, x + 6, y + ch - 66, 28);  // [U-586] Q / G / H under the splash
            text(ren_, x + 6, y + ch - 30, fit_text(e.name, cw - 22), {255, 255, 255});
            text(ren_, x + 6, y + ch - 16, fit_text(tr(champions()[std::size_t(e.champ)].name), cw - 22), {200, 200, 220});
            if (all) view_->draw_loadout_card(e, x + 4, y + 4, cw - 18, true, e.team == net_.my_team);
            else if (hover(ui_, x, y, cw - 10, ch)) hovered = &e, hover_x = x, hover_y = y, hover_w = cw - 10;
        }
    }
    const std::string t = std::format("{}{}", tr("Loading"), std::string(std::size_t(int(now_s * 3) % 4), '.'));
    text(ren_, W / 2 - text_w(t, 2) / 2, H / 2 - 16, t, {255, 220, 140}, 2);
    const std::string help = trf("Hover a player: their loadout   ·   hold {}: everyone's", SDL_GetScancodeName(set_.keys[std::size_t(Action::Score)]));
    fill_rect(ren_, W / 2 - text_w(help) / 2 - 8, H - 26, text_w(help) + 16, 20, {0, 0, 0, 170});
    text(ren_, W / 2 - text_w(help) / 2, H - 20, help, {220, 220, 230});
    if (hovered) {  // [U-586] the full card beside the hovered splash (kept on the screen)
        const float cw = 320, cx = hover_x + hover_w + 8 + cw <= W ? hover_x + hover_w + 8 : std::max(4.f, hover_x - cw - 8);
        view_->draw_loadout_card(*hovered, cx, std::clamp(hover_y, 4.f, H - 400), cw, false, hovered->team == net_.my_team);
    }
}

// [U-179] statistics of the match + what every keystone did
void App::postgame() {
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(ren_, &w, &h);
    const float W = float(w), H = float(h);
    const bool won = net_.winner == net_.my_team || net_.spectator;
    const std::string title = net_.spectator ? std::format("{} {}", net_.winner == 0 ? tr("Fire Nation") : tr("Earth Nation"), tr("wins"))  // [U-584] watched
                                             : won ? tr("VICTORY") : tr("DEFEAT");
    text(ren_, W / 2 - text_w(title, 4) / 2, 20, title, won ? Rgba{255, 220, 100} : Rgba{255, 90, 90}, 4);
    const float x = 30;
    float y = 80;
    // [U-587] what the table shows: the statistics, the damage record ([U-520] also while Alt is held), the loadouts + keystone effects
    const bool record = post_view_ == 1 || (SDL_GetModState() & SDL_KMOD_ALT) != 0, loadouts = post_view_ == 2 && !record;
    // [U-626] a column title with its icon when there is room for it (a long translation keeps only the word)
    auto col = [](const std::string& icon, const std::string& word, std::size_t width) {
        std::size_t chars = 0;
        for (unsigned char c : word) chars += (c & 0xC0) != 0x80;
        if (chars + 3 <= width) return icon + word;
        if (chars < width) return word;
        std::string cut;  // [fin-ui] a Polish word wider than its column ran into the next one: cut to fit
        std::size_t n = 0;
        for (unsigned char c : word) {
            n += (c & 0xC0) != 0x80;
            if (n > width - 1) break;
            cut += char(c);
        }
        return cut;
    };
    // [U-592] (record columns: "Before def." and "Best auto" are wider than 10 / 9: they ran into the column before)
    const std::string head = record ? std::format("{:<22}{:>12}{:>14}{:>12}{:>12}{:>14}{:>12}{:>12}{:>15}{:>11}{:>11}", tr("Player"), col(stat_icon(StatKey::Attack), tr("Dealt"), 12),
                                                  col("", tr("Before def."), 14), col(stat_icon(StatIcon::Mitigated), tr("Stopped"), 12), col(stat_icon(StatIcon::DamageTaken), tr("Taken"), 12),
                                                  col("", tr("Before def."), 14), col(stat_icon(StatIcon::Mitigated), tr("Stopped"), 12), col("", tr("Best hit"), 12), col("", tr("Best auto"), 15),
                                                  col(stat_icon(StatIcon::Minions), tr("Minions"), 11), col("", tr("Monsters"), 11))
                                    : std::format("{:<22}{:>5}{:>12}{:>6}{:>8}{:>9}{:>9}{:>9}{:>9}{:>8}   {}", tr("Player"), col(stat_icon(StatIcon::Experience), tr("Lvl"), 5), "K / D / A",
                                         col(stat_icon(StatIcon::Minions), "CS", 6), col(stat_icon(StatIcon::Gold), tr("Gold"), 8), col(stat_icon(StatKey::Attack), tr("Dmg"), 9),
                                         col(stat_icon(StatIcon::DamageTaken), tr("Taken"), 9), col(stat_icon(StatIcon::Healing), tr("Heal"), 9),
                                         col(stat_icon(StatIcon::Shield), tr("Shield"), 9), col(stat_icon(StatIcon::TrueSight), tr("Vision"), 8), tr("Keystone (impact)"));  // ([sec-vision] [U-688] the vision score)
    {
        constexpr const char* kViews[] = {"Statistics", "Damage record (Alt)", "Loadouts and keystones"};
        for (int v = 0; v < 3; ++v)
            if (button(ren_, ui_, x + 420 + float(v) * 214, 52, 208, 22, tr(kViews[v]), post_view_ == v)) post_view_ = v;
    }
    text(ren_, x, y, loadouts ? tr("Player                  Loadout  /  what the keystone did: in all · best once · times · gold · XP of kills it helped") : head, {255, 255, 255});
    y += 18;
    for (int team = 0; team < 2; ++team) {
        fill_rect(ren_, x - 6, y - 2, W - 48, 2, team == 0 ? hex(0xd8402a) : hex(0x4f9a35));
        y += 6;
        for (const net::FinalRow& r : net_.final_stats) {
            if (r.team != team) continue;
            const auto e = net_.roster.find(r.unit);
            const std::string who = e != net_.roster.end() ? e->second.name : "?";
            std::string ks = "-";
            if (r.keystone >= 0 && r.keystone < std::int8_t(keystones().size())) {
                const KeystoneDef& k = keystones()[std::size_t(r.keystone)];
                ks = std::format("{}{} ({} {})", loadout_icon("keystones", k.name, k.mod.key), tr(k.name), r.keystone_impact, tr(k.impact));  // [U-626]
            }
            const std::string line = record ? std::format("{:<22}{:>12}{:>14}{:>12}{:>12}{:>14}{:>12}{:>12}{:>15}{:>11}{:>11}", who.substr(0, 21), r.dmg_champs, r.dealt_pre, std::max(0, r.dealt_pre - r.dmg_champs),
                                                          r.dmg_taken, r.taken_pre, std::max(0, r.taken_pre - r.dmg_taken), r.highest_hit, r.highest_auto, r.dmg_minions, r.dmg_monsters)
                                            : std::format("{:<22}{:>5}{:>12}{:>6}{:>8}{:>9}{:>9}{:>9}{:>9}{:>8}   {}", who.substr(0, 21), r.level,
                                                 std::format("{}/{}/{}", r.kills, r.deaths, r.assists), r.cs, r.gold, r.dmg_champs,
                                                 r.dmg_taken, r.healing, r.shielding, std::format("{:.1f}", r.vscore / 10.0), ks);
            if (loadouts) {  // [U-587] two lines: the loadout, then what its keystone did
                text(ren_, x, y, fit_text(std::format("{:<22}{}", who.substr(0, 21), loadout_line(r)), W - 420), r.unit == net_.my_unit ? Rgba{255, 230, 120} : Rgba{220, 220, 230});
                if (r.keystone >= 0 && r.keystone < std::int8_t(keystones().size())) {
                    const KeystoneDef& k = keystones()[std::size_t(r.keystone)];
                    text(ren_, x + text_w(std::string(22, ' ')), y + 15, fit_text(trf("{}: {} {} · best {} · {} times · {} gold · {} XP", tr(k.name), r.keystone_impact, tr(k.impact), r.ks_best, r.ks_uses, r.ks_gold, r.ks_xp), W - 600),
                         {170, 210, 255});
                }
                y += 16;
            } else {
                text(ren_, x, y, line, r.unit == net_.my_unit ? Rgba{255, 230, 120} : Rgba{220, 220, 230});
            }
            // items (icons) [U-257]
            float ix = W - 360;
            for (std::int16_t it : r.items) {
                if (it >= 0) draw_item_icon(ren_, it, ix, y - 2, 16);
                ix += 20;
            }
            if (r.lp_after >= 0)  // [U-276] LP won / lost
                text(ren_, ix + 6, y, std::format("{:+} LP  {}", r.lp_delta, tr_rank(net::tier_name(r.lp_after))), r.lp_delta >= 0 ? Rgba{120, 230, 120} : Rgba{255, 120, 110});
            y += 18;
        }
        y += 12;
    }
    // ---------------------------------------------------------------- [U-371] graphs (one axis; team hue + my line brighter;
    // a legend with the names, crosshair + values under the mouse) and the chat
    const float gx = x + 44, gw = std::min(W - 420.f, 1100.f), gtop = y + 30, gh = std::max(90.f, H - 126 - gtop - 18);
    static constexpr const char* kKinds[] = {"Gold", "XP", "Gold lead", "Damage dealt", "Damage taken", "Healing", "CS"};
    for (int k = 0; k < 7; ++k)
        if (button(ren_, ui_, x + float(k) * 104, y, 100, 22, tr(kKinds[k]), graph_kind_ == k)) graph_kind_ = k;
    if (button(ren_, ui_, x + 7 * 104 + 12, y, 150, 22, graph_teams_ ? tr("Whole teams") : tr("Each player"), graph_teams_)) graph_teams_ = !graph_teams_;  // [U-585]
    if (!net_.timeline.empty() && gh > 60) {
        auto value = [&](const net::NetTimeline& q) -> std::int64_t {
            switch (graph_kind_) {
                case 1: return q.xp;
                case 3: return q.dealt;
                case 4: return q.taken;
                case 5: return q.healing;
                case 6: return q.cs;
                default: return q.gold;
            }
        };
        auto team_of = [&](std::uint32_t unit) {
            const auto f = std::ranges::find_if(net_.final_stats, [&](const net::FinalRow& r) { return r.unit == unit; });
            return f != net_.final_stats.end() ? int(f->team) : 1;
        };
        // one line per player (key = unit), or [U-585] per team (key = team: the sum of its players at each moment)
        std::int64_t maxv = 1, minv = 0, end_ms = 1;
        std::map<std::uint32_t, std::map<std::int32_t, std::int64_t>> lines;
        for (const net::NetTimeline& q : net_.timeline) {
            lines[graph_teams_ ? std::uint32_t(team_of(q.unit)) : q.unit][q.ms] += value(q);
            end_ms = std::max<std::int64_t>(end_ms, q.ms);
        }
        int my_side = net_.my_team;
        for (const net::FinalRow& r : net_.final_stats)
            if (r.unit == net_.my_unit) my_side = r.team;
        std::map<std::int32_t, std::int64_t> lead;  // Gold lead: Fire minus Earth, one line
        if (graph_kind_ == 2) {
            for (const net::NetTimeline& q : net_.timeline) {
                const auto f = std::ranges::find_if(net_.final_stats, [&](const net::FinalRow& r) { return r.unit == q.unit; });
                if (f != net_.final_stats.end()) lead[q.ms] += f->team == 0 ? q.gold : -std::int64_t(q.gold);
            }
            for (const auto& [ms, v] : lead) maxv = std::max(maxv, std::abs(v));
            minv = -maxv;
        } else {
            for (const auto& [key, pts] : lines)
                for (const auto& [ms, v] : pts) maxv = std::max(maxv, v);
        }
        auto px = [&](std::int64_t ms) { return gx + gw * float(ms) / float(end_ms); };
        auto py = [&](std::int64_t v) { return gtop + gh - gh * float(v - minv) / float(std::max<std::int64_t>(1, maxv - minv)); };
        for (int i = 0; i <= 4; ++i) {  // recessive grid
            const std::int64_t v = minv + (maxv - minv) * i / 4;
            line(ren_, gx, py(v), gx + gw, py(v), {70, 70, 85, 120});
            text(ren_, x - 4, py(v) - 4, std::format("{}", v), {150, 150, 165});
        }
        for (std::int64_t m = 0; m <= end_ms; m += std::max<std::int64_t>(60'000, end_ms / 8 / 60'000 * 60'000))
            text(ren_, px(m) - 8, gtop + gh + 4, std::format("{}'", m / 60'000), {150, 150, 165});
        const Rgba kFire = hex(0xD8622A), kEarth = hex(0x3F8FE0);  // (checked for colour blindness and on the dark surface)
        const float lx = gx + gw + 16;
        std::uint32_t hot = 0;
        auto line_name = [&](std::uint32_t key) {
            if (graph_teams_) return key == 0 ? tr("Fire Nation") : tr("Earth Nation");
            const auto e = net_.roster.find(key);
            return e != net_.roster.end() ? e->second.name : std::string("?");
        };
        if (graph_kind_ != 2) {  // the legend: every name with its line's colour; pointing at one lifts its line
            float ly = gtop;
            for (const auto& [key, pts] : lines) {
                const bool mine = graph_teams_ ? int(key) == my_side : key == net_.my_unit;
                fill_rect(ren_, lx, ly + 3, 14, 3, (graph_teams_ ? int(key) : team_of(key)) == 0 ? kFire : kEarth);
                text(ren_, lx + 20, ly, fit_text(line_name(key), 170), mine ? Rgba{255, 255, 255} : Rgba{190, 190, 200});
                if (hover(ui_, lx, ly - 2, 190, 15)) hot = key + 1;  // (+1: team 0 is a key too)
                ly += 15;
            }
            for (const auto& [key, pts] : lines) {
                const bool mine = graph_teams_ ? int(key) == my_side : key == net_.my_unit, lifted = key + 1 == hot;
                Rgba c = (graph_teams_ ? int(key) : team_of(key)) == 0 ? kFire : kEarth;
                c = with_alpha(c, mine || lifted ? 255 : hot ? 60 : 150);
                std::int32_t pm = -1;
                std::int64_t pv = 0;
                for (const auto& [ms, v] : pts) {
                    if (pm >= 0) {
                        const float x0 = px(pm), y0 = py(pv), x1 = px(ms), y1 = py(v);
                        line(ren_, x0, y0, x1, y1, c), line(ren_, x0, y0 + 1, x1, y1 + 1, c);
                        if (mine || lifted) line(ren_, x0, y0 - 1, x1, y1 - 1, mixc(c, {255, 255, 255, 255}, 40));
                    }
                    pm = ms, pv = v;
                }
            }
        } else {
            std::int64_t pm = -1, pv = 0;
            line(ren_, gx, py(0), gx + gw, py(0), {170, 170, 180, 200});
            for (const auto& [ms, v] : lead) {
                if (pm >= 0) {
                    const Rgba c = v >= 0 ? kFire : kEarth;
                    line(ren_, px(pm), py(pv), px(ms), py(v), c), line(ren_, px(pm), py(pv) + 1, px(ms), py(v) + 1, c);
                }
                pm = ms, pv = v;
            }
            text(ren_, lx, gtop, tr("Above the middle: Fire leads"), {190, 190, 200});
            text(ren_, lx, gtop + 15, tr("Below the middle: Earth leads"), {190, 190, 200});
        }
        // ---- under the mouse: a crosshair and the values
        if (hover(ui_, gx, gtop, gw, gh)) {
            const std::int64_t ms = std::int64_t((ui_.mx - gx) / gw * float(end_ms));
            const std::int64_t snap = (ms + 7'500) / 15'000 * 15'000;
            line(ren_, px(snap), gtop, px(snap), gtop + gh, {230, 230, 235, 160});
            std::vector<std::pair<std::int64_t, std::string>> rows;
            if (graph_kind_ == 2) {
                if (auto it = lead.find(std::int32_t(snap)); it != lead.end()) rows.push_back({0, std::format("{}", it->second)});
            } else {
                for (const auto& [key, pts] : lines)
                    if (const auto q = pts.find(std::int32_t(snap)); q != pts.end()) rows.push_back({q->second, std::format("{:>7}  {}", q->second, line_name(key))});
                std::ranges::sort(rows, std::greater<>{}, [](const auto& a) { return a.first; });
            }
            const float tw = 230, th = 18 + float(rows.size()) * 14;
            const float tx = std::min(px(snap) + 10, gx + gw - tw);
            fill_rect(ren_, tx, gtop + 4, tw, th, {18, 18, 28, 240});
            text(ren_, tx + 6, gtop + 8, std::format("{}:{:02}", snap / 60'000, snap / 1000 % 60), {255, 255, 255});
            float ty = gtop + 22;
            for (const auto& [v, s] : rows) {
                text(ren_, tx + 6, ty, fit_text(s, tw - 12), {220, 220, 230});
                ty += 14;
            }
        }
    }
    if (history_view_) {  // [U-587] a match of the history: only the way back
        if (button(ren_, ui_, W / 2 - 160, H - 70, 320, 44, tr("Back to the match history"))) {
            history_view_ = false;
            net_.final_stats.clear(), net_.timeline.clear(), net_.roster.clear();
            net_.winner = -1, net_.my_unit = 0, net_.spectator = false;
            go(Screen::Replays);
        }
        return;
    }
    // ---- the chat stays open after the match
    {
        const float cx = W - 620, cy = H - 124;
        float ly = cy - 4;
        std::size_t shown = 0;
        for (auto it = net_.chat.rbegin(); it != net_.chat.rend() && shown < 2; ++it, ++shown, ly -= 14)
            text(ren_, 30, H - 84 - float(shown) * 14, fit_text(it->channel == net::Chat::System ? tr_server(it->text) : it->text, W / 2 - 200), {200, 200, 210});  // ([U-182])
        (void)cx;
        if (text_field(ren_, ui_, 61, 30, H - 58, W / 2 - 200, post_chat_, tr("Chat (Enter sends)")) && !post_chat_.empty()) {
            net_.send_chat(net::Chat::All, post_chat_);
            post_chat_.clear();
        }
    }
    const bool lobby_ready = net_.back_in_lobby || net_.state != NetClient::State::Match;
    const bool auto_on = opt_.autotest_s > 0 && lobby_ready && SDL_getenv("EM_AUTO_CONTINUE");  // (a test: the next match on the same server)
    if (auto_on) autotest_picked_ = autotest_started_ = false;
    if (button(ren_, ui_, W / 2 - 160, H - 70, 320, 44, lobby_ready ? tr("Continue") : tr("Continue (waiting for the lobby…)"), false, lobby_ready) || auto_on) {
        net_.state = NetClient::State::Lobby;
        net_.winner = -1;
        net_.final_stats.clear();
        ready_ = false;
        ban_pick_ = -1;  // [U-636] (a new ban phase)
        go(Screen::ChampSelect);
    }
    if (button(ren_, ui_, W - 230, H - 70, 200, 44, tr("Leave"))) {
        net_.disconnect();
        stop_server();
        go(Screen::Menu);
    }
}

}  // namespace em
