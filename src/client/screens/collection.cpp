// [U-178][U-187][U-210][U-220] Collection: items + own builds, loadout setups, champion wiki, own champions.
#include <algorithm>
#include <filesystem>
#include <format>
#include <utility>

#include "client/app.hpp"
#include "game/match/maps.hpp"
#include "game/reference/interactions.hpp"
#include "client/custom_champions.hpp"
#include "client/item_browser.hpp"
#include "client/locale.hpp"
#include "client/tool_shell.hpp"
#include "client/skill_text.hpp"

namespace em {

using namespace gfx;

// ---------------------------------------------------------------- items and own builds [U-220]
void App::items_screen() {
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(ren_, &w, &h);
    const float W = float(w), H = float(h);
    text(ren_, 20, 14, tr("Items and builds"), {255, 200, 120}, 3);
    Build* b = build_selected_ >= 0 && build_selected_ < int(set_.builds.size()) ? &set_.builds[std::size_t(build_selected_)] : nullptr;
    const int added = shop_.draw(ren_, ui_, 20, 56, W - 380, H - 120, b ? tr("Add to the build") : "", [&](int) {
        return b && std::ranges::find(b->items, std::int16_t(-1)) != b->items.end();
    });
    if (b && added >= 0)
        if (auto it = std::ranges::find(b->items, std::int16_t(-1)); it != b->items.end()) *it = std::int16_t(added), set_.save();
    // builds list
    const float bx = W - 350;
    text(ren_, bx, 60, tr("My builds"), {255, 220, 140}, 2);
    float y = 90;
    for (int i = 0; i < int(set_.builds.size()); ++i, y += 30)
        if (button(ren_, ui_, bx, y, 330, 26, set_.builds[std::size_t(i)].name, build_selected_ == i)) build_selected_ = i;
    if (button(ren_, ui_, bx, y, 160, 26, tr("New build"))) {
        set_.builds.push_back({std::format("{} {}", tr("Build"), set_.builds.size() + 1), "", {}});
        set_.builds.back().items.fill(-1);
        build_selected_ = int(set_.builds.size()) - 1;
        set_.save();
    }
    y += 40;
    if (b) {
        if (text_field(ren_, ui_, 80, bx, y + 12, 330, b->name, tr("Name"))) set_.save();
        y += 52;
        // champion of the build ("" = any)
        text(ren_, bx, y, std::format("{}: {}", tr("Champion"), b->champ.empty() ? tr("any") : b->champ), {200, 200, 210});
        y += 16;
        for (int c = 0; c < int(champions().size()); ++c) {
            if (button(ren_, ui_, bx + float(c % 2) * 166, y + float(c / 2) * 24, 160, 22, tr(champions()[std::size_t(c)].name),
                       b->champ == champions()[std::size_t(c)].name))
                b->champ = b->champ == champions()[std::size_t(c)].name ? "" : std::string(champions()[std::size_t(c)].name), set_.save();
        }
        y += float((champions().size() + 1) / 2) * 24 + 10;
        int total = 0;
        for (int i = 0; i < 8; ++i) {
            const float ix = bx + float(i % 4) * 82, iy = y + float(i / 4) * 64;
            fill_rect(ren_, ix, iy, 56, 56, {30, 30, 40, 255});
            if (b->items[std::size_t(i)] >= 0) {
                draw_item_icon(ren_, b->items[std::size_t(i)], ix, iy, 56);
                total += kItems[std::size_t(b->items[std::size_t(i)])].cost;
                if (hover(ui_, ix, iy, 56, 56) && ui_.rclicked) b->items[std::size_t(i)] = -1, ui_.rclicked = false, set_.save();
            }
        }
        y += 132;
        text(ren_, bx, y, std::format("{}: {}   ({})", tr("Total"), total, tr("right click removes")), {255, 215, 80});
        y += 22;
        if (button(ren_, ui_, bx, y, 160, 26, tr("Delete build"))) {
            set_.builds.erase(set_.builds.begin() + build_selected_);
            build_selected_ = -1;
            set_.save();
        }
    }
    if (button(ren_, ui_, 20, H - 52, 200, 36, tr("Back"))) go(Screen::Menu);
}

// ---------------------------------------------------------------- loadout setups [U-178]
void App::setups_screen() {
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(ren_, &w, &h);
    const float H = float(h);
    text(ren_, 20, 14, tr("Setups — runes, masteries, keystone, build, levelling"), {255, 200, 120}, 2.5f);
    float y = 60;
    for (int i = 0; i < int(set_.setups.size()); ++i, y += 30)
        if (button(ren_, ui_, 20, y, 300, 26, set_.setups[std::size_t(i)].name, setup_selected_ == i)) setup_selected_ = i;
    // [U-432] which champions this setup is for (it is then picked first for them in champion select)
    if (setup_selected_ >= 0 && setup_selected_ < int(set_.setups.size())) {
        SavedSetup& s = set_.setups[std::size_t(setup_selected_)];
        float cy = y + 40;
        text(ren_, 20, cy, tr("For these champions (click = tie / untie):"), {255, 220, 140});
        cy += 18;
        text_field(ren_, ui_, 82, 20, cy + 10, 300, setup_champ_search_, tr("Search a champion"));
        cy += 34;
        for (const auto& nm : s.champs) {  // tied ones first
            if (cy > H - 70) break;
            if (button(ren_, ui_, 20, cy, 300, 22, std::format("✓ {}", nm), true)) {
                std::erase(s.champs, nm);
                set_.save();
                break;
            }
            cy += 24;
        }
        if (!setup_champ_search_.empty()) {
            std::string q = setup_champ_search_;
            q = fold(q);
            int shown = 0;
            for (const ChampionDef& c : champions()) {
                const std::string n = fold(c.name), np = fold(tr(c.name));
                if ((n.find(q) == std::string::npos && np.find(q) == std::string::npos) || std::ranges::find(s.champs, std::string(c.name)) != s.champs.end()) continue;
                if (cy > H - 70 || ++shown > 6) break;
                if (button(ren_, ui_, 20, cy, 300, 22, std::string(c.name))) s.champs.push_back(std::string(c.name)), set_.save();
                cy += 24;
            }
        }
    }
    if (button(ren_, ui_, 20, y, 300, 26, tr("New setup"))) {
        set_.setups.push_back({std::format("{} {}", tr("Setup"), set_.setups.size() + 1), {}});
        setup_selected_ = int(set_.setups.size()) - 1;
        set_.save();
    }
    if (setup_selected_ >= 0 && setup_selected_ < int(set_.setups.size())) {
        SavedSetup& s = set_.setups[std::size_t(setup_selected_)];
        if (text_field(ren_, ui_, 81, 360, 72, 340, s.name, tr("Name"))) set_.save();
        setup_editor(360, 110, float(w) - 380, H - 110 - 70, s);  // [U-318][U-319][U-323][U-324]
        if (button(ren_, ui_, 360, H - 52, 200, 30, tr("Delete setup"))) {
            set_.setups.erase(set_.setups.begin() + setup_selected_);
            setup_selected_ = 0;
            set_.save();
        }
    }
    if (button(ren_, ui_, 20, H - 52, 200, 36, tr("Back"))) go(Screen::Menu);
}

// ---------------------------------------------------------------- champion wiki [U-187]
void App::champion_info() {
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(ren_, &w, &h);
    const float W = float(w), H = float(h);
    text(ren_, 20, 14, tr("Champions — every number"), {255, 200, 120}, 2.5f);
    {  // [U-424] the champion list scrolls (mouse wheel) inside its column and never covers the Back button
        const float top = 56, bottom = H - 64, row = 30;
        const bool over = ui_.mx < 230 && ui_.my > top && ui_.my < bottom;
        if (over) info_scroll_ = info_scroll_ - ui_.wheel * 60;
        info_scroll_ = std::clamp(info_scroll_, 0.f, std::max(0.f, float(champions().size()) * row - (bottom - top)));
        const SDL_Rect clip{0, int(top), 230, int(bottom - top)};
        SDL_SetRenderClipRect(ren_, &clip);
        for (int c = 0; c < int(champions().size()); ++c) {
            const float by = top + float(c) * row - info_scroll_;
            if (by < top - row || by > bottom) continue;
            const bool inside = ui_.my >= top && ui_.my <= bottom;  // a click outside the clipped list is not for it
            if (button(ren_, ui_, 20, by, 200, 26, tr(champions()[std::size_t(c)].name), info_champ_ == c) && inside) info_champ_ = c, info_text_scroll_ = 0;
        }
        SDL_SetRenderClipRect(ren_, nullptr);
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
    const float col2 = W / 2 + 40;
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
    view_->draw_icon(info_champ_, 240, 56 - sc, 72, false);
    text(ren_, 324, 60 - sc, fit_text(std::format("{} — {} · {}", tr(c.name), tr(role_name(c.role)), tr(element_name(c.element))), col2 - 334, 2), hex(c.colour), 2);
    float y = 92 - sc;
    for (const std::string& l : champion_lines(c))
        for (const std::string& part : wrap_lines(l, col2 - 324 - 14)) text(ren_, 324, y, part, {225, 225, 235}), y += 13;
    y = std::max(y, 140.f - sc) + 10;
    float y2 = 60 - sc;
    auto block = [&](float x, float& yy, const SkillDef& s, std::string_view key) {
        bool first = true;
        const float wmax = x < col2 ? col2 - x - 14 : W - x - 10;
        for (const std::string& l : skill_lines(s)) {
            bool head = true;
            for (const std::string& part : wrap_lines(first ? std::format("[{}] {}", key, l) : "    " + l, wmax)) {
                text(ren_, x, yy, head ? part : "      " + part, first ? Rgba{255, 230, 150} : Rgba{215, 215, 225});
                yy += 13;
                head = false;
            }
            first = false;
        }
        yy += 6;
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
        if (out && !out->desc.empty()) text(ren_, 240, y, fit_text("    " + tr(out->desc), col2 - 260), {200, 215, 225}), y += 13;
    }
    y += 6;
    {  // [U-743] the model: a drag turns it to any side and up / down within limits, the wheel zooms, the numbers glide to a side
        const SDL_Rect box{int(mx0), int(my0), int(mw), int(mh)};
        SDL_SetRenderClipRect(ren_, &box);
        fill_rect(ren_, mx0, my0, mw, mh, {24, 28, 36, 255});
        info_orbit_.input(ui_, on_model && ui_.my < my0 + mh - 36);
        const double was = std::exchange(info_orbit_t_, now_s_);
        info_orbit_.step(was > 0 ? now_s_ - was : 0.0);
        const float turn = 1.5707963f - info_orbit_.yaw;  // (facing the camera = 0: r3d::yaw_to)
        view_->draw_lobby_model(info_champ_, "", mx0 + mw / 2, my0 + mh - 52, mh / 3.2f * info_orbit_.zoom, mw - 16, now_s_, 255, {}, 0, turn, info_orbit_.pitch);
        text_fit(ren_, mx0 + 8, my0 + 8, tr("Drag = turn it, up / down = the angle, wheel = zoom"), mw - 16, {150, 150, 170});
        const float by = my0 + mh - 32;
        text(ren_, mx0 + 8, by + 8, tr("Direction"), {230, 230, 235});
        for (int i = 0; i < 8; ++i)
            if (button(ren_, ui_, mx0 + 90 + float(i) * 34, by, 30, 26, std::to_string(i), info_orbit_.nearest(8) == i)) info_orbit_.preset(float(i) * 0.78539816f, info_orbit_.pitch_goal);
        const bool above = info_orbit_.pitch_goal > 1.4f;
        if (button(ren_, ui_, mx0 + 90 + 8 * 34 + 8, by, 120, 26, above ? tr("From above") : tr("From the front"), above))
            info_orbit_.preset(info_orbit_.yaw_goal, above ? 0.2f : 1.5f);
        rect(ren_, mx0, my0, mw, mh, {90, 90, 110, 255});
        const SDL_Rect below{int(col2 - 4), int(my0 + mh + 4), int(W - col2 + 4), int(std::max(0.f, H - my0 - mh - 4))};  // (the column's text: under it)
        SDL_SetRenderClipRect(ren_, &below);
        y2 += mh + 12;
    }
    // [U-325] a non-bender has tabs per element: the magic stance it can get from the planetary alignment (60:00)
    const bool tabs = c.element == Element::None && !c.avatar;
    if (!tabs) info_tab_ = 0;
    if (tabs) {  // ([U-743] under the model)
        const char* kTab[] = {"Kit", "Water", "Earth", "Fire", "Air"};
        for (int t = 0; t < 5; ++t)
            if (button(ren_, ui_, col2 + float(t) * 84, y2, 80, 22, tr(kTab[t]), info_tab_ == t)) info_tab_ = t;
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
    text(ren_, col2, y2, tr("Q options of this element:"), {255, 220, 140});
    y2 += 15;
    for (int q = 0; q < int(q_options().size()); ++q)
        if (q_allowed(info_champ_, q)) block(col2, y2, q_options()[std::size_t(q)], "Q");
    {
        text(ren_, col2, y2, tr("Special skills (F / G) of this element:"), {255, 220, 140});
        y2 += 15;
        for (int s = 0; s < int(specials().size()); ++s)
            if (special_allowed(s, c))
                for (const std::string& part : wrap_lines(std::format("{} — {}", tr(specials()[std::size_t(s)].name), tr(specials()[std::size_t(s)].desc)), W - col2 - 10))
                    text(ren_, col2, y2, part, {200, 200, 215}), y2 += 13;
    }
    }
    info_text_max_ = std::max(0.f, std::max(y, y2) + sc - H + 24);
    info_text_scroll_ = std::min(info_text_scroll_, info_text_max_);
    SDL_SetRenderClipRect(ren_, nullptr);
    if (button(ren_, ui_, 20, H - 52, 200, 36, tr("Back"))) go(Screen::Menu);
}

// ---------------------------------------------------------------- own champions [U-210]
void App::custom_champions() {
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(ren_, &w, &h);
    const float H = float(h);
    text(ren_, 20, 14, tr("Own champions"), {255, 200, 120}, 3);
    text(ren_, 20, 52, tr("Files in custom_champions/*.champ. Picked ones join the practice roster; with ANY error a file is ignored."), {170, 170, 190});
    float y = 80;
    // [U-353] the files are read once a second (not every frame); a change applies AT ONCE (no restart)
    if (now_s_ - custom_scan_t_ > 1.0) custom_scan_ = scan_custom_champions(), custom_scan_t_ = now_s_;
    // never while a server of this game runs (it shares the roster) or while I am connected to one (champion numbers)
    // locked only while I am really IN a server's lobby / match (after leaving or being refused it is free again) [U-425]
    const bool can_change = !server_ && net_.state != NetClient::State::Lobby && net_.state != NetClient::State::Match &&
                            net_.state != NetClient::State::Connecting;
    for (const CustomChampionFile& f : custom_scan_) {
        const bool on = std::ranges::find(set_.custom_champions, f.file) != set_.custom_champions.end();
        if (button(ren_, ui_, 20, y, 300, 26, std::format("{}  {}", f.ok ? "" : "[!]", f.file), on, f.ok && can_change)) {
            if (on) std::erase(set_.custom_champions, f.file);
            else set_.custom_champions.push_back(f.file);
            set_.save();
            reset_custom_champions();
            load_custom_champions(set_.custom_champions);
        }
        if (f.ok && on && !f.refused.empty())  // [roster16] valid, but it did not join the roster: why
            text(ren_, 330, y + 8, trf("{} — not in the roster: {}", f.name, f.refused), {255, 180, 110});
        else text(ren_, 330, y + 8, f.ok ? std::format("{} — {}", f.name, tr("valid")) : f.error, f.ok ? Rgba{140, 230, 140} : Rgba{255, 120, 120});
        y += 30;
    }
    if (y == 80) text(ren_, 20, y, tr("No files yet. Make one with the champion maker, or write a .champ file (docs/champion-file.md)."), {200, 200, 210});  // [U-769]
    if (!can_change) text(ren_, 20, H - 90, tr("Stop the running server to change own champions."), {255, 180, 120});
    if (button(ren_, ui_, 230, H - 52, 240, 36, tr("Champion maker"))) open_maker_ = 1;  // [U-510][U-529]
    if (button(ren_, ui_, 20, H - 52, 200, 36, tr("Back"))) go(Screen::Menu);
}

}  // namespace em

namespace em {
// [X-19][U-587] the match history: every match on this computer, newest first — from this game, from servers (they send their files
// after a match) and from other game versions. Each one: its replay, and the details like the post-game screen.
void App::replays_screen() {
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(ren_, &w, &h);
    const float W = float(w), H = float(h);
    if (!history_loaded_) {  // read once when the screen opens (the records are small, but not every frame)
        history_loaded_ = true;
        history_.clear();
        std::error_code ec;
        for (const auto& e : std::filesystem::directory_iterator("replays", ec)) {
            const std::string ext = e.path().extension().string(), stem = e.path().stem().string();
            if (ext != ".emr" && ext != ".emh") continue;
            auto it = std::ranges::find(history_, stem, &HistoryEntry::stem);
            if (it == history_.end()) history_.emplace_back().stem = stem, it = history_.end() - 1;
            if (ext == ".emr") it->replay = true;
            else it->record = net::read_match_history(e.path().string(), it->h, &it->error);
        }
        std::ranges::sort(history_, std::greater<>{}, &HistoryEntry::stem);
    }
    text(ren_, 20, 14, tr("Match history"), {255, 200, 120}, 3);
    text(ren_, 20, 52, fit_text(tr("Every match on this computer and on the servers you played on. A replay plays only on the same build of the game."), W - 40), {170, 170, 190});
    const float top = 84, bottom = H - 64, row = 44;
    // [U-592] not past the last match (the wheel scrolled the list away into an empty screen)
    replays_scroll_ = std::clamp(replays_scroll_ - ui_.wheel * 40, 0.f, std::max(0.f, float(history_.size()) * row - (bottom - top)));
    const SDL_Rect clip{0, int(top), w, int(bottom - top)};
    SDL_SetRenderClipRect(ren_, &clip);
    float y = top - replays_scroll_;
    const HistoryEntry* replay = nullptr;
    const HistoryEntry* details = nullptr;
    const bool in_list = hover(ui_, 0, top, W, bottom - top);
    for (const HistoryEntry& e : history_) {
        if (y > top - row && y < bottom) {
            const float rw = std::min(W - 40, 1200.f);
            fill_rect(ren_, 20, y, rw, row - 4, {24, 26, 38, 255});
            // <date>-<time>_<map>: 20261109-222302 → 2026-11-09 22:23
            const std::string& s = e.stem;
            const std::string when = s.size() >= 13 ? std::format("{}-{}-{} {}:{}", s.substr(0, 4), s.substr(4, 2), s.substr(6, 2), s.substr(9, 2), s.substr(11, 2)) : s;
            std::string what, mine;
            Rgba mine_col{200, 200, 210};
            if (e.record) {
                const net::MatchHistory& m = e.h;
                const int mi = map_index(m.map_id);
                what = std::format("{} · {} · {} · {}:{:02} · {}", mi >= 0 ? std::string(maps()[std::size_t(mi)].name) : m.map_id, tr(kGameModeNames[std::min<int>(m.mode, 2)]), m.version,
                                   m.ms / 60'000, m.ms / 1000 % 60, m.practice ? tr("practice") : m.server);
                for (std::size_t i = 0; i < m.rows.size(); ++i)
                    if (m.names[i] == set_.name) {
                        const net::FinalRow& r = m.rows[i];
                        const bool won = r.team == m.winner;
                        mine = std::format("{}  {}  {} / {} / {}", won ? tr("Victory") : tr("Defeat"),
                                           r.champ >= 0 && r.champ < int(champions().size()) ? tr(champions()[std::size_t(r.champ)].name) : "?", r.kills, r.deaths, r.assists);
                        mine_col = won ? Rgba{120, 230, 130} : Rgba{255, 120, 110};
                    }
                if (mine.empty()) mine = m.winner == 0 ? tr("Fire Nation won") : m.winner == 1 ? tr("Earth Nation won") : tr("not finished");
            } else {
                what = e.replay ? tr("a replay only (no record of the statistics)") : tr(e.error);
            }
            text(ren_, 30, y + 6, when, {255, 225, 160}, 1.2f);
            text(ren_, 190, y + 7, fit_text(what, rw - 560), {210, 210, 225});
            text(ren_, 30, y + 24, fit_text(mine, rw - 300), mine_col);
            if (button(ren_, ui_, 20 + rw - 250, y + 6, 120, 28, tr("Replay"), false, e.replay) && e.replay && in_list) replay = &e;
            if (button(ren_, ui_, 20 + rw - 124, y + 6, 120, 28, tr("Details"), false, e.record) && e.record && in_list) details = &e;
        }
        y += row;
    }
    SDL_SetRenderClipRect(ren_, nullptr);
    if (history_.empty()) text(ren_, 20, top, tr("No matches yet: play a match first."), {200, 200, 210});
    if (!status_.empty()) text(ren_, 20, H - 84, status_, {255, 160, 120});
    static bool test_opened = false;  // [U-755] (a test: EM_HISTORY_DETAILS=<n> opens the details of the n-th record, newest first, once)
    if (const char* n = SDL_getenv("EM_HISTORY_DETAILS"); n && !test_opened && !details && std::size_t(std::max(0, std::atoi(n))) < history_.size())
        test_opened = true, details = &history_[std::size_t(std::atoi(n))];
    if (replay) start_replay((std::filesystem::path("replays") / (replay->stem + ".emr")).string());
    else if (details) show_history_details(*details);
    if (button(ren_, ui_, 20, H - 52, 200, 36, tr("Back"))) go(Screen::Menu);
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

// [U-397] every interaction of the systems, generated from the game's own tables (game/reference/interactions.cpp);
// [U-640] its first tab: the combined abilities (core/combos.hpp) as tables, translated
void App::interactions() {
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(ren_, &w, &h);
    const float W = float(w), H = float(h);
    static const std::vector<std::string> lines = [] {  // [fin-lang] (the combined abilities and the clash are the first tab: translated there as tables)
        std::vector<std::string> all = interaction_lines();
        const auto from = std::ranges::find_if(all, [](const std::string& l) { return l.starts_with("## Skills against walls"); });
        return std::vector<std::string>(from, all.end());
    }();
    text(ren_, 20, 14, tr("Interactions"), {255, 200, 120}, 3);
    for (int t = 0; t < 2; ++t)
        if (button(ren_, ui_, 330 + 250 * float(t), 16, 240, 30, tr(t == 0 ? "Combined abilities" : "Every rule"), interactions_tab_ == t))
            interactions_tab_ = t, interactions_scroll_ = 0;
    text(ren_, 20, 52, tr(interactions_tab_ == 0 ? "How skills combine and clash, straight from the game's tables. Mouse wheel = scroll."
                                                 : "Every rule of the systems, straight from the game's tables. Mouse wheel = scroll."), {170, 170, 190});
    const float top = 80, bottom = H - 64, row = 18;
    fill_rect(ren_, 10, top - 6, W - 20, bottom - top + 12, {12, 12, 20, 215});  // ([U-640] readable over the menu picture)
    const SDL_Rect clip{0, int(top), int(W), int(bottom - top)};
    SDL_SetRenderClipRect(ren_, &clip);
    float y = top - interactions_scroll_;
    if (interactions_tab_ == 0) {
        const auto head = [&](const std::string& s) { text(ren_, 20, y + 6, s, {255, 210, 120}, 1.3f), y += row + 14; };
        const auto line = [&](const std::string& s, Rgba c = {225, 225, 235}) { text(ren_, 36, y, fit_text(s, W - 60), c), y += row; };
        // one table row: cells at x positions (the first one may have a colour sample)
        const auto cells = [&](std::initializer_list<std::pair<float, std::string>> cs, Rgba c, std::uint32_t sample = 0) {
            if (sample) fill_rect(ren_, 22, y + 3, 10, 10, hex(sample)), rect(ren_, 21, y + 2, 12, 12, {20, 16, 24, 255});
            float next = W;
            std::vector<std::pair<float, std::string>> v(cs);
            for (std::size_t i = 0; i < v.size(); ++i) {
                next = i + 1 < v.size() ? v[i + 1].first : W - 20;
                text(ren_, v[i].first, y, fit_text(v[i].second, next - v[i].first - 10), c);
            }
            y += row;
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
        const float c1 = 36, c2 = 220, c3 = 400, c4 = 560, c5 = 720;
        cells({{c1, tr("Level")}, {c2, tr("Per ability")}, {c3, tr("2 abilities")}, {c4, tr("3 abilities")}, {c5, tr("What happens")}}, {170, 200, 255});
        for (int lv = 0; lv < 4; ++lv)
            cells({{c1, tr(kMixLevelNames[std::size_t(lv)])}, {c2, trf("+{}%", kMixLevelPct[std::size_t(lv)])}, {c3, trf("+{}%", mix_pct(MixLevel(lv), 2))},
                   {c4, trf("+{}%", mix_pct(MixLevel(lv), 3))}, {c5, tr(lv == 0 ? "only the effect of the pair spreads" : "the effect of the pair + more damage")}},
                  {225, 225, 235});
        head(tr("Own and ally skills that meet (the first row that fits)"));
        const float d1 = 36, d2 = 290, d3 = 470, d4 = 620, d5 = 720;
        cells({{d1, tr("Skills")}, {d2, tr("Name")}, {d3, tr("Level")}, {d4, tr("2 abilities")}, {d5, tr("What spreads")}}, {170, 200, 255});
        for (const MixRule& r : kMixRules)
            cells({{d1, mix_part_text(r.parts[0]) + " + " + mix_part_text(r.parts[1])}, {d2, tr(r.name)}, {d3, tr(kMixLevelNames[std::size_t(r.level)])},
                   {d4, trf("+{}%", mix_pct(r.level, 2))}, {d5, tr(kMixFx[std::size_t(r.fx)].says)}},
                  {225, 225, 235}, kMixFx[std::size_t(r.fx)].colour);
        head(tr("Champions' own combined abilities (they come before the table)"));
        for (const ChampionDef& c : champions())
            for (const ChampionDef::Combo& k : c.combos) {
                if (!k.meets()) continue;
                std::string parts;
                for (const MixPart& p : k.meet.parts)
                    if (p.by != MixBy::None) parts += (parts.empty() ? "" : " + ") + mix_part_text(p);
                const SkillDef* out = k.skill.kind != SkillKind::None ? &k.skill : nullptr;
                cells({{d1, tr(c.name) + ": " + parts}, {d2 + 80, mix_rule_name(k.meet, out)},
                       {d3 + 80, tr(k.meet.who == kMixOwn ? "own" : k.meet.who == kMixAlly ? "ally" : "own / ally") + ", " + tr(kMixLevelNames[std::size_t(k.meet.level)])},
                       {d5, out ? tr(k.meet.outcome == 1 ? "its own skill replaces them" : "its own skill appears") : tr("its level")}},
                      {150, 230, 255});
            }
        head(tr("Against an enemy: the clash"));
        line(tr("Strength = damage x edge. The stronger goes on with (1 - weaker / stronger) of its damage and size; the weaker is gone; equal: both gone."));
        cells({{d1, tr("Skills")}, {d2, tr("Strength edge")}, {d3 + 80, tr("What happens")}}, {170, 200, 255});
        for (const ClashRule& r : kClashRules)
            cells({{d1, mix_part_text(r.a) + " " + tr("against") + " " + mix_part_text(r.b)}, {d2, trf("{}% / {}%", r.edge_a, r.edge_b)}, {d3 + 80, tr(r.says)}},
                  {225, 225, 235});
        line(tr("Every other pair passes each other; a skill without an element never clashes."), {190, 190, 200});
        interactions_scroll_ = std::clamp(interactions_scroll_ - ui_.wheel * 60, 0.f, std::max(0.f, y + interactions_scroll_ - top - (bottom - top) + 20));
    } else {
        // [U-702] the limit is the measured height: a heading is row + 8 tall (counted as row before, so the last ~50 lines stayed below the screen)
        static const float content_h = [&] {
            float hgt = 20;
            for (const std::string& ln : lines) hgt += ln.starts_with("## ") ? row + 8 : row;
            return hgt;
        }();
        interactions_scroll_ = std::clamp(interactions_scroll_ - ui_.wheel * 60, 0.f, std::max(0.f, content_h - (bottom - top)));
        // [fin-lang] table rows: the columns of a block of rows with the same number of cells are as wide as their widest cell (Polish is longer)
        std::vector<std::vector<std::string>> cells(lines.size());
        std::vector<std::vector<float>> col_x(lines.size());
        for (std::size_t i = 0; i < lines.size(); ++i)
            if (!lines[i].starts_with("## ")) cells[i] = tr_rule_cells(lines[i]);
        for (std::size_t i = 0; i < lines.size();) {
            std::size_t j = i + 1;
            while (j < lines.size() && cells[i].size() > 1 && cells[j].size() == cells[i].size()) ++j;
            if (cells[i].size() > 1) {
                std::vector<float> wmax(cells[i].size(), 0.f);
                for (std::size_t k = i; k < j; ++k)
                    for (std::size_t c = 0; c < cells[k].size(); ++c) wmax[c] = std::max(wmax[c], text_w(cells[k][c]));
                std::vector<float> xs(wmax.size(), 36.f);
                for (std::size_t c = 1; c < xs.size(); ++c) xs[c] = xs[c - 1] + wmax[c - 1] + 24;
                for (std::size_t k = i; k < j; ++k) col_x[k] = xs;
            }
            i = j;
        }
        std::size_t li = 0;
        for (const std::string& ln : lines) {
            const std::size_t idx = li++;
            if (y > top - row && y < bottom) {
                if (ln.starts_with("## ")) text(ren_, 20, y + 2, tr_rule(ln.substr(3)), {255, 210, 120}, 1.2f);  // [fin-lang]
                else if (!col_x[idx].empty())
                    for (std::size_t c = 0; c < cells[idx].size(); ++c) text(ren_, col_x[idx][c], y, fit_text(cells[idx][c], W - 40 - col_x[idx][c]), {225, 225, 235});
                else text_fit(ren_, 36, y, cells[idx].empty() ? ln : cells[idx][0], W - 60, {225, 225, 235}, 1, 0.75f);
            }
            y += ln.starts_with("## ") ? row + 8 : row;
        }
    }
    SDL_SetRenderClipRect(ren_, nullptr);
    if (button(ren_, ui_, 20, H - 52, 200, 36, tr("Back"))) go(Screen::Menu);
}
}  // namespace em
