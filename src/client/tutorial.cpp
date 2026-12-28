// [U-753] First Pass. Same picks, loadout editor and match commands as a normal lobby.
#include <algorithm>
#include <cmath>

#include "client/app.hpp"
#include "client/locale.hpp"
#include "client/skill_text.hpp"
#include "client/loadout_view.hpp"
#include "game/match/maps.hpp"
#include "game/match/pipeline.hpp"

namespace em {
using namespace gfx;

void App::tutorial_lobby(float w, float h) {
    const auto roster = champions();
    const float width = std::min(w - 40, 1120.f), x = (w - width) / 2;
    const bool choosing = lesson_page_ == 0;
    const bool editing = lesson_page_ == 2;
    const float panel_x = editing ? 6.f : x - 14;
    fill_rect(ren_, panel_x, 5, w - 2 * panel_x, h - 10, {12, 21, 33, 217});
    rect(ren_, panel_x, 5, w - 2 * panel_x, h - 10, {86, 108, 132});
    if (button(ren_, ui_, x + width - 162, 16, 162, 42, tr("Leave tutorial"))) {
        net_.disconnect();
        stop_server();
        return go(Screen::Menu);
    }
    if (net_.lobby.empty()) return text(ren_, x, 26, tr("Connecting…"), {220, 220, 230}, 2);
    if (pick_champ_ != -1 && (pick_champ_ < 0 || pick_champ_ >= int(roster.size()) || !champion_available(pick_champ_))) {
        pick_champ_ = -1;
        lesson_page_ = lesson_first_ = 0;
        return;
    }
    const std::string title = choosing ? tr("1 / 3   Choose your champion") :
        editing ? tr("3 / 3   Review your loadout") : tr("2 / 3   Choose a loadout");
    text_fit(ren_, x, 24, title, width - 180, {255, 201, 111}, 2.4f);
    for (int i = 0; i < 3; ++i)
        fill_rect(ren_, x + float(i) * width / 3, 100, width / 3 - 4, 3,
                  i <= lesson_page_ ? Rgba{107, 218, 183} : Rgba{76, 91, 112});
    const std::string guide = choosing ? tr("You control one champion. Choose any name to see its role. A fighter or tank can take more hits.") :
        editing ? tr("Open a tab to change bonuses or plan purchases. You can keep the defaults. Edits apply only to this lesson.") :
        tr("A loadout sets bonuses and can plan your items and skills. Try a saved setup that fits your role, or start empty.");
    text_fit(ren_, x, 75, guide, width, {215, 227, 238}, 1.4f);
    if (editing) {
        aspect_champ_ = pick_champ_;
        setup_editor(16, 110, w - 32, h - 190, match_setup_);
        if (button(ren_, ui_, x, h - 60, 170, 44, tr("Back"))) lesson_page_ = 1;
        if (button(ren_, ui_, x + width - 240, h - 60, 240, 44, tr("Start tutorial"), true)) {
            pick_loadout_ = visible_loadout(match_setup_.loadout);
            send_pick();
            net_.send_start();
        }
        return;
    }

    std::vector<int> choices;
    if (choosing) {
        for (int i = 0; i < int(roster.size()); ++i)
            if (champion_available(i)) choices.push_back(i);
        std::ranges::sort(choices, {}, [&](int i) { return roster[std::size_t(i)].name; });
    } else {
        for (int i = -1; i < int(set_.setups.size()); ++i) choices.push_back(i);
    }
    if (choices.empty()) {
        text_fit(ren_, x, 150, tr("No champions available. Enable a champion pack or a custom champion and try again."), width, {255, 185, 140}, 1.6f);
        return;
    }
    if (opt_.autotest_s > 0 && !autotest_started_ && choosing) {
        const auto* screen = SDL_getenv("EM_TUTORIAL");
        const int page = screen && opt_.shot_select ? std::clamp(SDL_atoi(screen), 1, 3) : 1;
        if (!opt_.shot_select || page != 1) {
            pick_champion(choices[std::size_t(std::clamp(opt_.champ, 0, int(choices.size()) - 1))]);
            if (opt_.shot_select) lesson_page_ = page - 1;
            else net_.send_start();
        }
        autotest_started_ = true;
    }
    const bool preview = !choosing && h >= 510;
    const int cols = std::max(1, int(width / 216)), rows = std::max(1, int((h - (preview ? 425 : 265)) / 60));
    const int count = int(choices.size()), page = cols * rows;
    const float cell = (width + 8) / float(cols);
    lesson_first_ -= lesson_first_ % page;  // the window may have changed size
    if (ui_.wheel != 0) lesson_first_ += ui_.wheel > 0 ? -page : page;
    lesson_first_ = std::clamp(lesson_first_, 0, (count - 1) / page * page);
    if (choosing) res_.load_budget(3);
    for (int k = 0; k < page && lesson_first_ + k < count; ++k) {
        const int i = choices[std::size_t(lesson_first_ + k)];
        const float cx = x + float(k % cols) * cell, cy = 115 + float(k / cols) * 60;
        const std::string name = choosing ? tr(roster[std::size_t(i)].name) :
            i < 0 ? tr("Empty loadout") : tr(set_.setups[std::size_t(i)].name);
        const float icon = choosing ? 48.f : 0;
        if (button(ren_, ui_, cx + icon, cy, cell - 8 - icon, 50, fit_text(name, cell - icon - 20), i == (choosing ? pick_champ_ : pick_setup_))) {
            if (choosing) pick_champion(i);
            else use_setup(i);
        }
        if (choosing) {
            if (SDL_Texture* portrait = res_.champion_icon(i, {})) {
                const SDL_FRect dst{cx, cy + 3, 44, 44};
                SDL_RenderTexture(ren_, portrait, nullptr, &dst);
            }
            if (ui_.clicked && hover(ui_, cx, cy, 48, 50)) ui_.clicked = false, pick_champion(i);
        }
    }
    if (choosing) res_.load_budget(-1);
    if (preview) {  // compare the actual bonuses before opening the editor
        const float y = 130 + float((std::min(page, count - lesson_first_) + cols - 1) / cols) * 60;
        const auto lo = visible_loadout(match_setup_.loadout);
        const auto gives = loadout_stat_lines(lo);
        fill_rect(ren_, x, y, width, 138, {24, 37, 52, 240});
        text_fit(ren_, x + 16, y + 15, tr("Starting bonuses"), width - 32, {255, 201, 111}, 1.7f);
        std::string bonuses;
        for (const auto& stat : gives) bonuses += (bonuses.empty() ? "" : "   ·   ") + stat;
        text_fit(ren_, x + 16, y + 48, gives.empty() ? tr("No extra stats. Pick a setup above to compare its bonuses.") : bonuses,
                 width - 32, {151, 231, 210}, 1.4f);
        if (loadout_part_on(LoadoutPart::Keystone)) {
            const std::string tip = lo.keystone < 0 ? tr("A keystone adds a special effect. You can choose one on the next screen.") :
                trf("Keystone   {}   ·   {}", tr(keystones()[std::size_t(lo.keystone)].name), combat_description(keystones()[std::size_t(lo.keystone)].desc));
            text_fit(ren_, x + 16, y + 78, tip, width - 32, {215, 227, 238}, 1.3f);
        }
        if (allows(StatKey::Health) && allows(StatKey::Attack) && allows(StatKey::ElementalPower))
            text_fit(ren_, x + 16, y + 106, tr("Health helps you survive. Attack strengthens basic hits. Elemental power improves many skills."),
                     width - 32, {215, 227, 238}, 1.3f);
    }
    if (count > page) {
        if (button(ren_, ui_, x, h - 139, 120, 38, tr("Previous"), false, lesson_first_ > 0)) lesson_first_ -= page;
        if (button(ren_, ui_, x + 134, h - 139, 120, 38, tr("Next"), false, lesson_first_ + page < count)) lesson_first_ += page;
        text(ren_, x + 272, h - 127, trf("Page {} of {}", lesson_first_ / page + 1, (count + page - 1) / page), {195, 205, 225}, 1.4f);
    }
    if (pick_champ_ < 0) return;
    const auto& champ = roster[std::size_t(pick_champ_)];
    if (!choosing && button(ren_, ui_, x, h - 60, 130, 44, tr("Back"))) {
        lesson_page_ = lesson_first_ = 0;
        return;
    }
    const float offset = choosing ? 0.f : 146.f;
    text_fit(ren_, x + offset, h - 50, trf("{}   ·   {}", tr(champ.name), tr(role_name(champ.role))), width - offset - 240, {151, 231, 210}, 1.7f);
    if (button(ren_, ui_, x + width - 224, h - 60, 224, 44, choosing ? tr("Choose loadout") : tr("Review loadout"), true)) {
        ++lesson_page_;
        lesson_first_ = setup_tab_ = 0;
        setup_scroll_ = 0;
        build_adding_ = false;
    }
}

// Only observations from this match count. A failed cast or cancelled windup earns no credit.
void GameView::draw_lesson(NetClient& net, Ui& ui) {
    if (!net.have_snapshot || net.spectator) return;
    const auto& me = net.cur.me;
    auto& l = lesson_;
    const auto* mine = me_unit();
    if (!mine) return;
    const auto& u = mine->u;
    const bool pad = pad_active_, touch = !pad && touch_on();
    const auto key = [&](Action a) -> std::string {
        const auto i = std::size_t(a);
        if (pad && set_.pad[i] != kPadNone) return pad_chord_label(set_.pad[i]);
        if (set_.keys[i] != SDL_SCANCODE_UNKNOWN) return SDL_GetScancodeName(set_.keys[i]);
        return tr("HUD");
    };
    int learn = 0, cast = 0;
    for (int i = int(Slot::Q); i <= int(Slot::G); ++i) {
        const auto* d = skill_of(net, i);
        if (!d || d->kind == SkillKind::None || d->kind == SkillKind::Passive) continue;
        if (i <= int(Slot::Y)) {
            if (me.rank[i]) l.learned = true;
            if (!learn && me.rank[i] < skill_max_rank(*d, u.level)) learn = i;
        }
        if (me.rank[i] && !cast) cast = i;
        if (me.recast[i] || me.cd_left_ms[i] > 0) l.cast = true;
    }
    // A starting trinket is free. Count new equipment and a paid purchase even if it
    // stacked in an existing slot or auto-buy beat our first view of the inventory.
    if (!l.starting_items) l.starting_items = std::to_array(me.items);
    l.bought |= me.undo_n && me.undo_gold > 0;
    for (std::size_t i = 0; i < std::size(me.items); ++i)
        if (me.items[i] >= 0 && me.items[i] != (*l.starting_items)[i] && me.can_shop) l.bought = true;
    l.moved |= u.alive && Grid::to_cell(u.y) <= cur_map().base.second;
    l.attacked |= me.recover_left_ms > 0;
    if (l.attacked && u.alive && me.can_shop && Grid::to_cell(u.y) > cur_map().base.second) l.returned = true;
    int towers = 0;
    bool inhibitor = false;
    for (const auto& other : net.cur.units) {
        if (other.team == u.team || other.alive) continue;
        towers += other.kind == std::uint8_t(UnitKind::Turret);
        inhibitor |= other.kind == std::uint8_t(UnitKind::Inhibitor);
    }
    // A controller can inspect the shop without a pointer. A custom kit may only have
    // passive or ally-only skills, so reaching the first objective also clears the drill.
    const bool objectives[] = {
        l.bought || (show_shop_ && pad),
        l.learned || !learn || me.skill_points <= 0,
        l.moved,
        l.attacked || towers > 0,
        l.cast || !cast || towers > 0,
        l.returned || towers > 0,
        towers >= 2,
        inhibitor,
        false,  // the server reports victory when the shrine falls
    };
    constexpr int steps = int(std::size(objectives));
    if (l.step == steps - 1 && !inhibitor) --l.step;  // the inhibitor can respawn
    while (objectives[l.step]) ++l.step;
    if (show_score_ || chat_open_) return;
    const bool over = net.winner >= 0;
    std::string title, hint;
    if (over) {
        title = net.winner == net.my_team ? tr("Tutorial complete!") : tr("Your shrine fell");
        hint = tr("Return to the menu to try another champion or play a practice match with bots.");
    } else if (!u.alive) {
        title = tr("Respawning");
        hint = tr("Your progress is safe. When you return, spend your gold and follow the next friendly wave.");
    } else if (show_shop_) {
        hint = pad ? tr("Start closes the shop. You can also buy automatically with a saved build.") :
            l.bought ? tr("Close the shop with X to continue.") : tr("Select an affordable item and use the buy button below its details. Close with X.");
    } else switch (l.step) {
        case 0:
            title = tr("Buy your first item");
            if (!me.can_shop) {
                hint = tr("You left the shop area. Move to safety, use HOME and stand still to return. You can also skip this purchase.");
                break;
            }
            hint = touch ? tr("Tap your gold to open the shop. Pick an item you can afford and tap Buy.") :
                pad ? trf("Use {} to inspect the shop. Gold buys items that strengthen your champion.", key(Action::Shop)) :
                trf("Press {} or select your gold. At the fountain, choose an affordable item and press Buy.", key(Action::Shop));
            break;
        case 1:
            title = tr("Learn a skill");
            hint = touch ? tr("Tap a bright + above a skill. Each level gives another point.") :
                pad ? trf("Hold LB and press {} to learn {}. Each level gives another point.", key(Action(learn - 1)), tr(skill_of(net, learn)->name)) :
                trf("Use Ctrl + {} to learn {} or select a bright + above a skill. Each level gives another point.", key(Action(learn - 1)), tr(skill_of(net, learn)->name));
            break;
        case 2:
            title = tr("Follow the road north");
            hint = pad ? tr("Use the left stick to follow the road past your shrine. The minimap shows both bases.") :
                touch ? (set_.touch_move ? tr("Tap the road ahead to move past your shrine. Follow your minions.") :
                    tr("Drag the left stick along the road past your shrine. Follow your minions.")) :
                trf("Right-click the road past your shrine. Follow the minions toward the opposite base. Use {} to centre the camera.", key(Action::CenterSelf));
            break;
        case 3:
            title = tr("Land a basic attack");
            hint = pad ? trf("Follow your wave and press {} near an enemy. Last hits earn gold.", key(Action::AttackNearest)) :
                touch ? tr("Follow your wave and tap Attack near an enemy. Last hits earn gold.") :
                tr("Follow your wave. Right-click an enemy minion and let the attack finish. Last hits earn gold.");
            break;
        case 4:
            title = tr("Cast a skill");
            hint = touch ? tr("Drag a learned skill to aim and release to cast. Try another if it needs a different target.") :
                pad ? trf("Hold {}, aim with the right stick and release. Try another skill if you need a different target.", key(Action(cast - 1))) :
                trf("Aim and press {} for {}. Click to confirm if prompted. Try another skill if it needs a different target.", key(Action(cast - 1)), tr(skill_of(net, cast)->name));
            break;
        case 5:
            title = tr("Return to heal");
            hint = touch ? tr("Step back behind your minions. Tap HOME once and stand still until you reach the fountain.") :
                trf("Step out of danger. Press {} once and stand still until you reach the fountain. Spend any spare gold.", key(Action::Recall));
            break;
        case 6:
            title = trf("Break the turrets   {} / 2", towers);
            hint = tr("Follow the road into enemy territory. Let your minions take turret fire first, then attack the turret. Retreat when your wave falls.");
            break;
        case 7:
            title = tr("Destroy the inhibitor");
            hint = tr("Attack the smaller building behind the turrets. Breaking it opens the way to the shrine.");
            break;
        default:
            title = tr("Destroy the Nation Shrine");
            hint = tr("Attack the final building with your minions. Destroying the enemy shrine wins the match.");
    }

    const float w = std::min(view_.sw - 32, 580.f), x = (view_.sw - w) / 2;
    const float y = show_shop_ && !over ? 4.f : 54.f;
    if (show_shop_ && !over && u.alive) {
        fill_rect(r_, x, y, w, 44, {15, 24, 35, 249});
        text_fit(r_, x + 10, y + 14, hint, w - 20, {247, 232, 199}, 1.15f);
        return;
    }
    const auto lines = wrap_lines(hint, (w - 30) / 1.2f);
    const float h = 52 + 21 * float(lines.size());
    fill_rect(r_, x, y, w, h, {15, 24, 35, 240});
    rect(r_, x, y, w, h, {121, 145, 161});
    const auto heading = over ? title : trf("{} / {}    {}", l.step + 1, steps, title);
    text_fit(r_, x + 15, y + 11, heading, w - 140, {255, 207, 123}, 1.6f);
    float line_y = y + 42;
    for (const auto& line : lines) {
        text(r_, x + 15, line_y, line, {221, 232, 242}, 1.2f);
        line_y += 21;
    }
    fill_rect(r_, x, y + h - 4, w * (over && net.winner == net.my_team ? 1.f : float(l.step) / steps), 4, {107, 218, 183});
    if (hover(ui, x, y, w, h)) mouse_on_hud_ = true;
    if (over) {
        if (button(r_, ui, x + w - 114, y + 5, 108, 32, tr("Finish"))) leave = true;
    } else if (u.alive && l.step < 6 && l.step != 2 &&
               button(r_, ui, x + w - 114, y + 5, 108, 32, tr("Skip step"))) ++l.step;
}
}  // namespace em
