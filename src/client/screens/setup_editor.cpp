// [U-177][U-178][U-318][U-319][U-323][U-324] The setup editor: one saved setup = everything prepared before a game.
// Tabs: Runes (classic marks / seals / glyphs / quintessences) · Masteries (30 points, three trees) ·
// Specialisation & Keystone (+ the rune shards) · Build (step list) · Levelling (skill order) · [U-680] Aspects (2 of the
// champion's 6, saved per champion).
// A summary panel on the right always shows what the whole setup gives. Readable from 1280 × 720.
#include <algorithm>
#include <format>
#include <numeric>
#include "game/loadout/rune_page.hpp"
#include "game/loadout/classic510.hpp"

#include "client/app.hpp"
#include "client/loadout_view.hpp"
#include "game/own_games.hpp"
#include "client/presentation.hpp"
#include "client/locale.hpp"
#include "client/perk_icons.hpp"
#include "client/skill_text.hpp"
#include "game/match/pipeline.hpp"
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]

namespace em {

using namespace gfx;

namespace {

constexpr const char* kKeyNames[] = {"P", "Q", "W", "E", "R", "T", "Y"};
constexpr auto kGold = chrome::brass, kGrey = chrome::soft, kText = chrome::paper, kAccent = chrome::jade;
constexpr Rgba kKindColour[] = {chrome::vermilion, chrome::brass, hex(0x7bbade), chrome::jade, hex(0xb9a4cf)};


struct Ctx {
    SDL_Renderer* r;
    Ui& ui;
    std::vector<std::string> tip;  // the hover tooltip, drawn last
    bool changed = false;
    bool apply_parts = false;
    bool part(LoadoutPart p) const { return !apply_parts || loadout_part_on(p); }
    bool left(float x, float y, float w, float h) const { return control(r, ui, x, y, w, h); }
    // [U-432] a square icon of a rune / mastery (icons/runes/<name>.png, icons/masteries/<name>.png; [U-626] else the
    // icon of its stat); returns how much room it took (0 = no picture at all)
    float icon(const char* folder, std::string_view name, StatKey stat, float x, float y, float s, bool dim) const {
        return tag_picture(r, loadout_icon(folder, name, stat), x, y, s, dim) ? s + 4 : 0;
    }
    bool right(float x, float y, float w, float h) const { return ui.rclicked && hover(ui, x, y, w, h); }
};

float draw_wrapped(Ctx& c, float x, float y, float w, const std::string& s, Rgba col) {
    float dy = 0;
    for (const std::string& l : wrap_lines(s, w)) text(c.r, x, y + dy, l, col), dy += 14;
    return dy;
}

#include "rune_editor.inc"

// ---------------------------------------------------------------- tab 0: classic runes [U-318]
float tab_runes(Ctx& c, float x, float y, float w, Loadout& lo) {
    const float y0 = y;
    if (c.part(LoadoutPart::Runes)) {
        text_fit(c.r, x, y + 4, tr("Left-click to add a rune. Right-click to remove one."), w, kGrey, 1.14f);
        y += 30;
        // [U-636] the cards are as wide as their longest name and value need (five in a row cut them at 1280 x 720: "Mark of Pierci…",
        // "+1 elemental pow…"); fewer in a row, more rows, when the room is small
        float need = 0;
        for (const auto& sec : classic_runes())
            for (const RuneDef& d : sec)
                if (!d.name.empty() && visible_bonus(d.mod)) need = std::max({need, text_w(tr(d.name)) + 40, text_w(fmt_mod(d.mod))});
        const int fit = std::clamp(int((w + 6) / (need + 66 + 6)), 1, kClassicKinds), rows = (kClassicKinds + fit - 1) / fit;
        const int cols = (kClassicKinds + rows - 1) / rows;  // (even rows: 3 + 2, not 4 + 1)
        const float cw = (w - float(cols - 1) * 6) / float(cols);
        for (int sec = 0; sec < kClassicSections; ++sec) {
            int used = 0;
            for (auto n : lo.classic[std::size_t(sec)]) used += n;
            text_fit(c.r, x, y + 2, std::format("{}   {}/{}", tr(kClassicSectionNames[sec]), used, kClassicSlots), w - 172, kGold, 1.2f);
            // the nine slots of the page, coloured by the kind that fills them
            const float sx = x + w - kClassicSlots * 18;
            int slot = 0;
            for (int k = 0; k < kClassicKinds; ++k)
                for (int n = 0; n < lo.classic[std::size_t(sec)][std::size_t(k)]; ++n, ++slot)
                    chrome::diamond(c.r, sx + float(slot) * 18 + 8, y + 8, 6, kKindColour[k]);
            for (; slot < kClassicSlots; ++slot) {
                const float cx = sx + float(slot) * 18 + 8;
                chrome::diamond(c.r, cx, y + 8, 6, chrome::line);
                chrome::diamond(c.r, cx, y + 8, 4, chrome::ink);
            }
            y += 25;
            int at = 0;
            for (int k = 0; k < kClassicKinds; ++k) {
                const RuneDef& d = classic_runes()[std::size_t(sec)][std::size_t(k)];
                if (d.name.empty() || !visible_bonus(d.mod)) continue;  // [U-483] removed by the game version
                const float cx = x + float(at % cols) * (cw + 6), cy = y + float(at / cols) * 52;
                ++at;
                std::uint8_t& n = lo.classic[std::size_t(sec)][std::size_t(k)];
                const bool hv = hover(c.ui, cx, cy, cw, 46);
                fill_rect(c.r, cx, cy, cw, 46, n ? chrome::selected : hv ? chrome::raised : chrome::panel);
                rect(c.r, cx, cy, cw, 46, n ? kKindColour[k] : chrome::line);
                fill_rect(c.r, cx, cy, 4, 46, kKindColour[k]);
                const float ic = c.icon("runes", d.name, d.mod.key, cx + 7, cy + 3, 40, n == 0);  // [U-432]
                text_fit(c.r, cx + 9 + ic, cy + 7, tr(d.name), cw - 44 - ic, kText, 1.14f);
                text_fit(c.r, cx + 9 + ic, cy + 26, fmt_mod(d.mod), cw - 14 - ic, kAccent, 1.04f);
                if (n) text(c.r, cx + cw - 30, cy + 5, std::format("x{}", n), {255, 220, 120});
                if (used < kClassicSlots && c.left(cx, cy, cw, 46)) ++n, c.changed = true, c.ui.clicked = false;
                if (c.right(cx, cy, cw, 46) && n > 0) --n, c.changed = true, c.ui.rclicked = false;
                if (hv) c.tip = {std::string(tr(d.name)), std::format("{} {}", tr("Each piece:"), fmt_mod(d.mod)),
                                 std::format("{} {}", tr("On the page:"), fmt_mod(d.mod, n)), tr("click +1 · right click −1")};
            }
            y += float((at + cols - 1) / cols) * 52 + 4;
        }
    }
    if (!c.part(LoadoutPart::Quints)) return y - y0;
    // quintessences: three slots, six kinds, strong
    text_fit(c.r, x, y + 2, tr("Quintessences · click again to clear a slot"), w, kGold, 1.16f);
    y += 22;
    // [U-636] their buttons without the words every name shares ("Quintessence of …", "Kwintesencja …"): the old cut at " of " was
    // English only, the Polish names were cut ("Kwintesencja Żywot…")
    int nq = 0;
    std::size_t shared = std::string::npos;
    const std::string* first = nullptr;
    for (const RuneDef& rd : quints()) {
        if (rd.name.empty() || !visible_bonus(rd.mod)) continue;
        ++nq;
        const std::string& nm = tr(rd.name);
        if (!first) first = &nm;
        shared = std::min<std::size_t>(shared, std::size_t(std::ranges::mismatch(*first, nm).in1 - first->begin()));
    }
    while (first && shared > 0 && shared != std::string::npos && (*first)[shared - 1] != ' ') --shared;  // (whole words)
    if (nq < 2 || shared == std::string::npos) shared = 0;
    for (int q = 0; q < kQuintSlots; ++q) {
        text(c.r, x, y + 6, std::format("Q{}", q + 1), kGrey);
        const float bw = (w - 34 - float(std::max(nq, 1) - 1) * 4) / float(std::max(nq, 1));
        for (int k = 0, at = 0; k < kQuintKinds; ++k) {
            if (quints()[std::size_t(k)].name.empty() || !visible_bonus(quints()[std::size_t(k)].mod)) continue;
            const float bx = x + 34 + float(at++) * (bw + 4);
            std::string nm = std::string(tr(quints()[std::size_t(k)].name)).substr(shared);
            nm = loadout_icon("runes", quints()[std::size_t(k)].name, quints()[std::size_t(k)].mod.key) + nm;  // [U-626]
            if (button(c.r, c.ui, bx, y, bw, 24, fit_text(nm, bw - 8), lo.quints[std::size_t(q)] == k)) lo.quints[std::size_t(q)] = std::int8_t(lo.quints[std::size_t(q)] == k ? -1 : k), c.changed = true;
            if (hover(c.ui, bx, y, bw, 24)) c.tip = {std::string(tr(quints()[std::size_t(k)].name)), fmt_mod(quints()[std::size_t(k)].mod)};
        }
        y += 28;
    }
    return y - y0;
}

// ---------------------------------------------------------------- tab 1: masteries [U-319]
float tab_masteries(Ctx& c, float x, float y, float w, Loadout& lo, int& tree) {
    const float y0 = y;
    const int total = mastery_points(lo);
    const float tw = (w - 12) / 3;
    for (int t = 0; t < kMasteryTrees; ++t)
        if (button(c.r, c.ui, x + float(t) * (tw + 6), y, tw, 28,
                   std::format("{}  {}", tr(mastery_trees()[std::size_t(t)].name), mastery_points_in_tree(lo, t)), tree == t))
            tree = t;
    y += 34;
    text(c.r, x, y, std::format("{}: {} / {}   ({}, {})", tr("Points spent"), total, kMasteryPoints, tr(league_combat() ? mastery_trees()[std::size_t(tree)].name : mastery_trees()[std::size_t(tree)].theme),
                               tr("click +1 · right click −1")), total >= kMasteryPoints ? Rgba{255, 200, 100} : kText);
    y += 20;
    const float lw = 96, nw = (w - lw - 2 * 8) / 3, nh = 46, gap = 16;
    const MasteryTree& tr_ = mastery_trees()[std::size_t(tree)];
    for (int tier = 0; tier < kMasteryTiers; ++tier) {
        const int below = mastery_points_below(lo, tree, tier), need = tier * kMasteryTierStep;
        const bool open = below >= need;
        text(c.r, x, y + 8, std::format("{} {}", tr("Tier"), tier + 1), open ? kGold : Rgba{110, 110, 120});
        text(c.r, x, y + 22, open ? tr("open") : std::format("{} {} {}", tr("needs"), need, tr("pts")), open ? Rgba{140, 200, 140} : Rgba{200, 110, 110});
        for (int col = 0; col < kMasteryPerTier; ++col) {
            const MasteryDef& d = tr_.tiers[std::size_t(tier)][std::size_t(col)];
            if (d.max_rank == 0 || !visible_bonus(d.mod)) continue;
            const float nx = x + lw + float(col) * (nw + 8);
            std::uint8_t& rank = lo.masteries[std::size_t(mastery_index(tree, tier, col))];
            if (tier + 1 < kMasteryTiers) {  // the "tree": connectors down to the next tier
                for (int c2 = 0; c2 < kMasteryPerTier; ++c2)
                    if (const auto& next = tr_.tiers[std::size_t(tier + 1)][std::size_t(c2)]; next.max_rank && visible_bonus(next.mod))
                        line(c.r, nx + nw / 2, y + nh, x + lw + float(c2) * (nw + 8) + nw / 2, y + nh + gap, rank ? Rgba{200, 150, 70, 200} : Rgba{70, 70, 85, 160});
            }
            const bool hv = hover(c.ui, nx, y, nw, nh);
            Rgba bg = !open ? chrome::ink : rank ? chrome::selected : hv ? chrome::raised : chrome::panel;
            fill_rect(c.r, nx, y, nw, nh, bg);
            rect(c.r, nx, y, nw, nh, !open ? chrome::line : rank ? Rgba{255, 190, 90} : chrome::line);
            const float ic = c.icon("masteries", d.name, d.mod.key, nx + 4, y + 4, 38, !open || rank == 0);  // [U-432]
            text_fit(c.r, nx + 6 + ic, y + 5, tr(d.name), nw - 56 - ic, open ? Rgba{235, 235, 240} : Rgba{100, 100, 108});  // [fin-lang] smaller, not cut
            text_fit(c.r, nx + 6 + ic, y + 26, fmt_mod(d.mod), nw - 60 - ic, open ? Rgba{138, 217, 198} : Rgba{90, 100, 90});
            for (int p = 0; p < d.max_rank; ++p) {  // pips + the number
                const float px = nx + nw - 8 - float(d.max_rank - p) * 9;
                fill_rect(c.r, px, y + 27, 7, 7, p < rank ? Rgba{255, 210, 90} : Rgba{50, 50, 60});
            }
            text(c.r, nx + nw - 44, y + 5, std::format("{}/{}", rank, d.max_rank), rank ? Rgba{255, 220, 120} : kGrey);
            if (open && c.left(nx, y, nw, nh)) {
                Loadout t = lo;
                ++t.masteries[std::size_t(mastery_index(tree, tier, col))];
                const Loadout v = validated(t);
                if (v == t) lo = v, c.changed = true;
                c.ui.clicked = false;
            }
            if (c.right(nx, y, nw, nh)) {
                Loadout t = lo;
                if (t.masteries[std::size_t(mastery_index(tree, tier, col))] > 0) {
                    --t.masteries[std::size_t(mastery_index(tree, tier, col))];
                    if (validated(t) == t) lo = t, c.changed = true;  // (a point that holds up a later tier stays)
                }
                c.ui.rclicked = false;
            }
            if (hv) {
                c.tip = {std::format("{}  ({}/{})", tr(d.name), rank, d.max_rank), std::format("{} {}", tr("Each rank:"), fmt_mod(d.mod)),
                         std::format("{} {}", tr("Now:"), fmt_mod(d.mod, rank))};
                if (!open) c.tip.push_back(std::format("{} {} {} ({} {})", tr("Locked: needs"), need, tr("points in the tiers above"), tr("you have"), below));
                else if (tier + 1 < kMasteryTiers && rank > 0) c.tip.push_back(tr("A point here may hold up a higher tier."));
            }
        }
        y += nh + gap;
    }
    return y - y0;
}

// ---------------------------------------------------------------- tab 2: specialisation + keystone + shards [U-177]
float tab_spec(Ctx& c, float x, float y, float w, Loadout& lo) {
    const float y0 = y;
    if (c.part(LoadoutPart::Keystone)) {
        text(c.r, x, y, tr("Keystone — pick 1 (a special effect)"), kGold);
        y += 18;
        int nk = 0;  // [U-483] only what is there (a version may remove / add)
        for (const KeystoneDef& kd : keystones()) nk += visible_keystone(kd);
        const float kw = (w - float(std::max(nk, 1) - 1) * 6) / float(std::max(nk, 1));
        for (int k = 0, at = 0; k < int(keystones().size()); ++k) {
            if (!visible_keystone(keystones()[std::size_t(k)])) continue;
            const float kx = x + float(at++) * (kw + 6);
            const KeystoneDef& kd = keystones()[std::size_t(k)];
            if (button(c.r, c.ui, kx, y, kw, 26, fit_text(loadout_icon("keystones", kd.name, kd.mod.key) + tr(kd.name), kw - 8), lo.keystone == k))  // [U-626]
                lo.keystone = std::int8_t(lo.keystone == k ? -1 : k), c.changed = true;
            if (hover(c.ui, kx, y, kw, 26)) c.tip = {std::string(tr(keystones()[std::size_t(k)].name)), combat_description(keystones()[std::size_t(k)].desc)};
        }
        y += 32;
        y += draw_wrapped(c, x, y, w, lo.keystone >= 0 ? combat_description(keystones()[std::size_t(lo.keystone)].desc) : std::string(tr("No keystone picked.")), {255, 230, 150});
        y += 10;
    }
    if (c.part(LoadoutPart::Tree)) {
        text(c.r, x, y, tr("Specialisation — 1 tree, then 1 node per tier"), kGold);
        y += 18;
        int nt = 0;
        for (const SpecTree& st : spec_trees()) nt += !st.name.empty();
        const float tw = (w - float(std::max(nt, 1) - 1) * 6) / float(std::max(nt, 1));
        for (int t = 0, at = 0; t < int(spec_trees().size()); ++t) {
            if (spec_trees()[std::size_t(t)].name.empty()) continue;
            const float tx = x + float(at++) * (tw + 6);
            if (button(c.r, c.ui, tx, y, tw, 26, fit_text(std::format("{}{} · {}", loadout_icon("loadout", spec_trees()[std::size_t(t)].name, StatKey::Count),  // [U-626]
                                                                  tr(spec_trees()[std::size_t(t)].name), combat_description(spec_trees()[std::size_t(t)].theme)), tw - 8), lo.tree == t))
                lo.tree = std::int8_t(lo.tree == t ? -1 : t), lo.nodes = {-1, -1, -1}, c.changed = true;
        }
        y += 34;
        const float nw = (w - 80 - 8) / 2;
        for (int tier = 0; tier < 3; ++tier) {
            text(c.r, x, y + 9, std::format("{} {}", tr("Tier"), tier + 1), lo.tree >= 0 ? kGold : Rgba{110, 110, 120});
            for (int n = 0; n < 2; ++n) {
                const float nx = x + 80 + float(n) * (nw + 8);
                if (lo.tree < 0) {  // greyed: no tree yet
                    fill_rect(c.r, nx, y, nw, 30, chrome::ink);
                    rect(c.r, nx, y, nw, 30, chrome::line);
                    continue;
                }
                const SpecNode& node = spec_trees()[std::size_t(lo.tree)].tiers[std::size_t(tier)][std::size_t(n)];
                if (node.name.empty() || !visible_bonus(node.mod)) continue;  // [U-483]
                if (button(c.r, c.ui, nx, y, nw, 30, fit_text(std::format("{}{}  {}", loadout_icon("loadout", node.name, node.mod.key), tr(node.name), fmt_mod(node.mod)), nw - 8),  // [U-626]
                           lo.nodes[std::size_t(tier)] == n))
                    lo.nodes[std::size_t(tier)] = std::int8_t(lo.nodes[std::size_t(tier)] == n ? -1 : n), c.changed = true;
                if (hover(c.ui, nx, y, nw, 30)) c.tip = {std::string(tr(node.name)), fmt_mod(node.mod)};
            }
            if (tier < 2) line(c.r, x + 80 + nw / 2, y + 30, x + 80 + nw / 2, y + 38, {120, 120, 150});
            y += 38;
        }
        y += 4;
    }
    if (!c.part(LoadoutPart::Shards)) return y - y0;
    text(c.r, x, y, tr("Rune shards · choose one per slot"), kGold);
    y += 18;
    for (int slot = 0; slot < 3; ++slot) {
        text(c.r, x, y + 6, tr(kRuneSlotNames[slot]), kGrey);
        int ns = 0;
        for (const RuneDef& rd : shards()[std::size_t(slot)]) ns += !rd.name.empty() && visible_bonus(rd.mod);
        const float bw = (w - 80 - float(std::max(ns, 1) - 1) * 6) / float(std::max(ns, 1));
        for (int r = 0, at = 0; r < kMaxShards; ++r) {
            if (const auto& shard = shards()[std::size_t(slot)][std::size_t(r)]; shard.name.empty() || !visible_bonus(shard.mod)) continue;
            const float bx = x + 80 + float(at++) * (bw + 6);
            const RuneDef& sd = shards()[std::size_t(slot)][std::size_t(r)];
            if (button(c.r, c.ui, bx, y, bw, 24, fit_text(stat_icon(sd.mod.key) + tr(sd.name), bw - 8), lo.runes[std::size_t(slot)] == r))  // [U-626] a shard = its stat
                lo.runes[std::size_t(slot)] = std::int8_t(lo.runes[std::size_t(slot)] == r ? -1 : r), c.changed = true;
        }
        y += 28;
    }
    return y - y0;
}

// ---------------------------------------------------------------- tab 5: aspects [U-680] [fin-aspects]
// Six cards, 2 × 3, every size fixed (nothing moves with the mouse or the picks [U-668][U-673]); a click picks / drops one.
// fixed: champion select (my champion); else the Setups screen picks the champion here
float tab_aspects(Ctx& c, float x, float y, float w, int& champ, bool fixed, std::uint8_t& picks, std::string& note) {
    const float y0 = y;
    const auto roster = champions();
    if (roster.empty()) return 0;
    text(c.r, x, y, fit_text(tr("Aspects — pick 2 of the 6: each changes one skill the champion already has"), w), kGold);
    y += 16;
    {  // (two lines always kept for it: the layout never moves)
        const std::vector<std::string> rules = wrap_lines(tr("Q, G and H never change (they come from the loadout); ultimates rarely do. A coloured stripe: only one of that colour; the others stack."), w);
        for (std::size_t l = 0; l < std::min<std::size_t>(rules.size(), 3); ++l) text(c.r, x, y + float(l) * 14, fit_text(rules[l], w), kGrey);  // [fin-lang] three lines (Polish runs longer)
    }
    y += 48;
    champ = std::clamp(champ, 0, int(roster.size()) - 1);
    float cx0 = x;
    if (!fixed) {
        if (button(c.r, c.ui, x, y, 28, 24, "<")) champ = (champ + int(roster.size()) - 1) % int(roster.size()), note.clear();
        fill_rect(c.r, x + 32, y, 220, 24, chrome::panel);
        rect(c.r, x + 32, y, 220, 24, {59, 87, 101});
        text(c.r, x + 40, y + 7, fit_text(tr(roster[std::size_t(champ)].name), 204), {235, 235, 240});
        if (button(c.r, c.ui, x + 256, y, 28, 24, ">")) champ = (champ + 1) % int(roster.size()), note.clear();
        cx0 = x + 296;
    }
    const ChampionDef& cd = roster[std::size_t(champ)];
    int n = 0;
    for (int i = 0; i < kAspectOptions; ++i) n += (picks >> i) & 1;
    text(c.r, cx0, y + 7, fit_text(std::format("{}   ·   {} {} / {}", fixed ? tr(cd.name) : tr("saved for this champion"), tr("Picked"), n, kAspectPicks), x + w - cx0), kText);
    y += 32;
    const bool on = aspects_on();
    const float cw = (w - 8) / 2, ch = 108;  // [fin-lang] room for a third description line (Polish runs longer)
    for (int i = 0; i < kAspectOptions; ++i) {
        const AspectDef& a = cd.aspects[std::size_t(i)];
        const float cx = x + float(i % 2) * (cw + 8), cy = y + float(i / 2) * (ch + 8);
        if (a.name.empty()) {
            fill_rect(c.r, cx, cy, cw, ch, {24, 24, 28, 230});
            rect(c.r, cx, cy, cw, ch, {55, 55, 62});
            text(c.r, cx + 12, cy + 10, tr("(no aspect in this place)"), {100, 100, 110});
            continue;
        }
        const int sl = aspect_slot(a);
        const SkillDef* sk = champion_skill(cd, sl);
        const bool picked = (picks >> i) & 1;
        int clash = -1, same = 0, nth = 0;
        for (int j = 0; j < kAspectOptions; ++j)
            if (aspects_exclude(cd, i, j) || j == i) {
                same += j == i || aspects_exclude(cd, i, j), nth += j < i;
                if (j != i && (picks >> j) & 1) clash = j;
            }
        const bool hv = hover(c.ui, cx, cy, cw, ch);
        fill_rect(c.r, cx, cy, cw, ch, picked ? chrome::selected : hv ? chrome::raised : chrome::panel);
        rect(c.r, cx, cy, cw, ch, picked ? Rgba{255, 200, 100} : clash >= 0 ? Rgba{140, 90, 90} : chrome::line);
        if (a.group) fill_rect(c.r, cx, cy, 5, ch, kKindColour[(a.group - 1) % 5]);
        // the key it changes (an ultimate in red)
        fill_rect(c.r, cx + 10, cy + 8, 26, 26, a.ultimate ? Rgba{120, 30, 30, 255} : Rgba{46, 46, 66, 255});
        text(c.r, cx + 18, cy + 15, std::string(1, sl >= 0 ? "PQWERTYGH"[sl] : '?'), {255, 230, 150});
        const std::string state = !on ? tr("off") : picked ? tr("picked") : clash >= 0 ? trf("swaps {}", tr(cd.aspects[std::size_t(clash)].name)) : tr("click: pick");
        // [fin-lang] the state keeps what it needs (up to half the card), the name gets the rest: neither is cut when a smaller size is enough
        const float sw = std::min(text_w(state), (cw - 52) * 0.5f);
        text_fit(c.r, cx + cw - 8 - sw, cy + 8, state, sw, picked ? Rgba{140, 230, 140} : kGrey);
        text_fit(c.r, cx + 44, cy + 8, tr(a.name), cw - 52 - sw - 8, picked ? kGold : Rgba{235, 235, 240});
        const std::string how = same > 1 ? trf("variant {} of {}: only one", nth + 1, same) : tr("stacks with the others");
        text_fit(c.r, cx + 44, cy + 22, std::format("{}{}  ·  {}", sk ? tr(sk->name) : std::string("?"), a.ultimate ? " (" + tr("ULTIMATE") + ")" : "", how), cw - 52, {170, 180, 205});
        const std::vector<std::string> d = wrap_lines(combat_description(a.desc), cw - 20);
        for (std::size_t l = 0; l < std::min<std::size_t>(d.size(), 3); ++l) text(c.r, cx + 12, cy + 42 + float(l) * 14, fit_text(d[l], cw - 20), kText);
        if (sk) {
            const std::vector<std::string> chg = skill_change_lines(*sk, aspect_applied(cd, sl, std::uint8_t(1u << i)));
            if (!chg.empty()) text_fit(c.r, cx + 12, cy + 88, chg.size() > 1 ? std::format("{}  (+{})", chg[0], chg.size() - 1) : chg[0], cw - 20, {170, 220, 170});
        }
        if (hv) c.tip = aspect_tip_lines(cd, i, 400);
        if (c.left(cx, cy, cw, ch)) {
            c.ui.clicked = false;
            if (!on) note = tr("Aspects are switched off in this game: nothing to pick.");
            else if (picked) picks = std::uint8_t(picks & ~(1u << i)), note.clear();
            else if (clash >= 0) picks = std::uint8_t((picks & ~(1u << clash)) | (1u << i)), note = trf("{} took the place of {} (only one of them).", tr(a.name), tr(cd.aspects[std::size_t(clash)].name));
            else if (n >= kAspectPicks) note = tr("Already 2 picked: click one of them to drop it first.");
            else picks = std::uint8_t(picks | (1u << i)), note.clear();
            c.changed = true;
        }
    }
    y += 3 * (ch + 8);
    // one line always there (its text changes, its place never does)
    const std::string info = !on ? tr("Aspects are switched off in this game (version or map): they do nothing now.")
                             : note.empty() ? tr("Click a card to pick it, click it again to drop it. Hover for the exact numbers.") : note;
    text(c.r, x, y + 2, fit_text(info, w), on ? kText : Rgba{255, 140, 120});
    y += 20;
    return y - y0;
}

}  // namespace

// ---------------------------------------------------------------- tab 3 + 4 are App members (they use the item browser / shop_)
void App::setup_editor(float x, float y, float w, float h, SavedSetup& s) {
    Ctx c{ren_, ui_, {}, false};
    if (&s == &match_setup_) {
        shop_.ruleset = net_.ruleset;
        shop_.features = net_.features;
        shop_.classic = classic_rules(net_.ruleset);
    } else shop_.use_menu_profile();
    int sw = 0, sh = 0;
    gfx::screen_size(ren_, &sw, &sh);
    // ---- tabs
    const auto era = rune_era();
    const char* kTabs[] = {era >= 2 ? "Primary path" : "Runes", era >= 2 ? "Secondary & shards" : "Masteries", "Specialisation & Keystone", "Build", "Levelling", "Aspects"};  // ([U-680] [fin-aspects] 6)
    constexpr int kTabCount = int(std::size(kTabs));
    // [U-596] each tab as wide as its name; all of them left of the summary panel (narrower together when the room is small)
    // Free editing remains available in the base collection. A custom game
    // and a live draft expose only parts used by their active rules.
    c.apply_parts = era || &s == &match_setup_ || games::active().enabled() || league_combat();
    const bool classic = c.apply_parts && classic_loadout_only();
    const auto visible = [&](int t) {
        if (era) return t == 0 || t == 1 || t == 3 || t == 4;
        switch (t) {
            case 0: return c.part(LoadoutPart::Runes) || c.part(LoadoutPart::Quints);
            case 1: return c.part(LoadoutPart::Masteries);
            case 2: return !classic && (c.part(LoadoutPart::Keystone) || c.part(LoadoutPart::Tree) || c.part(LoadoutPart::Shards));
            case 5: return !classic && c.part(LoadoutPart::Aspects);
            default: return t == 3 || t == 4;
        }
    };
    if (!visible(setup_tab_)) {
        setup_tab_ = 0;
        while (!visible(setup_tab_)) ++setup_tab_;
        setup_scroll_ = 0;
        build_adding_ = false;
    }
    float tab_w[kTabCount]{}, sum = 0;
    int shown = 0;
    for (int t = 0; t < kTabCount; ++t)
        if (visible(t)) sum += tab_w[t] = text_w(tr(kTabs[t])) + 30, ++shown;
    const float panel_w = std::clamp(w * .22f, 160.f, 270.f);
    const float room = w - panel_w - 12 - float(shown - 1) * 6, k = std::min(1.45f, room / sum);
    float tx = x;
    for (int t = 0; t < kTabCount; ++t) {
        if (!visible(t)) continue;
        if (chrome::tab(ren_, ui_, tx, y, tab_w[t] * k, 30, tr(kTabs[t]), setup_tab_ == t)) setup_tab_ = t, build_adding_ = false, setup_scroll_ = 0;
        tx += tab_w[t] * k + 6;
    }
    y += 38;
    h -= 38;
    const float top = y;  // [U-636] (the Build / Levelling tabs move y down: the summary used to slide down with it, off the screen)
    const bool wide = build_adding_ && setup_tab_ == 3;  // the item browser takes the whole width
    const float cw = wide ? w : w - panel_w - 12;
    Loadout lo = visible_loadout(s.loadout, c.apply_parts);
    if (era) {
        auto& page = s.pages[era - 1];
        if (page.era != era) page = rune_page::preset(era,Role::Fighter);
        lo.league = rune_page::canonical(page, era);
        if (&s == &match_setup_) s.loadout.league = lo.league;
    }
    const auto rankable = [&](int slot) {
        if (slot < 1 || slot > 6) return false;
        if (&s != &match_setup_ || pick_champ_ < 0 || pick_champ_ >= int(champions().size()))
            return !league_combat() || slot <= 4;
        const auto& champ=champions()[pick_champ_];
        const auto selected=pick_q_ >= 0 && pick_q_ < int(q_options().size()) ? &q_options()[pick_q_] : nullptr;
        const SkillDef* skills[] = {nullptr, selected, &champ.w, &champ.e, &champ.r, &champ.t, &champ.y};
        return skills[slot] && skill_rankable(*skills[slot]);
    };
    const Loadout before = lo;
    SDL_Rect clip{int(x - 4), int(y - 2), int(cw + 8), int(h + 2)};
    if (!wide) SDL_SetRenderClipRect(ren_, &clip);
    // [fin-ui] a tab taller than the window scrolls (wheel): the Runes tab ran off the bottom of the Setups screen (two columns of cards) with no way
    // to reach the rest. Clamped before the layout, to the height of the last frame (U-673); a click outside the window takes nothing under it.
    const bool scrollable = !wide;
    const bool in_tab = hover(ui_, x - 4, y - 2, cw + 8, h + 2);
    if (scrollable && in_tab) setup_scroll_ -= ui_.wheel * 40;
    setup_scroll_ = scrollable ? std::clamp(setup_scroll_, 0.f, setup_max_) : 0.f;
    float used = 0;
    const bool saved_click = ui_.clicked, saved_rclick = ui_.rclicked;
    if (scrollable && !in_tab) ui_.clicked = ui_.rclicked = false;
    if (scrollable) y -= setup_scroll_;
    const float start_y = y;
    if (era && setup_tab_ < 2) {
        used = era == 1 ? old_page(c,x,y,cw,lo.league,setup_tab_==1,mastery_tree_,rune_group_)
                        : new_page(c,x,y,cw,lo.league,setup_tab_==1,rune_replace_);
    } else switch (setup_tab_) {
        case 0: used = tab_runes(c, x, y, cw, lo); break;
        case 1: used = tab_masteries(c, x, y, cw, lo, mastery_tree_); break;
        case 2: used = tab_spec(c, x, y, cw, lo); break;
        case 5: {  // [U-680] [fin-aspects] champion select: my champion, this match's copy; the Setups screen: any champion, saved at once
            const bool here = &s == &match_setup_;
            if (!here && aspect_champ_ < 0)
                for (int i = 0; i < int(champions().size()) && aspect_champ_ < 0; ++i)
                    if (std::ranges::find(s.champs, std::string(champions()[std::size_t(i)].name)) != s.champs.end()) aspect_champ_ = i;
            if (champions().empty()) {  // [U-769] no champion: nothing to pick aspects for
                text(ren_, x, y, tr("No champions: add a champion pack"), {255, 200, 120});
                break;
            }
            int champ = std::clamp(aspect_champ_, 0, int(champions().size()) - 1);
            std::int16_t saved = -1;  // (only read: looking at a champion adds nothing to the settings)
            for (const ChampPrefs& p : set_.champs)
                if (p.champ == champions()[std::size_t(champ)].name) saved = p.aspects;
            std::uint8_t picks = here ? lo.aspects : std::uint8_t(saved >= 0 ? saved : bot_aspects(champ));
            const std::uint8_t was = picks;
            used = tab_aspects(c, x, y, cw, champ, here, picks, aspect_note_);
            if (here) lo.aspects = picks;
            else if (picks != was) set_.prefs(champions()[std::size_t(champ)].name).aspects = picks;
            aspect_champ_ = champ;
            break;
        }
        case 3: {  // build creator [U-323]
            if (build_adding_) {
                if (button(ren_, ui_, x, y, 160, 26, tr("Done"))) build_adding_ = false;
                text(ren_, x + 170, y + 8, std::format("{} {}/{}", tr("Steps:"), s.build.size(), kMaxBuildSteps), kText);
                const int added = shop_.draw(ren_, ui_, x, y + 32, cw, h - 32, tr("Add as the next step"), [&](int) { return int(s.build.size()) < kMaxBuildSteps; });
                if (added >= 0 && int(s.build.size()) < kMaxBuildSteps) s.build.push_back({std::int16_t(added), ""}), build_sel_ = int(s.build.size()) - 1, c.changed = true;
                break;
            }
            text_fit(ren_, x, y + 2, tr("Step by step, in buying order. Auto-buy buys it when you stand in the shop."), cw, kGrey);
            y += 20;
            if (button(ren_, ui_, x, y, std::min(172.f, cw * .29f), 26, tr("Add an item"), false, int(s.build.size()) < kMaxBuildSteps)) build_adding_ = true;
            std::int64_t total = 0;
            for (const BuildStep& st : s.build) if (shop_.available(st.item)) total += shop_price(st.item);
            const float edge = std::min(172.f, cw * .29f);
            text_fit(ren_, x + edge + 8, y + 8, std::format("{}: {}   ·   {}: {}", tr("Steps"), s.build.size(), tr("Total gold"), total), cw - 2 * edge - 16, kGold);
            if (button(ren_, ui_, x + cw - edge, y, edge, 26, std::format("{}: {}", tr("Auto-buy"), s.auto_buy ? tr("ON") : tr("OFF")), s.auto_buy)) s.auto_buy = !s.auto_buy, c.changed = true;  // [U-620]
            y += 32;
            build_sel_ = std::min(build_sel_, int(s.build.size()) - 1);
            int del = -1, swap_with = -1;
            for (int i = 0; i < int(s.build.size()); ++i, y += 31) {
                BuildStep& st = s.build[std::size_t(i)];
                if (!shop_.available(st.item)) {
                    text_fit(ren_, x + 6, y + 8, tr("Item unavailable in this version"), cw - 60, kGrey);
                    if (button(ren_, ui_, x + cw - 28, y + 3, 24, 23, "✕")) del = i;
                    continue;
                }
                const ItemDef& d = kItems[std::size_t(st.item)];
                const bool sel = build_sel_ == i;
                fill_rect(ren_, x, y, cw, 29, sel ? chrome::selected : chrome::panel);
                rect(ren_, x, y, cw, 29, sel ? Rgba{255, 170, 80} : chrome::line);
                draw_item_icon(ren_, st.item, x + 30, y + 2, 25);
                text(ren_, x + 8, y + 10, std::format("{}", i + 1), kGold);
                text(ren_, x + 62, y + 3, fit_text(tr(d.name), cw - 62 - 120), {235, 235, 240});
                text(ren_, x + 62, y + 16, fit_text(st.text.empty() ? std::string(tr("(no text)")) : st.text, cw - 62 - 120), st.text.empty() ? Rgba{100, 100, 110} : Rgba{170, 200, 230});
                text(ren_, x + cw - 112, y + 10, std::format("{}", shop_price(st.item)), {255, 215, 80});
                if (hover(ui_, x, y, cw - 84, 29) && ui_.clicked) build_sel_ = i, ui_.clicked = false;
                if (button(ren_, ui_, x + cw - 80, y + 3, 24, 23, "▲", false, i > 0)) swap_with = i - 1, build_sel_ = i - 1;
                if (button(ren_, ui_, x + cw - 54, y + 3, 24, 23, "▼", false, i + 1 < int(s.build.size()))) swap_with = i, build_sel_ = i + 1;
                if (button(ren_, ui_, x + cw - 28, y + 3, 24, 23, "✕")) del = i;
                if (hover(ui_, x + 30, y, cw - 120, 29)) c.tip = item_lines(d), c.tip.insert(c.tip.begin(), tr(d.name));
            }
            if (swap_with >= 0) std::swap(s.build[std::size_t(swap_with)], s.build[std::size_t(swap_with) + 1]), c.changed = true;
            if (del >= 0) s.build.erase(s.build.begin() + del), c.changed = true, build_sel_ = std::min(build_sel_, int(s.build.size()) - 1);
            if (build_sel_ >= 0 && build_sel_ < int(s.build.size()) && shop_.available(s.build[std::size_t(build_sel_)].item)) {
                y += 14;
                std::string& t = s.build[std::size_t(build_sel_)].text;
                const std::string old = t;
                text_field(ren_, ui_, 120, x, y, std::min(cw, 640.f), t, std::format("{} {}", tr("Text for step"), build_sel_ + 1));
                if (t != old) c.changed = true;
                y += 34;
            }
            break;
        }
        default: {  // auto-levelling [U-324]
            text_fit(ren_, x, y + 2, tr("The skill points are spent by this order when auto-levelling is on (Options → Game)."), cw, kGrey);
            y += 22;
            if (button(ren_, ui_, x, y, 200, 26, tr("Priority list"), s.level_mode == 0)) s.level_mode = 0, c.changed = true;
            if (button(ren_, ui_, x + 206, y, 200, 26, tr("Exact 18 steps"), s.level_mode == 1)) s.level_mode = 1, c.changed = true;
            y += 36;
            const int slots = 6;
            if (s.level_mode == 0) {
                y += draw_wrapped(c, x, y, cw, tr("The ultimate is always taken when it is allowed. After that the first skill of this list that can be raised is raised."), kText);
                y += 6;
                int up = -1, down = -1;
                std::array<std::size_t, 6> visible{};
                int count = 0;
                for (std::size_t i=0; i<s.level_prio.size(); ++i)
                    if (rankable(s.level_prio[i])) visible[std::size_t(count++)]=i;
                for (int i = 0; i < count; ++i, y += 30) {
                    text(ren_, x, y + 8, std::format("{}.", i + 1), kGold);
                    fill_rect(ren_, x + 30, y, 90, 26, {45, 40, 60, 235});
                    rect(ren_, x + 30, y, 90, 26, {140, 120, 190});
                    text(ren_, x + 50, y + 8, std::format("{}{}", kKeyNames[s.level_prio[visible[std::size_t(i)]]], s.level_prio[visible[std::size_t(i)]] == (league_combat() ? 4 : 6) ? "  (ult)" : ""), {235, 235, 240});
                    if (button(ren_, ui_, x + 130, y, 26, 26, "▲", false, i > 0)) up = i;
                    if (button(ren_, ui_, x + 160, y, 26, 26, "▼", false, i + 1 < count)) down = i;
                }
                if (up >= 0) std::swap(s.level_prio[visible[std::size_t(up)]], s.level_prio[visible[std::size_t(up) - 1]]), c.changed = true;
                if (down >= 0) std::swap(s.level_prio[visible[std::size_t(down)]], s.level_prio[visible[std::size_t(down) + 1]]), c.changed = true;
                if (button(ren_, ui_, x, y + 4, 200, 26, tr(league_combat() ? "Reset Q W E R" : "Reset: Q W E R T Y"))) s.level_prio = {1, 2, 3, 4, 5, 6}, c.changed = true;
            } else {
                y += draw_wrapped(c, x, y, cw, tr("One skill per level-up. Click = next skill, right click = previous, empty = use the priority list for that step. A step the game does not allow yet is taken from the priority list."), kText);
                y += 6;
                const float bw = (cw - 5 * 6) / 6;
                for (int i = 0; i < 18; ++i) {
                    const float bx = x + float(i % 6) * (bw + 6), by = y + float(i / 6) * 34;
                    std::int8_t& v = s.level_exact[std::size_t(i)];
                    const bool hv = hover(ui_, bx, by, bw, 28);
                    fill_rect(ren_, bx, by, bw, 28, v >= 0 ? chrome::selected : hv ? chrome::raised : chrome::panel);
                    rect(ren_, bx, by, bw, 28, v >= 0 ? Rgba{255, 170, 80} : chrome::line);
                    text(ren_, bx + 6, by + 10, std::format("{}", i + 1), kGrey);
                    text(ren_, bx + bw / 2 - 4, by + 10, rankable(v) ? kKeyNames[v] : "-", {235, 235, 240});
                    const int dir = c.left(bx,by,bw,28) ? 1 : c.right(bx,by,bw,28) ? -1 : 0;
                    if (dir) {
                        int next = rankable(v) ? int(v) : 0;
                        do next = (next + dir + slots + 1) % (slots + 1);
                        while (next != 0 && !rankable(next));
                        v = std::int8_t(next ? next : -1);
                        c.changed = true;
                        ui_.clicked = ui_.rclicked = false;
                    }
                }
                y += 3 * 34 + 8;
                int count[7] = {};
                for (auto v : s.level_exact)
                    if (rankable(v)) ++count[v];
                std::string sum = tr("Ranks after 18 steps:");
                for (int k = 1; k <= slots; ++k) if (rankable(k)) sum += std::format("  {} {}", kKeyNames[k], count[k]);
                text(ren_, x, y, sum, kText);
                y += 20;
                if (button(ren_, ui_, x, y, 200, 26, tr("Clear all steps"))) s.level_exact.fill(-1), c.changed = true;
            }
            break;
        }
    }
    if (scrollable) {
        // [U-776] Each tab reports a height, not an absolute position.
        // Adding scroll again let the list scroll past its last entry.
        if (setup_tab_ == 3 || setup_tab_ == 4) used = y - start_y + 36;
        setup_max_ = std::max(0.f, used - (h - 4));
        chrome::scroll_mark(ren_, x + cw + 1, top, h, setup_scroll_, setup_max_);
        if (!in_tab) ui_.clicked = saved_click, ui_.rclicked = saved_rclick;
    }
    if (!wide) SDL_SetRenderClipRect(ren_, nullptr);
    if (!(before == lo)) {
        auto& saved = s.loadout;
        if (era && before.league != lo.league) {
            s.pages[era - 1] = rune_page::canonical(lo.league,era);
            if (&s == &match_setup_) saved.league = s.pages[era - 1];
        }
        if (lo.keystone != before.keystone) saved.keystone = lo.keystone;
        if (lo.tree != before.tree || lo.nodes != before.nodes) saved.tree = lo.tree, saved.nodes = lo.nodes;
        if (lo.runes != before.runes) saved.runes = lo.runes;
        if (lo.classic != before.classic) saved.classic = lo.classic;
        if (lo.quints != before.quints) saved.quints = lo.quints;
        if (lo.masteries != before.masteries) saved.masteries = lo.masteries;
        if (lo.aspects != before.aspects) saved.aspects = lo.aspects;
        c.changed = true;
    }

    // [U-777] Keep numeric bonuses, point budgets and build choices in
    // separate groups. This summary also appears in the draft and tutorial.
    if (!wide) {
        const float px = x + w - panel_w, py = top - 38;
        const float left = px + 13, inner = panel_w - 26;
        chrome::sheet(ren_, px, py, panel_w, h + 38, chrome::indigo);
        display_text(ren_, left, py + 7, tr("Bonuses"), inner, chrome::paper, 20);
        static float offset = 0, limit = 0;
        if (hover(ui_, px, top, panel_w, h)) offset -= ui_.wheel * 40;
        offset = std::clamp(offset, 0.f, limit);
        const SDL_Rect summary_clip{int(px), int(top), int(panel_w), int(h)};
        SDL_SetRenderClipRect(ren_, &summary_clip);
        float ly = top - offset;
        const auto gives = loadout_stat_lines(lo);
        for (const auto& g : gives) {
            for (const auto& part : wrap_lines(g, inner - 8)) {
                text_fit(ren_, left, ly + 3, part, inner, kAccent, 1.15f);
                ly += 21;
            }
        }
        if (gives.empty()) {
            text_fit(ren_, left, ly + 3, tr("nothing yet"), inner, kGrey, 1.12f);
            ly += 21;
        }
        auto divider = [&] {
            chrome::rule(ren_, left, ly + 10, inner);
            ly += 26;
        };
        auto meter = [&](const std::string& name, int current, int max) {
            const auto count = std::format("{} / {}", current, max);
            const float size = text_w(count);
            text_fit(ren_, left, ly, name, inner - size - 8, kText, 1.12f);
            text(ren_, left + inner - size, ly, count, current == max ? kAccent : kGrey);
            fill_rect(ren_, left, ly + 18, inner, 3, chrome::line);
            if (current) fill_rect(ren_, left, ly + 18, inner * std::clamp(float(current) / float(max), 0.f, 1.f), 3, kAccent);
            ly += 32;
        };
        int marks = 0, quints = 0;
        for (const auto& section : lo.classic)
            for (auto number : section) marks += number;
        for (auto q : lo.quints) quints += q >= 0;
        divider();
        if (c.part(LoadoutPart::Runes)) meter(tr("Classic runes"), marks, kClassicSections * kClassicSlots);
        if (c.part(LoadoutPart::Quints)) meter(tr("Quintessences"), quints, kQuintSlots);
        if (c.part(LoadoutPart::Masteries)) meter(tr("Masteries"), mastery_points(lo), kMasteryPoints);
        auto choice = [&](const std::string& name, const std::string& value, const std::string& tag = {}) {
            const bool image = !tag.empty() && tag_picture(ren_, tag, left, ly + 2, 31);
            const float inset = image ? 39 : 0;
            text_fit(ren_, left + inset, ly + 2, name, inner - inset, kGrey);
            text_fit(ren_, left + inset, ly + 19, value, inner - inset, kText, 1.18f);
            ly += 43;
        };
        if (c.part(LoadoutPart::Keystone)) {
            if (lo.keystone >= 0 && std::size_t(lo.keystone) < keystones().size()) {
                const auto& key = keystones()[std::size_t(lo.keystone)];
                choice(tr("Keystone"), tr(key.name), loadout_icon("keystones", key.name, key.mod.key));
            } else choice(tr("Keystone"), tr("none"));
        }
        if (c.part(LoadoutPart::Tree)) {
            if (lo.tree >= 0 && std::size_t(lo.tree) < spec_trees().size()) {
                const auto& tree = spec_trees()[std::size_t(lo.tree)];
                choice(tr("Tree"), tr(tree.name), loadout_icon("loadout", tree.name, StatKey::Count));
            } else choice(tr("Tree"), tr("none"));
        }
        if (&s == &match_setup_ && c.part(LoadoutPart::Aspects)) choice(tr("Aspects"), aspects_text(aspect_champ_, lo.aspects));
        divider();
        std::int64_t total = 0;
        for (const auto& step : s.build)
            if (shop_.available(step.item)) total += shop_price(step.item);
        choice(tr("Build"), trf("{} steps · {} g", s.build.size(), total));
        if (!s.build.empty()) {
            const int columns = std::max(1, int(inner / 32));
            for (std::size_t i = 0; i < s.build.size(); ++i) {
                const auto item = s.build[i].item;
                const float ix = left + float(i % columns) * 32, iy = ly + float(i / columns) * 32;
                if (shop_.available(item)) draw_item_icon(ren_, item, ix, iy, 28);
                else rect(ren_, ix, iy, 28, 28, chrome::line);
            }
            ly += 32 * float((s.build.size() + columns - 1) / columns) + 6;
        }
        std::string levels = s.level_mode == 0 ? tr("priority") : tr("exact order");
        if (s.level_mode == 0)
            for (auto p : s.level_prio)
                if (rankable(p)) levels += std::string(" ") + kKeyNames[p];
        choice(tr("Levelling"), levels);
        for (const auto& [label, active] : {std::pair{tr("Auto-buy"), s.auto_buy}, std::pair{tr("auto-level"), set_.auto_level}}) {
            const auto& state = active ? tr("ON") : tr("OFF");
            const float size = text_w(state);
            text_fit(ren_, left, ly, label, inner - size - 8, kGrey);
            text(ren_, left + inner - size, ly, state, active ? kAccent : kText);
            ly += 21;
        }
        text_fit(ren_, left, ly, tr("(auto-level: Options → Game)"), inner, kGrey);
        ly += 24;
        limit = std::max(0.f, ly + offset - top - h + 8);
        chrome::scroll_mark(ren_, px + panel_w - 6, top, h, offset, limit);
        SDL_SetRenderClipRect(ren_, nullptr);
    }

    // ---- tooltip last, next to the mouse, kept on the screen
    if (in_tab && !c.tip.empty()) {
        float tw = 0;
        for (const std::string& l : c.tip) tw = std::max(tw, text_w(l));
        tw = std::min(tw + 16, 420.f);
        const float th = float(c.tip.size()) * 14 + 10;
        const float tx2 = std::min(ui_.mx + 16, float(sw) - tw - 4), ty2 = std::min(ui_.my + 16, float(sh) - th - 4);
        chrome::sheet(ren_, tx2, ty2, tw, th);
        for (std::size_t i = 0; i < c.tip.size(); ++i) text(ren_, tx2 + 8, ty2 + 6 + float(i) * 14, fit_text(c.tip[i], tw - 12), i == 0 ? kGold : kText);
    }
    if (c.changed && &s != &match_setup_) set_.save();  // ([U-636] the champion select's copy is not saved)
}

}  // namespace em
