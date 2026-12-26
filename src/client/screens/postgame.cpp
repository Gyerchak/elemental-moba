// [U-179][U-199] Loading screen with splash arts, and the post-game statistics.
#include "net/ranking.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <map>

#include "client/player_label.hpp"
#include "client/presentation.hpp"
#include "game/match/maps.hpp"
#include "client/app.hpp"
#include "client/item_browser.hpp"  // [U-721] (item_lines)
#include "client/locale.hpp"
#include "client/skill_text.hpp"
#include "game/loadout/aspects.hpp"  // [U-721] (aspect_slot)

namespace em {

using namespace gfx;

namespace {
// [U-776] Shared surfaces keep the load and result screens readable over any pack art.
constexpr auto ink = with_alpha(chrome::ink, 244), surface = with_alpha(chrome::panel, 240), edge = chrome::line;
constexpr auto ivory = chrome::paper, muted = chrome::soft, amber = chrome::brass, mint = chrome::jade;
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
}  // namespace

std::string mm_ss(double s) {
    const int t = std::max(0, int(s));
    return std::format("{}:{:02}", t / 60, t % 60);
}

// [U-199][U-721] One player's card: the splash art (skin from the network if allowed, else my pack, else a placeholder) as big as the
// card, brighter as it loads; over its lower part, on a see-through band (the face stays free): the aspects, the loadout's parts as
// icons, the champion, the player and the loading progress. Every size comes from the card's size alone (no jitter [U-668]).
void App::loading_card(const RosterEntry& e, float x, float y, float w, float h, float icon, int icon_rows, LoadHover& hv) {
    const Loadout& lo = e.loadout;
    const int pct = std::clamp(int(net_.load.of(e.id)), 0, 100);
    const float ts = std::clamp(w / 205.f, .84f, 1.5f), lh = 16 * ts, bar = std::max(3.f, std::round(h * 0.018f));
    const float wrap = std::min(420.f, hv.screen_w - 24) / hv.scale;  // (the tooltip's lines at its own scale)
    SDL_Texture* splash = nullptr;
    // [fin-ui][U-98] the same rules as the model in the match (groups, per champion, per server)
    // A disconnected pack may leave a seat before its portrait is available.
    if (e.champ < 0 || std::size_t(e.champ) >= champions().size()) {
        chrome::sheet(ren_, x, y, w, h, chrome::indigo, view_->team_colour(e.team));
        text_fit(ren_, x + 8, y + h / 2 - 8, e.name, w - 16, ivory);
        return;
    }
    const std::string_view cname = champions()[std::size_t(e.champ)].name;
    const std::string& mine = set_.prefs(cname).skin;
    const int policy = e.id == net_.my_unit ? 2 : set_.skin_policy(e.team == net_.my_team ? Settings::SkinWho::Ally : Settings::SkinWho::Enemy, e.name, cname);
    if (auto it = net_.skins.find(e.id); policy == 1 && it != net_.skins.end()) splash = res_.texture_from_bmp(e.id, it->second);  // [U-200]
    if (!splash) splash = res_.champion_splash(e.champ, policy == 2 ? mine : "");
    fill_rect(ren_, x, y, w, h, surface);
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
    // [U-776] Many teams on a short screen can leave less room than the two rows of icons need.
    // Keep the splash and the ready state visible, with the full loadout on hover.
    if (w < 109 || h < 148) {
        const float base = y+h-34;
        fill_rect(ren_, x, base, w, 34, ink);
        text_fit(ren_, x+4, base+3, tr(cname), w-8, ivory, .94f);
        const auto state = std::format("{}%", pct);
        const float sw = text_w(state, .85f);
        text_fit(ren_, x+4, base+17, player_label(e.name), std::max(0.f, w-sw-12), muted, .85f);
        text(ren_, x+w-sw-4, base+17, state, pct == 100 ? mint : amber, .85f);
        fill_rect(ren_, x, y+h-3, w*float(pct)/100, 3, mint);
        rect(ren_, x, y, w, h, e.id == net_.my_unit ? amber : view_->team_colour(e.team));
        if (hover(ui_, x, y, w, h)) hv.whole = &e, hv.at = {x, y, w, h};
        return;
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
    const float fade = std::clamp(h*.10f, 10.f, 54.f);
    for (int i = 0; i < 12; ++i)
        fill_rect(ren_, x, by-fade+float(i)*fade/12, w, fade/12+.5f, {9, 18, 30, std::uint8_t(10+i*12)});
    fill_rect(ren_, x, by, w, band, with_alpha(chrome::ink, 231));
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
            fill_rect(ren_, cx, ly, cw2, chip, surface);
            rect(ren_, cx, ly, cw2, chip, edge);
            const std::string key(1, sl >= 0 ? "PQWERTYGH"[sl] : '?');
            fill_rect(ren_, cx + 1, ly + 1, chip - 2, chip - 2, a.ultimate ? Rgba{104, 62, 47} : Rgba{29, 72, 76});
            text(ren_, cx + (chip - text_w(key, ts)) / 2, ly+(chip-10*ts)/2, key, amber, ts);
            text_fit(ren_, cx+chip+3, ly+(chip-10*ts)/2, tr(a.name), cw2-chip-6, ivory, ts);
            if (hover(ui_, cx, ly, cw2, chip)) hv.tip = aspect_tip_lines(cd, i, wrap), hv.at = {cx, ly, cw2, chip};
        }
        if (k == 0) chrome::rule(ren_, x + 8, ly + chip / 2, w - 16);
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
        if (!tag_picture(ren_, tag, ix, ly, icon)) {
            fill_rect(ren_, ix, ly, icon, icon, chrome::raised);
            chrome::diamond(ren_, ix + icon / 2, ly + icon / 2, icon * .22f, amber);
        }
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
            if (b[i].item >= 0 && std::size_t(b[i].item) < kItems.size()) tip.push_back(std::format("{}. {}", i + 1, tr(kItems[std::size_t(b[i].item)].name)));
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
    text_fit(ren_, x + 8, ly, tr(cname), w - 16, me ? amber : ivory, ts * 1.22f);
    ly += lh;
    const std::string state = pct >= 100 ? tr("Ready") : std::format("{}%", pct);
    const float sw = text_w(state, ts);
    text(ren_, x + w - 8 - sw, ly, state, pct >= 100 ? mint : ivory, ts);
    text_fit(ren_, x + 8, ly, player_label(e.name), w - 24 - sw, me ? amber : muted, ts);
    if (hover(ui_, x, ly - lh, w, 2 * lh)) hv.whole = &e, hv.at = {x, y, w, h};  // the names: the whole loadout card
    const float bb = y + h - bar;
    fill_rect(ren_, x, bb, w, bar, chrome::indigo);
    fill_rect(ren_, x, bb, w * float(pct) / 100.f, bar, pct >= 100 ? mint : amber);
    rect(ren_, x, y, w, h, me ? amber : edge);
    fill_rect(ren_, x + 1, y + 1, w - 2, 3, view_->team_colour(e.team));
    if (me) {
        rect(ren_, x + 2, y + 2, w - 4, h - 4, with_alpha(amber, 190));
        chrome::diamond(ren_, x + w / 2, y + 4, 8, ink);
        chrome::diamond(ren_, x + w / 2, y + 4, 5, amber);
    }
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
    gfx::screen_size(ren_, &w, &h);
    const float W = float(w), H = float(h);
    fill_rect(ren_, 0, 0, W, H, ink);
    res_.load_async(true), res_.load_budget(3);  // [U-721] new pictures (the background, splash arts, icons) decoded on worker threads, 3 made a
                                                 // frame: ten at once held the first frame ~400 ms
    // [U-257] a loading picture behind the splashes (one of loading_1…5, chosen by the match start time)
    if (SDL_Texture* bg = res_.texture(std::format("screens/loading_{}.png", 1 + int(std::uint64_t(net_.start_ms / 1000) % 5)))) {
        float tw = 0, th = 0;
        SDL_GetTextureSize(bg, &tw, &th);
        const float sc = std::max(W / tw, H / th);
        const SDL_FRect d{(W - tw * sc) / 2, (H - th * sc) / 2, tw * sc, th * sc};
        SDL_SetTextureColorMod(bg, 162, 175, 186);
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
    const float top = std::clamp(H * .092f, 40.f, 78.f), help_h = 14 + 14 * ui_s;
    const float margin = std::clamp(W * .035f, 14.f, 72.f);
    const double since = net_.load.got ? net_.load.since_s + (now_s - net_.load.at) : now_s - loading_since_;
    std::string waiting;
    int n_wait = 0;
    for (const auto& list : teams)
        for (const RosterEntry* e : list)
            if (net_.load.of(e->id) < 100) waiting += (waiting.empty() ? "" : ", ") + e->name, ++n_wait;
    const std::string status = teams.empty() || net_.load.phase == net::LoadPhase::Started ? trf("Loading match · {}%", pct)
                             : n_wait == 0 ? trf("Match starts in {} s", std::max(0, int(std::ceil(net_.load.min_s - since))))
                                           : trf("Players loading · {}", n_wait);
    const std::string clock = trf("{} (limit {})", mm_ss(since), mm_ss(net_.load.max_s));
    fill_rect(ren_, 0, 0, W, top, ink);
    const float title_w = std::min(W * .32f, 465.f), title_h = std::min(32.f, top * .48f);
    display_text(ren_, margin, (top - title_h) / 2, tr(cur_map().name), title_w, ivory, title_h);
    const float clock_w = std::min(W * .23f, text_w(clock, ui_s) + 10);
    text_fit(ren_, W - margin - clock_w, top / 2 - 4 * ui_s, clock, clock_w, muted, ui_s);
    const float left = margin + title_w + 18, room = W - margin - clock_w - left - 12;
    const auto summary = fit_text(waiting.empty() ? status : status + "   ·   " + waiting, room, ui_s);
    const float centre = left + room / 2;
    text(ren_, centre - text_w(summary, ui_s) / 2, top / 2 - 4 * ui_s, summary, n_wait ? amber : mint, ui_s);
    const float progress = W * std::clamp(float(pct) / 100, 0.f, 1.f);
    fill_rect(ren_, 0, top - 3, W, 3, edge);
    fill_rect(ren_, 0, top - 3, progress, 3, mint);
    if (pct > 0 && pct < 100) chrome::diamond(ren_, progress, top - 2, 4.f, ivory);
    if (teams.empty()) {
        res_.load_async(false), res_.load_budget(-1);
        return;
    }
    // ---- the cards as big as the screen allows: every way of putting the teams in rows is tried, the biggest card wins
    // the splash arts' shape (640 × 935), a little wider for the loadout; where the width is left over, up to kWide (the picture's
    // bottom is cut, never the face)
    constexpr float kAspect = 0.70f, kWide = 0.85f;
    const float gap = std::clamp(W * .009f, 5.f, 16.f), team_gap = gap * 3, row_gap = std::clamp(H * .022f, 8.f, 26.f);
    const float ax = margin, ay = top + gap, aw = W - 2 * margin, ah = H - top - help_h - gap * 2;
    const float caption = H >= 590 && teams.size() <= 4 ? 25.f : 0.f;
    const int nt = int(teams.size());
    int best_per = nt;
    float ch = 0, cw_max = 0, best_score = 0;
    for (int per = 1; per <= nt; ++per) {  // teams per row
        const int rows = (nt + per - 1) / per;
        float h_card = (ah - float(rows - 1) * row_gap) / float(rows) - caption, w_card = aw;
        for (int r = 0; r < rows; ++r) {
            int cards = 0, in_row = 0;
            for (int t = r * per; t < std::min(nt, (r + 1) * per); ++t) cards += int(teams[std::size_t(t)].size()), ++in_row;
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
    icon = std::min(icon, std::max(8.f, std::floor(ch*.23f/float(icon_rows))));
    const int rows = (nt + best_per - 1) / best_per;
    const float total_h = float(rows) * (ch + caption) + float(rows - 1) * row_gap;
    LoadHover hv;
    hv.screen_w = W, hv.scale = ui_s;
    const bool all = SDL_GetKeyboardState(nullptr)[set_.keys[std::size_t(Action::Score)]];  // [U-586] everyone's loadout while held
    for (int r = 0; r < rows; ++r) {
        float row_w = 0;
        int in_row = 0;
        for (int t = r * best_per; t < std::min(nt, (r + 1) * best_per); ++t)
            row_w += float(teams[std::size_t(t)].size()) * (cw + gap) - gap + (in_row++ ? team_gap : 0);
        float x = ax + (aw - row_w) / 2;
        const float y = ay + (ah - total_h) / 2 + caption + float(r) * (ch + row_gap + caption);
        for (int t = r * best_per; t < std::min(nt, (r + 1) * best_per); ++t) {
            if (t > r * best_per) x += team_gap - gap;
            if (caption > 0) {
                const auto& group = teams[std::size_t(t)];
                const float team_w = float(group.size()) * (cw + gap) - gap;
                const int team = group.front()->team;
                const auto tone = mixc(view_->team_colour(team), ivory, 46);
                const auto name = team_display_name(team);
                const float name_w = std::min(team_w - 16, text_w(name, 1.22f) + 20);
                const float tx = x + (team_w - name_w) / 2;
                fill_rect(ren_, tx - 4, y - caption, name_w + 8, caption - 2, with_alpha(ink, 214));
                text_fit(ren_, tx + 10, y - caption + 6, name, name_w - 20, tone, 1.22f);
                if (team_w - name_w > 50) {
                    line(ren_, x, y - 14, tx - 10, y - 14, with_alpha(tone, 170));
                    line(ren_, tx + name_w + 10, y - 14, x + team_w, y - 14, with_alpha(tone, 170));
                }
            }
            for (const RosterEntry* e : teams[std::size_t(t)]) {
                loading_card(*e, x, y, cw, ch, icon, icon_rows, hv);
                if (all) {
                    const SDL_Rect bounds{int(x), int(y), int(cw), int(ch)};
                    SDL_SetRenderClipRect(ren_, &bounds);
                    view_->draw_loadout_card(*e, x+4, y+4, cw-8, true, e->team == net_.my_team);
                    SDL_SetRenderClipRect(ren_, nullptr);
                }
                x += cw + gap;
            }
        }
    }
    res_.load_async(false), res_.load_budget(-1);
    const std::string help = trf("Hover for details    ·    Hold {} for loadouts",
                                 SDL_GetScancodeName(set_.keys[std::size_t(Action::Score)]));
    const std::string help_fit = fit_text(help, W - 24, ui_s);
    fill_rect(ren_, 0, H - help_h, W, help_h, with_alpha(ink, 215));
    text(ren_, W / 2 - text_w(help_fit, ui_s) / 2, H - help_h + 7, help_fit, ivory, ui_s);
    // ---- what the mouse is on, last (on top), beside the thing it belongs to and inside the screen
    if (!all && hv.whole && hv.tip.empty()) {
        const float lw = std::min(320.f, W - 8), lx = hv.at.x + hv.at.w + 8 + lw <= W ? hv.at.x + hv.at.w + 8 : std::max(4.f, hv.at.x - lw - 8);
        view_->draw_loadout_card(*hv.whole, lx, std::clamp(hv.at.y, 4.f, std::max(4.f, H - 420)), lw, false, hv.whole->team == net_.my_team);
    }
    if (!hv.tip.empty()) {
        const float lh = 16 * ui_s;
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
        chrome::sheet(ren_, tx, ty, tw, th, ink);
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
    gfx::screen_size(ren_, &w, &h);
    const float W = float(w), H = float(h);
    if (const char* at = SDL_getenv("EM_POST_HOVER"))  // [U-755] (a test: the mouse rests there, "x,y")
        ui_.mx = float(std::atof(at)), ui_.my = float(std::atof(std::strchr(at, ',') ? std::strchr(at, ',') + 1 : at));
    const bool won = net_.winner == net_.my_team || net_.spectator;
    const bool finished = net_.winner >= 0 && net_.winner != 255;
    const std::string title = !finished ? tr("not finished") : net_.spectator ? trf("{} wins", team_display_name(net_.winner))
                                                                            : won ? tr("Victory") : tr("Defeat");
    // [U-776] Keep the title, tabs and footer clear of the results at every window size.
    const bool small = W < 920 || H < 520;
    const float x = small ? 12.f : std::clamp(W*.026f, 20.f, 52.f), width = W-2*x;
    // [U-777] The result stays visible when changing analysis tabs. Avoid
    // presenting a partial or abandoned record as a defeat.
    const float title_w = std::min(415.f, width * .30f);
    const float top = small ? 46.f : 80.f;
    const auto result = !finished ? muted : won ? amber : chrome::vermilion;
    fill_rect(ren_, 0, 0, W, H, {7, 16, 25, 117});
    fill_rect(ren_, 0, 0, W, top, with_alpha(ink, 223));
    display_text(ren_, x, small ? 11 : 10, title, title_w - 6, result, small ? 22 : 34);
    if (!small) {
        std::map<int, int> kills;
        for (const auto& seat : net_.final_stats) kills[seat.team] += seat.kills;
        auto summary = trf("{} players · {} teams", net_.final_stats.size(), kills.size());
        if (kills.size() == 2) {
            const auto [a, score_a] = *kills.begin();
            const auto [b, score_b] = *kills.rbegin();
            summary = trf("Kills · {} {}   /   {} {}", team_display_name(a), score_a, score_b, team_display_name(b));
        }
        text_fit(ren_, x, 53, summary, title_w, ivory, 1.1f);
    }
    chrome::rule(ren_, x, top - 4, width, result);
    constexpr const char* views[] = {"Statistics", "Damage record (Alt)", "Loadouts and keystones", "Graphs"};
    const float tab_width = std::min(858.f, width-title_w-10);
    float bx = W-x-tab_width, total = 0;
    for (const char* name : views) total += text_w(tr(name))+42;
    for (int i = 0; i < 4; ++i) {
        const float tw = (tab_width-15)*(text_w(tr(views[i]))+42)/total;
        const float th = small ? 26.f : 32.f;
        if (chrome::tab(ren_, ui_, bx, (top-th)/2, tw, th, tr(views[i]), post_view_ == i)) post_view_ = i;
        bx += tw+5;
    }
    const bool record = post_view_ == 1 || (post_view_ != 3 && (SDL_GetModState() & SDL_KMOD_ALT) != 0);
    const bool loadouts = post_view_ == 2 && !record;
    const float bottom = history_view_ ? (small ? 52.f : 72.f) : (small ? 78.f : 94.f);
    float y = top + (small ? 6.f : 14.f);
    int& page = post_page_;
    std::string hover_text;
    if (post_view_ != 3) {
        std::vector<const net::FinalRow*> rows;
        bool ranked = false;
        for (const auto& r : net_.final_stats) rows.push_back(&r), ranked |= r.lp_after >= 0;
        std::ranges::stable_sort(rows, {}, [](const auto* row) { return row->team; });
        const float header_h = small ? 24.f : 30.f;
        const bool stacked = W < (ranked ? 1160 : 1040);
        const float min_h = (loadouts ? 35.f : 21.f)+(stacked ? 18.f : 0.f);
        const float room = std::max(min_h, H-bottom-y-header_h-6);
        const int per = std::max(1, int(room/min_h));
        const int pages = std::max(1, (int(rows.size())+per-1)/per);
        page = std::clamp(page, 0, pages-1);
        const float preferred = (loadouts ? 50.f : 40.f)+(stacked ? 19.f : 0.f);
        const float row_h = std::min(preferred, std::floor(room / float(std::clamp(int(rows.size()), 1, per))));
        const float line_h = row_h-(stacked ? 18.f : 0.f);
        const float pic = stacked ? 15.f : std::min(23.f, row_h-5);
        const float rank_w = ranked ? std::clamp(W*.095f, 98.f, 148.f) : 0;
        const float gear = (pic+2)*kItemSlots+rank_w+10;
        const float stats_w = width-(stacked ? 0.f : gear);
        const float player_w = std::clamp(stats_w*.174f, 96.f, 235.f);
        const float content_x = x+player_w, content_w = stats_w-player_w-5;
        const float sc = small ? .95f : W >= 1450 ? 1.18f : 1.05f;
        const auto label = [&](float left, float cy, float cell_w, const std::string& value, Rgba colour, bool centre = true, bool heading = false) {
            const float size = heading ? std::min(sc, 1.f) : sc;
            float used = size;
            if (text_w(value, size) > cell_w-4) used = std::clamp((cell_w-4)/std::max(1.f, text_w(value, size))*size, .78f, size);
            const auto str = fit_text(value, cell_w-4, used);
            text(ren_, left+(centre ? (cell_w-text_w(str, used))/2 : 2), cy-5*used, str, colour, used);
            if (str != value && hover(ui_, left, cy-7, cell_w, 14)) hover_text = value;
        };
        // One column definition serves headings and numbers. Free space goes to player and keystone names.
        const auto stats = [&](const net::FinalRow* r, float cy, const std::string& ks) {
            float left = content_x;
            auto cell = [&](float weight, const std::string& key, const std::string& value, const std::string& icon = {}, bool highlight = false) {
                const float cw = content_w*weight/100;
                const auto& s = r ? value : key;
                const auto caption = !r && text_w(icon+key) < cw-4 ? icon+key : s;
                label(left, cy, cw, caption, highlight ? amber : r ? ivory : muted, true, !r);
                left += cw;
            };
            const net::FinalRow blank{};
            const auto& v = r ? *r : blank;
            if (record) {
                cell(10, tr("Dealt"), std::to_string(v.dmg_champs), stat_icon(StatKey::Attack), true);
                cell(11, tr("Before def."), std::to_string(v.dealt_pre));
                cell(10, tr("Stopped"), std::to_string(std::max(0, v.dealt_pre-v.dmg_champs)), stat_icon(StatIcon::Mitigated));
                cell(10, tr("Taken"), std::to_string(v.dmg_taken), stat_icon(StatIcon::DamageTaken), true);
                cell(11, tr("Before def."), std::to_string(v.taken_pre));
                cell(10, tr("Stopped"), std::to_string(std::max(0, v.taken_pre-v.dmg_taken)), stat_icon(StatIcon::Mitigated));
                cell(9, tr("Best hit"), std::to_string(v.highest_hit));
                cell(10, tr("Best auto"), std::to_string(v.highest_auto));
                cell(9, tr("Minions"), std::to_string(v.dmg_minions), stat_icon(StatIcon::Minions));
                cell(10, tr("Monsters"), std::to_string(v.dmg_monsters));
            } else {
                cell(6, tr("Lvl"), std::to_string(v.level), stat_icon(StatIcon::Experience));
                cell(13, tr("K / D / A"), std::format("{} / {} / {}", v.kills, v.deaths, v.assists));
                cell(7, tr("CS"), std::to_string(v.cs), stat_icon(StatIcon::Minions));
                cell(10, tr("Gold"), std::to_string(v.gold), stat_icon(StatIcon::Gold), true);
                cell(10, tr("Dmg"), std::to_string(v.dmg_champs), stat_icon(StatKey::Attack));
                cell(9, tr("Taken"), std::to_string(v.dmg_taken), stat_icon(StatIcon::DamageTaken));
                cell(8, tr("Heal"), std::to_string(v.healing), stat_icon(StatIcon::Healing));
                cell(8, tr("Shield"), std::to_string(v.shielding), stat_icon(StatIcon::Shield));
                cell(8, tr("Vision"), std::format("{:.1f}", v.vscore/10.0), stat_icon(StatIcon::TrueSight));
                cell(21, tr("Keystone (impact)"), ks);
            }
        };
        fill_rect(ren_, x, y, width, header_h, surface);
        if (pages > 1) {
            if (button(ren_, ui_, x+4, y+2, 22, header_h-4, "‹", false, page > 0)) --page;
            if (button(ren_, ui_, content_x-26, y+2, 22, header_h-4, "›", false, page+1 < pages)) ++page;
            label(x+26, y+header_h/2, player_w-52, std::format("{} / {}", page+1, pages), ivory);
        } else label(x+9, y+header_h/2, player_w-10, tr("Player"), ivory, false, true);
        if (loadouts) label(content_x, y+header_h/2, content_w, tr("Loadouts and keystones"), ivory, false, true);
        else stats(nullptr, y+header_h/2, {});
        if (!stacked) {
            label(x+stats_w, y+header_h/2, gear-rank_w, tr("items"), muted, false, true);
            if (ranked) label(W-x-rank_w, y+header_h/2, rank_w, tr("Rank"), muted, false, true);
        }
        y += header_h;
        for (int i = page*per; i < std::min(int(rows.size()), (page+1)*per); ++i) {
            const net::FinalRow& r = *rows[std::size_t(i)];
            const auto e = net_.roster.find(r.unit);
            const std::string who = e != net_.roster.end() ? e->second.name : "?";
            const bool mine = r.unit == net_.my_unit, hot = hover(ui_, x, y, width, row_h);
            const Rgba team = team_colour_for(r.team, set_.colourblind);
            fill_rect(ren_, x, y, width, row_h - 1, hot ? chrome::raised : mine ? chrome::selected : i % 2 ? surface : ink);
            if (i > page * per && r.team != rows[std::size_t(i-1)]->team) line(ren_, x, y-1, x + width, y-1, with_alpha(amber, 178));
            fill_rect(ren_, x, y, 4, row_h-1, team);
            const float portrait = std::min(row_h-6, small ? 24.f : 34.f);
            const float cy = y+line_h/2;
            if (r.champ >= 0 && std::size_t(r.champ) < champions().size())
                view_->draw_icon(r.champ, x+9, y+(row_h-portrait)/2, portrait, false);
            label(x+portrait+13, cy, player_w-portrait-17, player_label(who), mine ? mint : ivory, false);
            if (hot && ui_.mx < x+player_w) hover_text = who;
            const KeystoneDef* k = r.keystone >= 0 && std::size_t(r.keystone) < keystones().size() ? &keystones()[std::size_t(r.keystone)] : nullptr;
            if (loadouts) {
                const std::string loadout = loadout_line(r);
                const std::string impact = k ? trf("{}: {} {} · best {} · {} times · {} gold · {} XP", tr(k->name), r.keystone_impact, tr(k->impact),
                                                    r.ks_best, r.ks_uses, r.ks_gold, r.ks_xp) : tr("no keystone");
                label(content_x, cy-8, content_w, loadout, ivory, false);
                label(content_x, cy+8, content_w, impact, mint, false);
            } else {
                stats(&r, cy, k ? std::format("{}{} ({} {})", loadout_icon("keystones", k->name, k->mod.key), tr(k->name), r.keystone_impact, tr(k->impact)) : "—");
            }
            float ix = stacked ? content_x : x+stats_w;
            const float iy = stacked ? y+line_h : y+(row_h-pic)/2;
            for (std::int16_t it : r.items) {
                if (it >= 0 && std::size_t(it) < kItems.size()) {
                    draw_item_icon(ren_, it, ix, iy, pic);
                    if (hover(ui_, ix, iy, pic, pic)) hover_text = tr(kItems[std::size_t(it)].name);
                }
                ix += pic+2;
            }
            if (r.lp_after >= 0)
                label(ix+5, iy+pic/2, rank_w-6, trf("{:+} LP  {}", r.lp_delta, tr_rank(net::tier_name(r.lp_after))), r.lp_delta >= 0 ? mint : Rgba{255, 143, 133}, false);
            y += row_h;
        }
        y += 6;
    }
    if (post_view_ == 3) post_graphs(x, y, width, H-bottom-y);
    else if (H-bottom-y >= 284) post_graphs(x, y+6, width, H-bottom-y-6);
    // Hover keeps a clipped name, number or full loadout accessible even on a small display.
    if (!hover_text.empty()) {
        const float tw = std::min({W-24, 544.f, text_w(hover_text)+24});
        const auto wrapped = wrap_lines(hover_text, tw-22);
        const float th = float(wrapped.size())*16+14;
        const float tx = std::clamp(ui_.mx+12, 6.f, W-tw-6), ty = ui_.my+th+16 < H ? ui_.my+12 : std::max(4.f, ui_.my-th-10);
        chrome::sheet(ren_, tx, ty, tw, th, ink);
        for (std::size_t n = 0; n < wrapped.size(); ++n) text(ren_, tx+10, ty+7+float(n)*16, wrapped[n], ivory);
    }
    fill_rect(ren_, 0, H-bottom, W, bottom, ink);
    line(ren_, 0, H-bottom, W, H-bottom, edge);
    if (history_view_) {  // [U-587] a match of the history: only the way back
        if (button(ren_, ui_, W / 2 - 160, H-bottom/2-19, 320, 38, tr("Back to the match history")))
            close_history_details();
        return;
    }
    const float leave_w = std::min(180.f, width*.18f), continue_w = std::min(320.f, width*.36f);
    const float leave_x = W-x-leave_w, continue_x = leave_x-continue_w-10, chat_w = continue_x-x-24;
    const float button_h = small ? 36.f : 44.f, button_y = H-(bottom+button_h)/2;
    // ---- the chat stays open after the match
    {
        std::size_t shown = 0;
        for (auto it = net_.chat.rbegin(); it != net_.chat.rend() && shown < (small ? 1u : 2u); ++it, ++shown)
            text(ren_, x, H - bottom + (small ? 8 : 24) - float(shown)*16, fit_text(it->channel == net::Chat::System ? tr_server(it->text) : it->text, chat_w), muted);  // ([U-182])
        if (text_field(ren_, ui_, 61, x, H - bottom + (small ? 40 : 56), chat_w, post_chat_, tr("Chat (Enter sends)")) && !post_chat_.empty()) {
            net_.send_chat(net::Chat::All, post_chat_);
            post_chat_.clear();
        }
    }
    const bool lobby_ready = net_.back_in_lobby || net_.state != NetClient::State::Match;
    const bool auto_on = opt_.autotest_s > 0 && lobby_ready && SDL_getenv("EM_AUTO_CONTINUE");  // (a test: the next match on the same server)
    if (auto_on) autotest_picked_ = autotest_started_ = false;
    if (button(ren_, ui_, continue_x, button_y, continue_w, button_h, lobby_ready ? tr("Continue") : tr("Continue (waiting for the lobby…)"), lobby_ready, lobby_ready) || auto_on) {
        page = 0;
        net_.state = NetClient::State::Lobby;
        net_.winner = -1;
        net_.final_stats.clear(), net_.timeline.clear();  // [U-755] (no graphs of this match in the next one)
        ready_ = false;
        ban_pick_ = -1;  // [U-636] (a new ban phase)
        go(Screen::ChampSelect);
    }
    if (button(ren_, ui_, leave_x, button_y, leave_w, button_h, tr("Leave"))) {
        page = 0;
        net_.disconnect();
        stop_server();
        go(Screen::Menu);
    }
}

void App::close_history_details() {
    post_page_ = 0;
    history_view_ = false;
    net_.final_stats.clear(), net_.timeline.clear(), net_.roster.clear();
    net_.winner = -1, net_.my_unit = 0, net_.spectator = false;
    go(Screen::Replays);
}

}  // namespace em
