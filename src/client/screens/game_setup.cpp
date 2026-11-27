// [U-698][U-700] The lobby's "Game loadout" tab: ready combinations (one click), then the five steps of entering a game in their
// order (version → map → resource packs → game mode → rules), the priority between them and every active value with where it came
// from (docs/game-setup.md). The lobby owner changes them (the practice player owns the practice lobby); the server keeps them.
#include <algorithm>
#include <filesystem>
#include <format>
#include <map>

#include "client/app.hpp"
#include "client/locale.hpp"
#include "game/match/maps.hpp"
#include "game/match/modes.hpp"
#include "game/match/pipeline.hpp"
#include "game/mobs/hitbox_systems.hpp"  // [U-712]
#include "game/versions.hpp"

namespace em {

using namespace gfx;

void App::game_setup_page(float x, float y, float w, float h, bool i_own) {
    fill_rect(ren_, x - 6, y - 6, w + 12, h + 12, {12, 12, 20, 255});
    rect(ren_, x - 6, y - 6, w + 12, h + 12, {150, 130, 90});
    const bool can = i_own && !net_.queue_mode && !net_.spectator;  // (everyone else sees the steps)
    const int map_now = std::max(0, map_index(cur_map().id));
    // one change: the other steps stay as the server has them
    auto send = [&](int map, int rules, int game_mode, int feats, int preset, std::int64_t blocks, const std::string& version, const std::string& packs,
                    const std::string& loadout) { net_.send_lobby_setup(map, rules, game_mode, feats, preset, blocks, version, packs, loadout); };
    auto keep = [&]() { return std::tuple{map_now, int(net_.ruleset), int(net_.mode), int(net_.features), int(net_.preset)}; };
    float cy = y;
    text(ren_, x, cy, tr("GAME LOADOUT"), {255, 210, 130}, 2);
    text_fit(ren_, x + text_w(tr("GAME LOADOUT"), 2) + 14, cy + 6, can ? tr("one click picks all five steps; or change each step below")
                                                                      : tr("the lobby owner picks; you see what the match will use"),
             w - text_w(tr("GAME LOADOUT"), 2) - 14, {170, 170, 190});
    cy += 30;

    // ---- [U-700] the ready combinations: built-in first (Elemental-Moba, 3v3, the sections, the mode presets), then my own
    std::vector<GameLoadout> all = builtin_game_loadouts();
    for (const std::string& l : set_.game_loadouts)
        if (GameLoadout g; parse_game_loadout(l, g)) all.push_back(std::move(g));
    float bx = x;
    std::string tip;
    int remove = -1, own_i = 0;
    for (const GameLoadout& g : all) {
        const std::string label = tr(g.name);
        const float bw = std::min(w, std::max(70.f, text_w(label) + 18)) + (g.own ? 22 : 0);
        if (bx + bw > x + w && bx > x) bx = x, cy += 28;
        static bool test_done = false;  // (a test without a person: EM_GAME_LOADOUT=<name> picks it once, as a click would)
        const char* test = SDL_getenv("EM_GAME_LOADOUT");
        const bool test_pick = test && !test_done && can && g.name == test && !net_.lobby_version_id.empty();
        if (test_pick) test_done = true;
        if (button(ren_, ui_, bx, cy, bw - (g.own ? 22 : 0), 24, fit_text(label, bw - 8 - (g.own ? 22 : 0)), net_.lobby_loadout == g.name, can) || test_pick) {
            // version / map / mode: the first of "a/b" that exists here; an empty map: the mode's own (the server brings it)
            std::string ver;
            for (std::string_view v = g.version; !v.empty();) {
                const std::size_t c = v.find('/');
                const std::string one(v.substr(0, c));
                if (ver.empty() && std::ranges::contains(list_versions(), one)) ver = one;
                v = c == std::string_view::npos ? std::string_view{} : v.substr(c + 1);
            }
            const std::string mode = first_existing(g.mode.empty() ? "normal" : g.mode, false);
            const int pr = std::max(0, mode_preset_index(mode.empty() ? "normal" : mode));
            std::string map = first_existing(g.map, true);
            if (map.empty() && !mode_presets()[std::size_t(pr)].map.empty()) map = std::string(mode_presets()[std::size_t(pr)].map);
            const int mi = map.empty() ? map_now : std::max(0, map_index(map));
            send(mi, g.systems, net_.mode, g.features, pr, 0, ver, g.packs.empty() ? net_.lobby_packs : g.packs, g.name);
            status_ = trf("Game loadout: {}", tr(g.name));
        }
        if (hover(ui_, bx, cy, bw, 24)) tip = std::format("{} — {}", tr(g.name), g.desc.empty() ? tr("(own)") : tr(g.desc));
        if (g.own) {
            if (button(ren_, ui_, bx + bw - 22, cy, 20, 24, "x")) remove = own_i;
            if (hover(ui_, bx + bw - 22, cy, 20, 24)) tip = tr("Delete this saved game loadout");
            ++own_i;
        }
        bx += bw + 4;
    }
    if (remove >= 0) {  // (index among my own, in the order of the settings)
        int k = -1;
        for (std::size_t i = 0; i < set_.game_loadouts.size(); ++i)
            if (GameLoadout g; parse_game_loadout(set_.game_loadouts[i], g) && ++k == remove) {
                set_.game_loadouts.erase(set_.game_loadouts.begin() + std::ptrdiff_t(i));
                set_.save();
                break;
            }
    }
    cy += 30;
    {  // save what the lobby has now as my own
        text_field(ren_, ui_, 61, x, cy + 12, 220, loadout_name_, tr("Name"));
        if (button(ren_, ui_, x + 230, cy + 2, 210, 26, tr("Save the current as mine"), false, !loadout_name_.empty())) {
            GameLoadout g{.name = loadout_name_, .version = current_version(), .map = std::string(cur_map().id), .packs = net_.lobby_packs,
                          .mode = std::string(mode_presets()[std::min<std::size_t>(net_.preset, mode_presets().size() - 1)].id), .systems = net_.ruleset,
                          .features = net_.features, .own = true};
            std::erase_if(set_.game_loadouts, [&](const std::string& l) { GameLoadout o; return parse_game_loadout(l, o) && o.name == g.name; });
            set_.game_loadouts.push_back(game_loadout_line(g));
            set_.save();
            status_ = trf("Saved the game loadout {}", g.name);
            loadout_name_.clear();
        }
        text_fit(ren_, x + 450, cy + 8, fit_text(tip, w - 450), w - 450, {200, 200, 160});
    }
    cy += 40;

    // ---- the five steps, in their order
    const float lw = 190;  // the step's title column
    auto step = [&](const std::string& title, const std::string& value, const std::string& what, bool changeable, int& delta) {
        delta = 0;
        text(ren_, x, cy + 5, fit_text(title, lw - 8), {255, 220, 140});
        if (changeable) {
            if (button(ren_, ui_, x + lw, cy, 26, 24, "<", false, can)) delta = -1;
            if (button(ren_, ui_, x + lw + 30, cy, 26, 24, ">", false, can)) delta = 1;
        }
        const float vx = x + lw + (changeable ? 62 : 0);
        text(ren_, vx, cy + 5, fit_text(value, w - (vx - x)), {235, 235, 245});
        text_fit(ren_, x + lw, cy + 22, fit_text(what, w - lw), w - lw, {160, 165, 185});
        cy += 42;
    };
    int d = 0;
    {  // 1 the version
        const auto vs = list_versions();
        const std::string cur = net_.lobby_version.empty() ? current_version() : net_.lobby_version;
        static std::map<std::string, std::string> desc;  // (read from its file once)
        if (!desc.contains(cur)) desc[cur] = version_description(cur);
        step(tr("1 Version"), std::format("{}  ({})", cur, net_.lobby_version_id.empty() ? version_id(cur) : net_.lobby_version_id),
             desc[cur] + (net_.lobby_versions || net_.practice ? "" : "  — " + tr("this server keeps its version")), true, d);
        if (d && !vs.empty()) {
            auto it = std::ranges::find(vs, cur);
            const std::ptrdiff_t i = it == vs.end() ? 0 : it - vs.begin();
            const std::string next = vs[std::size_t((i + d + std::ptrdiff_t(vs.size())) % std::ptrdiff_t(vs.size()))];
            auto [m, r, g, f, p] = keep();
            send(m, r, g, f, p, -1, next, net_.lobby_packs, "");
        }
    }
    {  // 2 the map
        step(tr("2 Map"), tr(cur_map().name), tr(cur_map().desc), true, d);
        if (d) {
            auto [m, r, g, f, p] = keep();
            send((m + d + int(maps().size())) % int(maps().size()), r, g, -1, p, -1, "", net_.lobby_packs, "");
        }
    }
    {  // 3 the resource packs: mine (the first wins), then the lobby's, the version's, the map's, the default
        std::string order;
        auto add = [&](const std::string& p) { order += (order.empty() ? "" : "  >  ") + p; };
        for (const std::string& p : Resources::split_packs(set_.resource_pack)) add(p);
        for (const std::string& p : res_.lobby_packs()) add(tr("lobby:") + " " + p);
        if (!version_pack_dir().empty()) add(tr("version pack"));
        if (!version_linked_pack().empty()) add(version_linked_pack());
        add(std::string(cur_map().pack)), add("default");
        step(tr("3 Resource packs"), order, tr("only pictures, models, sounds; the first pack that has a file wins (Options: the order of mine)"), false, d);
        cy -= 2;  // (the packs as buttons under it: a click puts one into my list at the end or takes it out)
        float px = x + lw;
        for (const std::string& p : res_.packs()) {
            if (p == "default") continue;
            auto mine = Resources::split_packs(set_.resource_pack);
            const bool on = std::ranges::contains(mine, p);
            const float pw = text_w(p) + 30;
            if (px + pw > x + w) break;
            if (button(ren_, ui_, px, cy, pw, 20, std::format("{} {}", on ? "[x]" : "[ ]", p), on)) {
                if (on) std::erase(mine, p);
                else mine.push_back(p);
                std::string s;
                for (const std::string& q : mine) s += (s.empty() ? "" : ",") + q;
                set_.resource_pack = s.empty() ? "default" : s;
                res_.init(ren_, set_.resource_pack);
                set_.save();
                if (can) {  // the owner's packs are the lobby's (players who have them use them too)
                    auto [m, r, g, f, pr] = keep();
                    send(m, r, g, f, pr, -1, "", s, "");
                }
            }
            px += pw + 4;
        }
        if (button(ren_, ui_, x + w - 230, cy, 230, 20, tr("Where each file comes from"), show_sources_)) show_sources_ = !show_sources_, lobby_setup_scroll_ = 0;
        cy += 26;
    }
    {  // 4 the game mode (a preset) and how the champions are picked
        const ModePreset& mp = mode_presets()[std::min<std::size_t>(net_.preset, mode_presets().size() - 1)];
        step(tr("4 Game mode"), std::format("{}  ·  {}: {}", tr(mp.name), tr("Pick"), tr(kGameModeNames[std::min<int>(net_.mode, 2)])), tr(mp.desc), true, d);
        if (d) {
            auto [m, r, g, f, p] = keep();
            const int n = int(mode_presets().size());
            send(m, r, g, f, (p + d + n) % n, 0, "", net_.lobby_packs, "");
        }
        if (button(ren_, ui_, x + w - 150, cy - 42, 150, 22, tr("Pick style"), false, can)) {
            auto [m, r, g, f, p] = keep();
            send(m, r, (g + 1) % int(GameMode::Count), f, p, -1, "", net_.lobby_packs, "");
        }
    }
    {  // 5 the rules: the systems, the features, the mode blocks switched, the server's own lines
        int on = 0, blocks = 0;
        for (int f = 0; f < kFeatureCount; ++f) on += (net_.features >> f) & 1;
        for (int b = 0; b < 32; ++b) blocks += ((net_.blocks >> (2 * b)) & 3) != 0;
        const std::string rules = net_.lobby_rules.empty() ? tr("the server adds no rule lines") : tr("server:") + " " + net_.lobby_rules;
        step(tr("5 Rules"), std::format("{}: {}  ·  {}: {}  ·  {}: {}", tr("Systems"), tr(kRuleSetNames[std::min<int>(net_.ruleset, int(RuleSet::Count) - 1)]),
                                        tr("Features"), on, tr("mode blocks switched"), blocks),
             rules, true, d);
        if (d) {
            auto [m, r, g, f, p] = keep();
            const int n = int(RuleSet::Count);
            send(m, (r + d + n) % n, g, f, p, -1, "", net_.lobby_packs, "");
        }
        // [U-712][U-715] the hitbox and turn-rate systems the units use (game keys hitbox.system, turn.system: by the systems above unless
        // the version, map, mode, the server's rules or a patch say another one)
        text_fit(ren_, x + lw, cy - 2, std::format("{}: {}  ·  {}: {}", tr("Hitboxes"), tr(kHitboxSystemTitles[std::size_t(active_hitbox_system())]), tr("Turning"),
                                                   tr(kTurnSystemTitles[std::size_t(active_turn_system())])), w - lw, {150, 220, 255});
        cy += 18;
    }

    // ---- the priority between them, and the version's patches that hold now
    text(ren_, x, cy + 4, tr("Priority, lowest first (a higher one wins):"), {255, 220, 140});
    text_fit(ren_, x + 8, cy + 20, std::format("{}  <  {}  <  {}  <  {}  <  {}  <  {}", tr(kLevelTitles[0]), tr(kLevelTitles[1]), tr(kLevelTitles[2]),
                                               tr(kLevelTitles[3]), tr(kLevelTitles[4]), tr(kLevelTitles[5])),
             w - 8, {230, 230, 240});
    {
        std::string ps;
        for (const std::string& p : active_patch_names()) ps += (ps.empty() ? "" : ", ") + p;
        text_fit(ren_, x + 8, cy + 36, std::format("{}: {}", tr("Patches that hold now"), ps.empty() ? tr("none") : ps), w - 8, {190, 200, 170});
    }
    cy += 58;

    // ---- every active value and where it came from (cached per change of the rules)
    struct Cache {
        unsigned gen = 0;
        std::string version;
        std::vector<TraceRow> rows;
    };
    static Cache tc;
    if (tc.gen != rules_gen() || tc.version != current_version()) {
        tc.gen = rules_gen(), tc.version = current_version(), tc.rows.clear();
        for (TraceRow& r : pipeline_trace())
            if (r.level != Level::Map || !r.under.empty()) tc.rows.push_back(std::move(r));  // (the map's own base settings: in the map maker)
    }
    if (SDL_getenv("EM_LOBBY_SOURCES")) show_sources_ = true;  // (screenshots)
    if (show_sources_) {  // [U-698] every file and the pack it comes from (the first that has it), counted per pack
        static std::string key;
        static std::vector<std::pair<std::string, std::string>> files;
        static std::string counts;
        if (key != res_.pack()) {
            key = res_.pack(), files = res_.sources();
            std::map<std::string, int> n;
            for (const auto& f : files) ++n[f.second];
            counts.clear();
            for (const auto& [d, k] : n) counts += std::format("{}{} {}", counts.empty() ? "" : "  ·  ", std::filesystem::path(d).filename().string() == "pack" ? d : std::filesystem::path(d).filename().string(), k);
        }
        text(ren_, x, cy, trf("Where each file comes from ({})", files.size()), {255, 220, 140});
        text_fit(ren_, x + 8, cy + 16, counts, w - 8, {200, 210, 170});
        cy += 34;
        const float lh = std::max(40.f, y + h - 40 - cy);
        if (hover(ui_, x, cy, w, lh)) lobby_setup_scroll_ -= ui_.wheel * 64;
        lobby_setup_scroll_ = std::clamp(lobby_setup_scroll_, 0.f, std::max(0.f, float(files.size()) * 16 - lh));
        const SDL_Rect fclip{int(x), int(cy), int(w), int(lh)};
        SDL_SetRenderClipRect(ren_, &fclip);
        for (std::size_t i = std::size_t(lobby_setup_scroll_ / 16); i < files.size(); ++i) {
            const float ry = cy + float(i) * 16 - lobby_setup_scroll_;
            if (ry > cy + lh) break;
            const bool dflt = files[i].second.ends_with("default");
            text(ren_, x + 4, ry, fit_text(files[i].first, w * 0.62f), {215, 215, 225});
            text(ren_, x + w * 0.64f, ry, fit_text("← " + files[i].second, w * 0.36f), dflt ? Rgba{150, 150, 160} : Rgba{150, 220, 255});
        }
        SDL_SetRenderClipRect(ren_, nullptr);
        if (button(ren_, ui_, x + w - 230, y + h - 32, 230, 30, tr("Champion select ▸"), true)) lobby_tab_ = 0;
        return;
    }
    text(ren_, x, cy, trf("Active values, where each comes from ({})", tc.rows.size()), {255, 220, 140});
    cy += 18;
    const float list_h = std::max(40.f, y + h - 40 - cy);
    const float row_h = 16;
    if (hover(ui_, x, cy, w, list_h)) lobby_setup_scroll_ -= ui_.wheel * 48;
    lobby_setup_scroll_ = std::clamp(lobby_setup_scroll_, 0.f, std::max(0.f, float(tc.rows.size()) * row_h - list_h));
    const SDL_Rect clip{int(x), int(cy), int(w), int(list_h)};
    SDL_SetRenderClipRect(ren_, &clip);
    static constexpr Rgba kLevelColour[] = {{150, 150, 160}, {150, 200, 150}, {130, 190, 255}, {255, 200, 120}, {255, 150, 150}, {230, 140, 255}};
    for (std::size_t i = 0; i < tc.rows.size(); ++i) {
        const float ry = cy + float(i) * row_h - lobby_setup_scroll_;
        if (ry + row_h < cy || ry > cy + list_h) continue;
        const TraceRow& r = tc.rows[i];
        std::string under;
        for (const auto& [l, v] : r.under) under += std::format("  [{}: {}]", tr(kLevelTitles[std::size_t(l)]), fit_text(v, 120));
        text(ren_, x + 4, ry, fit_text(r.key, w * 0.32f), {215, 215, 225});
        text(ren_, x + w * 0.33f, ry, fit_text(r.value, w * 0.27f), {240, 240, 245});
        text(ren_, x + w * 0.61f, ry, fit_text(std::format("← {}{}", tr(kLevelTitles[std::size_t(r.level)]), under), w * 0.39f), kLevelColour[std::size_t(r.level)]);
    }
    SDL_SetRenderClipRect(ren_, nullptr);
    if (button(ren_, ui_, x + w - 230, y + h - 32, 230, 30, tr("Champion select ▸"), true)) lobby_tab_ = 0;
}

}  // namespace em
