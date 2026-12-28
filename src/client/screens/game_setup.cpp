// [U-698][U-700] The lobby's "Game loadout" tab: ready combinations (one click), then the five steps of entering a game in their
// order (version → map → resource packs → game mode → rules; [U-742] then the setup parts: turrets, fountain, nexus, homeguard, spawn
// times, minions and autoattacks), the priority between them and every active value with where it came from
// (docs/game-setup.md). The lobby owner changes them (the practice player owns the practice lobby); the server keeps them.
// [U-717] Laid out so nothing hides anything, from 640 × 360 to 1920 × 1080, in every language: a header (the title, the way back to
// the champions); on a wide page the ready combinations as a scrolling list of equal rows on the left, the steps in one column on the
// right and under them, in their own tabbed panel, the priority with the active values or where each file comes from; on a small
// page the same four parts as tabs, one at a time, each scrolling inside its own box.
#include <algorithm>
#include <filesystem>
#include <format>
#include <map>

#include "client/app.hpp"
#include "client/presentation.hpp"
#include "client/locale.hpp"
#include "game/match/maps.hpp"
#include "game/match/modes.hpp"
#include "game/match/pipeline.hpp"
#include "game/match/setup_parts.hpp"  // [U-742]
#include "game/mobs/hitbox_systems.hpp"  // [U-712]
#include "game/versions.hpp"

