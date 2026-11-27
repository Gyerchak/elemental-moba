// [U-179][U-199] Loading screen with splash arts, and the post-game statistics.
#include "net/ranking.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <map>

#include "client/app.hpp"
#include "client/item_browser.hpp"  // [U-721] (item_lines)
#include "client/locale.hpp"
#include "client/skill_text.hpp"
#include "game/loadout/aspects.hpp"  // [U-721] (aspect_slot)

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

// [U-721] the hover lines of each loadout part on the loading screen: what it is, what it does, its exact numbers
namespace {
void add_wrapped(std::vector<std::string>& L, const std::string& s, float wrap) {
    for (const std::string& l : wrap_lines(s, wrap)) L.push_back(l);
}
std::vector<std::string> special_tip(const SkillDef& d, std::string_view key, std::string_view what, float wrap) {
    std::vector<std::string> L{std::format("{}  [{}]  ·  {}", tr(d.name), key, what)};
    add_wrapped(L, tr(d.desc), wrap);
    for (const std::string& s : skill_lines(d)) add_wrapped(L, s, wrap);
    return L;
}
std::vector<std::string> keystone_tip(const KeystoneDef& k, float wrap) {
    std::vector<std::string> L{std::format("{}  ·  {}", tr(k.name), tr("keystone"))};
    add_wrapped(L, tr(k.desc), wrap);
    if (k.mod.key < StatKey::Count) L.push_back(fmt_mod(k.mod));
    return L;
}
std::vector<std::string> tree_tip(const Loadout& lo) {
    const SpecTree& t = spec_trees()[std::size_t(lo.tree)];
    std::vector<std::string> L{std::format("{}  ·  {} ({})", tr(t.name), tr("Tree"), tr(t.theme))};
    for (std::size_t i = 0; i < 3; ++i)
        if (lo.nodes[i] >= 0) {
            const SpecNode& n = t.tiers[i][std::size_t(lo.nodes[i])];
            L.push_back(std::format("{}{}: {}", loadout_icon("loadout", n.name, n.mod.key), tr(n.name), fmt_mod(n.mod)));
        }
    return L;
}
std::vector<std::string> classic_tip(const Loadout& lo) {
    std::vector<std::string> L{tr("Rune page")};
    for (std::size_t sec = 0; sec < std::size_t(kClassicSections); ++sec)
        for (std::size_t k = 0; k < std::size_t(kClassicKinds); ++k)
            if (const int n = lo.classic[sec][k]; n > 0) {
                const RuneDef& d = classic_runes()[sec][k];
                L.push_back(std::format("{} × {}: {}", n, tr(d.name), fmt_mod(d.mod, n)));
            }
    for (auto q : lo.quints)
        if (q >= 0) L.push_back(std::format("{}: {}", tr(quints()[std::size_t(q)].name), fmt_mod(quints()[std::size_t(q)].mod)));
    return L;
}
std::vector<std::string> mastery_tip(const Loadout& lo) {
    std::vector<std::string> L{std::format("{}: {} / {} / {}", tr("Masteries"), mastery_points_in_tree(lo, 0), mastery_points_in_tree(lo, 1), mastery_points_in_tree(lo, 2))};
    for (int t = 0; t < kMasteryTrees; ++t)
        for (int tier = 0; tier < kMasteryTiers; ++tier)
            for (int c = 0; c < kMasteryPerTier; ++c)
                if (const int r = lo.masteries[std::size_t(mastery_index(t, tier, c))]; r > 0) {
                    const MasteryDef& d = mastery_trees()[std::size_t(t)].tiers[std::size_t(tier)][std::size_t(c)];
                    L.push_back(std::format("{} {}/{}: {}", tr(d.name), r, d.max_rank, fmt_mod(d.mod, r)));
                }
    return L;
}
std::string mm_ss(double s) {
    const int t = std::max(0, int(s));
    return std::format("{}:{:02}", t / 60, t % 60);
}
}  // namespace

