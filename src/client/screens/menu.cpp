// [U-95][U-100][U-101][U-208][U-210][U-212][U-220] Main menu.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <fstream>
#include <random>
#include <span>

#include "game/versions.hpp"
#include "client/app.hpp"
#include "game/match/maps.hpp"
#include "game/match/modes.hpp"
#include "client/locale.hpp"
#include "client/tool_shell.hpp"

namespace em {

using namespace gfx;

// [U-100] practice against bots on a server of my own (watch: only the bots play) ([U-771] the phone's home screen too)
void App::start_practice(bool watch, bool tutorial, std::string_view preset, int map) {
    net::ServerConfig c;
    c.version = set_.version; // [U-95]
    c.port = std::uint16_t(7790 + std::random_device{}() % 200);
    c.practice = true;
    c.ruleset = std::uint8_t(set_.ruleset);                  // [U-416] Options → Game
    c.map = std::clamp(map >= 0 ? map : set_.map, 0, int(maps().size()) - 1); // [U-420]
    if (const int index = mode_preset_index(preset); !preset.empty() && index > 0) {
        c.preset = std::uint8_t(index);
        c.map = map_index(mode_presets()[std::size_t(index)].map);
        if (c.map < 0) {
            status_ = tr("This map is unavailable.");
            return;
        }
        if (preset.starts_with("hollow_altars")) {
            c.ruleset = 1;
            c.game_loadout = preset == "hollow_altars" ? "3v3: two lanes" : std::string(mode_presets()[std::size_t(index)].name);
        } else c.game_loadout = mode_presets()[std::size_t(index)].name;
    }
    if (tutorial) {                                          // [U-753] the default rules, independent of the last practice
        c.map = kTutorialMap;
        c.ruleset = 0;
        c.record_replays = c.ranked = false;
    }
    c.loopback_only = true;
    c.host_secret = secret_;
    std::string err;
    watch_next_ = watch;
    if (start_server(c, &err)) {
        connect_local(c.port);
        if (c.preset) lobby_tab_auto_ = false;
        if (tutorial)
            lesson_page_ = lesson_first_ = pick_team_ = 0, pick_champ_ = -1;
    } else
        status_ = err, watch_next_ = false;
}

namespace {
constexpr Rgba ivory{246, 239, 218}, gold{241, 196, 125}, quiet{165, 190, 195}, jade{117, 215, 187};
enum class Choice {
    Practice,
    Hollow,
    Multiplayer,
    Tutorial,
    Watch,
    Host,
    Server,
    History,
    Heroes,
    Items,
    Setups,
    Custom,
    OwnMaps,
    OwnGames,
    GameCreators,
    CreateElse,
    Help,
    Champion,
    Map,
    Item,
    Loadout,
    Unit,
    Options,
    Quit
};
struct Entry {
    Choice choice;
    const char *label;
};
constexpr Entry play[] = {{Choice::Practice, "Practice"},    {Choice::Hollow, "3v3 · Hollow Altars"},
                          {Choice::Multiplayer, "Multiplayer"}, {Choice::Tutorial, "Tutorial"},
                          {Choice::Watch, "Watch bots"},     {Choice::Host, "Host a match"},       {Choice::Server, "Host a server"},
                          {Choice::History, "Match history"}};
constexpr Entry collection[] = {{Choice::Heroes, "Champions"},
                                {Choice::Items, "Items and builds"},
                                {Choice::Setups, "Loadouts"},
                                {Choice::Custom, "Own champions"},
                                {Choice::OwnMaps, "Own maps"},
                                {Choice::OwnGames, "OwnGames"},
                                {Choice::Help, "Game rules"}};
constexpr Entry create[] = {{Choice::GameCreators, "Game Creators"},
                            {Choice::Champion, "Champion maker"},
                            {Choice::Map, "Map maker"},
                            {Choice::Item, "Item maker"},
                            {Choice::Loadout, "Loadout maker"},
                            {Choice::Unit, "Unit maker"},
                            {Choice::CreateElse, "Create else"}};

// The control glyphs share a 24-unit pen grid. Large areas remain open so they
// are legible at the smallest menu size and over a custom pack's background.
void glyph(SDL_Renderer *r, Choice key, float x, float y, float side, Rgba c) {
    const float k = side / 24;
    auto edge = [&](float ax, float ay, float bx, float by) {
        line(r, x + ax * k, y + ay * k, x + bx * k, y + by * k, c);
        if (side >= 24)
            line(r, x + ax * k + .8f, y + ay * k, x + bx * k + .8f, y + by * k, with_alpha(c, 150));
    };
    auto ring = [&](float a, float b, float radius) { circle(r, x + a * k, y + b * k, radius * k, c, 28); };
    auto box = [&](float a, float b, float width, float height) { rect(r, x + a * k, y + b * k, width * k, height * k, c); };
    switch (key) {
    case Choice::Practice:
        edge(4, 20, 19, 5);
        edge(19, 5, 21, 3);
        edge(21, 3, 20, 8);
        edge(20, 8, 10, 18);
        edge(4, 13, 11, 20);
        edge(3, 19, 5, 21);
        edge(6, 4, 13, 11);
        edge(13, 15, 19, 21);
        edge(15, 18, 20, 13);
        break;
    case Choice::Hollow:
        edge(2, 9, 8, 4);
        edge(8, 4, 16, 4);
        edge(16, 4, 22, 9);
        edge(2, 15, 8, 20);
        edge(8, 20, 16, 20);
        edge(16, 20, 22, 15);
        ring(7, 12, 2.4f);
        ring(17, 12, 2.4f);
        break;
    case Choice::Multiplayer:
        ring(12, 7, 3.8f);
        ring(4, 10, 2.1f);
        ring(20, 10, 2.1f);
        edge(5, 20, 6, 16);
        edge(6, 16, 12, 13);
        edge(12, 13, 18, 16);
        edge(18, 16, 19, 20);
        edge(5, 20, 19, 20);
        edge(1, 18, 3, 15);
        edge(21, 15, 23, 18);
        break;
    case Choice::Tutorial:
    case Choice::Help:
        for (float q : {-1.f, 1.f}) {
            edge(12, 7, 12 + q * 9, 4);
            edge(12 + q * 9, 4, 12 + q * 9, 17);
            edge(12 + q * 9, 17, 12, 20);
            edge(12 + q * 3, 11, 12 + q * 6, 10);
            edge(12 + q * 3, 14, 12 + q * 6, 13);
        }
        edge(12, 7, 12, 20);
        break;
    case Choice::Watch:
        for (float q : {-1.f, 1.f}) {
            edge(1, 12, 8, 12 + q * 6);
            edge(8, 12 + q * 6, 16, 12 + q * 6);
            edge(16, 12 + q * 6, 23, 12);
        }
        ring(12, 12, 3.6f);
        break;
    case Choice::Server:
    case Choice::Loadout:
    case Choice::Setups:
        for (float j : {4.f, 11.f, 18.f}) {
            edge(3, j, 21, j);
            ring(key == Choice::Server ? 5 : j + 1, j, 2);
        }
        break;
    case Choice::History:
        ring(12, 12, 9);
        edge(12, 6, 12, 12);
        edge(12, 12, 17, 15);
        break;
    case Choice::Heroes:
    case Choice::Champion:
    case Choice::Custom:
    case Choice::Unit:
        ring(12, 7, 4);
        edge(3, 20, 5, 16);
        edge(5, 16, 12, 13);
        edge(12, 13, 19, 16);
        edge(19, 16, 21, 20);
        edge(4, 20, 20, 20);
        break;
    case Choice::Items:
    case Choice::Item:
        edge(2, 9, 7, 4);
        edge(7, 4, 17, 4);
        edge(17, 4, 22, 9);
        edge(22, 9, 12, 21);
        edge(12, 21, 2, 9);
        edge(2, 9, 22, 9);
        edge(7, 4, 12, 21);
        edge(17, 4, 12, 21);
        break;
    case Choice::GameCreators:
    case Choice::CreateElse:
    case Choice::OwnGames:
        box(3, 5, 14, 14);
        edge(7, 2, 21, 2);
        edge(21, 2, 21, 16);
        edge(6, 12, 14, 12);
        edge(10, 8, 10, 16);
        break;
    case Choice::OwnMaps:
    case Choice::Map:
        edge(2, 6, 9, 3);
        edge(9, 3, 15, 6);
        edge(15, 6, 22, 3);
        edge(2, 21, 9, 18);
        edge(9, 18, 15, 21);
        edge(15, 21, 22, 18);
        for (float a : {2.f, 9.f, 15.f, 22.f}) {
            float b = a == 9 || a == 22 ? 3 : 6;
            edge(a, b, a, b + 15);
        }
        break;
    case Choice::Options:
        ring(12, 12, 7.3f);
        ring(12, 12, 3);
        for (int i = 0; i < 8; i++) {
            const float t = float(i) * .7853982f;
            edge(12 + 7 * std::cos(t), 12 + 7 * std::sin(t), 12 + 10 * std::cos(t), 12 + 10 * std::sin(t));
        }
        break;
    case Choice::Quit:
        box(4, 3, 10, 18);
        edge(9, 12, 22, 12);
        edge(18, 8, 22, 12);
        edge(18, 16, 22, 12);
        break;
    case Choice::Host:
        ring(12, 12, 9);
        edge(12, 7, 12, 17);
        edge(7, 12, 17, 12);
        break;
    }
}

void fade(SDL_Renderer *r, float width, float h, float opaque) {
    const SDL_FColor left{.021f, .064f, .095f, opaque}, right{.021f, .064f, .095f, 0};
    const SDL_Vertex v[] = {{{0, 0}, left, {}}, {{0, h}, left, {}}, {{width, 0}, right, {}}, {{width, h}, right, {}}};
    const int ids[] = {0, 1, 2, 1, 2, 3};
    SDL_RenderGeometry(r, nullptr, v, 4, ids, 6);
}
} // namespace

void App::home_versions() {
    if (games::active().enabled()) return open_games();
    home_versions_ = games::catalog("versions",true);
    menu_version_.clear(); // A maker can edit the active version in place between visits.

    choosing_version_ = true;
    version_scroll_ = 0;
    ui_.focus = -1;
}

void App::home_dialog(float width, float height) {
    const bool offer = !version_offer_.empty();
    const float w = std::min(width - 40, 680.f), h = std::min(height - 32, offer ? 244.f : 520.f);
    const float x = (width - w) * .5f, y = (height - h) * .5f;
    fill_rect(ren_, 0, 0, width, height, {4, 10, 18, 185});
    fill_rect(ren_, x, y, w, h, hex(0x10232e));
    rect(ren_, x, y, w, h, hex(0x486573));
    fill_rect(ren_, x + 1, y + 1, w - 2, 3, jade);
    if (offer) {
        text_fit(ren_, x + 26, y + 34, trf("This server plays the game version {}", version_offer_), w - 52, gold, 2);
        float yy = y + 88;
        for (const auto &row :
             wrap_lines(tr("Download it and join? It is saved as a new version with the name of the server, a number and the date."), w - 52)) {
            text(ren_, x + 26, yy, row, ivory);
            yy += 18;
        }
        const float col = (w - 62) * .5f;
        if (button(ren_, ui_, x + 26, y + h - 68, col, 40, tr("Download and join"), true)) {
            version_offer_.clear();
            net_.fetch_version = true;
            connect_to(last_address_);
            return;
        }
        if (button(ren_, ui_, x + 36 + col, y + h - 68, col, 40, tr("Stay out")))
            version_offer_.clear();
        return;
    }
    text_fit(ren_, x + 24, y + 29, tr("Choose a game version"), w - 326, gold, 2);
    if (button(ren_,ui_,x+w-284,y+19,136,34,tr("+ New patch"),false,!server_)) {
        choosing_version_=false;
        open_games();
        refresh_games("",set_.version);
        games_edit_=standard_game_.versions[std::size_t(games_version_)];
        games_edit_.description.clear();
        games_name_.clear();
        games_form_=4;
        ui_.focus=840;
        return;
    }
    if (button(ren_, ui_, x + w - 138, y + 19, 114, 34, tr("Back"))) {
        choosing_version_ = false;
        return;
    }
    const float top = y + 76, bottom = y + h - 48, step = 58;
    const bool inside = hover(ui_, x, top, w, bottom - top);
    if (inside)
        version_scroll_ -= ui_.wheel * step;
    const float max_scroll = std::max(0.f, float(home_versions_.size()) * step - (bottom - top));
    version_scroll_ = std::clamp(version_scroll_, 0.f, max_scroll);
    const SDL_Rect clip{int(x), int(top), int(w), int(bottom - top)};
    SDL_SetRenderClipRect(ren_, &clip);
    float yy = top - version_scroll_;
    for (const auto &v : home_versions_) {
        const auto& name=v.id;
        if (yy < bottom && yy + step > top) {
            const bool active = name == set_.version;
            bool select = button(ren_, ui_, x + 24, yy, w - 52, step - 5, "", active);
            const auto label=trf("Season {}",v.season)+"  ·  "+loc::version_label(v);
            text_fit(ren_, x + 40, yy + 9, label, w - 92, ivory, 1.48f);
            const auto desc=name==kOfficialVersion ? tr("Official") : v.description;
            text_fit(ren_, x + 40, yy + 32, desc, w - 92, quiet);
            if (inside && select) {
                if (!active) {
                    int changes = 0;
                    if (const auto e = apply_version(name, &changes); e.empty()) {
                        set_.version = name;
                        set_.save();
                        status_ = name == kOfficialVersion ? tr("official game") : trf("{} changes", changes);
                    } else {
                        status_ = e;
                        apply_version(set_.version);
                    }
                }
                choosing_version_ = false;
            }
        }
        yy += step;
    }
    SDL_SetRenderClipRect(ren_, nullptr);
    if (max_scroll > 0) {
        const float thumb = (bottom - top) * (bottom - top) / (max_scroll + bottom - top);
        fill_rect(ren_, x + w - 18, top + (bottom - top - thumb) * version_scroll_ / max_scroll, 3, thumb, jade);
    }
    static const std::string build = [] {
        std::string game, title, number;
        std::ifstream in("VERSION.txt");
        if (!(in >> game >> title >> number)) {
            std::ifstream stamp("files.done");
            if (!(stamp >> game >> title >> number))
                return std::string{};
        }
        return game == "Elemental" && title == "MOBA" ? number : std::string{};
    }();
    if (menu_version_ != set_.version || menu_version_id_.empty()) {
        menu_version_id_ = version_id(set_.version);
        menu_version_ = set_.version;
    }
    const std::string details =
        (build.empty() ? std::string{} : trf("Build {}", build) + "   ·   ") + trf("Protocol {}", net::kProtocol) + "   ·   " + menu_version_id_;
    text_fit(ren_, x + 24, bottom + 16, details, w - 48, quiet, 1.15f);
}

void App::menu() {
    int w = 0, h = 0;
    screen_size(ren_, &w, &h);
    const float W = float(w), H = float(h);
    if (!version_offer_.empty() || choosing_version_)
        return home_dialog(W, H);
    // Keep an unobstructed view on the right, and shade the controls even if a
    // custom pack supplies a light panorama.
    const float u = std::min({W / 1330.f, H / 810.f, 1.65f});
    const float x = std::max(22.f, W * .066f), bw = std::min(W * .475f, 426 * u);
    fade(ren_, x + bw * 1.65f, H, .47f);
    const float brand = H * .093f;
    const auto& active_game = games::active();
    display_text(ren_, x - 3 * u, brand, active_game.enabled() ? active_game.game.name : "ELEMENTAL", bw + 6 * u, ivory, 64 * u);
    const float seal_y = brand + 82 * u, mid = x + bw * .5f;
    const auto letters = active_game.enabled() ? fit_text(active_game.version.id, bw - 48*u, 1.55f*u) : std::string("M  O  B  A");
    float ls = std::max(1.0f, 1.55f * u);
    const float gap = text_w(letters, ls) * .5f + 20 * u;
    line(ren_, x, seal_y, mid - gap, seal_y, with_alpha(gold, 160));
    line(ren_, mid + gap, seal_y, x + bw, seal_y, with_alpha(gold, 160));
    text(ren_, mid - text_w(letters, ls) * .5f, seal_y - 4 * ls, letters, gold, ls);

    constexpr const char *groups[] = {"Play", "Collection", "Create"};
    const float nav = brand + 123 * u, row = nav + 49 * u;
    for (int i = 0; i < 3; i++) {
        const float advance = bw / 3, bx = x + float(i) * advance;
        const bool hot = hover(ui_, bx, nav, advance, 38 * u);
        if (control(ren_, ui_, bx, nav, advance, 38 * u))
            home_group_ = i;
        const bool active = home_group_ == i;
        const float sc = std::clamp(u * 1.59f, 1.f, 2.4f);
        const auto label = fit_text(tr(groups[i]), advance - 6, sc);
        text(ren_, bx + (advance - text_w(label, sc)) * .5f, nav + 18 * u - 4 * sc, label, active ? jade : hot ? ivory : quiet, sc);
        fill_rect(ren_, bx, nav + 38 * u, advance, active ? 3 : 1, active ? jade : hex(0x3d5761));
    }

    auto activate = [&](Choice choice) {
        back_ = Screen::Menu;
        switch (choice) {
        case Choice::Practice:
            return start_practice(false, false, games::active().enabled() ? games::active().version.preset : "");
        case Choice::Hollow:
            if (games::active().enabled()) return open_games(games::Route::Practice);
            return start_practice(false, false, "hollow_altars");
        case Choice::Watch:
            return start_practice(true);
        case Choice::Tutorial:
            return start_practice(false, true);
        case Choice::Multiplayer:
            go(Screen::Multiplayer);
            break;
        case Choice::Host:
            go(Screen::HostMatch);
            break;
        case Choice::Server:
            go(server_ ? Screen::ServerRunning : Screen::HostServer);
            break;
        case Choice::History:
            history_loaded_ = false;
            go(Screen::Replays);
            break;
        case Choice::Heroes:
            go(Screen::ChampionInfo);
            break;
        case Choice::Items:
            go(Screen::Items);
            break;
        case Choice::Setups:
            go(Screen::Setups);
            break;
        case Choice::Custom:
            go(Screen::CustomChampions);
            break;
        case Choice::OwnMaps:
            status_.clear();
            go(Screen::CustomMaps);
            break;
        case Choice::GameCreators: return open_creators(false);
        case Choice::CreateElse: return open_creators(true);
        case Choice::OwnGames:
            return open_games();
        case Choice::Help:
            interactions_scroll_ = 0;
            go(Screen::Interactions);
            break;
        case Choice::Champion:
            open_maker_ = 1;
            break;
        case Choice::Map:
            open_maker_ = 2;
            break;
        case Choice::Item:
            open_maker_ = 3;
            break;
        case Choice::Loadout:
            open_maker_ = 4;
            break;
        case Choice::Unit:
            open_maker_ = 5;
            break;
        case Choice::Options:
            go(Screen::Options);
            break;
        case Choice::Quit:
            quit_ = true;
            break;
        }
    };
    const auto list = home_group_ == 0 ? std::span<const Entry>(play) : home_group_ == 1 ? std::span<const Entry>(collection) : std::span<const Entry>(create);
    float y = row + 12 * u;
    for (const auto &entry : list) {
        const bool first = &entry == &list.front();
        const float rh = (first ? 64 : 53) * u, cy = y + rh * .5f;
        const bool split = entry.choice == Choice::Practice && !games::active().enabled();
        const float side = split ? bw * .40f : 0.f;
        const bool hot = hover(ui_, x, y, bw-side, rh);
        if (first) {
            fill_rect(ren_, x, y, bw, rh, hot ? hex(0xffe2a3) : hex(0xedc17e));
            rect(ren_, x + 4 * u, y + 4 * u, bw - 8 * u, rh - 8 * u, hex(0x75502e, 147));
        } else {
            if (hot) {
                fill_rect(ren_, x, y, bw, rh, hex(0x254655, 205));
                fill_rect(ren_, x, y, 3, rh, jade);
            }
            fill_rect(ren_, x, y + rh - 1, bw, 1, hex(0x89b2bf, 54));
        }
        const auto ink = first ? hex(0x172b32) : hot ? ivory : hex(0xe4ebe9);
        glyph(ren_, entry.choice, x + 20 * u, cy - 12 * u, 24 * u, first ? ink : hot ? jade : gold);
        const float scale = std::clamp(u * (first ? 2.05f : 1.75f), 1.f, 3.1f);
        const auto label = entry.choice == Choice::Server && server_ ? "Server running" :
                           entry.choice == Choice::Hollow && games::active().enabled() ? "OwnGames" : entry.label;
        text_fit(ren_, x + 62 * u, cy - scale * 4, tr(label), bw - 108 * u - side, ink, scale);
        if (split) {
            const float xx = x+bw-side;
            fill_rect(ren_,xx,y,side,rh,hover(ui_,xx,y,side,rh) ? hex(0x356a69) : hex(0x1d4449));
            rect(ren_,xx,y,side,rh,jade);
            text_fit(ren_,xx+14*u,cy-6*u,tr("OwnGames"),side-45*u,ivory,1.42f*u);
            if (control(ren_,ui_,xx,y,side,rh)) return open_games(games::Route::Practice);
        }
        line(ren_, x + bw - 32 * u, cy - 5 * u, x + bw - 26 * u, cy, split ? jade : first ? ink : quiet);
        line(ren_, x + bw - 32 * u, cy + 5 * u, x + bw - 26 * u, cy, split ? jade : first ? ink : quiet);
        if (control(ren_, ui_, x, y, bw-side, rh)) {
            activate(entry.choice);
            return;
        }
        y += rh + (first ? 9.f : 0.f) * u;
    }
    const float footer = H - 73 * u;
    for (int i = 0; i < 2; ++i) {
        const float left = x + float(i) * bw * .5f, ww = bw * .5f;
        const Choice key = i ? Choice::Quit : Choice::Options;
        const auto col = hover(ui_, left, footer, ww, 42 * u) ? ivory : quiet;
        glyph(ren_, key, left + 2 * u, footer + 10 * u, 21 * u, col);
        text_fit(ren_, left + 34 * u, footer + 21 * u - 6 * u, tr(i ? "Quit" : "Options"), ww - 46 * u, col, 1.43f * u);
        if (control(ren_, ui_, left, footer, ww, 42 * u)) {
            activate(key);
            return;
        }
    }
    if (!status_.empty())
        text_fit(ren_, x, footer - 32 * u, status_, std::min(bw + 150 * u, W - x - 18), gold, 1.26f * u);

    const float ww = std::min(392 * u, W - x - bw - 24), vx = W - ww - x * .63f;
    const bool over = hover(ui_, vx, footer - 15 * u, ww, 64 * u);
    const float vs = std::max(1.f, 1.4f * u);
    const auto version = fit_text(trf("Game version: {}", set_.version) + "  ▾", ww, vs);
    text(ren_, vx + ww - text_w(version, vs), footer - 4 * u, version, over ? jade : ivory, vs);
    if (control(ren_, ui_, vx, footer - 15 * u, ww, 64 * u)) {
        if (games::active().enabled()) open_games();
        else home_versions();
    }
}
} // namespace em
