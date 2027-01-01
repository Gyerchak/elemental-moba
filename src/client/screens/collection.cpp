// [U-178][U-187][U-210][U-220] Collection: items + own builds, loadout setups, champion wiki, own champions.
#include "game/match/pipeline.hpp"
#include <algorithm>
#include <filesystem>
#include <format>
#include <utility>

#include "client/app.hpp"
#include "client/presentation.hpp"
#include <unordered_map>
#include "game/match/maps.hpp"
#include "game/match/game_rules.hpp"
#include "game/reference/interactions.hpp"
#include "client/custom_champions.hpp"
#include "client/item_browser.hpp"
#include "client/locale.hpp"
#include "client/tool_shell.hpp"
#include "client/skill_text.hpp"

namespace em {

using namespace gfx;

namespace {
// [U-776] Each list owns its scroll range. Growing the roster or a set of
// saved builds must not displace the controls below it.
constexpr auto kGoldText = chrome::brass, kSoftText = chrome::soft, kPaper = chrome::paper, kSelection = chrome::jade;
void list_rows(SDL_Renderer* r, Ui& ui, float x, float y, float w, float h, float step, int count, float& scroll, auto draw) {
    h = std::max(h, 1.f);
    const float content = step * count;
    const bool over = hover(ui, x, y, w, h);
    scroll = std::clamp(scroll - (over ? ui.wheel * step * 2 : 0), 0.f, std::max(0.f, content - h));
    const SDL_Rect clip{int(x), int(y), int(w), int(h)};
    SDL_SetRenderClipRect(r, &clip);
    const bool saved = ui.clicked;
    if (!over) ui.clicked = false;
    for (int i = int(scroll / step); i < count; ++i) {
        const float row = y + step * i - scroll;
        if (row >= y + h) break;
        draw(i, row);
    }
    if (!over) ui.clicked = saved;
    chrome::scroll_mark(r, x + w - 3, y, h, scroll, content - h);
    SDL_SetRenderClipRect(r, nullptr);
}

std::vector<int> matching_champions(const Resources& res, const std::string& query) {
    const auto q = fold(query);
    std::vector<int> list;
    const auto roster = champions();
    for (int i = 0; i < int(roster.size()); ++i) {
        if (res.matches_champion(i, q)) list.push_back(i);
    }
    std::ranges::sort(list, {}, [&](int i) { return roster[std::size_t(i)].name; });
    return list;
}
}  // namespace

// ---------------------------------------------------------------- items and own builds [U-220]
void App::items_screen() {
    int w = 0, h = 0;
    screen_size(ren_, &w, &h);
    const float W = float(w), H = float(h);
    const float side = std::clamp(.24f * W, 236.f, 342.f), bx = W - side - 20;
    static float builds_scroll = 0, roster_scroll = 0;
    static std::string query;
    display_text(ren_, 20, 11, tr("Items and builds"), bx - 40, kGoldText, 29);
    chrome::sheet(ren_, bx - 10, 54, side + 20, H - 116);
    text_fit(ren_, bx, 67, tr("My builds"), side * .5f - 6, kGoldText, 1.53f);
    const float list_h = std::clamp(H * .16f, 60.f, 148.f);
    if (button(ren_, ui_, bx + side / 2, 60, side / 2, 30, tr("New build"))) {
        set_.builds.push_back({std::format("{} {}", tr("Build"), set_.builds.size() + 1), ""});
        build_selected_ = int(set_.builds.size()) - 1;
        builds_scroll = 30.f * build_selected_;
        query.clear();
        roster_scroll = 0;
        ui_.focus = 80;
        set_.save();
    }
    list_rows(ren_, ui_, bx, 100, side, list_h, 30, int(set_.builds.size()), builds_scroll, [&](int i, float y) {
        if (chrome::choice(ren_, ui_, bx, y, side - 6, 26, set_.builds[std::size_t(i)].name, build_selected_ == i)) {
            build_selected_ = i;
            query.clear();
            roster_scroll = 0;
            ui_.focus = -1;
        }
    });
    // Take the pointer only after New build has finished growing the vector.
    Build* b = build_selected_ >= 0 && build_selected_ < int(set_.builds.size()) ? &set_.builds[std::size_t(build_selected_)] : nullptr;
    shop_.use_menu_profile();
    const int added = shop_.draw(ren_, ui_, 20, 56, bx - 44, H - 120, b ? tr("Add to the build") : "", [&](int) {
        return b && std::ranges::find(b->items, std::int16_t(-1)) != b->items.end();
    });
    float y = 116 + list_h;
    if (b) {
        if (added >= 0)
            if (auto it = std::ranges::find(b->items, std::int16_t(-1)); it != b->items.end()) *it = std::int16_t(added), set_.save();
        const auto old = b->name;
        text_field(ren_, ui_, 80, bx, y, side, b->name, tr("Name"));
        if (b->name != old) set_.save();
        y += 42;
        std::int64_t total = 0;
        const float size = std::clamp(H * .066f, 32.f, side / 4 - 6);
        for (int i = 0; i < int(b->items.size()); ++i) {
            const float ix = bx + float(i % 4) * side / 4, iy = y + float(i / 4) * (size + 5);
            fill_rect(ren_, ix, iy, size, size, {12, 22, 32});
            rect(ren_, ix, iy, size, size, {59, 87, 101});
            auto& item = b->items[std::size_t(i)];
            if (item < 0) text(ren_, ix + 6, iy + 6, std::to_string(i + 1), kSoftText);
            else {
                if (shop_.available(item)) {
                    draw_item_icon(ren_, item, ix, iy, size);
                    total += shop_price(item);
                } else text(ren_, ix + 6, iy + 6, "?", kGoldText);
                if (hover(ui_, ix, iy, size, size) && ui_.rclicked) item = -1, ui_.rclicked = false, set_.save();
            }
        }
        y += 2 * (size + 5) + 6;
        text_fit(ren_, bx, y, trf("Total · {} g", total), side, kGoldText, 1.38f);
        text_fit(ren_, bx, y + 22, tr("right click removes"), side, kSoftText);
        y += 48;
        if (button(ren_, ui_, bx, y, side, 26, std::format("{} · {}", tr("Champion"), b->champ.empty() ? tr("any") : tr(b->champ)), !b->champ.empty()) && !b->champ.empty())
            b->champ.clear(), set_.save();
        y += 46;
        const auto before = query;
        text_field(ren_, ui_, 83, bx, y, side, query, tr("Search a champion"));
        if (query != before) roster_scroll = 0;
        y += 35;
        const auto names = matching_champions(res_, query);
        list_rows(ren_, ui_, bx, y, side, H - y - 70, 30, int(names.size()), roster_scroll, [&](int i, float by) {
            const auto name = champions()[std::size_t(names[std::size_t(i)])].name;
            if (chrome::choice(ren_, ui_, bx, by, side - 7, 26, tr(name), b->champ == name))
                b->champ = b->champ == name ? "" : std::string(name), set_.save();
        });
        if (button(ren_, ui_, bx, H - 52, side, 34, tr("Delete build"))) {
            set_.builds.erase(set_.builds.begin() + build_selected_);
            build_selected_ = -1;
            set_.save();
        }
    } else {
        for (const auto& line : wrap_lines(tr("Select or create a build, then add items from the shop."), side - 8))
            text(ren_, bx, y, line, kSoftText), y += 19;
    }
    if (button(ren_, ui_, 20, H - 52, 200, 36, tr("Back"))) go(Screen::Menu);
}

// ---------------------------------------------------------------- loadout setups [U-178]
void App::setups_screen() {
    int w = 0, h = 0;
    screen_size(ren_, &w, &h);
    const float H = float(h), side = std::clamp(w * .21f, 196.f, 292.f), main_x = side + 52;
    static float setups_scroll = 0, roster_scroll = 0;
    display_text(ren_, 20, 12, tr("Loadouts"), side, kPaper, 29);
    chrome::sheet(ren_, 12, 56, side + 16, H - 120);
    auto choose = [&](int i) {
        setup_selected_ = i;
        build_sel_ = aspect_champ_ = -1;
        setup_scroll_ = roster_scroll = 0;
        setup_champ_search_.clear();
        ui_.focus = -1;
    };
    if (button(ren_, ui_, 20, 64, side, 32, tr("New setup"))) {
        set_.setups.emplace_back().name = std::format("{} {}", tr("Setup"), set_.setups.size() + 1);
        choose(int(set_.setups.size()) - 1);
        setups_scroll = 32.f * setup_selected_;
        ui_.focus = 81;
        set_.save();
    }
    const float list_h = std::clamp(float(set_.setups.size()) * 32, 32.f, H * .27f);
    list_rows(ren_, ui_, 20, 106, side, list_h, 32, int(set_.setups.size()), setups_scroll, [&](int i, float y) {
        if (chrome::choice(ren_, ui_, 20, y, side - 6, 28, tr(set_.setups[std::size_t(i)].name), setup_selected_ == i)) choose(i);
    });
    if (setup_selected_ >= 0 && setup_selected_ < int(set_.setups.size())) {
        SavedSetup& s = set_.setups[std::size_t(setup_selected_)];
        const float cy = 122 + list_h;
        text_fit(ren_, 20, cy, trf("Linked champions ({})", s.champs.size()), side, kGoldText, 1.25f);
        const auto prior = setup_champ_search_;
        text_field(ren_, ui_, 82, 20, cy + 36, side, setup_champ_search_, tr("Search a champion"));
        if (setup_champ_search_ != prior) roster_scroll = 0;
        // Tied entries stay removable even when their pack is currently off.
        auto names = s.champs;
        const auto needle = fold(setup_champ_search_);
        std::erase_if(names, [&](const auto& n) { return !fold(n).contains(needle) && !fold(tr(n)).contains(needle); });
        for (int c : matching_champions(res_, setup_champ_search_)) {
            const auto name = champions()[std::size_t(c)].name;
            if (std::ranges::find(names, name) == names.end()) names.emplace_back(name);
        }
        if (names.empty()) text_fit(ren_, 24, cy + 84, tr("No matches"), side - 12, kSoftText);
        list_rows(ren_, ui_, 20, cy + 74, side, H - cy - 148, 31, int(names.size()), roster_scroll, [&](int i, float y) {
            const auto& name = names[std::size_t(i)];
            const bool tied = std::ranges::find(s.champs, name) != s.champs.end();
            if (chrome::choice(ren_, ui_, 20, y, side - 6, 29, tr(name), tied)) {
                if (tied) std::erase(s.champs, name);
                else s.champs.push_back(name);
                set_.save();
            }
        });
        const auto before = s.name;
        text_field(ren_, ui_, 81, main_x, 20, std::min(float(w) - main_x - 216, 440.f), s.name, tr("Name"));
        if (before != s.name) set_.save();
        setup_editor(main_x, 66, float(w) - main_x - 20, H - 132, s);
        if (button(ren_, ui_, w - 210, 16, 190, 32, tr("Delete setup"))) {
            // Preferences store indices, so the entries after this one move too.
            for (auto& pref : set_.champs) {
                if (pref.setup == setup_selected_) pref.setup = -1;
                else if (pref.setup > setup_selected_) --pref.setup;
            }
            set_.setups.erase(set_.setups.begin() + setup_selected_);
            choose(0);
            set_.save();
        }
    } else text_fit(ren_, main_x, 76, tr("Create a setup to choose runes, a build and linked champions."), w - main_x - 20, kSoftText, 1.45f);
    if (button(ren_, ui_, 20, H - 52, 200, 36, tr("Back"))) go(Screen::Menu);
}

// ---------------------------------------------------------------- champion wiki [U-187]
void App::champion_info() {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float W = float(w), H = float(h);
    // [U-776] A searchable roster, with the same portraits as the draft.
    auto& query = info_query_;
    display_text(ren_, 20, 11, tr("Champions"), 200, kGoldText, 26);
    chrome::sheet(ren_, 12, 58, 216, H - 122);
    const auto before = query;
    text_field(ren_, ui_, 84, 20, 78, query.empty() ? 198.f : 164.f, query, tr("Search a champion"));
    if (!query.empty() && button(ren_, ui_, 188, 78, 30, 28, "×")) query.clear();
    if (before != query) info_scroll_ = 0;
    const auto list = matching_champions(res_, query);
    if (!query.empty() && !list.empty()) {
        // Prefer an exact name to a matching skill or title. While typing,
        // never leave details of a champion outside the filtered list.
        const auto needle = fold(query);
        const auto exact = std::ranges::find_if(list, [&](int id) {
            const auto name = champions()[std::size_t(id)].name;
            return fold(name) == needle || fold(tr(name)) == needle;
        });
        if (exact != list.end() && before != query) info_champ_ = *exact;
        else if (std::ranges::find(list, info_champ_) == list.end()) info_champ_ = list.front();
        if (before != query) info_text_scroll_ = 0, info_tab_ = 0;
    }
    res_.load_budget(3);
    list_rows(ren_, ui_, 20, 116, 200, H - 228, 49, int(list.size()), info_scroll_, [&](int i, float by) {
        const int id = list[std::size_t(i)];
        const auto& entry = champions()[std::size_t(id)];
        if (button(ren_, ui_, 20, by, 194, 44, "", info_champ_ == id)) {
            info_champ_ = id;
            info_text_scroll_ = 0;
            info_tab_ = 0;
            ui_.focus = -1;
        }
        if (SDL_Texture* portrait = res_.champion_icon(id, "")) {
            const SDL_FRect dst{24, by + 4, 36, 36};
            SDL_RenderTexture(ren_, portrait, nullptr, &dst);
        } else view_->draw_icon(id, 24, by + 4, 36, false);
        text_fit(ren_, 67, by + 7, tr(entry.name), 139, kPaper, 1.14f);
        text_fit(ren_, 67, by + 26, tr(role_name(entry.role)), 139, kSoftText);
    });
    res_.load_budget(-1);
    if (list.empty() && !champions().empty()) {
        text_fit(ren_, 24, 126, tr("No matches"), 180, kSoftText);
        if (button(ren_, ui_, 20, H - 52, 200, 36, tr("Back"))) go(Screen::Menu);
        return;
    }
    if (champions().empty()) {  // [U-769] no champion is built in: none here (no pack with "lobby = on" carries one, no own one)
        text(ren_, 260, 70, tr("No champions: add a champion pack"), {255, 200, 120}, 2);
        text(ren_, 260, 104, fit_text(tr("The champions come from the packs a new lobby starts with (pack.txt: lobby = on) and own champions."), W - 280),
             {200, 200, 210});
        if (button(ren_, ui_, 20, H - 52, 200, 36, tr("Back"))) go(Screen::Menu);
        return;
    }
    info_champ_ = std::clamp(info_champ_, 0, int(champions().size()) - 1);  // [U-769] (the roster can shrink: a server left)
    const ChampionDef& c = champions()[std::size_t(info_champ_)];
    const float col2 = 240 + (W - 256) * .52f;
    fill_rect(ren_, 236, 54, col2 - 246, H - 68, {16, 29, 40, 236});
    fill_rect(ren_, col2 - 4, 54, W - col2 - 8, H - 68, {16, 29, 40, 236});
    const auto skins = res_.skins_of(info_champ_);
    const float action = std::min(166.f, (W - 260) * .28f);
    const float skin_w = skins.empty() ? 0.f : std::min(222.f, (W - 260) * .40f);
    const float skin_x = W - 25 - action - skin_w;
    display_text(ren_, 246, 11, tr(c.name), skin_x - 254, kPaper, 26);
    const auto pref = std::ranges::find(set_.champs, c.name, &ChampPrefs::champ);
    const bool favourite = pref != set_.champs.end() && pref->favourite;
    std::string skin = pref == set_.champs.end() ? "" : pref->skin;
    if (std::ranges::find(skins, skin) == skins.end()) skin.clear();
    if (button(ren_, ui_, W - 18 - action, 12, action, 31, fit_text(tr("Favourite"), action - 8), favourite))
        set_.prefs(c.name).favourite = !favourite, set_.save();
    if (!skins.empty() && button(ren_, ui_, skin_x, 12, skin_w, 31,
                                 fit_text(tr("Skin:") + " " + Resources::skin_label(skin, info_champ_) + "  ›", skin_w - 8), !skin.empty())) {
        const auto it = std::ranges::find(skins, skin);
        skin = it == skins.end() ? skins.front() : it + 1 == skins.end() ? "" : *(it + 1);
        set_.prefs(c.name).skin = skin;
        set_.save();
    }
    // [U-743] its 3D model stays at the top of the second column (the text of that column scrolls under it, cut off)
    const float mx0 = col2, my0 = 56, mw = W - col2 - 16, mh = std::clamp(H * 0.42f, 220.f, 440.f);
    const bool on_model = ui_.mx >= mx0 && ui_.mx <= mx0 + mw && ui_.my >= my0 && ui_.my <= my0 + mh;
    // [fin-ui] the text of the champion scrolls (wheel) when it is longer than the window; a line longer than its column wraps (it ran into the
    // other column and off the screen). The scroll is clamped before the layout, to the height of the last frame.
    if (ui_.mx > 232 && ui_.my > 52 && !on_model) info_text_scroll_ -= ui_.wheel * 60;
    info_text_scroll_ = std::clamp(info_text_scroll_, 0.f, info_text_max_);
    const float sc = info_text_scroll_;
    const SDL_Rect info_clip{232, 52, int(W - 232), int(H - 52)};
    SDL_SetRenderClipRect(ren_, &info_clip);
    if (auto* portrait = res_.champion_icon(info_champ_, skin)) {
        const SDL_FRect dst{246, 66 - sc, 64, 64};
        SDL_RenderTexture(ren_, portrait, nullptr, &dst);
    } else view_->draw_icon(info_champ_, 246, 66 - sc, 64, false);
    text_fit(ren_, 324, 69 - sc, tr(role_name(c.role)), col2 - 342, kGoldText, 1.65f);
    if (!league_combat()) text_fit(ren_, 324, 98 - sc, tr(element_name(c.element)), col2 - 342, kSelection, 1.45f);
    float y = 146 - sc;
    for (const std::string& l : champion_lines(c))
        for (const std::string& part : wrap_lines(l, col2 - 266)) text(ren_, 246, y, part, kPaper), y += 17;
    y += 14;
    float y2 = 60 - sc;
    auto block = [&](float x, float& yy, const SkillDef& s, std::string_view key) {
        bool first = true;
        const float wmax = x < col2 ? col2 - x - 14 : W - x - 10;
        for (const std::string& l : skill_lines(s)) {
            const float inset = first ? 0 : 10;
            if (first) {
                fill_rect(ren_, x, yy, wmax, 24, {28, 48, 61});
                fill_rect(ren_, x, yy, 2, 24, kSelection);
                yy += 6;
            }
            for (const std::string& part : wrap_lines(first ? std::format("[{}] {}", key, l) : l, wmax - inset - 16)) {
                text(ren_, x + 7 + inset, yy, part, first ? kGoldText : kSoftText);
                yy += 17;
            }
            if (first) yy += 5;
            first = false;
        }
        yy += 12;
    };
    block(240, y, c.p, "P");
    block(240, y, c.w, "W");
    block(240, y, c.e, "E");
    for (const ChampionDef::Combo& k : c.combos) {  // [U-640][U-641] its own combined abilities
        if (!k.meets()) continue;
        std::string parts;
        for (const MixPart& p : k.meet.parts)
            if (p.by != MixBy::None) parts += (parts.empty() ? "" : " + ") + mix_part_text(p);
        const SkillDef* out = k.skill.kind != SkillKind::None ? &k.skill : nullptr;
        text(ren_, 240, y, fit_text(trf("Combined ability: {} → {} ({}{})", parts, mix_rule_name(k.meet, out), mix_level_text(k.meet.level),
                                        out ? ", " + tr(k.meet.outcome == 1 ? "its own skill replaces them" : "its own skill appears") : std::string()), col2 - 260),
             {150, 230, 255});
        y += 13;
        if (out && !out->desc.empty()) text(ren_, 240, y, fit_text("    " + combat_description(out->desc), col2 - 260), {200, 215, 225}), y += 13;
    }
    y += 6;
    {  // [U-743] the model: a drag turns it to any side and up / down within limits, the wheel zooms, the numbers glide to a side
        const SDL_Rect box{int(mx0), int(my0), int(mw), int(mh)};
        SDL_SetRenderClipRect(ren_, &box);
        fill_rect(ren_, mx0, my0, mw, mh, {12, 22, 32});
        soft_disc(ren_, mx0 + mw * .5f, my0 + mh * .52f, mw * .63f, mh * .6f, with_alpha(hex(c.colour), 72));
        info_orbit_.input(ui_, on_model && ui_.my < my0 + mh - 36);
        const double was = std::exchange(info_orbit_t_, now_s_);
        info_orbit_.step(was > 0 ? now_s_ - was : 0.0);
        const float turn = 1.5707963f - info_orbit_.yaw;  // (facing the camera = 0: r3d::yaw_to)
        view_->draw_lobby_model(info_champ_, skin, mx0 + mw / 2, my0 + mh - 49, (mh - 78) * .5f * info_orbit_.zoom, mw - 16, now_s_, 255, {}, 0, turn, info_orbit_.pitch);
        text_fit(ren_, mx0 + 8, my0 + 8, tr("Drag = turn it, up / down = the angle, wheel = zoom"), mw - 16, {150, 150, 170});
        const float by = my0 + mh - 32;
        const float label = mw >= 468 ? 86 : 8, toggle = std::min(126.f, mw * .28f);
        const float step = (mw - label - toggle - 14) / 8;
        if (label > 8) text_fit(ren_, mx0 + 8, by + 8, tr("Direction"), label - 12, kSoftText);
        for (int i = 0; i < 8; ++i)
            if (button(ren_, ui_, mx0 + label + float(i) * step, by, step - 3, 26, std::to_string(i), info_orbit_.nearest(8) == i)) info_orbit_.preset(float(i) * 0.78539816f, info_orbit_.pitch_goal);
        const bool above = info_orbit_.pitch_goal > 1.4f;
        if (button(ren_, ui_, mx0 + mw - toggle - 8, by, toggle, 26, above ? tr("From above") : tr("From the front"), above))
            info_orbit_.preset(info_orbit_.yaw_goal, above ? 0.2f : 1.5f);
        rect(ren_, mx0, my0, mw, mh, {90, 90, 110, 255});
        const SDL_Rect below{int(col2 - 4), int(my0 + mh + 4), int(W - col2 + 4), int(std::max(0.f, H - my0 - mh - 4))};  // (the column's text: under it)
        SDL_SetRenderClipRect(ren_, &below);
        y2 += mh + 12;
    }
    // [U-325] a non-bender has tabs per element: the magic stance it can get from the planetary alignment (60:00)
    const bool tabs = sky_enabled() && (cur_rules().sky_events & kSkyAlignment) && c.element == Element::None && !c.avatar;
    if (!tabs) info_tab_ = 0;
    if (tabs) {  // ([U-743] under the model)
        const char* kTab[] = {"Kit", "Water", "Earth", "Fire", "Air"};
        for (int t = 0; t < 5; ++t)
            if (button(ren_, ui_, col2 + float(t) * mw / 5, y2, mw / 5 - 4, 22, tr(kTab[t]), info_tab_ == t)) info_tab_ = t;
        y2 += 30;
    }
    if (info_tab_ > 0) {
        const Element el = Element(info_tab_ - 1);
        text(ren_, col2, y2, fit_text(trf("Magic stance: {}", tr(element_name(el))), W - col2 - 10), {255, 220, 140});
        y2 += 15;
        text(ren_, col2, y2, fit_text(tr("Available from the planetary alignment at 60:00"), W - col2 - 10), {150, 230, 255});
        y2 += 15;
        if (c.awaken_element == el) text(ren_, col2, y2, tr("This is its own awakening element"), {200, 215, 225}), y2 += 15;
        else if (c.awaken_element == Element::None) text(ren_, col2, y2, tr("The element is chosen by the damage it took from champions"), {200, 215, 225}), y2 += 15;
        else text(ren_, col2, y2, trf("This champion awakens as {}", tr(element_name(c.awaken_element))), {200, 215, 225}), y2 += 15;
        y2 += 4;
        static constexpr const char* kKey[] = {"Q", "W", "E", "R"};
        for (int sl = 1; sl <= 4; ++sl)
            if (const SkillDef* sk = awakened_skill(c, el, sl)) block(col2, y2, *sk, kKey[sl - 1]);
    } else {
    block(col2, y2, c.r, "R");
    block(col2, y2, c.t, "T");
    block(col2, y2, c.y, "Y");  // [U-289]
    if (q_choices_enabled()) {
        text(ren_, col2, y2, tr("Q options of this element:"), {255, 220, 140});
        y2 += 15;
        for (int q = 0; q < int(q_options().size()); ++q)
            if (q_allowed(info_champ_, q)) block(col2, y2, q_options()[std::size_t(q)], "Q");
    } else if (const int q = default_q(info_champ_); q >= 0) {
        block(col2, y2, q_options()[std::size_t(q)], "Q");
    }
    {
        text(ren_, col2, y2, league_combat() ? trf("Summoner spells ({}/{}):", set_.key_name(Action::F), set_.key_name(Action::G)) : tr("Special skills (F / G) of this element:"), {255, 220, 140});
        y2 += 15;
        for (int s = 0; s < int(specials().size()); ++s)
            if (special_allowed(s, c))
                for (const std::string& part : wrap_lines(std::format("{} — {}", tr(specials()[std::size_t(s)].name), skill_description(specials()[std::size_t(s)])), W - col2 - 10))
                    text(ren_, col2, y2, part, {200, 200, 215}), y2 += 13;
    }
    }
    info_text_max_ = std::max(0.f, std::max(y, y2) + sc - H + 24);
    info_text_scroll_ = std::min(info_text_scroll_, info_text_max_);
    SDL_SetRenderClipRect(ren_, nullptr);
    chrome::scroll_mark(ren_, W - 9, 54, H - 66, sc, info_text_max_);
    if (button(ren_, ui_, 20, H - 93, 200, 34, tr("Test in practice"), true)) {
        const std::string name(c.name);  // the server replaces the offline roster
        start_practice(false);
        if (screen_ == Screen::ChampSelect) pending_practice_name_ = name;
        return;
    }
    if (button(ren_, ui_, 20, H - 52, 200, 36, tr("Back"))) go(Screen::Menu);
}

// [U-785] Use the loaded .emap documents, including edits that replaced an existing map ID.
void App::custom_maps() {
    int w = 0, h = 0;
    screen_size(ren_, &w, &h);
    const float width = std::min(float(w) - 48, 1080.f), x = (w - width) / 2;
    const float H = float(h), row_w = width - 10;
    const bool narrow = width < 735;
    const float row_h = narrow ? 148 : 121, start = 100;
    const bool can_open = !server_ && net_.state != NetClient::State::Connecting && net_.state != NetClient::State::Lobby &&
                          net_.state != NetClient::State::Match;
    display_text(ren_, x, 20, tr("Own maps"), width - 196, kPaper, 30);
    if (button(ren_, ui_, x + width - 180, 17, 180, 36, tr("Map maker"), true, can_open)) open_maker_ = 2;
    text_fit(ren_, x, 64, tr("Maps from custom_maps/. Edit a map or open it in a practice lobby."), width, kSoftText, 1.15f);
    chrome::rule(ren_, x, start - 13, width);

    std::vector<int> entries;
    for (int i = 0; i < int(maps().size()); ++i)
        if (map_at(i).cells) entries.push_back(i);
    int play = -1;
    list_rows(ren_, ui_, x, start, width, H - start - 75, row_h, int(entries.size()), custom_maps_scroll_, [&](int i, float y) {
        const int index = entries[std::size_t(i)];
        const auto& m = map_at(index);
        fill_rect(ren_, x, y, row_w, row_h - 10, chrome::panel);
        const float side = narrow ? 72.f : 90.f;
        const float ox = x + 12, oy = y + 10;
        fill_rect(ren_, ox, oy, side, side, chrome::ink);
        // A diagram of the actual lanes and both bases, independent of any pack artwork.
        const auto point = [&](CellPt cell) {
            return std::pair{ox + 5 + float(cell.first) * (side - 10) / kGridSize,
                             oy + 5 + float(cell.second) * (side - 10) / kGridSize};
        };
        for (const auto& lane : m.lanes) {
            auto prev = point(m.base);
            for (const auto& cell : lane) {
                const auto next = point(cell);
                line(ren_, prev.first, prev.second, next.first, next.second, chrome::jade);
                prev = next;
            }
            const auto end = point(mirror(m.base));
            line(ren_, prev.first, prev.second, end.first, end.second, chrome::jade);
        }
        for (bool far : {false, true}) {
            const auto [cx, cy] = point(far ? mirror(m.base) : m.base);
            chrome::diamond(ren_, cx, cy, 4.f, far ? chrome::jade : chrome::vermilion);
        }
        const float info = ox + side + 16, room = x + row_w - info - (narrow ? 14 : 269);
        display_text(ren_, info, y + 13, tr(m.name), room, kPaper, 23);
        text_fit(ren_, info, y + 44, trf("{} per team · {} lanes", m.team_size, m.lanes.size()), room, chrome::jade, 1.13f);
        text_fit(ren_, info, y + 66, std::format("{}  ·  {}", m.id, m.pack), room, kSoftText);
        if (!narrow) text_fit(ren_, info, y + 87, tr(m.desc), room, kSoftText);
        const float bw = narrow ? (row_w - 32) / 2 : 227.f, bx = narrow ? x + 12 : x + row_w - bw - 14;
        if (button(ren_, ui_, bx, y + (narrow ? 92 : 16), bw, 35, tr("Test in practice"), false, can_open)) play = index;
        if (button(ren_, ui_, narrow ? bx + bw + 8 : bx, y + (narrow ? 92 : 59), bw, 35, tr("Edit"), false, can_open)) {
            edit_map_ = m.id;
            open_maker_ = 2;
        }
    });
    if (entries.empty()) text_fit(ren_, x, start + 10, tr("Save a map in Map maker to see it here."), width, kSoftText);
    if (button(ren_, ui_, x, H - 53, 180, 36, tr("Back"))) return go(Screen::Menu);
    if (!can_open || !status_.empty())
        text_fit(ren_, x + 194, H - 43, can_open ? status_ : tr("Leave the lobby or stop the running server to edit or test maps."), width - 194, chrome::vermilion);
    if (play >= 0) start_practice(false, false, map_at(play).id == "crescent_hollow" ? "hollow_altars" : "", play);
}

// ---------------------------------------------------------------- own champions [U-210]
void App::custom_champions() {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float H = float(h);
    const float width = std::min(float(w) - 48, 1160.f), x = (w - width) / 2;
    const bool narrow = width < 670;
    const float intro_y = narrow ? 116 : 67, list_y = intro_y + 51;
    display_text(ren_, x, 20, tr("Own champions"), narrow ? width : width - 260, kPaper, 31);
    if (button(ren_, ui_, narrow ? x : x + width - 230, narrow ? 65 : 18, std::min(width, 230.f), 38, tr("Champion maker"), true))
        open_maker_ = 1;
    text_fit(ren_, x, intro_y, tr("Select champions to include in practice. Invalid files stay out of the roster."), width, kSoftText, 1.17f);
    chrome::rule(ren_, x, list_y - 17, width);

    static float scroll = 0;
    if (now_s_ - custom_scan_t_ > 1.0) custom_scan_ = scan_custom_champions(), custom_scan_t_ = now_s_;
    // A server or a pending connection can still be using the shared roster.
    const bool can_change = !server_ && net_.state != NetClient::State::Lobby && net_.state != NetClient::State::Match &&
                            net_.state != NetClient::State::Connecting;
    enum class Action { Enable, Disable, Test };
    Action action = Action::Enable;
    std::string chosen;
    const float row_h = narrow ? 134 : 91;
    const float row_w = width - 10;
    const float info_w = narrow ? row_w - 114 : row_w - 540;
    res_.load_async(true);
    res_.load_budget(3);
    list_rows(ren_, ui_, x, list_y, width, H - list_y - 110, row_h, int(custom_scan_.size()), scroll, [&](int i, float y) {
        const auto& f = custom_scan_[std::size_t(i)];
        const bool on = std::ranges::contains(set_.custom_champions, f.file);
        const bool valid = f.ok && (!on || f.refused.empty());
        const auto status = valid ? (on ? tr("Enabled") : tr("Disabled")) : tr("Unavailable");
        const auto accent = !valid ? chrome::vermilion : on ? chrome::jade : chrome::soft;
        fill_rect(ren_, x, y, row_w, row_h - 8, on ? chrome::selected : chrome::panel);
        // Disabled champions have no roster index yet. Resolve their art by name.
        const SDL_FRect thumb{x + 12, y + 10, 62, 62};
        fill_rect(ren_, thumb.x, thumb.y, thumb.w, thumb.h, chrome::ink);
        auto* icon = f.ok ? res_.texture("champions/" + Resources::slug(f.name) + "/base/icon.png") : nullptr;
        if (icon) SDL_RenderTexture(ren_, icon, nullptr, &thumb);
        else chrome::diamond(ren_, x + 43, y + 41, 12, accent);
        rect(ren_, thumb.x, thumb.y, thumb.w, thumb.h, accent);
        text_fit(ren_, x + 88, y + 9, f.ok ? tr(f.name) : f.file, info_w, kPaper, 1.46f);
        text_fit(ren_, x + 88, y + 32, f.file, info_w, kSoftText);
        const auto details = !f.ok ? tr(f.error) : valid ? status : tr(f.refused);
        text_fit(ren_, x + 88, y + 50, details, info_w, accent, 1.16f);
        if (f.local_only)
            text_fit(ren_, x + 88, y + 66, tr("Local practice only"), info_w, kSoftText);

        const float button_y = y + (narrow ? 88 : 25);
        const float actions_w = narrow ? row_w - 28 : 416;
        const float test_w = actions_w * .68f, toggle_w = actions_w - test_w - 8;
        const float actions_x = x + row_w - actions_w - 14;
        const auto toggle = fit_text(on ? tr("Disable") : tr("Enable"), toggle_w - 12);
        const auto test = fit_text(on ? tr("Test in practice") : tr("Enable and test"), test_w - 12);
        if (button(ren_, ui_, actions_x, button_y, toggle_w, 34, toggle, on, (f.ok || on) && can_change)) {
            action = on ? Action::Disable : Action::Enable;
            chosen = f.file;
        }
        if (button(ren_, ui_, actions_x + toggle_w + 8, button_y, test_w, 34, test, false, f.ok && can_change)) {
            action = Action::Test;
            chosen = f.file;
        }
    });
    res_.load_async(false);
    res_.load_budget(-1);
    if (custom_scan_.empty()) text_fit(ren_, x, list_y + 14, tr("Create your first champion with Champion maker."), width, kPaper, 1.38f);
    if (!can_change) text_fit(ren_, x, H - 90, tr("Leave the lobby or stop the running server to change your roster."), width, chrome::vermilion);
    else if (!status_.empty()) {
        const auto lines = wrap_lines(status_, width);
        for (std::size_t i = 0; i < std::min<std::size_t>(2, lines.size()); ++i)
            text_fit(ren_, x, H - 94 + 18 * float(i), lines[i], width, chrome::vermilion);
    }
    if (button(ren_, ui_, x, H - 52, std::min(width, 200.f), 36, tr("Back"))) {
        status_.clear();
        go(Screen::Menu);
        return;
    }
    if (chosen.empty()) return;

    auto enabled = set_.custom_champions;
    if (action == Action::Disable) std::erase(enabled, chosen);
    else if (!std::ranges::contains(enabled, chosen)) enabled.push_back(chosen);

    reset_custom_champions();
    load_custom_champions(enabled);
    custom_scan_ = scan_custom_champions();
    custom_scan_t_ = now_s_;
    if (action != Action::Disable) {
        const auto file = std::ranges::find(custom_scan_, chosen, &CustomChampionFile::file);
        const bool loaded = file != custom_scan_.end() && file->ok && file->refused.empty() &&
                            std::ranges::find(champions(), file->name, &ChampionDef::name) != champions().end();
        if (!loaded) {
            const auto reason = file == custom_scan_.end() ? tr("Champion file is missing.")
                              : !file->ok ? tr(file->error)
                              : !file->refused.empty() ? tr(file->refused)
                              : tr("The champion did not join the roster.");
            status_ = trf("Could not load {}: {}", chosen, reason);
            if (enabled != set_.custom_champions) {
                reset_custom_champions();
                load_custom_champions(set_.custom_champions);
                custom_scan_ = scan_custom_champions();
            }
            return;
        }
    }
    if (enabled != set_.custom_champions) {
        set_.custom_champions = std::move(enabled);
        set_.save();
    }
    status_.clear();
    if (action == Action::Test) {
        practice_with_ = chosen;
        start_practice(false);
    }
}

}  // namespace em

