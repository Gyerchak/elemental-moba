// [U-371][U-755] The post-game graphs. One picked statistic at a time:
//  - a line chart (the totals over the match, or their rate per minute): a line per player, or per team (sums); ONE y axis;
//  - leads: a team's total minus the others', around a neutral zero line;
//  - single values (highest hit, highest autoattack): a bar list, the biggest first.
// A team keeps its colour (the game's team colours) for all its lines; the players of a team are told apart by the lightness AND by the
// marker's shape (and a dash after five), never by colour alone. Lines are 2 px, markers 9 px, the grid is quiet (3 … 5 lines, labelled),
// time is on x. A legend is always there; labels and the tooltip use the normal text colours. The mouse on the chart: a vertical cursor
// line and a tooltip with every line's value at that time.
#include <algorithm>
#include <cmath>
#include <format>
#include <map>

#include "client/app.hpp"
#include "client/presentation.hpp"
#include "client/game_view.hpp"  // team_colour_for, team_display_name
#include "client/locale.hpp"

namespace em {

using namespace gfx;

namespace {

enum class Qty : std::uint8_t { Gold, Xp, Dealt, Taken, Healing, Cs, Minions, Monsters, BestHit, BestAuto };
enum class Form : std::uint8_t { Total, PerMin, Lead, Bars };
struct Kind {
    const char* name;
    Qty stat;
    Form form;
};
// (the order of the picker: the SPEC's list [U-371])
constexpr Kind kKinds[] = {
    {"Gold", Qty::Gold, Form::Total},
    {"XP", Qty::Xp, Form::Total},
    {"Gold lead", Qty::Gold, Form::Lead},
    {"XP lead", Qty::Xp, Form::Lead},
    {"Damage dealt", Qty::Dealt, Form::Total},
    {"Healing", Qty::Healing, Form::Total},
    {"Highest hit", Qty::BestHit, Form::Bars},
    {"Highest autoattack", Qty::BestAuto, Form::Bars},
    {"Damage / min", Qty::Dealt, Form::PerMin},
    {"Gold / min", Qty::Gold, Form::PerMin},
    {"CS / min", Qty::Cs, Form::PerMin},
    {"CS", Qty::Cs, Form::Total},
    {"Damage taken", Qty::Taken, Form::Total},
    {"Damage taken / min", Qty::Taken, Form::PerMin},
    {"Damage to minions", Qty::Minions, Form::Total},
    {"Damage to monsters", Qty::Monsters, Form::Total},
};
constexpr int kNumKinds = int(std::size(kKinds));

// [U-776] Keep data colours reserved for the series and the player's own row.
constexpr auto kText = chrome::paper, kMine = chrome::brass, kDimText = chrome::soft;
constexpr auto kSurface = chrome::ink, kPanel = chrome::panel, kEdge = chrome::line, kActive = chrome::jade;
constexpr float kMarker = 9;  // px (at least 8)

double stat_of(const net::NetTimeline& q, Qty s) {
    switch (s) {
        case Qty::Gold: return q.gold;
        case Qty::Xp: return q.xp;
        case Qty::Dealt: return q.dealt;
        case Qty::Taken: return q.taken;
        case Qty::Healing: return q.healing;
        case Qty::Cs: return q.cs;
        case Qty::Minions: return q.dmg_minions;
        case Qty::Monsters: return q.dmg_monsters;
        default: return 0;
    }
}

using Points = std::vector<std::pair<std::int32_t, double>>;  // (ms, value) by time
struct Line {
    std::uint32_t key = 0;  // the unit (a team line: the team)
    int team = 0;
    int shape = 0;  // the marker: 0 circle, 1 square, 2 triangle, 3 diamond, 4 plus
    bool dashed = false, mine = false;
    Rgba col;
    std::string name;
    Points pts;
};

struct Axis {
    double lo = 0, hi = 1, step = 1;
};

struct Chart {
    std::vector<Line> lines;
    std::vector<std::int32_t> times;  // every moment a point exists at (sorted)
    Axis y;
    std::int32_t end_ms = 1;
    bool two_team_lead = false;  // one line: the first team minus the second (above zero: the first leads)
    int lead_a = 0, lead_b = 1;  // (those two teams)
    bool decimals = false;
};

// the colour of the idx-th of n players of a team: the team's colour, darker … lighter (never another hue)
Rgba shade(Rgba base, int idx, int n) {
    if (n <= 1) return base;
    const float t = -0.25f + 0.8f * float(idx) / float(n - 1);
    return t < 0 ? mixc(base, {0, 0, 0, 255}, int(-t * 100)) : mixc(base, {255, 255, 255, 255}, int(t * 100));
}

Axis nice_axis(double lo, double hi) {
    if (hi <= lo) hi = lo + 1;
    const double raw = (hi - lo) / 4;  // (about four intervals: 3 … 5 lines)
    const double mag = std::pow(10.0, std::floor(std::log10(raw)));
    double step = mag * 10;
    for (const double m : {1.0, 2.0, 2.5, 5.0, 10.0})
        if (m * mag >= raw) {
            step = m * mag;
            break;
        }
    return {std::floor(lo / step) * step, std::ceil(hi / step) * step, step};
}

std::string axis_label(double v, double step) {
    if (std::abs(v) >= 10'000) {
        std::string s = std::format("{:.1f}", v / 1000);
        if (s.ends_with(".0")) s.resize(s.size() - 2);
        return s + "k";
    }
    if (step < 1 || std::fmod(step, 1.0) != 0) return std::format("{:.1f}", v);
    return std::format("{}", std::int64_t(std::llround(v)));
}

std::string value_text(double v, bool decimals) { return decimals ? std::format("{:.1f}", v) : std::format("{}", std::int64_t(std::llround(v))); }

// ---- what a line is made of: a 2 px line (two triangles), dashed when asked; markers; a filled area
void thick_line(SDL_Renderer* r, float x0, float y0, float x1, float y1, Rgba c, float w = 2) {
    const float dx = x1 - x0, dy = y1 - y0, len = std::hypot(dx, dy);
    if (len < 0.01f) return;
    const float nx = -dy / len * w / 2, ny = dx / len * w / 2;
    fill_tri(r, {x0 + nx, y0 + ny}, {x1 + nx, y1 + ny}, {x1 - nx, y1 - ny}, c);
    fill_tri(r, {x0 + nx, y0 + ny}, {x1 - nx, y1 - ny}, {x0 - nx, y0 - ny}, c);
}
// `run`: how far along the dash pattern the line is (it goes on over the next segment)
void dashed_line(SDL_Renderer* r, float x0, float y0, float x1, float y1, Rgba c, float& run) {
    constexpr float kDash = 8, kGap = 5;
    const float len = std::hypot(x1 - x0, y1 - y0);
    if (len < 0.01f) return;
    float at = 0;
    while (at < len) {
        const float in = std::fmod(run, kDash + kGap);
        const float seg = std::min(len - at, in < kDash ? kDash - in : kDash + kGap - in);
        if (in < kDash) thick_line(r, x0 + (x1 - x0) * at / len, y0 + (y1 - y0) * at / len, x0 + (x1 - x0) * (at + seg) / len, y0 + (y1 - y0) * (at + seg) / len, c);
        at += seg, run += seg;
    }
}
void shape_at(SDL_Renderer* r, float x, float y, int shape, Rgba c, float s) {
    switch (shape) {
        case 1: fill_rect(r, x - s * 0.45f, y - s * 0.45f, s * 0.9f, s * 0.9f, c); break;
        case 2: fill_tri(r, {x, y - s * 0.62f}, {x - s * 0.58f, y + s * 0.46f}, {x + s * 0.58f, y + s * 0.46f}, c); break;
        case 3:
            fill_tri(r, {x, y - s * 0.66f}, {x + s * 0.66f, y}, {x, y + s * 0.66f}, c);
            fill_tri(r, {x, y - s * 0.66f}, {x - s * 0.66f, y}, {x, y + s * 0.66f}, c);
            break;
        case 4:
            fill_rect(r, x - s / 2, y - 1.5f, s, 3, c);
            fill_rect(r, x - 1.5f, y - s / 2, 3, s, c);
            break;
        default: fill_circle(r, x, y, s / 2, c, 16); break;
    }
}
// a marker with a 2 px ring in the surface colour (where lines cross it stays readable)
void marker(SDL_Renderer* r, float x, float y, int shape, Rgba c) {
    shape_at(r, x, y, shape, with_alpha(kSurface, c.a), kMarker + 4);
    shape_at(r, x, y, shape, c, kMarker);
}

// the line's value at a moment (its last point not after it)
double value_at(const Line& l, std::int32_t ms) {
    const auto it = std::ranges::upper_bound(l.pts, ms, {}, &std::pair<std::int32_t, double>::first);
    return it == l.pts.begin() ? 0.0 : std::prev(it)->second;
}

// the rate per minute over the last minute (over the match so far at the start): from a line of totals. The total a minute ago is on the
// straight line between the two points around it (the last point is not on the 15 s grid)
Points per_minute(const Points& cum) {
    Points out;
    for (const auto& [ms, v] : cum) {
        const std::int32_t from = std::max(0, ms - 60'000);
        const auto next = std::ranges::lower_bound(cum, from, {}, &Points::value_type::first);
        double before = next == cum.end() ? v : next->second;
        if (next != cum.begin() && next != cum.end() && next->first != from) {
            const auto prev = std::prev(next);
            before = prev->second + (next->second - prev->second) * double(from - prev->first) / double(next->first - prev->first);
        }
        out.push_back({ms, ms > from ? (v - before) * 60'000.0 / double(ms - from) : 0.0});
    }
    return out;
}

// the lines of a kind from the match's points (the players of final_stats, a line each; or a line per team)
Chart build_chart(const NetClient& net, const Kind& kind, bool by_team, bool colourblind) {
    Chart c;
    struct Who {
        std::uint32_t unit;
        int team;
        ChampId champ;
    };
    std::vector<Who> who;
    for (const net::FinalRow& r : net.final_stats) who.push_back({r.unit, r.team, r.champ});
    std::ranges::sort(who, {}, [](const Who& w) { return std::pair{w.team, w.unit}; });
    std::map<int, int> n_team;
    for (const Who& w : who) ++n_team[w.team];
    std::map<std::uint32_t, const Who*> by_unit;
    for (const Who& w : who) by_unit[w.unit] = &w;
    // totals by unit (or team) over time
    std::map<std::uint32_t, std::map<std::int32_t, double>> cum;
    std::map<int, std::map<std::int32_t, double>> team_sum;
    std::map<std::int32_t, bool> moments;
    for (const net::NetTimeline& q : net.timeline) {
        const auto w = by_unit.find(q.unit);
        if (w == by_unit.end()) continue;
        cum[q.unit][q.ms] += stat_of(q, kind.stat);
        team_sum[w->second->team][q.ms] += stat_of(q, kind.stat);
        moments[q.ms] = true;
        c.end_ms = std::max(c.end_ms, q.ms);
    }
    for (const auto& [ms, ignore] : moments) c.times.push_back(ms);
    auto to_pts = [&](const std::map<std::int32_t, double>& m) {
        Points p(m.begin(), m.end());
        return kind.form == Form::PerMin ? per_minute(p) : p;
    };
    if (kind.form == Form::Lead) {
        std::vector<int> teams;
        for (const auto& [t, m] : team_sum) teams.push_back(t);
        c.two_team_lead = teams.size() == 2;
        if (c.two_team_lead) {
            c.lead_a = teams[0], c.lead_b = teams[1];
            Line l;
            l.team = teams[0], l.name = trf("{} − {}", team_display_name(teams[0]), team_display_name(teams[1]));
            for (const std::int32_t ms : c.times) l.pts.push_back({ms, team_sum[teams[0]][ms] - team_sum[teams[1]][ms]});
            c.lines.push_back(std::move(l));
        } else {  // (more teams: each one's total minus the best of the others)
            int i = 0;
            for (const int t : teams) {
                Line l;
                l.key = std::uint32_t(t), l.team = t, l.shape = i++ % 5, l.col = team_colour_for(t, colourblind), l.name = team_display_name(t);
                for (const std::int32_t ms : c.times) {
                    double best = -1e18;
                    for (const int o : teams)
                        if (o != t) best = std::max(best, team_sum[o][ms]);
                    l.pts.push_back({ms, team_sum[t][ms] - (best < -1e17 ? 0.0 : best)});
                }
                c.lines.push_back(std::move(l));
            }
        }
    } else if (by_team) {
        int i = 0;
        for (const auto& [t, m] : team_sum) {
            Line l;
            l.key = std::uint32_t(t), l.team = t, l.shape = i++ % 5, l.col = team_colour_for(t, colourblind), l.name = team_display_name(t), l.pts = to_pts(m);
            c.lines.push_back(std::move(l));
        }
    } else {
        std::map<int, int> idx;
        for (const Who& w : who) {
            const int i = idx[w.team]++;
            const auto m = cum.find(w.unit);
            if (m == cum.end()) continue;
            Line l;
            l.key = w.unit, l.team = w.team, l.shape = i % 5, l.dashed = i >= 5, l.col = shade(team_colour_for(w.team, colourblind), i, n_team[w.team]);
            l.name = w.champ >= 0 && w.champ < ChampId(champions().size()) ? tr(champions()[std::size_t(w.champ)].name) : std::string("?");
            l.mine = w.unit == net.my_unit;
            l.pts = to_pts(m->second);
            c.lines.push_back(std::move(l));
        }
    }
    // the axis: from zero (leads: zero inside it)
    double lo = 0, hi = 0;
    for (const Line& l : c.lines)
        for (const auto& [ms, v] : l.pts) lo = std::min(lo, v), hi = std::max(hi, v);
    c.y = nice_axis(lo, hi);
    c.decimals = kind.form == Form::PerMin && c.y.step < 10;
    return c;
}

}  // namespace

// [U-755] a team's line / bar colour is team_colour_for; this screen's rectangle is (x, y, w, h): the picker, then the chart and its legend
void App::post_graphs(float x, float y, float w, float h) {
    const float kBtn = h < 320 ? 23.f : 27.f;
    const std::string teams_label = graph_teams_ ? tr("Whole teams") : tr("Each player");
    // Older records may contain only the final rows. Offer the real totals
    // they carry, without inventing XP, lead changes or per-minute samples.
    const bool totals_only = net_.timeline.empty() && !net_.final_stats.empty();
    const auto visible = [totals_only](int k) {
        return !totals_only || kKinds[k].form == Form::Bars || (kKinds[k].form == Form::Total && kKinds[k].stat != Qty::Xp);
    };
    const auto advance = [&](int delta) {
        do graph_kind_ = (graph_kind_ + delta + kNumKinds) % kNumKinds;
        while (!visible(graph_kind_));
    };
    // [U-777] Keep the inline chart picker on one line. The dedicated view
    // separates totals, rates, leads and single hits before choosing a metric.
    const bool compact = post_view_ != 3 || h < 326 || w < 740;
    const float team_w = std::min(w * .25f, std::max(120.f, text_w(teams_label, 1.18f) + 32));
    graph_kind_ = std::clamp(graph_kind_, 0, kNumKinds - 1);
    if (!visible(graph_kind_)) graph_kind_ = 0;
    float by = y;
    if (compact) {
        const float span = std::min(364.f, w - team_w - 12);
        if (button(ren_, ui_, x, by, 32, kBtn, "‹")) advance(-1);
        if (button(ren_, ui_, x + span - 32, by, 32, kBtn, "›")) advance(1);
        const auto name = tr(kKinds[graph_kind_].name);
        const float label = std::min(span - 80, text_w(name, 1.28f));
        text_fit(ren_, x + (span - label) / 2, by + kBtn / 2 - 5, name, label, kText, 1.28f);
        chrome::rule(ren_, x + span + 18, by + kBtn / 2, w - team_w - span - 36);
    } else {
        const std::string groups[] = {tr("Totals"), tr("Per minute"), tr("Team leads"), tr("Best hits")};
        const float group_w = std::min(158.f, (w - team_w - 22) / (totals_only ? 2 : 4));
        float left = x;
        for (auto form : {Form::Total, Form::PerMin, Form::Lead, Form::Bars}) {
            const auto first = std::ranges::find(kKinds, form, &Kind::form);
            if (first == std::end(kKinds) || !visible(int(first - std::begin(kKinds)))) continue;
            const bool on = kKinds[graph_kind_].form == form;
            if (chrome::tab(ren_, ui_, left, by, group_w - 4, kBtn, groups[std::size_t(form)], on) && !on)
                graph_kind_ = int(first - std::begin(kKinds));
            left += group_w;
        }
        const auto selected = kKinds[graph_kind_].form;
        float natural = 0;
        for (int i = 0; i < kNumKinds; ++i)
            if (visible(i) && kKinds[i].form == selected) natural += text_w(tr(kKinds[i].name), 1.18f) + 36;
        by += kBtn + 8;
        left = x;
        for (int i = 0; i < kNumKinds; ++i) {
            if (!visible(i) || kKinds[i].form != selected) continue;
            const auto& name = tr(kKinds[i].name);
            const float size = (text_w(name, 1.18f) + 36) * std::min(1.38f, w / natural);
            if (button(ren_, ui_, left, by, size - 4, kBtn, name, graph_kind_ == i)) graph_kind_ = i;
            left += size;
        }
    }
    const Kind& kind = kKinds[graph_kind_];
    if (kind.form != Form::Lead && button(ren_, ui_, x + w - team_w, y, team_w, kBtn, teams_label, graph_teams_)) graph_teams_ = !graph_teams_;
    const float top = by + kBtn + 15, area_h = y + h - top - 7;
    if (area_h < 70 || w < 200) return;
    chrome::sheet(ren_, x - 4, top - 9, w + 8, area_h + 14, kPanel);  // (the labels and the legend stay readable over the screen's picture)
    // ---- the single values: a sorted bar list
    if (kind.form == Form::Bars || totals_only) {
        struct Bar {
            double v;
            int team, idx, n;
            std::string name;
            bool mine;
        };
        std::vector<Bar> bars;
        std::map<int, int> n_team, idx;
        for (const net::FinalRow& r : net_.final_stats) ++n_team[r.team];
        std::vector<const net::FinalRow*> rows;
        for (const net::FinalRow& r : net_.final_stats) rows.push_back(&r);
        std::ranges::sort(rows, {}, [](const net::FinalRow* r) { return std::pair{r->team, r->unit}; });
        for (const net::FinalRow* r : rows) {
            double v = 0;
            switch (kind.stat) {
                case Qty::Gold: v = r->gold; break;
                case Qty::Cs: v = r->cs; break;
                case Qty::Dealt: v = r->dmg_champs; break;
                case Qty::Taken: v = r->dmg_taken; break;
                case Qty::Healing: v = r->healing; break;
                case Qty::Minions: v = r->dmg_minions; break;
                case Qty::Monsters: v = r->dmg_monsters; break;
                case Qty::BestHit: v = r->highest_hit; break;
                case Qty::BestAuto: v = r->highest_auto; break;
                case Qty::Xp: continue;
            }
            const int i = idx[r->team]++;
            if (graph_teams_) {  // (a team's best)
                const auto same = std::ranges::find_if(bars, [&](const Bar& b) { return b.team == r->team; });
                if (same != bars.end()) {
                    same->v = kind.form == Form::Bars ? std::max(same->v, v) : same->v + v;
                    continue;
                }
                bars.push_back({v, r->team, 0, 1, team_display_name(r->team), false});
            } else {
                bars.push_back({v, r->team, i, n_team[r->team], r->champ >= 0 && r->champ < ChampId(champions().size()) ? tr(champions()[std::size_t(r->champ)].name) : std::string("?"),
                                r->unit == net_.my_unit});
            }
        }
        std::ranges::stable_sort(bars, std::greater<>{}, &Bar::v);
        fill_rect(ren_, x, top, w, area_h, kSurface);
        if (bars.empty()) return;
        double vmax = 1;
        for (const Bar& b : bars) vmax = std::max(vmax, b.v);
        const int cols = std::clamp(int(std::ceil(float(bars.size()) * 15 / (area_h - 8))), 1, std::max(1, int(w / 180)));  // (many players on a small screen: two columns)
        const int per_col = int((bars.size() + std::size_t(cols) - 1) / std::size_t(cols));
        const float cw = (w - 16 - float(cols - 1) * 16) / float(cols), row = std::min(40.f, (area_h - 8) / float(per_col));
        const float inset = std::min(26.f, (area_h - row * per_col) / 2);
        const float sc = std::clamp(row / 20.f, .85f, 1.3f);
        float name_w = 0;
        for (const Bar& b : bars) name_w = std::max(name_w, text_w(b.name, sc));
        name_w = std::min(name_w + 8, cw * 0.35f);
        float val_w = 32.f;
        for (const Bar& b : bars) val_w = std::max(val_w, text_w(std::format("{}", std::int64_t(b.v)), sc)+12);
        for (std::size_t i = 0; i < bars.size(); ++i) {
            const Bar& b = bars[i];
            const float bx0 = x + 8 + float(int(i) / per_col) * (cw + 16), by0 = top + inset + float(int(i) % per_col) * row;
            const float full = std::max(1.f, cw - name_w - val_w - 4), len = std::max(2.f, full * float(b.v / vmax));
            const Rgba col = graph_teams_ ? team_colour_for(b.team, set_.colourblind) : shade(team_colour_for(b.team, set_.colourblind), b.idx, b.n);
            const float bh = std::clamp(row*.45f, 3.f, 12.f), cy = by0 + row/2;
            if (b.mine) fill_rect(ren_, bx0 - 4, by0 + 1, cw + 8, row - 2, with_alpha(chrome::selected, 130));
            text_fit(ren_, bx0, cy - 4 * sc, b.name, name_w - 4, b.mine ? kMine : kText, sc);
            fill_rect(ren_, bx0+name_w, cy-bh/2, full, bh, kPanel);
            if (b.v > 0) {
                fill_rect(ren_, bx0+name_w, cy-bh/2, len, bh, col);
                fill_rect(ren_, bx0+name_w+len-2, cy-bh/2, 2, bh, mixc(col, kText, 55));
            }
            const auto value = std::to_string(std::int64_t(b.v));
            text(ren_, bx0+cw-text_w(value, sc), cy-4*sc, value, b.mine ? kMine : kText, sc);
        }
        return;
    }
    // ---- the line charts
    if (net_.timeline.empty() || net_.final_stats.empty()) {
        text(ren_, x + 8, top + 8, tr("No timeline in this record"), kDimText);
        return;
    }
    const Chart ch = build_chart(net_, kind, graph_teams_, set_.colourblind);
    if (ch.lines.empty() || ch.times.size() < 2) {
        text(ren_, x + 8, top + 8, tr("The match was too short for a graph."), kDimText);
        return;
    }
    const float plot_h = area_h - 22;  // (the time labels under it)
    // the legend: a column (columns when there are many) at the right, each entry a line sample with its marker and the champion's name
    struct Entry {
        std::string name;
        std::size_t line;
    };
    std::vector<Entry> legend;
    if (ch.two_team_lead) {
        legend.push_back({trf("{} ahead (above zero)", team_display_name(ch.lead_a)), 0});
        legend.push_back({trf("{} ahead (below zero)", team_display_name(ch.lead_b)), 0});
    } else {
        for (std::size_t i = 0; i < ch.lines.size(); ++i) legend.push_back({ch.lines[i].mine ? ch.lines[i].name + " (" + tr("you") + ")" : ch.lines[i].name, i});
    }
    const float legend_pitch = std::clamp(plot_h/std::max(1.f, float(legend.size())), 16.f, 24.f);
    const int rows_fit = std::max(1, int(plot_h / legend_pitch));
    const int lcols = int((legend.size() + std::size_t(rows_fit) - 1) / std::size_t(rows_fit));
    float name_w = 0;
    for (const Entry& e : legend) name_w = std::max(name_w, text_w(e.name));
    const float colw = std::min(name_w + 44, std::max(90.f, w * 0.42f / float(lcols)));
    const float legend_w = colw * float(lcols);
    // the y labels' width, then the plot
    std::vector<std::pair<double, std::string>> yticks;
    float lab_w = 0;
    for (double v = ch.y.lo; v <= ch.y.hi + ch.y.step * 0.01; v += ch.y.step) {
        yticks.push_back({v, axis_label(v, ch.y.step)});
        lab_w = std::max(lab_w, text_w(yticks.back().second));
    }
    const float px0 = x + lab_w + 12, pw = std::max(60.f, w - lab_w - 12 - legend_w - 12), py0 = top;
    fill_rect(ren_, px0, py0, pw, plot_h, kSurface);
    const auto X = [&](double ms) { return px0 + pw * float(ms / ch.end_ms); };
    const auto Y = [&](double v) { return py0 + plot_h - plot_h * float((v - ch.y.lo) / (ch.y.hi - ch.y.lo)); };
    for (const auto& [v, label] : yticks) {  // a quiet grid, labelled in the text colour
        line(ren_, px0, Y(v), px0 + pw, Y(v), with_alpha(kEdge, 130));
        text(ren_, px0 - 6 - text_w(label), Y(v) - 7, label, kDimText);
    }
    {  // time: mm:ss at a step that keeps the labels apart
        constexpr std::int32_t kSteps[] = {15, 30, 60, 120, 300, 600, 900, 1800, 3600};
        std::int32_t step_s = kSteps[std::size(kSteps) - 1];
        for (const std::int32_t s : kSteps)
            if (float(ch.end_ms) / 1000.f / float(s) * 62.f <= pw) {
                step_s = s;
                break;
            }
        for (std::int32_t ms = 0; ms <= ch.end_ms; ms += step_s * 1000) {
            line(ren_, X(ms), py0 + plot_h, X(ms), py0 + plot_h + 4, kEdge);
            const std::string t = mm_ss(double(ms) / 1000);
            text(ren_, std::clamp(X(ms) - text_w(t) / 2, px0 - 4, px0 + pw - text_w(t) + 4), py0 + plot_h + 6, t, kDimText);
        }
    }
    // the legend's hover first: pointing at an entry lifts its line, the others fade
    int hot = -1;
    const float lx = px0 + pw + 12;
    for (std::size_t i = 0; i < legend.size(); ++i) {
        const float ex = lx + float(int(i) / rows_fit) * colw, ey = py0 + float(int(i) % rows_fit) * legend_pitch + (legend_pitch-14)/2;
        if (!ch.two_team_lead && hover(ui_, ex, ey + 7 - legend_pitch/2, colw - 4, legend_pitch)) hot = int(legend[i].line);
    }
    const auto alpha = [&](std::size_t i) -> std::uint8_t { return hot < 0 || int(i) == hot ? 255 : 55; };
    // the zero line of the leads (neutral), then the lines
    if (kind.form == Form::Lead) line(ren_, px0, Y(0), px0 + pw, Y(0), {190, 190, 200, 220});
    const float gap_px = pw / float(std::max<std::size_t>(1, ch.times.size() - 1));
    const std::size_t stride = std::max<std::size_t>(1, std::size_t(std::ceil(44.f / gap_px)));  // (markers about 44 px apart, each line's on other points)
    auto draw_line = [&](std::size_t li) {
        const Line& l = ch.lines[li];
        float run = 0;
        for (std::size_t i = 1; i < l.pts.size(); ++i) {
            const float x0 = X(l.pts[i - 1].first), y0 = Y(l.pts[i - 1].second), x1 = X(l.pts[i].first), y1 = Y(l.pts[i].second);
            if (ch.two_team_lead) {  // above zero the first team's colour, below the second's (split where it crosses), a faint area to the zero line
                const double v0 = l.pts[i - 1].second, v1 = l.pts[i].second;
                const Rgba ca = team_colour_for(ch.lead_a, set_.colourblind), cb = team_colour_for(ch.lead_b, set_.colourblind);
                auto piece = [&](float ax, float ay, float bx2, float by2, bool up) {
                    const Rgba c = up ? ca : cb;
                    const float zy = Y(0);
                    fill_tri(ren_, {ax, ay}, {bx2, by2}, {ax, zy}, with_alpha(c, 70)), fill_tri(ren_, {bx2, by2}, {bx2, zy}, {ax, zy}, with_alpha(c, 70));
                    thick_line(ren_, ax, ay, bx2, by2, c);
                };
                if ((v0 >= 0) == (v1 >= 0) || v0 == 0 || v1 == 0) {
                    piece(x0, y0, x1, y1, v0 + v1 >= 0);
                } else {
                    const float t = float(v0 / (v0 - v1)), xm = x0 + (x1 - x0) * t;
                    piece(x0, y0, xm, Y(0), v0 > 0), piece(xm, Y(0), x1, y1, v1 > 0);
                }
                continue;
            }
            const Rgba c = with_alpha(l.col, alpha(li));
            if (l.dashed) dashed_line(ren_, x0, y0, x1, y1, c, run);
            else thick_line(ren_, x0, y0, x1, y1, c);
        }
    };
    auto draw_marks = [&](std::size_t li) {
        const Line& l = ch.lines[li];
        if (ch.two_team_lead) return;
        for (std::size_t i = 0; i < l.pts.size(); ++i)
            if ((i + li) % stride == 0 || i + 1 == l.pts.size()) marker(ren_, X(l.pts[i].first), Y(l.pts[i].second), l.shape, with_alpha(l.col, alpha(li)));
    };
    for (std::size_t i = 0; i < ch.lines.size(); ++i)
        if (int(i) != hot) draw_line(i);
    if (hot >= 0) draw_line(std::size_t(hot));
    for (std::size_t i = 0; i < ch.lines.size(); ++i)
        if (int(i) != hot) draw_marks(i);
    if (hot >= 0) draw_marks(std::size_t(hot));
    rect(ren_, px0, py0, pw, plot_h, kEdge);
    // ---- the legend itself (the names in the text colour; the sample is the line with its marker)
    for (std::size_t i = 0; i < legend.size(); ++i) {
        const float ex = lx + float(int(i) / rows_fit) * colw, ey = py0 + float(int(i) % rows_fit) * legend_pitch + (legend_pitch-14)/2;
        const Line& l = ch.lines[legend[i].line];
        Rgba c = ch.two_team_lead ? team_colour_for(i == 0 ? ch.lead_a : ch.lead_b, set_.colourblind) : l.col;
        c = with_alpha(c, alpha(legend[i].line));
        if (hot == int(legend[i].line)) fill_rect(ren_, ex-4, ey+8-legend_pitch/2, colw-2, legend_pitch-2, {39, 67, 80});
        float run = 0;
        if (l.dashed && !ch.two_team_lead) dashed_line(ren_, ex, ey + 7, ex + 26, ey + 7, c, run);
        else thick_line(ren_, ex, ey + 7, ex + 26, ey + 7, c);
        if (!ch.two_team_lead) marker(ren_, ex + 13, ey + 7, l.shape, c);
        text_fit(ren_, ex+32, ey+2, legend[i].name, colw-38, l.mine && !ch.two_team_lead ? kMine : kText);
    }
    // ---- the mouse on the plot: a vertical cursor line (on the nearest point in time) and every line's value then
    if (hover(ui_, px0, py0, pw, plot_h)) {
        const double want = double(ui_.mx - px0) / pw * ch.end_ms;
        std::int32_t snap = ch.times.front();
        for (const std::int32_t t : ch.times)
            if (std::abs(double(t) - want) < std::abs(double(snap) - want)) snap = t;
        line(ren_, X(snap), py0, X(snap), py0 + plot_h, {230, 230, 235, 170});
        struct Row {
            double v;
            std::string value, name;
            Rgba col;
        };
        std::vector<Row> rows;
        for (const Line& l : ch.lines) {
            const double v = value_at(l, snap);
            const Rgba c = ch.two_team_lead ? team_colour_for(v >= 0 ? ch.lead_a : ch.lead_b, set_.colourblind) : l.col;
            rows.push_back({v, ch.two_team_lead ? std::format("{:+}", std::int64_t(std::llround(v))) : value_text(v, ch.decimals), l.name, c});
        }
        std::ranges::stable_sort(rows, std::greater<>{}, &Row::v);
        constexpr float pitch = 17;
        const int fit_rows = std::max(1, int((plot_h-28)/pitch));
        const int tcols = (int(rows.size())+fit_rows-1)/fit_rows;
        const int per = (int(rows.size())+tcols-1)/tcols;
        const auto clock = mm_ss(double(snap)/1000);
        float rw = text_w(clock)+16, value_w = 0;
        for (const Row& row : rows) {
            value_w = std::max(value_w, text_w(row.value)+8);
            rw = std::max(rw, text_w(row.name)+38);
        }
        rw = std::min(rw+value_w, (w-12)/float(tcols));
        value_w = std::min(rw*.54f, value_w);
        const float tw = rw*float(tcols)+4, th = 26+float(per)*pitch;
        const float tx = std::clamp(X(snap)+tw+12 > x+w ? X(snap)-12-tw : X(snap)+12, x+2, x+w-tw-2);
        const float ty = py0+2;
        chrome::sheet(ren_, tx, ty, tw, th, kSurface, kActive);
        text(ren_, tx+8, ty+7, clock, kMine);
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const float rx = tx+4+float(int(i)/per)*rw, ry = ty+24+float(int(i)%per)*pitch;
            fill_rect(ren_, rx+4, ry, 4, 11, rows[i].col);
            text_fit(ren_, rx+14, ry, rows[i].name, rw-value_w-20, kDimText);
            const auto value = fit_text(rows[i].value, value_w);
            text(ren_, rx+rw-text_w(value)-8, ry, value, kText);
        }
    }
}

}  // namespace em