// [U-199][U-721] One player's card: the splash art (skin from the network if allowed, else my pack, else a placeholder) as big as the
// card, brighter as it loads; over its lower part, on a see-through band (the face stays free): the aspects, the loadout's parts as
// icons, the champion, the player and the loading progress. Every size comes from the card's size alone (no jitter [U-668]).
void App::loading_card(const RosterEntry& e, float x, float y, float w, float h, float icon, int icon_rows, LoadHover& hv) {
    const Loadout& lo = e.loadout;
    const int pct = net_.load.of(e.id);
    const float ts = std::clamp(w / 190.f, 1.f, 1.6f), lh = 14 * ts, bar = std::max(3.f, std::round(h * 0.018f));
    const float wrap = std::min(420.f, hv.screen_w - 24) / hv.scale;  // (the tooltip's lines at its own scale)
    SDL_Texture* splash = nullptr;
    // [fin-ui][U-98] the same rules as the model in the match (groups, per champion, per server)
    const std::string_view cname = champions()[std::size_t(e.champ)].name;
    const std::string& mine = set_.prefs(cname).skin;
    const int policy = e.id == net_.my_unit ? 2 : set_.skin_policy(e.team == net_.my_team ? Settings::SkinWho::Ally : Settings::SkinWho::Enemy, e.name, cname);
    if (auto it = net_.skins.find(e.id); policy == 1 && it != net_.skins.end()) splash = res_.texture_from_bmp(e.id, it->second);  // [U-200]
    if (!splash) splash = res_.champion_splash(e.champ, policy == 2 ? mine : "");
    fill_rect(ren_, x, y, w, h, {24, 24, 34, 255});
    if (splash) {  // the card covered, cut at the sides / the bottom (the face is at the top)
        float tw = 0, th = 0;
        SDL_GetTextureSize(splash, &tw, &th);
        const float sc = std::max(w / tw, h / th);
        const SDL_FRect src{(tw - w / sc) / 2, 0, w / sc, h / sc}, dst{x, y, w, h};
        const std::uint8_t v = std::uint8_t(150 + 105 * pct / 100);
        SDL_SetTextureColorMod(splash, v, v, v);
        SDL_RenderTexture(ren_, splash, &src, &dst);
        SDL_SetTextureColorMod(splash, 255, 255, 255);
    } else {
        view_->draw_icon(e.champ, x + w / 2 - w * 0.3f, y + h * 0.15f, w * 0.6f, false);
    }
    // ---- the see-through band: its height is fixed by the card's size
    const float chip = lh + 4;
    float big = 0;  // [U-721] a big card (few players) also shows what the loadout gives in total, a line or two
    std::vector<std::string> gives;
    if (h >= 420) {
        std::string all;
        for (const std::string& g : loadout_stat_lines(lo)) all += (all.empty() ? "" : "  ") + g;
        if (!all.empty()) gives = wrap_lines(all, (w - 16) * 0.9f / ts);  // (wrapped at scale 1, drawn at ts: a bigger font is a little wider)
        if (gives.size() > 2) gives.resize(2), gives[1] += " …";
        for (std::string& g : gives) g = fit_text(g, w - 16, ts);
        big = float(gives.size()) * lh;
    }
    const float band = 6 + big + chip + 4 + float(icon_rows) * (icon + 4) + 2 + 2 * lh + 4 + bar;
    const float by = y + h - band;
    for (int i = 0; i < 8; ++i)  // a soft top edge, then dark enough to read on any picture
        fill_rect(ren_, x, by + float(i) * band / 8, w, band / 8 + 1, {6, 8, 14, std::uint8_t(100 + i * 18)});
    float ly = by + 6;
    if (!gives.empty()) {
        for (const std::string& g : gives) text(ren_, x + 8, ly, g, {170, 230, 170}, ts), ly += lh;
    }
    // ---- the aspects: two chips, the key they change and the name (hover: the whole text and the changed numbers)
    const ChampionDef& cd = champions()[std::size_t(e.champ)];
    {
        const float cw2 = (w - 12) / 2;
        int k = 0;
        for (int i = 0; i < kAspectOptions && k < 2; ++i) {
            const AspectDef& a = cd.aspects[std::size_t(i)];
            if (!((lo.aspects >> i) & 1) || a.name.empty()) continue;
            const float cx = x + 4 + float(k++) * (cw2 + 4);
            const int sl = aspect_slot(a);
            fill_rect(ren_, cx, ly, cw2, chip, {40, 30, 70, 190});
            rect(ren_, cx, ly, cw2, chip, {150, 130, 220, 200});
            const std::string key(1, sl >= 0 ? "PQWERTYGH"[sl] : '?');
            fill_rect(ren_, cx + 1, ly + 1, chip - 2, chip - 2, a.ultimate ? Rgba{120, 30, 30, 230} : Rgba{60, 50, 100, 230});
            text(ren_, cx + (chip - text_w(key, ts)) / 2, ly + 2, key, {255, 230, 150}, ts);
            text(ren_, cx + chip + 3, ly + 2, fit_text(tr(a.name), cw2 - chip - 6, ts), {220, 210, 255}, ts);
            if (hover(ui_, cx, ly, cw2, chip)) hv.tip = aspect_tip_lines(cd, i, wrap), hv.at = {cx, ly, cw2, chip};
        }
        if (k == 0) text_fit(ren_, x + 8, ly + 2, std::format("{}: {}", tr("Aspects"), tr("none")), w - 16, {150, 150, 170}, ts);
    }
    ly += chip + 4;
    // ---- the parts as icons: Q, the two specials (G / H), the keystone, the tree, the shards, an old rune page and masteries, my build
    float ix = x + 6;
    const auto part = [&](float px, std::vector<std::string> tip) {
        if (hover(ui_, px, ly, icon, icon)) hv.tip = std::move(tip), hv.at = {px, ly, icon, icon};
    };
    {
        view_->draw_special_icons(e, ix, ly, icon);
        const SkillDef* list[] = {e.q >= 0 && e.q < int(q_options().size()) ? &q_options()[std::size_t(e.q)] : nullptr,
                                  e.f >= 0 && e.f < int(specials().size()) ? &specials()[std::size_t(e.f)] : nullptr,
                                  e.g >= 0 && e.g < int(specials().size()) ? &specials()[std::size_t(e.g)] : nullptr};
        static constexpr const char* kKey[] = {"Q", "G", "H"};
        for (int i = 0; i < 3; ++i)
            if (list[i]) part(ix + float(i) * (icon + 6), special_tip(*list[i], kKey[i], i == 0 ? tr("the Q option") : tr("special spell"), wrap));
        ix += 3 * (icon + 6) + 2;
        if (icon_rows > 1) ix = x + 6, ly += icon + 4;  // (a small card: the rest on a second row)
    }
    const auto pic = [&](const std::string& tag, std::vector<std::string> tip) {
        fill_rect(ren_, ix - 1, ly - 1, icon + 2, icon + 2, {10, 10, 16, 230});
        if (!tag_picture(ren_, tag, ix, ly, icon)) fill_rect(ren_, ix, ly, icon, icon, {60, 60, 80, 255});
        part(ix, std::move(tip));
        ix += icon + 3;
    };
    if (lo.keystone >= 0) {
        const KeystoneDef& k = keystones()[std::size_t(lo.keystone)];
        pic(loadout_icon("keystones", k.name, k.mod.key), keystone_tip(k, wrap));
    }
    if (lo.tree >= 0) pic(loadout_icon("loadout", spec_trees()[std::size_t(lo.tree)].name, StatKey::Count), tree_tip(lo));
    for (std::size_t s = 0; s < 3; ++s)
        if (lo.runes[s] >= 0) {
            const RuneDef& d = shards()[s][std::size_t(lo.runes[s])];
            pic(stat_icon(d.mod.key), {std::format("{}  ·  {}", tr(d.name), tr("Shards")), fmt_mod(d.mod)});
        }
    if (std::ranges::any_of(lo.classic, [](const auto& sec) { return std::ranges::any_of(sec, [](std::uint8_t n) { return n > 0; }); }) ||
        std::ranges::any_of(lo.quints, [](std::int8_t q) { return q >= 0; })) {
        std::string tag;  // the picture of its first rune
        for (std::size_t sec = 0; sec < std::size_t(kClassicSections) && tag.empty(); ++sec)
            for (std::size_t k = 0; k < std::size_t(kClassicKinds) && tag.empty(); ++k)
                if (lo.classic[sec][k]) tag = loadout_icon("runes", classic_runes()[sec][k].name, classic_runes()[sec][k].mod.key);
        pic(tag, classic_tip(lo));
    }
    if (mastery_points(lo) > 0) {
        int best = 0;
        for (int t = 1; t < kMasteryTrees; ++t)
            if (mastery_points_in_tree(lo, t) > mastery_points_in_tree(lo, best)) best = t;
        pic(loadout_icon("masteries", mastery_trees()[std::size_t(best)].name, StatKey::Count), mastery_tip(lo));
    }
    if (e.id == net_.my_unit && view_->match_setup_champ == e.champ && !view_->match_setup.build.empty()) {  // my build (only mine is known here)
        const std::vector<BuildStep>& b = view_->match_setup.build;
        std::vector<std::string> tip{std::format("{}  ({})", tr("My build"), view_->match_setup.auto_buy ? tr("auto-buy ON") : tr("auto-buy OFF"))};
        for (std::size_t i = 0; i < b.size(); ++i)
            if (b[i].item >= 0 && std::size_t(b[i].item) < kItems.size()) tip.push_back(std::format("{}. {}", i + 1, kItems[std::size_t(b[i].item)].name));
        if (b[0].item >= 0 && std::size_t(b[0].item) < kItems.size()) {
            const ItemDef& first = kItems[std::size_t(b[0].item)];
            for (const std::string& l : item_lines(first)) add_wrapped(tip, l, wrap);
            fill_rect(ren_, ix - 1, ly - 1, icon + 2, icon + 2, {10, 10, 16, 230});
            if (SDL_Texture* t = res_.item_icon(first.name)) {
                const SDL_FRect d{ix, ly, icon, icon};
                SDL_RenderTexture(ren_, t, nullptr, &d);
            }
            part(ix, std::move(tip));
            ix += icon + 3;
        }
    }
    ly += icon + 6;
    // ---- the champion, the player with the progress, the bar
    const bool me = e.id == net_.my_unit;
    text_fit(ren_, x + 8, ly, tr(cname), w - 16, {255, 230, 150}, ts);
    ly += lh;
    const std::string state = pct >= 100 ? tr("ready") : std::format("{}%", pct);
    const float sw = text_w(state, ts);
    text(ren_, x + w - 8 - sw, ly, state, pct >= 100 ? Rgba{140, 230, 140} : Rgba{230, 230, 240}, ts);
    text_fit(ren_, x + 8, ly, e.name, w - 24 - sw, me ? Rgba{255, 215, 90} : Rgba{235, 235, 240}, ts);
    if (hover(ui_, x, ly - lh, w, 2 * lh)) hv.whole = &e, hv.at = {x, y, w, h};  // the names: the whole loadout card
    const float bb = y + h - bar;
    fill_rect(ren_, x, bb, w, bar, {20, 20, 30, 255});
    fill_rect(ren_, x, bb, w * float(pct) / 100.f, bar, pct >= 100 ? Rgba{255, 200, 90, 255} : with_alpha(view_->team_colour(e.team), 255));
    rect(ren_, x, y, w, h, me ? Rgba{255, 210, 90} : view_->team_colour(e.team));
    if (me) rect(ren_, x + 1, y + 1, w - 2, h - 2, {255, 210, 90});
}