namespace em {
// [X-19][U-587] the match history: every match on this computer, newest first — from this game, from servers (they send their files
// after a match) and from other game versions. Each one: its replay, and the details like the post-game screen.
void App::replays_screen() {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float W = float(w), H = float(h);
    static std::unordered_map<std::string, std::uintmax_t> sizes;
    static std::vector<std::string> terms;
    static std::string language;
    const bool reload = !history_loaded_;
    if (reload) {  // read once when the screen opens (the records are small, but not every frame)
        history_loaded_ = true;
        history_.clear(), sizes.clear(), terms.clear();
        std::unordered_map<std::string, std::size_t> by_stem;
        std::error_code ec;
        for (const auto& e : std::filesystem::directory_iterator("replays", ec)) {
            const std::string ext = e.path().extension().string(), stem = e.path().stem().string();
            if (ext != ".emr" && ext != ".emh") continue;
            auto [key, inserted] = by_stem.try_emplace(stem, history_.size());
            if (inserted) history_.emplace_back().stem = stem;
            auto& match = history_[key->second];
            if (ext == ".emr") {
                match.replay = true;
                const auto bytes = e.file_size(ec);
                if (!ec) sizes.emplace(stem, bytes);
            }
            else match.record = net::read_match_history(e.path().string(), match.h, &match.error);
        }
        std::ranges::sort(history_, std::greater<>{}, &HistoryEntry::stem);
    }
    // [U-777] A replay without a final score still has a map and a timestamp.
    // Parse the filename only. Do not load replay commands to browse history.
    const float width = std::min(1240.f, W - 44), x = (W - width) / 2;
    const bool compact = width < 820 || H < 520;
    const float top = compact ? 97 : 122, bottom = H - (compact ? 60 : 78);
    const float row = compact ? 63 : 76;
    const float tw = std::min(152.f, width * .19f);
    static int filter = 0;
    static std::string query;
    display_text(ren_, x, compact ? 8 : 17, tr("Match history"), width * .5f, kPaper, compact ? 26 : 34);
    const float search_w = std::min(width * .36f, 356.f);
    const float search_x = x + width - search_w;
    const auto old_query = query;
    const int old_filter = filter;
    text_field(ren_, ui_, 672, search_x, compact ? 18 : 28, search_w - 70, query, tr("Search"));
    if (button(ren_, ui_, x + width - 64, compact ? 18 : 28, 64, 28, tr("Clear"), false, !query.empty())) query.clear();
    if (query != old_query) replays_scroll_ = 0;
    const auto needle = fold(query);
    const std::string labels[] = {tr("All matches"), tr("Replays"), tr("Results")};
    for (int i = 0; i < 3; ++i)
        if (chrome::tab(ren_, ui_, x + i * (tw + 6), top - 42, tw, 32, labels[i], filter == i)) {
            filter = i;
            replays_scroll_ = 0;
            ui_.focus = -1;
        }
    auto map_name = [](const HistoryEntry& entry, const chrome::Recording& stamp) {
        const auto& id = entry.record && !entry.h.map_id.empty() ? entry.h.map_id : stamp.map;
        const int map = map_index(id);
        if (map >= 0) return std::string(tr(maps()[std::size_t(map)].name));
        return id;
    };
    const bool reindex = !needle.empty() && (terms.size() != history_.size() || language != loc::current());
    if (reindex) {
        language = loc::current();
        terms.clear();
        for (const auto& entry : history_) {
            const chrome::Recording stamp(entry.stem);
            auto words = std::format("{} {} {} {} {} {}", entry.stem, stamp.date, stamp.time, map_name(entry, stamp), entry.h.server, entry.h.version);
            if (entry.record) {
                for (const auto& name : entry.h.names) words += " " + name;
                for (const auto& r : entry.h.rows)
                    if (r.champ >= 0 && std::size_t(r.champ) < champions().size()) words += " " + tr(champions()[std::size_t(r.champ)].name);
            }
            terms.push_back(fold(words));
        }
    }
    // [U-778] Keep only indices. Files and language can change between visits.
    static std::vector<std::size_t> shown;
    if (reload || reindex || old_query != query || old_filter != filter) {
        shown.clear();
        for (std::size_t i = 0; i < history_.size(); ++i) {
            const auto& entry = history_[i];
            if ((filter == 1 && !entry.replay) || (filter == 2 && !entry.record)) continue;
            if (!needle.empty() && !terms[i].contains(needle)) continue;
            shown.push_back(i);
        }
    }
    const auto count = trf("{} of {} matches", shown.size(), history_.size());
    const float count_w = std::min(width * .32f, text_w(count, 1.14f));
    text_fit(ren_, x + width - count_w, top - 31, count, count_w, kSoftText, 1.14f);
    chrome::rule(ren_, x + 3 * (tw + 6) + 10, top - 25, width - count_w - 3 * (tw + 6) - 36);
    if (shown.empty()) {
        const auto message = history_.empty() ? tr("No matches yet: play a match first.") : tr("No matches");
        text_fit(ren_, x, top + 18, message, width, kSoftText, 1.45f);
    }
    const HistoryEntry* replay = nullptr;
    const HistoryEntry* details = nullptr;
    std::string hover_note;
    res_.load_budget(3);
    list_rows(ren_, ui_, x, top, width, bottom - top, row, int(shown.size()), replays_scroll_, [&](int index, float y) {
        const auto& e = history_[shown[std::size_t(index)]];
        const auto& m = e.h;
        const chrome::Recording stamp(e.stem);
        const auto map = map_name(e, stamp);
        const float height = row - 6, cy = y + height / 2, rw = width - 8;
        const float date_w = compact ? 96 : 128;
        const float bw = std::min(compact ? 86.f : 124.f, width * .145f);
        const float action_x = x + rw - bw * 2 - 20;
        const float map_x = x + date_w + 26;
        const float available = action_x - map_x - 8;
        const bool hot = hover(ui_, x, y, rw, height);
        fill_rect(ren_, x, y, rw, height, hot ? chrome::raised : index % 2 ? chrome::indigo : chrome::panel);
        stamp.draw(ren_, x + 14, cy, date_w);
        const auto mine = e.record ? std::ranges::find(m.names, set_.name) : m.names.end();
        const auto i = std::size_t(mine - m.names.begin());
        const auto* player = e.record && i < m.rows.size() ? &m.rows[i] : nullptr;
        const auto result = !e.record ? (e.replay ? tr("Recording") : tr("Unavailable")) : m.winner == 255 ? tr("not finished") :
            player ? (player->team == m.winner ? tr("Victory") : tr("Defeat")) :
            trf("{} wins", team_display_name(m.winner));
        const auto tone = !e.record || !player || m.winner == 255 ? kGoldText : player->team == m.winner ? kSelection : chrome::vermilion;
        fill_rect(ren_, x, y + 6, 3, height - 12, tone);
        const float map_w = available * .53f, player_x = map_x + map_w + 8;
        text_fit(ren_, map_x, cy - 18, map, map_w - 6, kPaper, compact ? 1.15f : 1.48f);
        std::string sub;
        if (e.record) {
            sub = std::format("{}   ·   {}:{:02}   ·   {}", tr(kGameModeNames[std::min<int>(m.mode, 2)]), m.ms / 60'000, m.ms / 1000 % 60,
                              m.practice ? tr("practice") : m.server);
        } else if (!e.error.empty()) sub = tr(e.error);
        else if (const auto it = sizes.find(e.stem); it != sizes.end())
            sub = chrome::Recording::size_label(it->second);
        text_fit(ren_, map_x, cy + 6, sub, map_w - 6, kSoftText, 1.05f);
        float px = player_x;
        std::string note;
        if (player) {
            if (player->champ >= 0 && std::size_t(player->champ) < champions().size()) {
                if (!compact) {
                    const SDL_FRect dst{px, cy - 21, 42, 42};
                    if (auto* tex = res_.champion_icon(player->champ, "")) SDL_RenderTexture(ren_, tex, nullptr, &dst);
                    else view_->draw_icon(player->champ, px, cy - 21, 42, false);
                    px += 52;
                }
                note = tr(champions()[std::size_t(player->champ)].name);
            }
            note = std::format("{}   {} / {} / {}", note, player->kills, player->deaths, player->assists);
        } else if (e.record) note = m.version;
        text_fit(ren_, px, cy - (note.empty() ? 6 : 17), result, action_x - px - 8, tone, 1.22f);
        if (!note.empty()) text_fit(ren_, px, cy + 6, note, action_x - px - 8, kSoftText, 1.06f);
        if (hot && ui_.my >= top && ui_.my < bottom && e.record) hover_note = m.version;
        if (e.replay && button(ren_, ui_, action_x + bw + 6, cy - 17, bw, 34, tr("Replay"))) replay = &e;
        if (e.record && button(ren_, ui_, e.replay ? action_x : action_x + bw + 6, cy - 17, bw, 34, tr("Details"))) details = &e;
    });
    res_.load_budget(-1);
    const auto footer = !status_.empty() ? status_ : hover_note.empty() ? tr("Search by map, date, player or champion.") : trf("Game version: {}", hover_note);
    text_fit(ren_, x + 194, H - 40, footer, width - 194, status_.empty() ? kSoftText : chrome::vermilion, 1.16f);
    static bool test_opened = false;  // [U-755] (a test: EM_HISTORY_DETAILS=<n> opens the details of the n-th record, newest first, once)
    if (const char* n = SDL_getenv("EM_HISTORY_DETAILS"); n && !test_opened && !details && std::atoi(n) >= 0 && std::size_t(std::atoi(n)) < history_.size())
        test_opened = true, details = &history_[std::size_t(std::atoi(n))];
    if (replay) start_replay((std::filesystem::path("replays") / (replay->stem + ".emr")).string());
    else if (details && details->record) show_history_details(*details);
    if (button(ren_, ui_, x, H - 52, 174, 36, tr("Back"))) go(Screen::Menu);
}

// [U-587] the post-game screen for a match of the history: its record goes where the post-game screen reads (nothing is connected now)
void App::show_history_details(const HistoryEntry& e) {
    const net::MatchHistory& m = e.h;
    net_.final_stats = m.rows;
    net_.timeline = m.timeline;
    net_.roster.clear();
    net_.my_unit = 0;
    for (std::size_t i = 0; i < m.rows.size(); ++i) {
        const net::FinalRow& r = m.rows[i];
        net_.roster[r.unit] = RosterEntry{r.unit, r.team, r.champ, r.q, r.f, r.g, m.names[i]};
        if (m.names[i] == set_.name && !net_.my_unit) net_.my_unit = r.unit, net_.my_team = r.team;
    }
    net_.spectator = net_.my_unit == 0;  // (not in it: "X wins" instead of victory / defeat)
    net_.winner = m.winner;
    history_view_ = true;
    go(Screen::PostGame);
}

namespace {
// [U-397][U-640] Both tabs use the same flow layout. Keep the table cells
// separate until we have the translated widths of every row in the table.
struct RuleRow {
    std::vector<std::string> cells;
    Rgba colour{225, 225, 235};
    std::uint32_t sample = 0;
    bool heading = false;
};

std::vector<RuleRow> rule_rows(int tab) {
    std::vector<RuleRow> rows;
    const auto head = [&](const std::string& s) { rows.push_back({{s}, {255, 210, 120}, 0, true}); };
    if (league_combat()) {
        // This profile has no elemental combinations. Use the same rule sources as the lobby.
        if (tab == 0) {
            head(tr("All stats"));
            for (std::size_t i = 0; i < std::size_t(StatKey::Count); ++i) {
                const auto stat = StatKey(i);
                if (!allows(stat)) continue;
                std::string name(kStatKeyNames[i]);
                std::ranges::replace(name, '_', ' ');
                rows.push_back({{stat_icon(stat) + " " + tr(combat_stat_name(stat, name))}});
            }
        } else {
            head(tr("Active values"));
            for (const auto& r : pipeline_trace()) {
                if (!match_key_visible(r.key) || r.key == "hud.stats" || r.key == "tooltip.stats" || r.key == "talents") continue;
                rows.push_back({{r.key, r.value, tr(kLevelTitles[std::size_t(r.level)])}});
            }
        }
        return rows;
    }
    if (tab == 0) {
        const auto line = [&](const std::string& s, Rgba c = {225, 225, 235}) { rows.push_back({{s}, c}); };
        const auto cells = [&](std::vector<std::string> values, Rgba c, std::uint32_t sample = 0) {
            rows.push_back({std::move(values), c, sample});
        };
        head(tr("When do skills meet?"));
        line(tr("Touch: a moving skill (a bolt, a wave, a tornado) passes through another skill's area."));
        line(trf("Same target: two skills hit the same champion or monster within {} s.", kMixWindowMs / 1000));
        line(trf("Every pair meets once. Skills that joined are one combination: up to {} abilities count.", kMixMax));
        head(tr("Who meets decides the rules"));
        line(tr("Own skills: only Avatars and Dark Avatars combine their own skills; without own rules they work like an ally's."));
        line(tr("An own skill with an ally's: the table below. Every skill still deals its own damage, nothing disappears."));
        line(tr("Against an enemy: the skills clash (the table at the end)."));
        head(tr("The four levels (damage of every joined skill)"));
        cells({tr("Level"), tr("Per ability"), tr("2 abilities"), tr("3 abilities"), tr("What happens")}, {170, 200, 255});
        for (int lv = 0; lv < 4; ++lv)
            cells({tr(kMixLevelNames[std::size_t(lv)]), trf("+{}%", kMixLevelPct[std::size_t(lv)]), trf("+{}%", mix_pct(MixLevel(lv), 2)),
                   trf("+{}%", mix_pct(MixLevel(lv), 3)), tr(lv == 0 ? "only the effect of the pair spreads" : "the effect of the pair + more damage")},
                  {225, 225, 235});
        head(tr("Own and ally skills that meet (the first row that fits)"));
        cells({tr("Skills"), tr("Name"), tr("Level"), tr("2 abilities"), tr("What spreads")}, {170, 200, 255});
        for (const MixRule& r : kMixRules)
            cells({mix_part_text(r.parts[0]) + " + " + mix_part_text(r.parts[1]), tr(r.name), tr(kMixLevelNames[std::size_t(r.level)]),
                   trf("+{}%", mix_pct(r.level, 2)), tr(kMixFx[std::size_t(r.fx)].says)},
                  {225, 225, 235}, kMixFx[std::size_t(r.fx)].colour);
        head(tr("Champions' own combined abilities (they come before the table)"));
        for (const ChampionDef& c : champions())
            for (const ChampionDef::Combo& k : c.combos) {
                if (!k.meets()) continue;
                std::string parts;
                for (const MixPart& p : k.meet.parts)
                    if (p.by != MixBy::None) parts += (parts.empty() ? "" : " + ") + mix_part_text(p);
                const SkillDef* out = k.skill.kind != SkillKind::None ? &k.skill : nullptr;
                cells({tr(c.name) + ": " + parts, mix_rule_name(k.meet, out),
                       tr(k.meet.who == kMixOwn ? "own" : k.meet.who == kMixAlly ? "ally" : "own / ally") + ", " + tr(kMixLevelNames[std::size_t(k.meet.level)]),
                       out ? tr(k.meet.outcome == 1 ? "its own skill replaces them" : "its own skill appears") : tr("its level")},
                      {150, 230, 255});
            }
        head(tr("Against an enemy: the clash"));
        line(tr("Strength = damage x edge. The stronger goes on with (1 - weaker / stronger) of its damage and size; the weaker is gone; equal: both gone."));
        cells({tr("Skills"), tr("Strength edge"), tr("What happens")}, {170, 200, 255});
        for (const ClashRule& r : kClashRules)
            cells({mix_part_text(r.a) + " " + tr("against") + " " + mix_part_text(r.b), trf("{}% / {}%", r.edge_a, r.edge_b), tr(r.says)},
                  {225, 225, 235});
        line(tr("Every other pair passes each other; a skill without an element never clashes."), {190, 190, 200});
    } else {
        const auto all = interaction_lines();
        const auto from = std::ranges::find_if(all, [](const auto& s) { return s.starts_with("## Skills against walls"); });
        for (auto it = from; it != all.end(); ++it) {
            if (it->starts_with("## ")) head(tr_rule(it->substr(3)));
            else rows.push_back({tr_rule_cells(*it)});
        }
    }
    return rows;
}

// [U-784] Leave short columns at their natural width and share the remaining
// space between longer ones. Measure once on reflow, never truncate a cell.
struct RulePage {
    struct Run {
        float x, y, scale;
        std::string value;
        Rgba colour;
        std::uint32_t sample;
    };
    std::vector<Run> runs;
    float height = 0;