namespace em {

using namespace gfx;

namespace {
// Values such as hud.stats are comma-separated lists, including in the rule history.
std::string visible_value(std::string_view key, std::string_view value) {
    if (key != "hud.stats" && key != "tooltip.stats") return std::string(value);
    std::string out;
    while (!value.empty()) {
        const auto end = value.find(',');
        auto stat = value.substr(0, end);
        while (!stat.empty() && stat.front() == ' ') stat.remove_prefix(1);
        while (!stat.empty() && stat.back() == ' ') stat.remove_suffix(1);
        if (!stat.empty() && match_key_visible(stat)) {
            if (league_combat() && stat == "elemental_defence") stat = "magic_resistance";
            if (league_combat() && stat == "defence") stat = "armor";
            out += (out.empty() ? "" : ", ") + std::string(stat);
        }
        if (end == value.npos) break;
        value.remove_prefix(end + 1);
    }
    return out;
}

constexpr auto kTitle = chrome::brass, kGrey = chrome::soft, kValue = chrome::paper, kActive = chrome::jade;
constexpr Rgba kLevelColour[] = {kGrey, kActive, hex(0x86c3de), kTitle, chrome::vermilion, hex(0xd0b7df)};
void panel(SDL_Renderer* r, float x, float y, float w, float h) {  // a box of its own for each part
    fill_rect(r, x, y, w, h, chrome::indigo);
    rect(r, x, y, w, h, chrome::line);
}

// [U-778] Built-ins include loadouts read from the installed packs.
// Rebuild at once for player edits and poll for external pack edits.
const std::vector<GameLoadout>& setup_presets(const std::vector<std::string>& saved, int map, const std::string& packs) {
    static std::vector<GameLoadout> all;
    static std::vector<std::string> prior;
    static Uint64 refresh = 0;
    static unsigned gen = 0;
    static std::string build, lobby_packs;
    const auto& profile = games::active();
    const auto now = SDL_GetTicks();
    if (build != profile.fingerprint || lobby_packs != packs || now >= refresh || gen != rules_gen() || saved != prior) {
        build = profile.fingerprint;
        lobby_packs = packs;
        const auto& v = profile.version;
        const bool strict = profile.enabled() && league_combat();
        if (profile.enabled()) {
            const auto rs = std::uint8_t(v.systems);
            all = {{.name = v.name, .desc = v.description, .version = v.id, .map = v.map, .packs = packs, .mode = v.preset,
                    .systems = rs, .features = v.features < 0 ? default_features(map, rs) : std::uint16_t(v.features),
                    .parts = v.parts, .pick = int(GameMode::Classic)}};
        } else all = builtin_game_loadouts();
        for (const auto& line : saved) {
            GameLoadout g;
            if (!parse_game_loadout(line, g)) continue;
            if (profile.enabled() && (g.version != v.id || g.map != v.map || g.mode != v.preset || g.packs != packs ||
                                      (strict && g.systems != v.systems) || g.pick < -1 || g.pick >= int(GameMode::Count) ||
                                      !games::valid_blocks(0, g.blocks, strict) || !games::valid_parts(g.parts, strict))) continue;
            all.push_back(std::move(g));
        }
        prior = saved;
        gen = rules_gen();
        refresh = now + 1'000;
    }
    return all;
}
}  // namespace

void App::game_setup_page(float x, float y, float w, float h, bool i_own) {
    chrome::sheet(ren_, x - 6, y - 6, w + 12, h + 12, chrome::ink);
    const bool can = i_own && !net_.queue_mode && !net_.spectator;
    const bool own_game = games::active().enabled();
    const bool strict = own_game && league_combat();
    const int map_now = std::max(0, map_index(cur_map().id));
    // one change: the other steps stay as the server has them ([U-742] the setup parts too)
    auto send = [&](int map, int rules, int game_mode, int feats, int preset, std::int64_t blocks, const std::string& version, const std::string& packs,
                    const std::string& loadout) { net_.send_lobby_setup(map, rules, game_mode, feats, preset, blocks, version, packs, loadout, net_.lobby_parts); };
    auto keep = [&]() { return std::tuple{map_now, int(net_.ruleset), int(net_.mode), int(net_.features), int(net_.preset)}; };
    if (SDL_getenv("EM_LOBBY_SOURCES")) show_sources_ = true, setup_section_ = 3;  // (screenshots; EM_SETUP_PART=<0..3>: that part of a small page)
    if (const char* part = SDL_getenv("EM_SETUP_PART")) setup_section_ = std::clamp(std::atoi(part), 0, 3), show_sources_ = setup_section_ == 3;

    // ---- the header: the title, what this page does, the way back to the champions (its own place: it covers nothing)
    // [U-776] Keep a compact summary in sight. The rule trace and the
    // asset list each get the full available height when requested.
    const bool wide = w >= 680 && h >= 440;
    const float back_w = std::min(212.f, w * .31f);
    const auto selected = net_.lobby_loadout.empty() ? tr(cur_map().name) : tr(net_.lobby_loadout);
    display_text(ren_, x + 8, y + 4, selected, w - back_w - 24, kValue, 23);
    if (button(ren_, ui_, x + w - back_w, y + 2, back_w, 32, tr("Champion select ▸"), true)) lobby_tab_ = 0;
    const std::string help = own_game && can ? tr("Version, map, packs and mode preset are fixed for this game.") :
                             can ? tr("Choose a preset or adjust the match settings.") : tr("The lobby owner chooses the match settings.");
    text_fit(ren_, x + 8, y + 38, !wide && !status_.empty() ? status_ : help, w - 16, kGrey, 1.08f);
    float top = y + 60;

    // ---- the ready combinations: built-in first (Elemental-Moba, 3v3, the sections, the mode presets), then my own. A list of equal
    // rows that scrolls in its box; under it what the row under the mouse is, then saving the current one as mine
    const auto presets = [&](float px, float py, float pw, float ph) {
        const auto& all = setup_presets(set_.game_loadouts, map_now, net_.lobby_packs);
        panel(ren_, px, py, pw, ph);
        text_fit(ren_, px + 10, py + 10, trf("Presets ({})", all.size()), pw - 20, kTitle, 1.35f);
        // the save row(s): the name and the button side by side, or one under the other on a narrow box; the description of the row
        // under the mouse: two lines (one on a low box)
        const bool one_row = pw >= 420;
        const float save_h = (one_row ? 56 : 88) + 38, tip_h = ph < 300 ? 18 : 38;  // ([U-718] + the description row)
        const float lx = px + 8, ly = py + 36, lw = pw - 16, lh = std::max(30.f, ph - 36 - tip_h - save_h - 8);
        constexpr float kRow = 34;
        if (hover(ui_, lx, ly, lw, lh)) setup_list_scroll_ -= ui_.wheel * kRow * 2;
        setup_list_scroll_ = std::clamp(setup_list_scroll_, 0.f, std::max(0.f, float(all.size()) * kRow - lh));
        const SDL_Rect clip{int(lx), int(ly), int(lw), int(lh)};
        SDL_SetRenderClipRect(ren_, &clip);
        std::string tip;
        int remove = -1;
        static bool test_done = false;  // (a test without a person: EM_GAME_LOADOUT=<name> picks it once, as a click would)
        const char* test = SDL_getenv("EM_GAME_LOADOUT");
        for (std::size_t i = 0; i < all.size(); ++i) {
            const GameLoadout& g = all[i];
            const float ry = ly + float(i) * kRow - setup_list_scroll_;
            const bool seen = ry >= ly - 0.5f && ry + kRow - 4 <= ly + lh + 0.5f;  // (only a whole row takes clicks)
            const bool test_pick = test && !test_done && can && g.name == test && !net_.lobby_version_id.empty();
            if (test_pick) test_done = true;
            const float bw = lw - (g.own ? 26 : 0) - (float(all.size()) * kRow > lh ? 8 : 0);
            if ((ry + kRow >= ly && ry <= ly + lh) || test_pick) {
                if (chrome::choice(ren_, ui_, lx, ry, bw, kRow - 4, tr(g.name), net_.lobby_loadout == g.name, can && seen) || test_pick) {
                    if (own_game) {
                        net_.send_lobby_setup(map_now, g.systems, g.pick < 0 ? net_.mode : g.pick, g.features, net_.preset,
                                              std::int64_t(g.blocks), "", net_.lobby_packs, g.name, g.parts);
                        status_ = trf("Game loadout: {}", tr(g.name));
                        continue;
                    }
                    // version / map / mode: the first of "a/b" that exists here; an empty map: the mode's own (the server brings it)
                    std::string ver;
                    const auto versions = list_versions();
                    for (std::string_view v = g.version; !v.empty() && ver.empty();) {
                        const std::size_t c = v.find('/');
                        const auto one = v.substr(0, c);
                        if (std::ranges::contains(versions, one)) ver = one;
                        v = c == std::string_view::npos ? std::string_view{} : v.substr(c + 1);
                    }
                    const std::string mode = first_existing(g.mode.empty() ? "normal" : g.mode, false);
                    const int pr = std::max(0, mode_preset_index(mode.empty() ? "normal" : mode));
                    std::string map = first_existing(g.map, true);
                    if (map.empty() && !mode_presets()[std::size_t(pr)].map.empty()) map = std::string(mode_presets()[std::size_t(pr)].map);
                    const int mi = map.empty() ? map_now : std::max(0, map_index(map));
                    // A ready 3v3 setup should not inherit All Random from the preceding lobby.
                    const int pick = !g.own && mode.starts_with("hollow_altars") ? int(GameMode::Classic) : net_.mode;
                    net_.send_lobby_setup(mi, g.systems, pick, g.features, pr, 0, ver, g.packs.empty() ? net_.lobby_packs : g.packs, g.name, g.parts);
                    status_ = trf("Game loadout: {}", tr(g.name));
                }
                if (seen && hover(ui_, lx, ry, bw, kRow - 4)) tip = std::format("{} — {}", tr(g.name), g.desc.empty() ? tr("(own)") : tr(g.desc));
                if (g.own) {
                    if (button(ren_, ui_, lx + bw + 2, ry, 22, kRow - 4, "x", false, seen)) remove = int(i);
                    if (seen && hover(ui_, lx + bw + 2, ry, 22, kRow - 4)) tip = tr("Delete this saved game loadout");
                }
            }
        }
        SDL_SetRenderClipRect(ren_, nullptr);
        if (float(all.size()) * kRow > lh) {  // where the list is: a thin bar at its right edge
            const float bh = std::max(16.f, lh * lh / (float(all.size()) * kRow));
            fill_rect(ren_, lx + lw - 5, ly + (lh - bh) * setup_list_scroll_ / std::max(1.f, float(all.size()) * kRow - lh), 4, bh, kActive);
        }
        if (remove >= 0) {
            for (std::size_t i = 0; i < set_.game_loadouts.size(); ++i)
                if (GameLoadout g; parse_game_loadout(set_.game_loadouts[i], g) && g == all[std::size_t(remove)]) {
                    set_.game_loadouts.erase(set_.game_loadouts.begin() + std::ptrdiff_t(i));
                    set_.save();
                    break;
                }
        }
        float ty = ly + lh + 4;
        if (tip.empty()) {
            const auto current = std::ranges::find(all, net_.lobby_loadout, &GameLoadout::name);
            tip = current != all.end() && !current->desc.empty() ? tr(current->desc) : tr(cur_map().desc);
        }
        const std::vector<std::string> tl = wrap_lines(tip, pw - 16);
        for (std::size_t i = 0; i < std::min<std::size_t>(tl.size(), tip_h > 20 ? 2 : 1); ++i) text(ren_, px + 8, ty + float(i) * 15, fit_text(tl[i], pw - 16), {200, 200, 160});
        ty += tip_h;
        // save what the lobby has now as my own
        const float fw = one_row ? std::min(220.f, pw * 0.45f) : pw - 16, sx = one_row ? px + 8 + fw + 8 : px + 8, sy = one_row ? ty + 13 : ty + 46;
        text_field(ren_, ui_, 61, px + 8, ty + 12, fw, loadout_name_, tr("Name"));
        text_field(ren_, ui_, 62, px + 8, ty + (one_row ? 44.f : 76.f) + 12, pw - 16, loadout_desc_, tr("Description"), false, 120);  // [U-718]
        const float sw = one_row ? px + pw - 8 - sx : pw - 16;
        if (button(ren_, ui_, sx, sy, sw, 26, fit_text(tr("Save preset"), sw - 8), false, !loadout_name_.empty())) {
            GameLoadout g{.name = loadout_name_, .desc = loadout_desc_, .version = current_version(), .map = std::string(cur_map().id), .packs = net_.lobby_packs,
                          .mode = std::string(mode_presets()[std::min<std::size_t>(net_.preset, mode_presets().size() - 1)].id), .systems = net_.ruleset,
                          .features = net_.features, .parts = net_.lobby_parts, .own = true};
            if (own_game) g.pick = net_.mode, g.blocks = net_.blocks;
            std::erase_if(set_.game_loadouts, [&](const std::string& l) {
                GameLoadout o;
                return parse_game_loadout(l, o) && o.name == g.name && (!own_game || o.version == g.version);
            });
            set_.game_loadouts.push_back(game_loadout_line(g));
            set_.save();
            status_ = trf("Saved the game loadout {}", g.name);
            loadout_name_.clear();
            loadout_desc_.clear();
        }
    };

    // ---- the five steps, in their order: one column, each step a title, its value (with < > where it can change) and what it means
    // under it. Drawn from `sy` (scrolled by `off`) inside [py, py + ph): what is outside takes no clicks. Returns the height used.
    const auto steps = [&](float px, float py, float pw, float ph, float off) {
        float tw = 0;  // the titles' column: as wide as the widest title, never more than a third
        for (const char* t : {"1 Version", "2 Map", "3 Resource packs", "4 Game mode", "5 Rules", "6 Setup parts"}) tw = std::max(tw, text_w(tr(t)));
        tw = std::min(tw + 14, pw * 0.34f);
        const float vx = px + tw, vw = pw - tw;
        float cy = py - off;
        const auto inside = [&](float yy, float hh) { return yy >= py - 0.5f && yy + hh <= py + ph + 0.5f; };
        const SDL_Rect clip{int(px), int(py), int(pw), int(ph)};
        SDL_SetRenderClipRect(ren_, &clip);
        // a step: its title, its value with < > (when it changes), its meaning; returns -1 / +1 when < / > was clicked
        const auto step = [&](const std::string& title, const std::string& value, const std::string& what, bool changeable) {
            int delta = 0;
            fill_rect(ren_, px, cy, pw, 26, chrome::panel);
            fill_rect(ren_, px, cy, 2, 26, kActive);
            text_fit(ren_, px + 7, cy + 7, title, tw - 14, kTitle, 1.14f);
            if (changeable) {
                if (button(ren_, ui_, vx, cy, 26, 24, "<", false, can && inside(cy, 24))) delta = -1;
                if (button(ren_, ui_, vx + 30, cy, 26, 24, ">", false, can && inside(cy, 24))) delta = 1;
            }
            const float tx = vx + (changeable ? 62 : 0);
            text_fit(ren_, tx + 4, cy + 7, value, px + pw - tx - 12, kValue, 1.13f);
            const std::vector<std::string> wl = wrap_lines(what, vw);  // (its meaning on up to two lines, the second cut when longer)
            for (std::size_t i = 0; i < std::min<std::size_t>(wl.size(), 2); ++i)
                text(ren_, vx, cy + 32 + float(i) * 16, fit_text(i == 1 && wl.size() > 2 ? wl[1] + " " + wl[2] : wl[i], vw), kGrey);
            cy += wl.size() > 1 ? 70 : 54;
            return delta;
        };
        // [U-778] Hashing a local version reads every file. The server
        // normally supplies its id. Only compute the fallback if needed.
        struct VersionInfo {
            std::string version, fallback, game;
            unsigned gen = 0;
            Uint64 refresh = 0;
            bool pack = false;
            std::vector<games::Version> all;
        };
        static VersionInfo info;
        {
            const auto& cur = net_.lobby_version.empty() ? current_version() : net_.lobby_version;
            const auto now = SDL_GetTicks();
            const auto& profile=games::active();
            if (info.version != cur || info.game!=profile.game.id || info.gen != rules_gen() || now >= info.refresh)
                info = {cur, {}, profile.game.id, rules_gen(), now + 5'000, !version_pack_dir().empty(),
                        own_game ? profile.game.versions : games::catalog("versions",true)};
            if (net_.lobby_version_id.empty() && info.fallback.empty()) info.fallback = version_id(cur);
            const auto& id=net_.lobby_version_id.empty() ? info.fallback : net_.lobby_version_id;
            auto it=std::ranges::find(info.all,cur,&games::Version::id);
            if (it==info.all.end()) it=std::ranges::find(info.all,current_version(),&games::Version::id);
            if (it!=info.all.end()) {
                const auto index=std::size_t(it-info.all.begin());
                const bool unlocked=!own_game && net_.lobby_versions;
                const auto change=[&](bool season,int d) {
                    if (!d) return;
                    const auto next=games::step_version(info.all,index,d,season);
                    auto [m,r,g,f,p]=keep();
                    send(m,r,g,f,p,-1,info.all[next].id,net_.lobby_packs,"");
                };
                change(true,step(tr("Season"),it->season,unlocked ? tr("Choose a season, then a version or patch.") :
                                 tr("this server keeps its version"),unlocked && games::step_version(info.all,index,1,true)!=index));
                change(false,step(tr("1 Version"),std::format("{}  ({})",loc::version_label(*it),id),it->description,
                                  unlocked && games::step_version(info.all,index,1,false)!=index));
            } else step(tr("1 Version"),cur,id,false);
        }
        if (const int d = step(tr("2 Map"), tr(cur_map().name), tr(cur_map().desc), !own_game)) {  // 2 the map
            auto [m, r, g, f, p] = keep();
            send((m + d + int(maps().size())) % int(maps().size()), r, g, -1, p, -1, "", net_.lobby_packs, "");
        }
        {  // 3 the resource packs: mine (the first wins), then the lobby's, the version's, the map's, the default
            std::string order;
            auto add = [&](const std::string& p) { order += (order.empty() ? "" : "  >  ") + p; };
            auto mine = Resources::split_packs(set_.resource_pack);
            for (const std::string& p : mine) add(p);
            for (const std::string& p : res_.lobby_packs()) add(tr("lobby:") + " " + p);
            if (info.pack) add(tr("version pack"));
            if (!version_linked_pack().empty()) add(version_linked_pack());
            add(std::string(cur_map().pack)), add("default");
            step(tr("3 Resource packs"), order, tr("only pictures, models, sounds; the first pack that has a file wins (Options: the order of mine)"), false);
            float bx = vx;  // the packs as buttons, wrapped in rows: a click puts one into my list at the end or takes it out
            for (const std::string& p : res_.packs()) {
                if (own_game) break;
                if (p == "default") continue;
                const bool on = std::ranges::contains(mine, p);
                const std::string& label = p;
                const float bw = std::min(vw, text_w(label) + 16);
                if (bx + bw > px + pw && bx > vx) bx = vx, cy += 26;
                if (button(ren_, ui_, bx, cy, bw, 22, fit_text(label, bw - 8), on, inside(cy, 22))) {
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
                bx += bw + 4;
            }
            if (!own_game) cy += 32;
        }
        {  // 4 the game mode (a preset), and under it how the champions are picked (its own button: never over the text)
            const ModePreset& mp = mode_presets()[std::min<std::size_t>(net_.preset, mode_presets().size() - 1)];
            if (const int d = step(tr("4 Game mode"), tr(mp.name), tr(mp.desc), !own_game)) {
                auto [m, r, g, f, p] = keep();
                const int n = int(mode_presets().size());
                send(m, r, g, f, (p + d + n) % n, 0, "", net_.lobby_packs, "");
            }
            const std::string pick = std::format("{}: {}", tr("Pick"), tr(kGameModeNames[std::min<int>(net_.mode, 2)]));
            const float bw = std::min(vw, std::max(180.f, text_w(pick) + 20));
            if (button(ren_, ui_, vx, cy - 2, bw, 24, fit_text(pick, bw - 8), false, can && inside(cy - 2, 24))) {
                auto [m, r, g, f, p] = keep();
                send(m, r, (g + 1) % int(GameMode::Count), f, p, -1, "", net_.lobby_packs, "");
            }
            if (inside(cy - 2, 24) && hover(ui_, vx, cy - 2, bw, 24)) text_fit(ren_, vx + bw + 8, cy + 3, tr("Pick style"), px + pw - vx - bw - 8, kGrey);
            cy += 30;
        }
        {  // 5 the rules: the systems, the features, the mode blocks switched, the server's own lines
            int on = 0, blocks = 0;
            for (int f = 0; f < kFeatureCount; ++f) on += (net_.features >> f) & 1;
            for (int b = 0; b < 32; ++b) blocks += ((net_.blocks >> (2 * b)) & 3) != 0;
            std::string lines;
            if (strict) {
                for (const auto& [key, val] : server_rule_pairs())
                    if (match_key_visible(key) && key != "talents") lines += (lines.empty() ? "" : "; ") + key + " " + visible_value(key, val);
            } else lines = net_.lobby_rules;
            const std::string rules = lines.empty() ? tr("the server adds no rule lines") : tr("server:") + " " + lines;
            if (const int d = step(tr("5 Rules"), std::format("{}: {}  ·  {}: {}  ·  {}: {}", tr("Systems"), tr(kRuleSetNames[std::min<int>(net_.ruleset, int(RuleSet::Count) - 1)]),
                                                               tr("Features"), on, tr("mode blocks switched"), blocks),
                                   rules, !strict)) {
                auto [m, r, g, f, p] = keep();
                const int n = int(RuleSet::Count);
                send(m, (r + d + n) % n, g, f, p, -1, "", net_.lobby_packs, "");
            }
            const float bw = std::min(165.f, (vw - 8) * .5f);
            if (button(ren_, ui_, vx, cy, bw, 24, tr("Blocks"), blocks_open_, !net_.queue_mode && inside(cy, 24))) blocks_open_ = true;
            if ((!own_game || allowed_features()) && button(ren_, ui_, vx + bw + 8, cy, bw, 24, tr("Features"), features_open_,
                                                         !net_.queue_mode && inside(cy, 24))) features_open_ = true;
            cy += 32;
            // [U-712][U-715] the hitbox and turn-rate systems the units use (game keys hitbox.system, turn.system: by the systems above unless
            // the version, map, mode, the server's rules or a patch say another one)
            text(ren_, vx, cy - 4, fit_text(std::format("{}: {}  ·  {}: {}", tr("Hitboxes"), tr(kHitboxSystemTitles[std::size_t(active_hitbox_system())]), tr("Turning"),
                                                        tr(kTurnSystemTitles[std::size_t(active_turn_system())])), vw), {150, 220, 255});
            cy += 18;
        }
        {  // [U-742] 6 the setup parts: each part's version with < > (the lobby owner's pick), what it means under the mouse; where a higher
           // level (the server's rules, a patch) sets another one: the one the match uses and that level
            text(ren_, px, cy + 5, fit_text(tr("6 Setup parts"), tw - 8), kTitle);
            const float nw = std::min(130.f, vw * 0.3f), tx = vx + nw + 62;
            std::string tip;
            for (std::size_t i = 0; i < std::size_t(Part::Count); ++i) {
                const Part part = Part(i);
                if (strict && (part == Part::QChoices || part == Part::RuneEra)) continue;
                const std::vector<PartVersion>& vs = part_versions(part);
                const std::string pick = lobby_part_pick(net_.lobby_parts, part);
                const int mine = std::max(0, part_version_index(part, pick.empty() ? "auto" : pick));
                const PartVersion* used = part_version(part);
                const std::size_t used_i = used ? std::size_t(used - vs.data()) : 0;
                text(ren_, vx, cy + 4, fit_text(tr(kPartTitles[i]), nw - 6), kGrey);
                int d = 0;
                if (button(ren_, ui_, vx + nw, cy, 26, 22, "<", false, can && inside(cy, 22))) d = -1;
                if (button(ren_, ui_, vx + nw + 30, cy, 26, 22, ">", false, can && inside(cy, 22))) d = 1;
                std::string value = tr(vs[std::size_t(mine)].title);
                if (used_i != std::size_t(mine))
                    value += std::format("  → {} ({})", tr(vs[used_i].title), tr(kLevelTitles[std::size_t(game_key_level(kPartGameKeys[i]))]));
                const bool hovered = inside(cy, 22) && hover(ui_, vx, cy, vw, 22);
                if (part == Part::AttackDistance) {
                    // Explicit rule lines override a setup part. Show the effective distance even in a locked build.
                    const auto sys = active_hitbox_system();
                    const auto key = sys == StatSystem::Dota ? RuleKey::DotaSwingHold : sys == StatSystem::Smite ? RuleKey::SmiteSwingHold : RuleKey::AttackSwingHold;
                    const int hold = rule_value(key) / 100;
                    if (hold == kUnlimitedSwingHold) value = tr("No range limit");
                    else value = std::format("{} +{}", used ? tr("Rules") : tr("As before"), hold);
                    if (hovered) tip = std::format("{}: {}", tr("No range limit"), tr("After an autoattack starts, distance alone cannot cancel it."));
                } else if (hovered) {
                    tip = std::format("{}: {}", tr(vs[std::size_t(mine)].title), tr(vs[std::size_t(mine)].desc));
                }
                text(ren_, tx, cy + 4, fit_text(value, px + pw - tx), kValue);
                if (d) {
                    const int n = int(vs.size());
                    int next = mine;
                    do next = (next + d + n) % n; while (strict && !games::league_part(vs[std::size_t(next)].id));
                    auto [m, r, g, f, p] = keep();
                    net_.send_lobby_setup(m, r, g, f, p, -1, "", net_.lobby_packs, "", lobby_parts_with(net_.lobby_parts, part, vs[std::size_t(next)].id));
                }
                cy += 26;
            }
            const std::vector<std::string> wl = wrap_lines(tip.empty() ? tr("each part by a version of its history; a rule line of the server still wins over it") : tip, vw);
            for (std::size_t i = 0; i < std::min<std::size_t>(wl.size(), 2); ++i) text(ren_, vx, cy + float(i) * 15, fit_text(wl[i], vw), kGrey);
            cy += 36;
        }
        SDL_SetRenderClipRect(ren_, nullptr);
        return cy + off - py;
    };

    // ---- the lists in their own panel: the priority and every active value with where it came from, or where each file comes from
    // (cached per change); each scrolls in its box, rows of one height
    const auto lists = [&](float px, float py, float pw, float ph) {
        // [U-778] Populate the selected tab after processing the click.
        // Otherwise the filter can cache indices from the previous data.
        struct Cache {
            unsigned gen = 0;
            std::string version;
            std::vector<TraceRow> rows;
        };
        static Cache tc;
        if (!show_sources_ && (tc.gen != rules_gen() || tc.version != current_version())) {
            tc.gen = rules_gen(), tc.version = current_version(), tc.rows.clear();
            for (TraceRow& r : pipeline_trace()) {
                if ((r.level == Level::Map && r.under.empty()) || !match_key_visible(r.key)) continue;
                if (strict && r.key == "talents") continue;
                if (r.key == "hud.stats" || r.key == "tooltip.stats") {
                    r.value = visible_value(r.key, r.value);
                    for (auto& entry : r.under) entry.second = visible_value(r.key, entry.second);
                }
                tc.rows.push_back(std::move(r));
            }
        }
        static std::string files_key;
        static std::vector<std::pair<std::string, std::string>> files;
        static std::string counts;
        const std::string source_key = std::format("{}|{}|{}|{}", res_.pack(), current_version(), strict, sky_enabled());
        if (show_sources_ && files_key != source_key) {
            files_key = source_key, files = res_.sources();
            if (strict) std::erase_if(files, [](const auto& entry) {
                auto path = fold(entry.first);
                std::ranges::replace(path, '/', '.');
                if (!match_key_visible(path) || path.starts_with("data.") || path.starts_with("champions_data.")) return true;
                const auto dot = path.rfind('.');
                return dot != path.npos && !match_key_visible(std::string_view(path).substr(0, dot));
            });
            std::map<std::string, int> n;
            for (const auto& f : files) ++n[f.second];
            counts.clear();
            for (const auto& [d, k] : n) counts += std::format("{}{} {}", counts.empty() ? "" : "  ·  ", std::filesystem::path(d).filename().string() == "pack" ? d : std::filesystem::path(d).filename().string(), k);
        }
        float cy = py;
        panel(ren_, px, cy, pw, py + ph - cy);
        cy += 6;
        const float ix = px + 8, iw = pw - 16;
        if (!show_sources_) {  // the priority: each level in the colour its values have in the list
            text(ren_, ix, cy, fit_text(tr("Rule priority · highest priority on the right"), iw), kTitle);
            cy += 18;
            float lx = ix;
            for (std::size_t l = 0; l < std::size(kLevelTitles); ++l) {
                const std::string t = tr(kLevelTitles[l]) + (l + 1 < std::size(kLevelTitles) ? "  <  " : "");
                if (lx + text_w(t) > ix + iw && lx > ix) lx = ix + 8, cy += 16;
                text(ren_, lx, cy, fit_text(t, iw), kLevelColour[l]);
                lx += text_w(t);
            }
            cy += 18;
            std::string ps;
            for (const std::string& p : active_patch_names()) ps += (ps.empty() ? "" : ", ") + p;
            text_fit(ren_, ix, cy, std::format("{}: {}", tr("Active patches"), ps.empty() ? tr("none") : ps), iw, {190, 200, 170}, 1.f, 0.7f);
            cy += 20;
            line(ren_, ix, cy, ix + iw, cy, {60, 58, 74});
            cy += 4;
        } else {
            text_fit(ren_, ix, cy, counts, iw, {200, 210, 170}, 1.f, 0.7f);
            cy += 20;
        }
        static std::string queries[2];
        auto& query = queries[show_sources_ ? 1 : 0];
        const std::string prior = query;
        text_field(ren_, ui_, 671 + int(show_sources_), ix, cy + 16, iw - 88, query, tr("Search"));
        if (button(ren_, ui_, ix + iw - 80, cy + 16, 80, 28, tr("Clear"), false, !query.empty())) query.clear();
        cy += 54;
        if (prior != query) lobby_setup_scroll_ = 0;
        const auto needle = fold(query);
        const std::size_t count = show_sources_ ? files.size() : tc.rows.size();
        static std::vector<std::size_t> matches;
        static std::string last;
        const auto key = std::format("{}|{}|{}|{}|{}|{}", show_sources_, rules_gen(), files_key, current_version(), loc::current(), needle);
        if (key != last) {
            matches.clear();
            last = key;
            for (std::size_t i = 0; i < count; ++i) {
                if (!needle.empty()) {
                    const auto fields = show_sources_ ? files[i].first + " " + files[i].second
                        : tc.rows[i].key + " " + tc.rows[i].value + " " + tr(kLevelTitles[std::size_t(tc.rows[i].level)]);
                    if (!fold(fields).contains(needle)) continue;
                }
                matches.push_back(i);
            }
        }
        const float lh = std::max(16.f, py + ph - 6 - cy);
        constexpr float kRow = 24;
        const std::size_t n = matches.size();
        if (!n) text(ren_, ix, cy, tr("No matches"), kGrey);
        if (hover(ui_, ix, cy, iw, lh)) lobby_setup_scroll_ -= ui_.wheel * kRow * 3;
        lobby_setup_scroll_ = std::clamp(lobby_setup_scroll_, 0.f, std::max(0.f, float(n) * kRow - lh));
        const SDL_Rect clip{int(ix), int(cy), int(iw), int(lh)};
        SDL_SetRenderClipRect(ren_, &clip);
        for (std::size_t row = std::size_t(lobby_setup_scroll_ / kRow); row < n; ++row) {
            const auto i = matches[row];
            const float ry = cy + float(row) * kRow - lobby_setup_scroll_ + 5;
            if (row % 2 == 0) fill_rect(ren_, ix, ry - 5, iw, kRow, {17, 30, 42});
            if (ry > cy + lh) break;
            if (show_sources_) {
                text(ren_, ix, ry, fit_text(files[i].first, iw * 0.6f), {215, 215, 225});
                text(ren_, ix + iw * 0.62f, ry, fit_text("← " + files[i].second, iw * 0.38f), files[i].second.ends_with("default") ? Rgba{150, 150, 160} : Rgba{150, 220, 255});
            } else {
                const TraceRow& r = tc.rows[i];
                std::string under;
                for (const auto& [l, v] : r.under) under += std::format("  [{}: {}]", tr(kLevelTitles[std::size_t(l)]), fit_text(v, 120));
                text(ren_, ix, ry, fit_text(r.key, iw * 0.31f), {215, 215, 225});
                text(ren_, ix + iw * 0.33f, ry, fit_text(r.value, iw * 0.27f), {240, 240, 245});
                text(ren_, ix + iw * 0.62f, ry, fit_text(std::format("← {}{}", tr(kLevelTitles[std::size_t(r.level)]), under), iw * 0.38f), kLevelColour[std::size_t(r.level)]);
            }
        }
        SDL_SetRenderClipRect(ren_, nullptr);
        if (float(n) * kRow > lh) {
            const float bh = std::max(16.f, lh * lh / (float(n) * kRow));
            fill_rect(ren_, ix + iw + 2, cy + (lh - bh) * lobby_setup_scroll_ / std::max(1.f, float(n) * kRow - lh), 4, bh, kActive);
        }
    };

    // [U-776] Show the presets beside the editable steps where they fit.
    // The full trace is opt-in. Extra packs and setup parts never run off the page.
    const float bh = y + h - top;
    const float left = wide ? std::clamp(w * .32f, 226.f, 404.f) : 0;
    if (wide) presets(x, top, left, bh);
    const float rx = wide ? x + left + 12 : x, rw = x + w - rx;
    const std::string labels[] = {tr("Presets"), tr("Match settings"), tr("Active values"), tr("Files")};
    const int first = wide ? 1 : 0;
    const float tw = (rw + 4) / (4 - first);
    for (int i = first; i < 4; ++i)
        if (chrome::tab(ren_, ui_, rx + float(i - first) * tw, top, tw - 4, 30, labels[i], std::max(first, setup_section_) == i)) {
            setup_section_ = i;
            ui_.focus = -1;
            if (i >= 2) show_sources_ = i == 3, lobby_setup_scroll_ = 0;
        }
    top += 36;
    const float body = bh - 36;
    switch (std::max(first, setup_section_)) {
        case 0: presets(rx, top, rw, body); break;
        case 1: {
            panel(ren_, rx, top, rw, body);
            if (hover(ui_, rx, top, rw, body)) setup_steps_scroll_ -= ui_.wheel * 48;
            const float view = body - 20;
            setup_steps_scroll_ = std::clamp(setup_steps_scroll_, 0.f, std::max(0.f, setup_steps_h_ - view));
            setup_steps_h_ = steps(rx + 10, top + 10, rw - 24, view, setup_steps_scroll_);
            chrome::scroll_mark(ren_, rx + rw - 8, top + 10, view, setup_steps_scroll_, setup_steps_h_ - view);
            break;
        }
        default: show_sources_ = setup_section_ == 3, lists(rx, top, rw, body); break;
    }
}

}  // namespace em