// [U-721] The one loading screen: it stays while the match loads behind it (GameView::preload: the models, the map, the sounds), at
// least load_min_s and until every player has loaded (each card shows its progress); a player not loaded by load_max_s disbands the game
void App::loading(double now_s) {
    // (not in the frame the match came in: that one read the map already; the renderer and the ground start in the next one)
    const float prog = now_s > loading_since_ ? view_->preload(net_, now_s) : 0.f;
    int pct = view_->preloaded() ? 100 : std::min(99, int(prog * 100));
    if (const char* st = SDL_getenv("EM_LOAD_STALL")) pct = std::min(pct, std::atoi(st));  // (a test: a client that never finishes)
    if (pct != load_sent_pct_ && (pct == 100 || now_s - load_sent_at_ >= 0.1)) net_.send_load(pct), load_sent_pct_ = pct, load_sent_at_ = now_s;
    if (const char* at = SDL_getenv("EM_LOAD_HOVER"))  // (a test: the mouse rests there)
        ui_.mx = float(std::atoi(at)), ui_.my = float(std::atoi(std::strchr(at, ',') ? std::strchr(at, ',') + 1 : at));
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(ren_, &w, &h);
    const float W = float(w), H = float(h);
    fill_rect(ren_, 0, 0, W, H, {8, 8, 14, 255});
    res_.load_async(true), res_.load_budget(3);  // [U-721] new pictures (the background, splash arts, icons) decoded on worker threads, 3 made a
                                                 // frame: ten at once held the first frame ~400 ms
    // [U-257] a loading picture behind the splashes (one of loading_1…5, chosen by the match start time)
    if (SDL_Texture* bg = res_.texture(std::format("screens/loading_{}.png", 1 + int(std::uint64_t(net_.start_ms / 1000) % 5)))) {
        float tw = 0, th = 0;
        SDL_GetTextureSize(bg, &tw, &th);
        const float sc = std::max(W / tw, H / th);
        const SDL_FRect d{(W - tw * sc) / 2, (H - th * sc) / 2, tw * sc, th * sc};
        SDL_SetTextureColorMod(bg, 70, 70, 80);
        SDL_RenderTexture(ren_, bg, nullptr, &d);
        SDL_SetTextureColorMod(bg, 255, 255, 255);
    }
    // ---- the teams, a row each: the others on top, mine at the bottom (where my base is on the map)
    std::map<int, std::vector<const RosterEntry*>> by_team;
    for (const auto& [id, e] : net_.roster) by_team[e.team].push_back(&e);
    std::vector<std::vector<const RosterEntry*>> teams;
    for (auto& [t, list] : by_team) {
        std::ranges::sort(list, {}, [](const RosterEntry* e) { return e->id; });
        if (t != net_.my_team) teams.push_back(list);
    }
    if (const auto it = by_team.find(net_.my_team); it != by_team.end()) teams.push_back(it->second);
    // ---- the top bar: what it waits for, the time (and its limit); the help line at the bottom
    const float ui_s = H >= 900 ? 1.4f : 1.f;  // (the bars' text: bigger on a big screen)
    const float top = std::clamp(H * 0.075f, 26.f, 56.f), tscale = top >= 44 ? 2.f : 1.5f, help_h = 8 + 14 * ui_s;
    const double since = net_.load.got ? net_.load.since_s + (now_s - net_.load.at) : now_s - loading_since_;
    std::string waiting;
    int n_wait = 0;
    for (const auto& list : teams)
        for (const RosterEntry* e : list)
            if (net_.load.of(e->id) < 100) waiting += (waiting.empty() ? "" : ", ") + e->name, ++n_wait;
    const std::string status = net_.load.phase == net::LoadPhase::Started ? trf("The match runs: loading the rest ({}%)", pct)
                             : n_wait == 0 ? trf("Everyone is ready: the match starts in {} s", std::max(0, int(std::ceil(net_.load.min_s - since))))
                                           : trf("Waiting for {}: {}", n_wait, waiting);
    const std::string clock = trf("{} (limit {})", mm_ss(since), mm_ss(net_.load.max_s));
    fill_rect(ren_, 0, 0, W, top, {0, 0, 0, 170});
    const std::string title = tr("Loading");
    text(ren_, 12, (top - 14 * tscale) / 2, title, {255, 220, 140}, tscale);
    text(ren_, 12 + text_w(title, tscale), (top - 14 * tscale) / 2, std::string(std::size_t(int(now_s * 3) % 4), '.'), {255, 220, 140}, tscale);
    const float title_w = text_w(title + "...", tscale) + 24, clock_w = text_w(clock, ui_s) + 16;
    text(ren_, W - clock_w, (top - 14 * ui_s) / 2, clock, {220, 220, 230}, ui_s);
    text(ren_, title_w, (top - 14 * ui_s) / 2, fit_text(status, W - title_w - clock_w - 12, ui_s), n_wait ? Rgba{230, 230, 240} : Rgba{140, 230, 140}, ui_s);
    // ---- the cards as big as the screen allows: every way of putting the teams in rows is tried, the biggest card wins
    // the splash arts' shape (640 × 935), a little wider for the loadout; where the width is left over, up to kWide (the picture's
    // bottom is cut, never the face)
    constexpr float kAspect = 0.70f, kWide = 0.85f;
    const float gap = std::clamp(W * 0.008f, 4.f, 12.f), team_gap = gap * 4, row_gap = std::clamp(H * 0.02f, 6.f, 20.f);
    const float ax = 8, ay = top + 6, aw = W - 16, ah = H - top - 6 - help_h - 6;
    const int nt = std::max<int>(1, int(teams.size()));
    int best_per = nt;
    float ch = 0, cw_max = 0, best_score = 0;
    for (int per = 1; per <= nt; ++per) {  // teams per row
        const int rows = (nt + per - 1) / per;
        float h_card = (ah - float(rows - 1) * row_gap) / float(rows), w_card = aw;
        for (int r = 0; r < rows; ++r) {
            int cards = 0, in_row = 0;
            for (int t = r * per; t < std::min(nt, (r + 1) * per); ++t) cards += int(teams.empty() ? 0 : teams[std::size_t(t)].size()), ++in_row;
            if (cards > 0) w_card = std::min(w_card, (aw - float(cards - in_row) * gap - float(in_row - 1) * team_gap) / float(cards));
        }
        h_card = std::min(h_card, w_card / kAspect);
        // (nearly the same size: the teams in rows of their own win, mine at the bottom)
        if (const float score = h_card * (1 + 0.1f * float(rows - 1)); score > best_score) best_score = score, ch = h_card, cw_max = w_card, best_per = per;
    }
    const float cw = std::floor(std::min(ch * kWide, cw_max));
    ch = std::floor(ch);
    // the icon size: one for every card (the most icons any card has must fit)
    int most = 6;  // (3 specials + 3 others: the same size whatever the loadouts)
    for (const auto& list : teams)
        for (const RosterEntry* e : list) {
            const Loadout& lo = e->loadout;
            const bool classic = std::ranges::any_of(lo.classic, [](const auto& sec) { return std::ranges::any_of(sec, [](std::uint8_t n) { return n > 0; }); }) ||
                                 std::ranges::any_of(lo.quints, [](std::int8_t q) { return q >= 0; });
            most = std::max(most, 3 + (lo.keystone >= 0) + (lo.tree >= 0) + int(std::ranges::count_if(lo.runes, [](std::int8_t r) { return r >= 0; })) + classic +
                                      (mastery_points(lo) > 0) + (e->id == net_.my_unit));
        }
    // (the row: 3 specials 6 px apart, 2 px, the rest 3 px apart, inside the card's 6 px edges; too small for 12 px icons: two rows,
    // the specials on the first)
    float icon = std::floor(std::min(34.f, (cw - 12 - 2 - 18 - 3 * float(most - 3)) / float(most)));
    int icon_rows = 1;
    if (icon < 12) icon = std::floor(std::clamp(std::min((cw - 12 - 18) / 3, (cw - 12 + 3) / float(most - 3) - 3), 8.f, 34.f)), icon_rows = 2;
    const int rows = (nt + best_per - 1) / best_per;
    const float total_h = float(rows) * ch + float(rows - 1) * row_gap;
    LoadHover hv;
    hv.screen_w = W, hv.scale = ui_s;
    const bool all = SDL_GetKeyboardState(nullptr)[set_.keys[std::size_t(Action::Score)]];  // [U-586] everyone's loadout while held
    for (int r = 0; r < rows; ++r) {
        float row_w = 0;
        int in_row = 0;
        for (int t = r * best_per; t < std::min(nt, (r + 1) * best_per); ++t)
            row_w += float(teams[std::size_t(t)].size()) * (cw + gap) - gap + (in_row++ ? team_gap : 0);
        float x = ax + (aw - row_w) / 2;
        const float y = ay + (ah - total_h) / 2 + float(r) * (ch + row_gap);
        for (int t = r * best_per; t < std::min(nt, (r + 1) * best_per); ++t) {
            if (t > r * best_per) x += team_gap - gap;
            for (const RosterEntry* e : teams[std::size_t(t)]) {
                loading_card(*e, x, y, cw, ch, icon, icon_rows, hv);
                if (all) view_->draw_loadout_card(*e, x + 4, y + 4, cw - 8, true, e->team == net_.my_team);
                x += cw + gap;
            }
        }
    }
    res_.load_async(false), res_.load_budget(-1);
    const std::string help = trf("Hover an icon or an aspect: its exact numbers   ·   a name: the whole loadout   ·   hold {}: everyone's",
                                 SDL_GetScancodeName(set_.keys[std::size_t(Action::Score)]));
    const std::string help_fit = fit_text(help, W - 24, ui_s);
    fill_rect(ren_, W / 2 - text_w(help_fit, ui_s) / 2 - 8, H - help_h, text_w(help_fit, ui_s) + 16, help_h, {0, 0, 0, 170});
    text(ren_, W / 2 - text_w(help_fit, ui_s) / 2, H - help_h + 4, help_fit, {220, 220, 230}, ui_s);
    // ---- what the mouse is on, last (on top), beside the thing it belongs to and inside the screen
    if (!all && hv.whole && hv.tip.empty()) {
        const float lw = std::min(320.f, W - 8), lx = hv.at.x + hv.at.w + 8 + lw <= W ? hv.at.x + hv.at.w + 8 : std::max(4.f, hv.at.x - lw - 8);
        view_->draw_loadout_card(*hv.whole, lx, std::clamp(hv.at.y, 4.f, std::max(4.f, H - 420)), lw, false, hv.whole->team == net_.my_team);
    }
    if (!hv.tip.empty()) {
        const float lh = 14 * ui_s;
        float tw = 0;
        for (const std::string& l : hv.tip) tw = std::max(tw, text_w(l, ui_s));
        tw = std::min(tw + 16, W - 8);
        const std::size_t fit_n = std::size_t(std::max(1.f, (H - 18) / lh));
        if (hv.tip.size() > fit_n) hv.tip.resize(fit_n), hv.tip.back() = "…";
        const float th = float(hv.tip.size()) * lh + 10;
        float tx = hv.at.x + hv.at.w + 6;
        if (tx + tw > W - 4) tx = hv.at.x - tw - 6;
        tx = std::clamp(tx, 4.f, std::max(4.f, W - tw - 4));
        const float ty = std::clamp(hv.at.y, 4.f, std::max(4.f, H - th - 4));
        fill_rect(ren_, tx, ty, tw, th, {12, 12, 20, 245});
        rect(ren_, tx, ty, tw, th, {255, 190, 100});
        for (std::size_t i = 0; i < hv.tip.size(); ++i)
            text(ren_, tx + 8, ty + 6 + float(i) * lh, fit_text(hv.tip[i], tw - 12, ui_s), i == 0 ? Rgba{255, 220, 140} : Rgba{225, 225, 235}, ui_s);
    }
    // (a test: EM_LOADING_SHOT=<file.bmp> a picture of this screen EM_LOADING_SHOT_AT s after it came (default 3); EM_LOADING_SHOT_QUIT=1: then quit)
    if (const char* shot = SDL_getenv("EM_LOADING_SHOT"); shot && !load_shot_done_ &&
        now_s - loading_since_ >= (SDL_getenv("EM_LOADING_SHOT_AT") ? std::atof(SDL_getenv("EM_LOADING_SHOT_AT")) : 3.0))
        if (SDL_Surface* s = (SDL_FlushRenderer(ren_), SDL_RenderReadPixels(ren_, nullptr))) {
            SDL_SaveBMP(s, shot);
            SDL_DestroySurface(s);
            load_shot_done_ = true;
            if (SDL_getenv("EM_LOADING_SHOT_QUIT")) quit_ = true;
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
        std::size_t shown = 0;
        for (auto it = net_.chat.rbegin(); it != net_.chat.rend() && shown < 2; ++it, ++shown)
            text(ren_, 30, H - 84 - float(shown) * 14, fit_text(it->channel == net::Chat::System ? tr_server(it->text) : it->text, W / 2 - 200), {200, 200, 210});  // ([U-182])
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