    void layout(const std::vector<RuleRow>& rows, float width) {
        runs.clear();
        height = 0;
        constexpr float gap = 16;
        for (std::size_t i = 0; i < rows.size();) {
            const auto count = rows[i].cells.size();
            std::size_t end = i + 1;
            while (count > 1 && end < rows.size() && rows[end].cells.size() == count) ++end;
            std::vector<float> widths(count);
            for (std::size_t j = i; j < end; ++j)
                for (std::size_t c = 0; c < count; ++c) widths[c] = std::max(widths[c], text_w(rows[j].cells[c]));
            const bool stacked = count > 1 && width < count * 76;
            float left = stacked ? width : width - gap * (count - 1);
            auto sorted = widths;
            std::ranges::sort(sorted);
            float cap = width;
            for (std::size_t c = 0; !stacked && c < count; ++c) {
                cap = left / (count - c);
                if (sorted[c] >= cap) break;
                left -= sorted[c];
            }
            for (; i < end; ++i) {
                const auto& row = rows[i];
                if (row.heading) height += 9;
                float x = row.heading ? 20 : 36, next = height;
                for (std::size_t c = 0; c < count; ++c) {
                    const float room = stacked || count == 1 ? width : std::min(cap, widths[c]);
                    float y = stacked ? next : height;
                    for (auto& part : wrap_lines(row.cells[c], row.heading ? room / 1.3f : room)) {
                        const float scale = row.heading && text_w(part, 1.2f) <= room ? 1.2f : 1.f;
                        runs.push_back({x, y, scale, std::move(part), row.colour, c == 0 && y == height ? row.sample : 0});
                        y += row.heading ? 22 : 18;
                    }
                    next = std::max(next, y);
                    if (!stacked) x += room + gap;
                }
                height = next + (stacked ? 9 : count > 1 ? 3 : 0);
            }
        }
        height += 16;
    }
};
}  // namespace

void App::interactions() {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float W = float(w), H = float(h);
    const bool narrow = W < 660;
    const float tab_x = narrow ? 20 : std::min(330.f, W - 420), tab_y = narrow ? 46 : 16;
    const float tab_w = std::min(240.f, (W - tab_x - 30) / 2);
    display_text(ren_, 20, 12, tr("Game rules"), narrow ? W - 40 : tab_x - 32, kPaper, 28);
    for (int t = 0; t < 2; ++t)
        if (chrome::tab(ren_, ui_, tab_x + (tab_w + 10) * t, tab_y, tab_w, 30, tr(league_combat() ? (t == 0 ? "All stats" : "Active values") :
                           (t == 0 ? "Combined abilities" : "Every rule")), interactions_tab_ == t))
            interactions_tab_ = t, interactions_scroll_ = 0;
    const auto& hint = tr(!league_combat() && interactions_tab_ == 0 ? "How skills combine and clash, straight from the game's tables. Mouse wheel = scroll."
                                                : "Every rule of the systems, straight from the game's tables. Mouse wheel = scroll.");
    float top = tab_y + 36;
    for (const auto& part : wrap_lines(hint, W - 40)) {
        text(ren_, 20, top, part, {170, 170, 190});
        top += 18;
    }
    top += 10;
    const float view = std::max(1.f, H - 64 - top);
    static RulePage page;
    static int prior_width = 0, prior_tab = -1;
    static std::string language;
    static unsigned generation = 0;
    static std::size_t roster = 0;
    if (prior_width != w || prior_tab != interactions_tab_ || language != loc::current() || generation != rules_gen() || roster != champions().size()) {
        prior_width = w, prior_tab = interactions_tab_, language = loc::current(), generation = rules_gen(), roster = champions().size();
        page.layout(rule_rows(prior_tab), std::max(1.f, W - 68));
    }
    const float limit = std::max(0.f, page.height - view);
    interactions_scroll_ = std::clamp(interactions_scroll_ - ui_.wheel * 60, 0.f, limit);
    chrome::sheet(ren_, 10, top - 6, W - 20, view + 12, with_alpha(chrome::ink, 240));
    const SDL_Rect clip{10, int(top), w - 20, int(view)};
    SDL_SetRenderClipRect(ren_, &clip);
    for (const auto& run : page.runs) {
        const float y = top + run.y - interactions_scroll_;
        if (y + 22 < top || y >= top + view) continue;
        if (run.sample) {
            fill_rect(ren_, 22, y + 3, 10, 10, hex(run.sample));
            rect(ren_, 21, y + 2, 12, 12, {20, 16, 24, 255});
        }
        text(ren_, run.x, y, run.value, run.colour, run.scale);
    }
    chrome::scroll_mark(ren_, W - 19, top, view, interactions_scroll_, limit);
    SDL_SetRenderClipRect(ren_, nullptr);
    if (button(ren_, ui_, 20, H - 52, 200, 36, tr("Back"))) go(Screen::Menu);
}
}  // namespace em
