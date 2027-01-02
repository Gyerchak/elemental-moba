// [U-10][U-11][U-71][U-177][U-178][U-180][U-181][U-182][U-200] Champion select like LoL (also in practice).
#include "net/ranking.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <print>

#include "client/app.hpp"
#include "game/loadout/rune_page.hpp"
#include "client/presentation.hpp"
#include "game/match/pipeline.hpp"  // [U-698]
#include "game/match/maps.hpp"
#include "game/packs.hpp"  // [U-769] default_lobby_packs
#if !defined(_WIN32)
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#endif
#include "client/own_emotes.hpp"
#include "client/locale.hpp"
#include "client/tool_shell.hpp"
#include "client/loadout_view.hpp"
#include "client/perk_icons.hpp"
#include "client/skill_text.hpp"     // [U-680] [fin-aspects]
#include "game/loadout/aspects.hpp"
#include "game/skills/summoners.hpp"  // [sec-roles] [U-687]

namespace em {

using namespace gfx;

namespace {

// [fin-sections] [U-575] the League-like summoner spells (the League rule set or a version that allows the League section): their own
// row in the loadout part. A pick takes the G or H key like an elemental special (the same two picks): an empty key first, then a key
// that holds an elemental special, then H. true = the picks changed (the caller sends them).
bool summoner_picker(SDL_Renderer* ren, Ui& ui, Resources& resources, float x0, float& py, float right, const ChampionDef& c, int& f, int& g, int position, const Settings& settings) {
    if (!allows(Mech::SummonerSpells)) return false;
    // [sec-roles] [U-687] with positions only the Spirit Hunter (jungle) takes Spirit Strike, and it always has it (the server sets it)
    const int smite = summoner_special(std::uint8_t(Summoner::Smite));
    const bool smite_ok = !positions_allowed() || position == int(lol::Position::Jungle);
    const std::string first = settings.key_name(Action::F), second = settings.key_name(Action::G);
    text_fit(ren, x0, py + 4, trf("Summoner spells ({}/{}):", first, second), right - x0, {255, 220, 140});
    py += 24;
    const bool exclusive = mode_summoners_only();
    bool changed = false;
    std::string tip;
    if (exclusive) {
        // [U-784] The host can switch eras after a champion was picked. Keep legal picks and replace obsolete ones.
        const auto before = std::pair{f, g};
        const auto legal = [&](int i) { return is_summoner_special(i) && special_allowed(i, c) && (i != smite || smite_ok); };
        if (!legal(f)) f = -1;
        if (!legal(g) || g == f) g = -1;
        if (positions_allowed() && smite_ok && legal(smite) && f != smite && g != smite) g = smite;
        for (int i = 0; i < int(specials().size()) && (f < 0 || g < 0); ++i)
            if (i != f && i != g && legal(i)) (f < 0 ? f : g) = i;
        changed = before != std::pair{f, g};
        tip = trf("Click a selected spell to swap {} and {}.", first, second);
    }
    float sx = x0;
    for (int i = 0; i < int(specials().size()); ++i) {
        if (!is_summoner_special(i) || !special_allowed(i, c) || (i == smite && !smite_ok)) continue;
        if (sx + 140 > right && sx > x0) sx = x0, py += 26;
        const bool on_f = f == i, on_g = g == i;
        const auto& spell = specials()[std::size_t(i)];
        const auto label = std::format("{}{}", on_f ? first + ": " : on_g ? second + ": " : "", tr(spell.name));
        auto* icon = resources.skill_icon(spell);
        const bool picked = button(ren, ui, sx, py, 140, 22, icon ? std::string{} : fit_text(label, 136), on_f || on_g);
        if (icon) {
            const SDL_FRect tile{sx + 5, py + 2, 18, 18};
            SDL_RenderTexture(ren, icon, nullptr, &tile);
            text_fit(ren, sx + 27, py + 7, label, 109, on_f || on_g ? hex(0xc8f3e5) : hex(0xe4e9e9));
        }
        if (picked) {
            if (exclusive && (on_f || on_g)) std::swap(f, g);
            else if (exclusive && positions_allowed() && g == smite) f = i;
            else if (on_f) f = -1;
            else if (on_g) g = -1;
            else if (f < 0) f = i;
            else if (g < 0) g = i;
            else if (!is_summoner_special(f)) f = i;
            else g = i;
            changed = true;
        }
        if (hover(ui, sx, py, 140, 22)) tip = skill_description(specials()[std::size_t(i)]);
        sx += 144;
    }
    py += 26;
    text(ren, x0, py + 2, fit_text(tip, right - x0), {190, 190, 210});  // (the line is always there: the panel never jumps)
    py += 18;
    return changed;
}
}  // namespace

// [U-178] the last full setup / Q / F / G used on this champion; first options if never set
void App::apply_champion_defaults(int champ) {
    if (champ < 0 || champ >= int(champions().size())) return;  // ([U-769] the roster can be empty or smaller: no champion is built in)
    const ChampionDef& c = champions()[std::size_t(champ)];
    ChampPrefs& p = set_.prefs(c.name);
    pick_setup_ = p.setup >= 0 && p.setup < int(set_.setups.size()) ? p.setup : -1;
    // [U-432] a setup made for this champion is picked first (when there is no last-used one)
    if (pick_setup_ < 0)
        for (int s = 0; s < int(set_.setups.size()); ++s)
            if (std::ranges::find(set_.setups[std::size_t(s)].champs, std::string(champions()[std::size_t(champ)].name)) != set_.setups[std::size_t(s)].champs.end()) {
                pick_setup_ = s;
                break;
            }
    use_setup(pick_setup_);
    // [U-680] [fin-aspects] its aspects: the last picked on this champion, else a pair that fits it
    std::uint8_t asp = p.aspects >= 0 ? std::uint8_t(p.aspects) : bot_aspects(champ);
    if (aspects_on()) asp = validated_aspects(champ, asp);
    pick_loadout_.aspects = match_setup_.loadout.aspects = asp;
    pick_q_ = q_allowed(champ, p.q) ? p.q : default_q(champ);
    pick_q_locked_ = !q_choices_enabled();
    auto first_special = [&](int other) {
        // [U-707] its own F / G first (an own champion got the first shared special: its own G never came into the practice test)
        for (const SkillDef* own : {&c.f_own, &c.g_own})
            for (int i = int(specials().size()) - 1; i >= 0 && own->kind != SkillKind::None; --i)
                if (specials()[std::size_t(i)].name == own->name && special_allowed(i, c) && i != other && special_after_ok(i, other, c)) return i;
        for (int i = 0; i < int(specials().size()); ++i)
            if (special_allowed(i, c) && i != other && special_after_ok(i, other, c)) return i;  // ([fin-bending] [U-76])
        return -1;
    };
    pick_f_ = special_allowed(p.f, c) && special_after_ok(p.f, -1, c) ? p.f : first_special(-1);
    pick_g_ = special_allowed(p.g, c) && p.g != pick_f_ && special_after_ok(p.g, pick_f_, c) ? p.g : first_special(pick_f_);
}

// [U-636] a saved setup (−1 = none) for this match: the overlay's copy gets ALL of it (it got only the runes: its build, levelling and
// auto-buy were the defaults or another champion's, and its edits never reached the match)
void App::use_setup(int setup) {
    const std::uint8_t asp = pick_loadout_.aspects;  // [U-680] [fin-aspects] (per champion: a setup never brings its own)
    pick_setup_ = setup >= 0 && setup < int(set_.setups.size()) ? setup : -1;
    match_setup_ = pick_setup_ >= 0 ? set_.setups[std::size_t(pick_setup_)] : SavedSetup{};
    const auto role = pick_champ_ >= 0 && pick_champ_ < int(champions().size()) ? champions()[pick_champ_].role : Role::Fighter;
    select_match_page(match_setup_.loadout, match_setup_.pages, rune_era(), role);
    pick_loadout_ = match_setup_.loadout;
    pick_loadout_.aspects = match_setup_.loadout.aspects = asp;
}

// [U-200] Minecraft-like: my skin goes to the server. [U-636] Also none (the base look): the last one sent stayed on the server and
// showed on the next champion I locked in
void App::send_skin() {
    const auto kit = net::skin_kit_name(pick_champ_);
    if (kit.empty()) return;
    const auto& skin = set_.prefs(kit).skin;
    const auto available = res_.skins_of(pick_champ_);
    if (std::ranges::find(available, skin) == available.end()) {
        net_.send_skin({}, {});
        return;
    }
    net_.send_skin(res_.skin_upload(pick_champ_, skin), {std::string(kit), skin});
}

// a click on a champion of the grid (also the EM_PICK_CYCLE test [U-636])
void App::pick_champion(int champ) {
    if (rule_value(RuleKey::RandomGod) > 0) return;  // [U-690] (sec-smite) random champions: the server draws them
    status_.clear();  // [U-636] (a line about the last pick, e.g. "your pick was reset", stayed after a new one)
    if (champ != pick_champ_ && champ >= 0 && champ < int(champions().size()) && !net_.spectator) {
        const auto& skin = set_.prefs(champions()[std::size_t(champ)].name).skin;
        if (!audio_.champion(res_, champ, skin, "select") && games::active().enabled())
            audio_.play(res_.sound("champions/" + Resources::champion_id(champ) + "/select"), SoundCat::Ui, .48f);
    }
    pick_champ_ = champ;
    apply_champion_defaults(champ);
    send_pick();
}

void App::send_pick() {
    ++pick_sends_, pick_sent_at_ = now_s_;  // [U-636]
    net_.send_pick(pick_team_, pick_champ_, pick_q_, pick_f_, pick_g_, ready_, pick_for_server(pick_loadout_), pick_pos_, pick_pos2_);
    if (pick_champ_ >= 0 && lesson_page_ < 0) {  // remember for next time [U-178]
        ChampPrefs& p = set_.prefs(champions()[std::size_t(pick_champ_)].name);
        p.setup = pick_setup_;
        if (!pick_q_locked_ && q_choices_enabled()) p.q = pick_q_;
        // The compulsory pair belongs to this match. Preserve the champion's usual elemental specials.
        if (!mode_summoners_only()) p.f = pick_f_, p.g = pick_g_;
        if (aspects_on()) p.aspects = pick_loadout_.aspects;  // [U-680] [fin-aspects] (a game without aspects keeps the saved ones)
    }
}

// [U-182] a chat box for one channel (team = champion-select chat, lobby = server chat); "/w name text" = friend
void App::draw_chat_box(float x, float y, float w, float h, net::Chat channel) {
    fill_rect(ren_, x, y, w, h, chrome::ink);
    rect(ren_, x, y, w, h, chrome::line);
    // [U-737] the server's system messages: shown or muted (muted by default in the game; the server app shows them), kept in settings
    // (a thin row: at 1280 × 720 the box is small)
    if (button(ren_, ui_, x + 3, y + 3, w - 6, 17, set_.chat_system ? tr("System messages: shown") : tr("System messages: muted"), set_.chat_system))
        set_.chat_system = !set_.chat_system, chat_log_.scroll = 0, set_.save();
    // [U-737] the lines wrapped to the box, never outside it, scrolled back with the wheel (they ran out of the box over the screen)
    const std::uint64_t key = std::hash<std::string>{}(loc::current()) ^ (std::uint64_t(net_.chat.size()) << 8) ^ (std::uint64_t(channel) << 1) ^
                              std::uint64_t(set_.chat_system) ^ (net_.chat.empty() ? 0 : std::hash<double>{}(net_.chat.back().born) << 3);
    const float log_w = w - 14;  // (the bar on the right)
    if (chat_log_.stale(key, log_w)) {
        std::vector<LogBox::Line> lines;
        for (const ChatLine& c : net_.chat) {
            const bool sys = c.channel == net::Chat::System;
            if ((c.channel != channel && c.channel != net::Chat::Whisper && !sys) || (sys && !set_.chat_system)) continue;
            const Rgba col = c.channel == net::Chat::Whisper ? Rgba{230, 140, 255} : sys ? Rgba{255, 220, 120} : Rgba{220, 230, 255};
            // [fin-net][U-182] the server's own lines (and "to Bob" of my whisper) in my language; players' words as they are
            const bool echo = c.channel == net::Chat::Whisper && c.from.starts_with("to ");
            lines.emplace_back(std::format("{}: {}", sys || echo ? tr_server(c.from) : c.from, sys ? tr_server(c.text) : c.text), col);
        }
        chat_log_.set(key, log_w, lines);
    }
    chat_log_.draw(ren_, ui_, x + 2, y + 22, w - 4, h - 56);
    if (text_field(ren_, ui_, 60, x + 4, y + h - 32, w - 8, chat_text_, "") && !chat_text_.empty()) {
        if (chat_text_.starts_with("/w ")) {
            const std::string rest = chat_text_.substr(3);
            const auto sp = rest.find(' ');
            if (sp != std::string::npos) net_.send_chat(net::Chat::Whisper, rest.substr(sp + 1), rest.substr(0, sp));
        } else if (chat_text_.starts_with("/friend ")) {  // [U-182] a friend request (the list is kept when they accept)
            net_.send_friend(net::FriendOp::Request, chat_text_.substr(8));
        } else {
            net_.send_chat(channel, chat_text_);
        }
        chat_text_.clear();
    }
}

namespace {
// [U-422] the address others can use: the one I joined, or — when I host on this PC — my LAN address
std::string invite_address(const std::string& joined) {
    if (joined != "127.0.0.1" && joined != "localhost" && joined != "::1" && !joined.empty()) return joined;
#if !defined(_WIN32)
    ifaddrs* all = nullptr;
    std::string best = "127.0.0.1";
    if (getifaddrs(&all) == 0) {
        for (ifaddrs* i = all; i; i = i->ifa_next)
            if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && !(i->ifa_flags & IFF_LOOPBACK)) {
                char buf[INET_ADDRSTRLEN] = {};
                inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in*>(i->ifa_addr)->sin_addr, buf, sizeof buf);
                best = buf;
                break;
            }
        freeifaddrs(all);
    }
    return best;
#else
    return tool::lan_address();
#endif
}
}  // namespace

void App::champ_select() {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float W = float(w), H = float(h);
    if (net_.state == NetClient::State::Connecting) {
        text(ren_, 40, 40, tr("Connecting…"), {230, 230, 230}, 3);
        if (button(ren_, ui_, 40, 100, 200, 36, tr("Cancel"))) net_.disconnect(), stop_server(), go(Screen::Menu);
        return;
    }
    if (lesson_page_ >= 0) return tutorial_lobby(W, H);  // [U-753]
    pick_cycle_test();  // [U-636] (only with EM_PICK_CYCLE)
    const bool banning = net_.bans_enabled && net_.phase == net::DraftPhase::Banning;
    const auto roster = champions();
    // A changed lobby pack can shorten the roster between snapshots.
    const auto known = [&](int id) { return id >= 0 && id < int(roster.size()); };
    const auto& game = games::active();
    const bool fixed_queue = game.enabled() && net_.queue_mode;
    const bool grove = game.enabled() && game.game.editions;
    if (!net_.spectator && (game.enabled() || res_.champion_audio_enabled())) {
        for (const auto& seat : net_.lobby) {
            if (seat.id != net_.my_id) continue;
            const auto cue = [&](int current, int& heard, const char* event) {
                if (known(current) && current != heard) {
                    const auto& skin = set_.prefs(roster[std::size_t(current)].name).skin;
                    if (!audio_.champion(res_, current, skin, event) && game.enabled()) {
                        const char* legacy = std::string_view(event) == "lock" ? "/choose" : "/ban";
                        audio_.play(res_.sound("champions/" + Resources::champion_id(current) + legacy), SoundCat::Champion, .9f);
                    }
                }
                heard = current;
            };
            cue(seat.ban, voiced_ban_, "ban");
            cue(seat.ready ? seat.champ : -1, voiced_pick_, "lock");
            break;
        }
    }
    if (!known(pick_champ_)) pick_champ_ = -1;
    if (!known(stage_champ_)) stage_champ_ = -1;
    if (!known(ban_pick_)) ban_pick_ = -1;
    // The host can switch page format or fix Q while a character is already selected.
    if (!net_.spectator && !banning && known(pick_champ_)) {
        const auto desired = rune_era();
        const auto& champ = roster[std::size_t(pick_champ_)];
        const bool locked = !q_choices_enabled();
        int q = locked ? default_q(pick_champ_) : pick_q_;
        if (!locked && pick_q_locked_) {
            const int saved = set_.prefs(champ.name).q;
            q = q_allowed(pick_champ_, saved) ? saved : default_q(pick_champ_);
        }
        pick_q_locked_ = locked;
        if (desired != pick_loadout_.league.era || pick_q_ != q) {
            if (desired != pick_loadout_.league.era) {
                select_match_page(match_setup_.loadout, match_setup_.pages, desired, champ.role);
                pick_loadout_ = match_setup_.loadout;
            }
            pick_q_ = q;
            send_pick();
        }
    }
    // [U-636] my pick as the server has it, once no pick of mine is on the way: a pick it did not take (someone took that champion a moment
    // before me, it is banned, a popped queue or the pick time reset it) or one it gave back (I came back to the lobby). It used to show
    // my click for good while the server held another champion for me (the match then started with that one); the team too
    if (!net_.spectator && now_s_ - pick_sent_at_ > 0.3 + net_.ping_ms / 500.0)
        for (const net::LobbySlot& s : net_.lobby) {
            if (s.id != net_.my_id) continue;
            pick_team_ = s.team;
            if (s.position != pick_pos_ && s.position <= 5) {  // [cmp-lol] [U-687] a swap the server made: kept (the next pick message undid it)
                pick_pos_ = s.position;
                if (pick_pos2_ == pick_pos_) pick_pos2_ = 255;
            }
            if (s.champ == pick_champ_) {
                ready_ = s.ready;
            } else if (known(s.champ)) {
                const bool had = pick_champ_ >= 0;
                ready_ = s.ready;
                pick_champion(s.champ);
                status_ = had ? trf("That champion was just taken or is banned: you keep {}", tr(roster[std::size_t(s.champ)].name))
                              : trf("Your pick is back: {}", roster[std::size_t(s.champ)].name);
            } else {
                status_ = tr("Your pick was reset: choose a champion");
                pick_champ_ = -1, ready_ = false;
            }
        }
    // [U-623] a found match waits for my answer: the prompt on top is modal (no click reaches the screen under it)
    std::uint8_t my_accept = 0;
    for (const auto& s : net_.lobby)
        if (s.id == net_.my_id) my_accept = s.accept;
    const bool accept_open = my_accept != 0 && net_.accept_left_s > 0;
    const bool click_under = ui_.clicked, rclick_under = ui_.rclicked;
    const float wheel_under = ui_.wheel, mx_under = ui_.mx, my_under = ui_.my;
    // [U-636] the loadout overlay is on top too: a click / the wheel inside it never reaches what is under it (a click on a rune
    // picked the champion under it, changed the Q option / setup or pressed Ready; the wheel scrolled the grid). [U-668] Nor does the
    // mouse itself: nothing under it is hovered (the pick panel's Q / G / H buttons under the overlay showed their descriptions, and
    // the panel and the grid moved in the strip under the overlay as the mouse went over the runes)
    const bool overlay = show_loadout_ && pick_champ_ >= 0 && !banning;
    const float lox = W < 1500 ? 16 : 270, loy = 70, low = W - 2 * lox, loh = H - 150;  // [U-596] the whole width on a small screen
    const bool in_overlay = overlay && hover(ui_, lox - 6, loy - 30, low + 12, loh + 36);
    // [U-698][U-700] the Game loadout tab: a page over the middle (the grid and the pick panel stay under it, untouched)
    if (const char* t = SDL_getenv("EM_LOBBY_TAB")) lobby_tab_ = std::atoi(t), lobby_tab_auto_ = false;  // (screenshots)
    // [U-779] The offline roster can have a different order from a server's.
    // Wait for our own slot, then make an ordinary pick by exact name.
    bool named_pick = false;
    if (!pending_practice_name_.empty() && net_.state == NetClient::State::Lobby &&
        std::ranges::any_of(net_.lobby, [&](const auto& seat) { return seat.id == net_.my_id; })) {
        const auto wanted = fold(pending_practice_name_);
        auto it = std::ranges::find(roster, pending_practice_name_, &ChampionDef::name);
        if (it == roster.end()) it = std::ranges::find_if(roster, [&](const ChampionDef& c) { return fold(c.name) == wanted; });
        lobby_tab_auto_ = false;
        lobby_tab_ = 0;
        if (it != roster.end() && champion_available(int(it - roster.begin())) && !banning &&
            net_.mode != std::uint8_t(GameMode::AllRandom) && !net_.spectator && rule_value(RuleKey::RandomGod) <= 0) {
            pick_champion(int(it - roster.begin()));
            search_ = it->name;
            named_pick = true;
            if (opt_.autotest_s > 0) SDL_Log("Practice pick: %s (%d)", search_.c_str(), pick_champ_);
        } else {
            status_ = trf("Cannot pick {} in this lobby. Check the packs and mode.", pending_practice_name_);
            SDL_Log("%s", status_.c_str());
            if (opt_.autotest_s > 0) {
                quit_ = true;
                exit_code_ = 1;
                return;
            }
        }
        pending_practice_name_.clear();
    }
    if (lobby_tab_auto_ && !net_.lobby.empty()) {
        lobby_tab_auto_ = false;
        for (const auto& s : net_.lobby)
            if (s.id == net_.my_id && s.host && !net_.spectator && !net_.queue_mode && opt_.autotest_s == 0) {
                lobby_tab_ = 1;
                if (game.enabled()) setup_section_ = 1;
            }
    }
    // ([U-717] from y 64: over the champion search; on a small screen all of it under the tabs: the team lists, the buttons and the
    // status line under it, the status in its header)
    const bool gs_small = W < 1100;
    const float gsx = gs_small ? 12 : 282, gsy = gs_small ? 44 : 64, gsw = gs_small ? W - 24 : W - 564, gsh = gs_small ? H - gsy - 8 : H - gsy - 34;
    const bool setup_open = lobby_tab_ == 1 && !accept_open;
    if (setup_open) show_loadout_ = false;
    const bool in_setup = setup_open && hover(ui_, gsx - 6, gsy - 6, gsw + 12, gsh + 12);
    if (net_.queue_mode || overlay) blocks_open_ = features_open_ = false;
    const bool rules_open = !accept_open && (features_open_ || blocks_open_);
    const bool in_social = !overlay && !setup_open && !rules_open && (friends_open_ || (dev_open_ && net_.dev_share)) &&
                           hover(ui_, W - 612, 86, 340, std::min(H - 150, 470.f));
    if (accept_open || rules_open || in_social || in_overlay || in_setup) ui_.clicked = ui_.rclicked = false, ui_.wheel = 0, ui_.mx = ui_.my = -1e6f;
    // ---- header
    // [U-636] All Random: the server draws everyone's champion at the start, whatever was picked (the screen still said "choose")
    std::uint8_t my_rules = net_.mode;
    for (const auto& s : net_.lobby)
        if (s.id == net_.my_id && net_.queue_mode) my_rules = s.q_rules;
    const bool all_random = my_rules == std::uint8_t(GameMode::AllRandom);
    // [U-690] (sec-smite) random champions with rerolls (the map's / version's rule random_god, Assault-like): mine is the one the server drew
    const bool random_god = !net_.spectator && rule_value(RuleKey::RandomGod) > 0;
    if (random_god)
        for (const auto& s : net_.lobby)
            if (s.id == net_.my_id) {
                if (known(s.champ) && s.champ != pick_champ_) pick_champ_ = s.champ, apply_champion_defaults(s.champ);
                if (s.champ < 0) rerolls_used_ = 0;
                if (s.champ < 0 && now_s_ - pick_sent_at_ > 1.0) send_pick();  // (asks the server to draw one)
            }
    if (grove) {
        fill_rect(ren_, 0, 0, W, H, {13, 9, 29, 162});
        soft_disc(ren_, W * .5f, H * .34f, W * .4f, H * .57f, {72, 53, 105, 78});
    }
    fill_rect(ren_, 0, 0, W, 56, grove ? Rgba{18, 15, 33, 248} : with_alpha(chrome::ink, 244));
    chrome::rule(ren_, 12, 55, W - 24);
    fill_rect(ren_, 10, 58, 262, H - 64, grove ? Rgba{13, 24, 44, 230} : Rgba{14, 26, 37, 228});
    fill_rect(ren_, W - 272, 58, 262, H - 64, grove ? Rgba{34, 20, 45, 230} : Rgba{14, 26, 37, 228});
    if (grove) {
        fill_rect(ren_, 10, 58, 262, 2, {111, 198, 238});
        fill_rect(ren_, W - 272, 58, 262, 2, {214, 125, 221});
    }
    const std::string title = lobby_tab_ == 1 ? tr("Game loadout")  // [U-698]
                              : net_.spectator ? tr("WATCHING — the match starts when the lobby owner starts it")  // [U-584]
                              : banning      ? tr("BAN PHASE — choose a champion to ban")
                              : all_random   ? tr("ALL RANDOM — champions are drawn at the start")
                              : random_god   ? tr("RANDOM CHAMPIONS — the server draws yours; you may reroll")
                                             : tr("Choose a champion");
    // [U-698][U-700] the lobby's tabs: the game loadout (version, map, packs, mode, rules) and the champion select
    if (chrome::tab(ren_, ui_, 16, 8, 124, 30, tr("Game loadout"), lobby_tab_ == 1)) lobby_tab_ = 1;
    if (chrome::tab(ren_, ui_, 144, 8, 122, 30, tr("Champions"), lobby_tab_ == 0)) lobby_tab_ = 0;
    const float heading_w = W - (net_.lobby_timer_s > 0 ? 576 : 304);
    display_text(ren_, 288, 4, title, heading_w, banning ? Rgba{244, 139, 117} : Rgba{240, 194, 122}, 24);
    if (!gs_small || !setup_open) {
        const std::string sub = net_.server_motd.empty() ? net_.server_name : std::format("{}  ·  {}", net_.server_name, net_.server_motd);
        text_fit(ren_, 288, 36, grove ? game.version.name + "  ·  " + sub : sub, heading_w, grove ? Rgba{192, 182, 218} : Rgba{162, 185, 197});
    }
    // [U-276] the pick timer of the server
    if (net_.lobby_timer_s > 0) {
        const int left = std::max(0, net_.lobby_timer_s - int(now_s_ - net_.lobby_timer_at));
        // [U-623] a server that lets the time run out without ending the champion select: it stays at 0
        const std::string t = left == 0 && !net_.pick_timeout_ends ? tr("Pick time is over: the match starts when everyone has picked")
                                                                   : std::format("{} {} s", banning ? tr("Ban time left:") : tr("Pick time left:"), left);  // [U-636]
        text_fit(ren_, W - 266, 16, t, 248, left <= 10 ? Rgba{255, 129, 100} : Rgba{240, 194, 122}, 1.8f);
    }
    // [U-422] am I the lobby owner? (the "host" flag of my lobby slot; it can be handed over)
    bool i_own = false;
    for (const auto& s : net_.lobby)
        if (s.id == net_.my_id && s.host) i_own = true;
    // ---- teams (mine left, the other right), bans under them ([U-695] a mode with more teams: the others under each other on the
    // right, smaller)
    const int nteams = mode_team_count();
    auto draw_team = [&](int team, float x, float y0 = 60, bool small = false) {
        const std::string head = team == 0 ? tr("FIRE NATION") : team == 1 ? tr("EARTH NATION") : trf("TEAM {}", team + 1);
        const Rgba crest = team < 2 ? (team == 0 ? hex(0xf19c73) : hex(0x88cfa3)) : view_->team_colour(int(team_of_index(team)));
        fill_rect(ren_, x, y0 + 2, 3, small ? 13 : 19, crest);
        text_fit(ren_, x + 10, y0 + 4, head, 230, crest, small ? 1.25f : 1.63f);
        float y = y0 + (small ? 18 : 26);
        for (const auto& s : net_.lobby) {
            if (s.team != team) continue;
            if (small) {  // (one line: the name and the champion)
                fill_rect(ren_, x, y, 250, 20, s.id == net_.my_id ? Rgba{31, 57, 64} : Rgba{22, 37, 48});
                text(ren_, x + 6, y + 4, fit_text(std::format("{}{} — {}{}", s.host ? "* " : "", s.name, known(s.champ) ? tr(roster[std::size_t(s.champ)].name) : tr("picking…"),
                                                              s.ready ? " — " + tr("ready") : std::string()), 238), {225, 225, 235});
                y += 22;
                continue;
            }
            fill_rect(ren_, x, y, 250, 54, s.id == net_.my_id ? Rgba{31, 57, 64} : Rgba{22, 37, 48});
            if (known(s.champ)) {
                if (SDL_Texture* t = res_.champion_icon(s.champ, "")) {
                    const SDL_FRect d{x + 3, y + 3, 48, 48};
                    SDL_RenderTexture(ren_, t, nullptr, &d);
                } else {
                    view_->draw_icon(s.champ, x + 3, y + 3, 48, false);
                }
            }
            const bool owner_button = i_own && s.id != net_.my_id && !s.bot;
            const bool swap_button = positions_allowed() && s.position <= 5 && s.id != net_.my_id && s.team == pick_team_ && !net_.spectator;
            const bool queue_state = net_.queue_mode && !s.plays;
            if (s.ready) fill_rect(ren_, x, y, 3, 54, {101, 208, 182});
            const float name_w = swap_button || s.lp >= 0 ? 119 : 182;
            text_fit(ren_, x + 58, y + 5, std::format("{}{}", s.host ? "★ " : "", s.name), name_w, {244, 238, 223}, 1.15f);
            text_fit(ren_, x + 58, y + 22, known(s.champ) ? tr(roster[std::size_t(s.champ)].name) : tr("picking…"), queue_state && swap_button && s.lp >= 0 ? 54 : queue_state || (swap_button && s.lp >= 0) ? 118 : 182, {164, 192, 201});
            if (s.ready) text_fit(ren_, x + 58, y + 38, tr("ready"), 40, {101, 208, 182});
            if (known(s.ban)) text_fit(ren_, x + 148, y + 38, trf("Ban: {}", tr(roster[std::size_t(s.ban)].name)), owner_button ? 36 : 96, {255, 149, 124});
            if (s.lp >= 0) text_fit(ren_, x + 180, y + (swap_button ? 22 : 6), tr_rank(net::tier_name(s.lp)), 64, {240, 194, 122});
            if (owner_button && button(ren_, ui_, x + 186, y + 34, 60, 18, tr("owner"))) net_.send_transfer_owner(s.id);
            if (queue_state) text_fit(ren_, x + (swap_button && s.lp >= 0 ? 116 : 182), y + 22, s.queued ? tr("queued") : tr("waiting"), 62, {162, 185, 197});
            if (positions_allowed() && s.position <= 5) {  // [sec-roles] [U-687] an ally's position (the other team's are hidden), a swap ask
                const std::string ps = tr(lol::kPositionNames[s.position]) + (s.position2 <= 5 ? " / " + tr(lol::kPositionNames[s.position2]) : std::string());
                text_fit(ren_, x + 102, y + 38, ps, known(s.ban) ? 42 : owner_button ? 80 : 140, {150, 210, 255});
                if (s.id != net_.my_id && s.team == pick_team_ && !net_.spectator) {
                    const bool asked_me = s.swap_ask == net_.my_id;
                    bool mine_ask = false;
                    for (const auto& m : net_.lobby) mine_ask = mine_ask || (m.id == net_.my_id && m.swap_ask == s.id);
                    if (button(ren_, ui_, x + 186, y + 4, 60, 16, asked_me ? tr("accept swap") : mine_ask ? tr("asked") : tr("swap"), asked_me))
                        net_.send_swap(s.id);
                }
            }
            y += 58;
        }
        // [U-752] the bots that fill this team's empty places, each with its level (like League's custom lobby): the owner picks it
        // (left click: the next level, right click: the one before); everyone sees it
        if (!net_.queue_mode && std::size_t(team) < net_.bot_levels.size()) {
            static constexpr Rgba kLevelColour[] = {{150, 220, 150}, {170, 220, 120}, {230, 220, 140}, {255, 170, 90}, {255, 110, 110}};
            const auto& lv = net_.bot_levels[std::size_t(team)];
            int humans = 0;
            for (const auto& s : net_.lobby) humans += s.team == team && s.plays;
            const float h = small ? 20 : 24;
            for (int k = 0; k + humans < int(lv.size()); ++k) {
                const int l = std::clamp(int(lv[std::size_t(k)]), 0, int(BotLevel::Count) - 1);
                fill_rect(ren_, x, y, 250, h, {22, 37, 48});
                fill_circle(ren_, x + 10, y + h / 2, 3, kLevelColour[std::min<std::size_t>(l, std::size(kLevelColour) - 1)]);
                text(ren_, x + 20, y + (h - 12) / 2, fit_text(trf("Bot {}", k + 1), 104), {170, 170, 190});
                const std::string name = tr(kBotLevelNames[l]);
                if (i_own) {
                    if (button(ren_, ui_, x + 112, y + 2, 134, h - 4, fit_text(name, 128)))
                        net_.send_bot_level(std::uint8_t(team), std::uint8_t(k), BotLevel((l + 1) % int(BotLevel::Count)));
                    if (hover(ui_, x + 112, y + 2, 134, h - 4) && ui_.rclicked)
                        ui_.rclicked = false, net_.send_bot_level(std::uint8_t(team), std::uint8_t(k), BotLevel((l + int(BotLevel::Count) - 1) % int(BotLevel::Count)));
                } else {
                    text(ren_, x + 116, y + (h - 12) / 2, fit_text(name, 128), kLevelColour[std::min<std::size_t>(l, std::size(kLevelColour) - 1)]);
                }
                y += h + 2;
            }
        }
        return y;
    };
    // [U-752] Leave room for chat and the map controls even when a mode adds teams.
    const float chat_y = std::min(434.f, H - (positions_allowed() && !net_.spectator ? 290.f : 180.f));
    const bool all_button = i_own && !net_.queue_mode && !net_.bot_levels.empty() && !net_.spectator;
    auto team_list = [&](bool mine, float x, float bottom, float& scroll) {
        const float height = std::max(32.f, bottom - 60);
        const bool over = hover(ui_, x, 60, 250, height);
        if (over) scroll -= ui_.wheel * 36;
        const auto included = [&](int t) { return mine == (t == pick_team_); };
        const bool small = !mine && nteams > 2;
        float content = 0;
        for (int t = 0; t < nteams; ++t) {
            if (!included(t)) continue;
            content += small ? 24 : 26;
            int players = 0;
            for (const auto& seat : net_.lobby)
                if (seat.team == t) content += small ? 22 : 58, players += seat.plays;
            if (!net_.queue_mode && std::size_t(t) < net_.bot_levels.size())
                content += float(std::max(0, int(net_.bot_levels[std::size_t(t)].size()) - players)) * (small ? 22.f : 26.f);
        }
        scroll = std::clamp(scroll, 0.f, std::max(0.f, content - height));
        const SDL_Rect clip{int(x), 60, 250, int(height)};
        SDL_SetRenderClipRect(ren_, &clip);
        const float old_x = ui_.mx;
        if (!over) ui_.mx = -1e6f;
        float y = 60 - scroll;
        for (int t = 0; t < nteams; ++t)
            if (included(t)) y = draw_team(t, x, y, small) + (small ? 6.f : 0.f);
        ui_.mx = old_x;
        SDL_SetRenderClipRect(ren_, nullptr);
        if (content > height) fill_rect(ren_, x + 247, 60 + scroll * height / content, 3, height * height / content, {200, 180, 120});
        return std::min(y, 60 + height);
    };
    const float my_team_end = team_list(true, 16, chat_y - (all_button ? 58 : 30), own_team_scroll_);
    // [U-752] every bot's level at once (the owner; a practice game remembers it for the next one)
    if (all_button) {
        // A remote server can have a different default from the last local practice.
        int all = -1;
        bool mixed = false;
        for (const auto& team : net_.bot_levels)
            for (BotLevel level : team) {
                if (all < 0) all = int(level);
                mixed |= all != int(level);
            }
        if (all < 0) all = int(kDefaultBotLevel);
        const std::string label = trf("All bots: {}", mixed ? tr("Mixed") : tr(kBotLevelNames[all]));
        const bool l = button(ren_, ui_, 16, my_team_end + 4, 250, 24, fit_text(label, 240)), r = hover(ui_, 16, my_team_end + 4, 250, 24) && ui_.rclicked;
        if (l || r) {
            if (r) ui_.rclicked = false;
            set_.bot_level = (int(all) + (r ? int(BotLevel::Count) - 1 : 1)) % int(BotLevel::Count);
            set_.save();
            net_.send_bot_level(255, 255, BotLevel(set_.bot_level));
        }
    }
    team_list(false, W - 266, H - (net_.queue_mode ? 342 : 372), other_teams_scroll_);
    if (positions_allowed() && !net_.spectator) {  // [sec-roles] [U-687] League: my position, first (left click) and second (right click) choice
        const float py0 = H - 82 - 112;  // ([cmp-lol] two buttons a row: the names fit)
        text(ren_, 16, py0, fit_text(tr("Position (left: first, right: second):"), 250), {255, 220, 140});
        std::string tip;
        for (int p = 0; p < int(lol::Position::Count); ++p) {
            const float bx = 16 + float(p % 2) * 126, by = py0 + 16 + float(p / 2) * 26;
            const std::string label = std::format("{}{}", pick_pos2_ == p ? "2: " : "", tr(lol::kPositionNames[p]));
            if (button(ren_, ui_, bx, by, 122, 22, fit_text(label, 118), pick_pos_ == p)) {
                pick_pos_ = p;
                if (pick_pos2_ == p) pick_pos2_ = 255;
                send_pick();
            }
            if (hover(ui_, bx, by, 122, 22)) {
                tip = std::format("{}: {}", tr(lol::kPositionNames[p]), tr(lol::kPositionHints[p]));
                if (ui_.rclicked && p != pick_pos_) pick_pos2_ = pick_pos2_ == p ? 255 : p, ui_.rclicked = false, send_pick();
            }
        }
        if (!tip.empty()) text(ren_, 16, py0 + 96, fit_text(tip, 250), {190, 190, 210});
    }
    if (button(ren_, ui_, 16, H - 46, 250, 32, tr("Switch team"), false, !fixed_queue)) pick_team_ = (pick_team_ + 1) % nteams, send_pick();
    if (const int left = rule_value(RuleKey::GodRerolls) / 100 - rerolls_used_; random_god && left > 0 && pick_champ_ >= 0 &&  // [U-690] (sec-smite)
                                                                                 button(ren_, ui_, 16, H - 118, 250, 30, std::format("{} ({})", tr("Reroll my champion"), left)))
        ++rerolls_used_, net_.send_pick(pick_team_, -2, pick_q_, pick_f_, pick_g_, ready_, pick_for_server(pick_loadout_));
    // [U-429] the travel companion (recall) — also in Options → Game; sent when the match starts
    if (grove) {
        chrome::rule(ren_, 18, H - 79, 246);
        text_fit(ren_, 21, H - 69, std::format("{}   ·   {}", game.game.name, game.version.id), 237, {185, 184, 218}, 1.24f);
    } else if (button(ren_, ui_, 16, H - 82, 250, 30, std::format("{}: {}", tr("Companion"), tr(kCompanionNames[std::size_t(std::clamp(set_.companion, 0, int(CompanionKind::Count) - 1))])), false))
        set_.companion = (std::clamp(set_.companion, 0, 5) + 1) % int(CompanionKind::Count), set_.save();

    // [U-776] Keep the roster and the selected champion visible at once.
    // Less common filters share a drawer with an explicit reset.
    const float stage_w = W >= 1100 ? std::clamp((W - 580) * .40f, 210.f, 615.f) : 0.f;
    const float gx = 288, gw = std::max(1.f, W - 576 - stage_w);
    static bool filters = false;
    static const char* kEl[] = {"Water", "Earth", "Fire", "Air", "Non-bender"};
    const auto previous_query = search_;
    // Family membership comes from editions.tsv independently of old.txt.
    const bool editions = grove && cur_map().id == game.version.map && (!game.old.empty() || !game.editions.empty());
    const bool legacy_filters = editions && !game.old.empty();
    const auto edition_of = [&](int id) -> const games::Edition* {
        return editions && !game.editions.empty() && known(id) ? game.edition(Resources::champion_id(id)) : nullptr;
    };
    const auto* family = edition_of(pick_champ_);
    const auto in_family = [&](int id) {
        const auto* entry = edition_of(id);
        return family && entry && family->family == entry->family;
    };
    int family_count = 0;
    if (family) for (int i=0; i<int(roster.size()); ++i)
        if (champion_available(i) && in_family(i)) ++family_count;
    if (filter_edition_ == 3 ? family_count < 2 : !legacy_filters) filter_edition_ = 0;
    if (league_combat()) filter_element_ = -1, filter_non_mage_ = false, filter_avatar_ = 0;
    const auto legacy = [&](int id) { return game.old.contains(Resources::champion_id(id)); };
    const int active = (filter_role_ >= 0) + (filter_element_ >= 0) + filter_non_mage_ + (filter_avatar_ != 0) + (filter_edition_ != 0);
    const float chip = std::min(106.f, gw * .27f);
    text_field(ren_, ui_, 50, gx, 82, gw - chip * 2 - 12, search_, tr("Search"));
    if (previous_query != search_) grid_scroll_ = 0;
    if (button(ren_, ui_, gx + gw - 2 * chip - 6, 82, chip, 28, tr("Favourites"), filter_fav_))
        filter_fav_ = !filter_fav_, grid_scroll_ = 0;
    if (button(ren_, ui_, gx + gw - chip, 82, chip, 28, active ? trf("Filters ({})", active) : tr("Filters"), filters || active))
        filters = !filters;
    float y = 118;
    if (legacy_filters) {
        const float width = (gw-8)/3;
        const char* labels[] = {"All", "Old", "New"};
        for (int k = 0; k < 3; ++k)
            if (button(ren_, ui_, gx + k*(width+4), y, width, 27, tr(labels[k]), filter_edition_ == k))
                filter_edition_ = k, grid_scroll_ = 0;
        y += 32;
    }
    const auto reset = [&] {
        filter_edition_ = 0;
        search_.clear();
        filter_role_ = filter_element_ = -1;
        filter_avatar_ = 0;
        filter_non_mage_ = filter_fav_ = false;
        grid_scroll_ = 0;
    };
    if (filters) {
        const int columns = std::clamp(int(gw / 89), 3, 6);
        const float width = (gw + 4) / columns;
        int n = 0;
        auto filter = [&](const std::string& label, bool on) {
            const float bx = gx + float(n % columns) * width, by = y + float(n / columns) * 28;
            ++n;
            if (!button(ren_, ui_, bx, by, width - 4, 24, label, on)) return false;
            grid_scroll_ = 0;
            return true;
        };
        if (filter(tr("All"), !active && !filter_fav_ && search_.empty())) reset();
        for (int role = 0; role <= int(Role::Support); ++role)
            if (filter(tr(role_name(Role(role))), filter_role_ == role)) filter_role_ = filter_role_ == role ? -1 : role;
        if (!league_combat()) {
            for (int el = 0; el < 5; ++el)
                if (filter(tr(kEl[el]), filter_element_ == el)) filter_element_ = filter_element_ == el ? -1 : el;
            if (filter(tr("Non-mages"), filter_non_mage_)) filter_non_mage_ = !filter_non_mage_;
            if (filter(tr("Avatars"), filter_avatar_ == 1)) filter_avatar_ = filter_avatar_ == 1 ? 0 : 1;
            if (filter(tr("Dark Avatars"), filter_avatar_ == 2)) filter_avatar_ = filter_avatar_ == 2 ? 0 : 2;
        }
        y += 28 * ((n + columns - 1) / columns);
    }
    const auto needle = fold(search_);

    // ---- the grid, alphabetical
    std::vector<int> list;
    for (int i = 0; i < int(roster.size()); ++i) {
        const ChampionDef& c = roster[std::size_t(i)];
        if (!res_.matches_champion(i, needle)) continue;
        if (filter_role_ >= 0 && int(c.role) != filter_role_) continue;
        if (filter_edition_ == 3 && !in_family(i)) continue;
        if ((filter_edition_ == 1 || filter_edition_ == 2) && legacy(i) != (filter_edition_ == 1)) continue;
        if (filter_element_ >= 0 && int(c.element) != filter_element_) continue;
        if (filter_non_mage_ && c.mage) continue;
        if (filter_fav_ && !set_.prefs(c.name).favourite) continue;
        if (filter_avatar_ == 1 && !(c.avatar && !c.dark)) continue;
        if (filter_avatar_ == 2 && !(c.avatar && c.dark)) continue;
        if (!champion_available(i)) continue;  // [U-698] not in this match (the version / mode / rules / a patch: champions)
        list.push_back(i);
    }
    std::ranges::sort(list, [&](int a, int b) {
        const auto& left = tr(roster[std::size_t(a)].name);
        const auto& right = tr(roster[std::size_t(b)].name);
        if (left == right) return editions && legacy(a) && !legacy(b);
        if (!editions) return left < right;
        // Compare numeric patch components as numbers (9.9 precedes 9.14).
        const auto digit = [](char c) { return c >= '0' && c <= '9'; };
        std::size_t i = 0, j = 0;
        while (i < left.size() && j < right.size()) {
            if (digit(left[i]) && digit(right[j])) {
                const std::size_t p = i, q = j;
                while (i < left.size() && digit(left[i])) ++i;
                while (j < right.size() && digit(right[j])) ++j;
                if (i - p != j - q) return i - p < j - q;
                if (const int cmp = left.compare(p, i - p, right, q, j - q)) return cmp < 0;
            } else {
                if (left[i] != right[j]) return left[i] < right[j];
                ++i, ++j;
            }
        }
        return left.size() < right.size();
    });
    text_fit(ren_, gx, y + 5, list.size() == 1 ? tr("1 champion") : trf("{} champions", list.size()), gw - 88, {162, 185, 197}, 1.14f);
    if ((!needle.empty() || active || filter_fav_) && button(ren_, ui_, gx + gw - 82, y, 82, 23, tr("Reset"))) reset();
    y += 32;
    const int cols = std::max(1, int((gw - 6) / 76));
    const float cell = (gw - 6) / cols, row_h = 110;
    // [U-596] the grid has its own place: down to the pick panel (which keeps up to ~250 px for itself), clipped, scrolled by the wheel
    const float grid_rows = float((int(list.size()) + cols - 1) / cols);
    const bool panel = pick_champ_ >= 0 && !banning;
    const float min_grid = std::clamp(H - y - (panel ? 150.f : 52.f), 28.f, row_h);
    const float grid_bot = std::max(y + min_grid, std::min(y + grid_rows * row_h, panel ? H - 52 - std::min({pick_panel_h_, 250.f, H * 0.36f}) : H - 52));
    const bool over_grid = hover(ui_, gx, y, gw, grid_bot - y);
    if (over_grid) grid_scroll_ -= ui_.wheel * 50;
    grid_scroll_ = std::clamp(grid_scroll_, 0.f, std::max(0.f, grid_rows * row_h - (grid_bot - y)));
    const SDL_Rect gclip{int(gx - 3), int(y - 3), int(gw + 3), int(grid_bot - y + 3)};
    SDL_SetRenderClipRect(ren_, &gclip);
    const bool grid_click = ui_.clicked, grid_rclick = ui_.rclicked;
    if (!over_grid) ui_.clicked = ui_.rclicked = false;  // (icons scrolled out of the place are not clickable)
    int hovered = -1;
    res_.load_budget(3);  // [U-636] new icons: a few a frame (all ~80 at once stalled the first frame ~260 ms)
    for (std::size_t k = 0; k < list.size(); ++k) {
        const int i = list[k];
        const ChampionDef& c = roster[std::size_t(i)];
        const float cx = gx + float(int(k) % cols) * cell + (cell - 68) / 2, cy = y + float(int(k) / cols) * row_h - grid_scroll_;
        if (cy + row_h < y || cy > grid_bot) continue;
        bool taken = false, banned = false;
        for (const auto& s : net_.lobby) {
            if (s.id != net_.my_id && s.champ == i) taken = true;
            if (s.ban == i) banned = true;
        }
        if (SDL_Texture* t = res_.champion_icon(i, set_.prefs(c.name).skin)) {
            const SDL_FRect d{cx, cy, 68, 68};
            SDL_RenderTexture(ren_, t, nullptr, &d);
            if (taken || banned) fill_rect(ren_, cx, cy, 68, 68, {0, 0, 0, 170});
        } else {
            view_->draw_icon(i, cx, cy, 68, taken || banned);
        }
        const bool hot = over_grid && hover(ui_, cx - 2, cy - 2, 72, row_h - 5);
        if (hot) rect(ren_, cx - 2, cy - 2, 72, 72, {101, 208, 182});
        if (pick_champ_ == i || ban_pick_ == i) rect(ren_, cx - 2, cy - 2, 72, 72, banning ? Rgba{255, 90, 90} : Rgba{255, 220, 120});
        if (set_.prefs(c.name).favourite) text(ren_, cx + 48, cy + 4, "★", {255, 222, 126}, 1.45f);
        if (banned || taken) text_fit(ren_, cx + 5, cy + 30, banned ? tr("BANNED") : tr("Taken"), 58, {255, 180, 138});
        if (editions && legacy(i)) {
            fill_rect(ren_, cx, cy + 50, 37, 18, {32, 24, 21, 233});
            text_fit(ren_, cx + 3, cy + 54, tr("Old"), 31, {246, 202, 132});
        }
        const std::vector<std::string> nm = wrap_lines(tr(c.name), cell - 6);  // [U-596] the whole name (two lines at most)
        for (std::size_t l = 0; l < std::min<std::size_t>(nm.size(), 2); ++l)
            text(ren_, cx + 34 - std::min(text_w(nm[l]), cell - 6) / 2, cy + 74 + float(l) * 14, fit_text(nm[l], cell - 6), hot || i == pick_champ_ ? Rgba{245, 240, 222} : Rgba{180, 200, 208});
        const bool picked = control(ren_, ui_, cx - 2, cy - 2, 72, row_h - 5, !taken && !banned);
        if (hot) {
            if (over_grid && !banning && !ready_) hovered = i;  // [U-647] (locked in: my champion stays)
            if (ui_.rclicked) {  // [U-180] right click = favourite
                set_.prefs(c.name).favourite = !set_.prefs(c.name).favourite;
                set_.save();
                ui_.rclicked = false;
            }
            if (picked) {
                ui_.focus = -1;
                if (banning) ban_pick_ = i;
                else if (ready_ && i != pick_champ_) status_ = tr("Locked in: press Ready! again to change the champion");  // [U-636]
                else pick_champion(i);
            }
        }
    }
    SDL_SetRenderClipRect(ren_, nullptr);
    res_.load_budget(-1);
    if (hovered != stage_hover_) stage_hover_ = hovered, stage_hover_at_ = now_s_;  // [U-647]
    if (hovered >= 0) view_->preload_lobby_model(hovered, set_.prefs(roster[std::size_t(hovered)].name).skin, now_s_);  // [U-669] read while it is hovered
    if (!over_grid) ui_.clicked = grid_click, ui_.rclicked = grid_rclick;
    if (grid_rows * row_h > grid_bot - y) {  // scroll bar
        const float vis = (grid_bot - y) / (grid_rows * row_h);
        fill_rect(ren_, gx + gw - 5, y, 4, grid_bot - y, {34, 54, 65});
        fill_rect(ren_, gx + gw - 5, y + (grid_bot - y) * (grid_scroll_ / (grid_rows * row_h)), 4, (grid_bot - y) * vis, {101, 208, 182});
    }
    if (list.empty() && !roster.empty()) text_fit(ren_, gx, y + 12, tr("No matches"), gw - 8, {240, 194, 122}, 1.5f);
    if (roster.empty()) {  // [U-769] no champion in this lobby (no champion is built in): why, and the packs that carry champions
        float ny = y + 10;
        text(ren_, gx, ny, fit_text(tr("No champions: add a champion pack"), gw, 2), {255, 200, 120}, 2), ny += 34;
        text(ren_, gx, ny, fit_text(tr("The champions come from the lobby's packs (Game loadout, 3 Resource packs) and own champions."), gw), {200, 200, 210});
        ny += 26;
        const std::string def = default_lobby_packs();
        if (game.enabled() || def.empty()) {
            text(ren_, gx, ny, fit_text(tr("No pack of this game carries champions (resourcepacks/<pack>/champions_data/)."), gw), {255, 150, 120});
        } else if (i_own && !net_.queue_mode && !net_.spectator) {
            const std::string label = trf("Use the default packs: {}", def);
            if (button(ren_, ui_, gx, ny, std::min(gw, text_w(label) + 24), 30, fit_text(label, gw - 16)))
                net_.send_lobby_setup(std::max(0, map_index(cur_map().id)), int(net_.ruleset), int(net_.mode), int(net_.features), int(net_.preset), -1, "", def,
                                      "", net_.lobby_parts);
        } else {
            text(ren_, gx, ny, fit_text(trf("The lobby owner can add the default packs: {}", def), gw), {200, 200, 210});
        }
    }
    if (banning && button(ren_, ui_, gx, H - 48, 220, 34, tr("Ban this champion"), false, ban_pick_ >= 0)) net_.send_ban(ban_pick_);

    // ---- [U-548][U-647] the stage: my champion (or the one I hover in the grid) big and animated in the middle, allies at the sides
    if (stage_w > 0) {
        const float sx0 = gx + gw + 10, sw = stage_w - 14, sy0 = 66, sh = H - sy0 - 56;
        sweep_.stage = {sx0, sy0, sw, sh};  // [U-668] (EM_PICK_SWEEP)
        fill_rect(ren_, sx0, sy0, sw, sh, {15, 28, 40, 219});
        rect(ren_, sx0, sy0, sw, sh, {59, 87, 101});
        const SDL_Rect sclip{int(sx0), int(sy0), int(sw), int(sh)};
        SDL_SetRenderClipRect(ren_, &sclip);
        // A pack can supply a portrait-format backdrop independently of its menu.
        // The large pack painting can arrive after joining. Use the already
        // visible valley as the fallback until its decode is complete.
        res_.load_async(true);
        SDL_Texture* scene = res_.texture("screens/stage.png");
        res_.load_async(false);
        if (!scene) scene = res_.texture("screens/menu.png");
        if (scene) {
            float tw = 0, th = 0;
            if (SDL_GetTextureSize(scene, &tw, &th) && tw > 0 && th > 0) {
                const float k = std::max(sw / tw, sh / th);
                const SDL_FRect dst{sx0 + (sw - tw*k) * .68f, sy0 + (sh - th*k) / 2, tw*k, th*k};
                SDL_RenderTexture(ren_, scene, nullptr, &dst);
                fill_rect(ren_, sx0, sy0, sw, sh, hex(0x061625, 135));
            }
        }
        const float cx = sx0 + sw / 2, floor_y = sy0 + sh * .81f;
        const float ppm = std::min(sw * .90f, sh * .377f);
        const float base = std::min(sw * .47f, sh * .34f);
        soft_disc(ren_, cx, sy0 + sh * .49f, sw * .77f, sh * .53f, {124, 171, 170, 87});
        fill_ellipse(ren_, cx, floor_y, base, base * .23f, hex(0x10232f, 226), 72);
        ellipse(ren_, cx, floor_y, base, base * .23f, hex(0xd3be88, 177), 72);
        ellipse(ren_, cx, floor_y, base * .93f, base * .20f, hex(0x8ac7bc, 110), 72);
        int my_team = 0;
        for (const auto& s : net_.lobby)
            if (s.id == net_.my_id) my_team = s.team;
        struct Place { float dx, dy, scale; std::uint8_t shade; };
        static constexpr Place kPlaces[] = {{-0.30f, -0.11f, 0.5f, 170}, {0.30f, -0.11f, 0.5f, 170}, {-0.15f, -0.20f, 0.4f, 120}, {0.15f, -0.20f, 0.4f, 120}, {-0.42f, -0.02f, 0.45f, 150}, {0.42f, -0.02f, 0.45f, 150}};
        std::vector<std::pair<int, const net::LobbySlot*>> allies;
        for (const auto& s : net_.lobby)
            if (s.team == my_team && s.id != net_.my_id && known(s.champ) && allies.size() < std::size(kPlaces)) allies.push_back({int(allies.size()), &s});
        for (auto it = allies.rbegin(); it != allies.rend(); ++it) {  // the far ones first
            const Place& p = kPlaces[std::size_t(it->first)];
            const float ax = cx + p.dx * sw, ay = floor_y + p.dy * sh;
            fill_ellipse(ren_, ax, ay, 0.45f * ppm * p.scale, 0.14f * ppm * p.scale, {0, 0, 0, 90}, 20);
            view_->draw_lobby_model(it->second->champ, "", ax, ay, ppm * p.scale, sw * 0.4f, now_s_, p.shade);
            const std::string nm = fit_text(it->second->name, 150);
            text(ren_, ax - text_w(nm) / 2, ay + 8, nm, {200, 200, 215});
        }
        // [U-647] the champion hovered in the grid for a moment is shown in my place; a new one casts, lock-in attacks, the mouse on it casts.
        // [U-668] Going back to my pick waits that moment too: the gap between two icons flipped the stage to my champion and on to the
        // next one (two swaps and casts per icon as the mouse went over the grid)
        const int shown = now_s_ - stage_hover_at_ > 0.12 ? (stage_hover_ >= 0 ? stage_hover_ : pick_champ_) : stage_champ_;
        if (shown != stage_champ_) stage_champ_ = shown, stage_anim_ = "cast", stage_anim_at_ = now_s_, preview_take_ = -1;
        if (known(shown)) {  // me, in front, big, with my skin
            const auto& skin = set_.prefs(roster[std::size_t(shown)].name).skin;
            if (preview_skin_ != skin) {
                preview_skin_ = skin;
                preview_take_ = -1;
                stage_anim_.clear();
            }
            if (game.enabled() && sh >= 250 && !ready_ && !overlay && !accept_open) {
                const auto& clips = view_->lobby_takes(shown, skin);
                if (!clips.empty()) {
                    const int count = int(clips.size());
                    const float x = sx0 + 5, y = sy0 + 6;
                    if (preview_take_ >= count) preview_take_ = -1;
                    const bool prev = button(ren_, ui_, x, y, 27, 24, "<", false);
                    const bool next = button(ren_, ui_, x + sw - 37, y, 27, 24, ">", false);
                    const int wheel = hover(ui_, x, y, sw - 10, 24) && ui_.wheel ? (ui_.wheel > 0 ? -1 : 1) : 0;
                    if (prev || next || wheel) {
                        const int delta = prev ? -1 : next ? 1 : wheel;
                        if (preview_take_ < 0 && delta < 0) preview_take_ = 0;
                        preview_take_ = (preview_take_ + count + delta) % count;
                        stage_anim_ = "@" + clips[std::size_t(preview_take_)];
                        stage_anim_at_ = now_s_;
                        ui_.wheel = 0;
                    }
                    const std::string label = preview_take_ < 0 ? trf("{} animations", count) :
                        std::format("{}/{}  {}", preview_take_ + 1, count, clips[std::size_t(preview_take_)]);
                    if (button(ren_, ui_, x + 30, y, sw - 70, 24, label, preview_take_ >= 0)) {
                        preview_take_ = preview_take_ >= 0 ? -1 : 0;
                        stage_anim_ = preview_take_ < 0 ? "idle" : "@" + clips.front();
                        stage_anim_at_ = now_s_;
                    }
                }
            }
            soft_disc(ren_, cx, floor_y, base*.8f, base*.16f, hex(0x030916, 224));
            const SDL_FRect box = view_->draw_lobby_model(shown, set_.prefs(roster[std::size_t(shown)].name).skin, cx, floor_y, ppm, sw - 8,
                                                          now_s_, shown == pick_champ_ ? 255 : 210, stage_anim_, stage_anim_at_, .16f, .14f);
            const bool on = hover(ui_, box.x + box.w * 0.25f, box.y + box.h * 0.2f, box.w * 0.5f, box.h * 0.75f);
            if (on && !stage_mouse_on_ && preview_take_ < 0) stage_anim_ = "cast", stage_anim_at_ = now_s_;
            stage_mouse_on_ = on;
            const auto nm = fit_text(tr(roster[std::size_t(shown)].name), sw - 8, 2);
            text(ren_, cx - text_w(nm, 2) / 2, sy0 + sh * .91f, nm, shown == pick_champ_ ? Rgba{255, 225, 150} : Rgba{200, 200, 215}, 2);
        } else {
            const auto t = tr("Hover to preview");
            text_fit(ren_, sx0 + 16, sy0 + sh * .47f, t, sw - 32, {162, 185, 197}, 1.45f);
        }
        SDL_SetRenderClipRect(ren_, nullptr);
    }
    // ---- my picks: Q option [U-11], specials F/G [U-71], skin [U-197], loadout [U-177][U-178]
    // The panel sits under the grid in the middle column. Rows wrap; if it is still taller than the space,
    // it scrolls with the mouse wheel and is clipped to its area → nothing ever leaves the screen [U-250].
    const float px0 = gx, pw = gw, ptop = grid_bot + 10, pbot = H - 52;
    if (panel) {
        fill_rect(ren_, px0 - 6, ptop - 6, pw + 12, pbot - ptop + 10, {22, 37, 48, 242});  // [U-596] a panel of its own, readable over the art
        rect(ren_, px0 - 6, ptop - 6, pw + 12, pbot - ptop + 10, {59, 87, 101});
        const bool in_panel = hover(ui_, px0, ptop, pw, pbot - ptop);
        if (in_panel) pick_scroll_ = std::max(0.f, pick_scroll_ - ui_.wheel * 40);
        if (static bool once = false; !once && SDL_getenv("EM_PICK_SCROLL")) once = true, pick_scroll_ = float(std::atof(SDL_getenv("EM_PICK_SCROLL")));  // [fin-ui] (a test: the panel starts scrolled that far; too far = the maximum)
        // [fin-ui][U-673] the wheel (and a test's start value) is clamped BEFORE the panel is laid out, to the height measured last frame:
        // it was clamped only after drawing, so every wheel notch at the maximum drew the panel 40 px too far for one frame and jumped back (the shaking)
        pick_scroll_ = std::clamp(pick_scroll_, 0.f, std::max(0.f, pick_panel_h_ - 12 - (pbot - ptop)));
        // clicks outside the panel must not reach buttons scrolled out of view
        const bool saved_click = ui_.clicked;
        if (!in_panel) ui_.clicked = false;
        const SDL_Rect clip{int(px0), int(ptop), int(pw), int(pbot - ptop)};
        SDL_SetRenderClipRect(ren_, &clip);
        float py = ptop - pick_scroll_;
        const float right = px0 + pw;
        auto wrap = [&](float& bx, float x0, float bw) {
            if (bx + bw > right && bx > x0) bx = x0, py += 26;
            const float at = bx;
            bx += bw + 4;
            return at;
        };
        const ChampionDef& c = roster[std::size_t(pick_champ_)];
        const auto title_line = grove || league_combat() ? std::format("{}   ·   {}", tr(c.name), tr(role_name(c.role)))
                                      : std::format("{}   ·   {}   ·   {}", tr(c.name), tr(role_name(c.role)), tr(kEl[int(c.element)]));
        text_fit(ren_, px0 + 2, py + 2, title_line, pw - 8,
                 mixc(hex(c.colour), {244, 238, 224}, 50), 1.65f);
        py += 26;
        if (family) {
            const char* status = "Model date unconfirmed";
            switch (family->body) {
                case games::BodySource::Base: status = "Base model"; break;
                case games::BodySource::Earlier: status = "Earlier model"; break;
                case games::BodySource::Shared: status = "Shared model"; break;
                case games::BodySource::Fallback: status = "Earlier model missing"; break;
                case games::BodySource::Adapted: status = "Adapted earlier outfit"; break;
                case games::BodySource::Unconfirmed: break;
            }
            const float width = std::min(pw * .48f,156.f);
            const auto label = filter_edition_ == 3 ? tr("All champions") : trf("Editions ({})",family_count);
            if (button(ren_,ui_,px0,py,width,22,fit_text(label,width-8),filter_edition_ == 3,family_count > 1)) {
                filter_edition_ = filter_edition_ == 3 ? 0 : 3;
                if (filter_edition_ == 3) {
                    search_.clear();
                    filter_fav_ = false;
                    filter_role_ = filter_element_ = -1;
                    filter_avatar_ = 0;
                    filter_non_mage_ = false;
                }
                grid_scroll_ = 0;
            }
            const bool unresolved = family->body == games::BodySource::Fallback || family->body == games::BodySource::Unconfirmed;
            text_fit(ren_,px0+width+8,py+4,tr(status),pw-width-10,
                     unresolved ? Rgba{253,193,137} : Rgba{153,219,201});
            py += 26;
        }
        std::string tip;
        if (!q_choices_enabled()) {
            const int fixed = default_q(pick_champ_);
            const SkillDef* kit[] = {&c.p, fixed >= 0 ? &q_options()[std::size_t(fixed)] : nullptr, &c.w, &c.e, &c.r, &c.t, &c.y};
            const int count = int(std::ranges::count_if(kit, [](auto* d) { return d && d->kind != SkillKind::None; }));
            const float size = std::min(40.f, (pw + 5.f) / float(std::max(count, 1)) - 5.f);
            int column = 0;
            for (int slot = 0; slot < int(std::size(kit)); ++slot) {
                if (!kit[slot] || kit[slot]->kind == SkillKind::None) continue;
                const SDL_FRect tile{px0 + float(column++) * (size + 5), py, size, size};
                const auto& skill = *kit[slot];
                if (auto* icon = res_.skill_icon(skill)) SDL_RenderTexture(ren_, icon, nullptr, &tile);
                const bool on = hover(ui_, tile.x, py, size, size);
                rect(ren_, tile.x, py, size, size, on ? Rgba{253, 213, 139} : Rgba{143, 125, 167});
                fill_rect(ren_, tile.x + 1, py + size - 14, 14, 13, {10, 14, 27, 238});
                text(ren_, tile.x + 4, py + size - 12, std::string(1, "PQWERTY"[slot]), {243, 212, 153});
                if (on) tip = tr(skill.name) + "  " + skill_description(skill);
            }
            py += size + 5;
        } else {
            text(ren_, px0, py + 4, "Q:", {255, 220, 140});
            float qx = px0 + 40;
            for (int q = 0; q < int(q_options().size()); ++q)
                if (q_allowed(pick_champ_, q)) {
                    const float at = wrap(qx, px0 + 40, 150);
                    if (button(ren_, ui_, at, py, 150, 22, fit_text(tr(q_options()[std::size_t(q)].name), 146), pick_q_ == q)) pick_q_ = q, send_pick();
                    if (hover(ui_, at, py, 150, 22)) tip = skill_description(q_options()[std::size_t(q)]);
                }
            py += 26;
        }
        if (!mode_summoners_only()) {
            const std::string first = set_.key_name(Action::F), second = set_.key_name(Action::G);
            text_fit(ren_, px0, py + 4, first + "/" + second + ":", 38, {255, 220, 140});  // [U-289] the specials' keys
            float sx = px0 + 40;
            for (int i = 0; i < int(specials().size()); ++i) {
                if (!special_allowed(i, c) || is_summoner_special(i)) continue;  // ([fin-sections] the summoner spells: their own row below)
                const bool f = pick_f_ == i, g = pick_g_ == i;
                // [fin-bending] [U-76] Iron Armour waits for a metalbending special on G (it can only be the second pick)
                const bool locked = !f && !g && !special_after_ok(i, pick_f_ < 0 ? -1 : pick_f_, c);
                const float at = wrap(sx, px0 + 40, 168);
                if (button(ren_, ui_, at, py, 168, 22, fit_text(std::format("{}{}", f ? first + ": " : g ? second + ": " : "", tr(specials()[std::size_t(i)].name)), 164), f || g) && !locked) {
                    if (f) pick_f_ = -1, pick_g_ = special_after_ok(pick_g_, -1, c) ? pick_g_ : -1;
                    else if (g) pick_g_ = -1;
                    else if (pick_f_ < 0) pick_f_ = i;
                    else pick_g_ = i;
                    send_pick();
                }
                if (hover(ui_, at, py, 168, 22)) tip = locked ? tr("Pick a metalbending special on G first") : skill_description(specials()[std::size_t(i)]);
            }
            py += 26;
        }
        // the hovered option's description, in its own line (never on top of buttons). [U-668] The line is always there: it came only
        // while an option was hovered, so the panel grew, the grid over it shrank and both moved under the mouse — off the option the
        // line went, the panel shrank, back on it … every frame (the shaking)
        if (!tip.empty()) text(ren_, px0, py + 2, fit_text(tip, pw), {190, 190, 210});
        py += 18;
        // skins of this champion in my resource pack [U-197][U-200]
        text(ren_, px0, py + 4, tr("Skin:"), {255, 220, 140});
        ChampPrefs& pr = set_.prefs(c.name);
        float kx = px0 + 50;
        const std::string skin_was = pr.skin;
        const auto skins = res_.skins_of(pick_champ_);
        const bool base_skin = pr.skin.empty() || std::ranges::find(skins, pr.skin) == skins.end();
        const auto skin_button = [&](float width, const std::string& label, bool active) {
            width = std::min(width, pw - 50);
            // wrap() advances py, so finish the layout before consuming either coordinate.
            const float at = wrap(kx, px0 + 50, width);
            return button(ren_, ui_, at, py, width, 22, fit_text(label, width - 8), active);
        };
        if (skin_button(90, tr("Base"), base_skin)) pr.skin.clear(), set_.save();
        for (const auto& sk : skins) {
            const auto label = Resources::skin_label(sk, pick_champ_);
            const float width = std::max(120.f, text_w(label) + 16.f);
            if (skin_button(width, label, pr.skin == sk)) pr.skin = sk, set_.save();
        }
        {  // [fin-ui][U-98] my skin of this champion on other players' units
            static constexpr const char* kForce[] = {"My skin on others: by groups", "My skin on others: always", "My skin on others: never"};
            if (skin_button(230, tr(kForce[pr.skin_force]), false)) pr.skin_force = std::int8_t((pr.skin_force + 1) % 3), set_.save();
        }
        if (ready_ && pr.skin != skin_was) send_skin();  // [U-636] already locked in: the server gets the new one
        py += 30;
        // loadout: a saved setup in one click; the full editor only when opened (folded by default)
        if (summoner_picker(ren_, ui_, res_, px0, py, right, c, pick_f_, pick_g_, pick_pos_, set_)) send_pick();  // [fin-sections] [U-575] (the top of the loadout part: seen without scrolling)
        text(ren_, px0, py + 4, tr("Setup:"), {255, 220, 140});
        float ux = px0 + 60;
        if (button(ren_, ui_, wrap(ux, px0 + 60, 70), py, 70, 22, tr("None"), pick_setup_ < 0)) use_setup(-1), send_pick();
        for (int s = 0; s < int(set_.setups.size()); ++s) {
            const float at = wrap(ux, px0 + 60, 150);
            if (button(ren_, ui_, at, py, 150, 22, fit_text(tr(set_.setups[std::size_t(s)].name), 146), pick_setup_ == s))
                use_setup(s), send_pick();
        }
        py += 30;
        const bool classic = classic_loadout_only();
        const auto lo = visible_loadout(pick_loadout_);
        std::string summary;
        if (lo.league.era) summary = perk_icons::summary(lo.league);
        else if (classic) {
            int runes = 0;
            for (const auto& section : lo.classic)
                for (auto count : section) runes += count;
            const auto quints = std::ranges::count_if(lo.quints, [](auto q) { return q >= 0; });
            summary = std::format("{} {}/{} · {} {}/{} · {} {}/{}", tr("Runes"), runes, kClassicSections * kClassicSlots,
                                  tr("Quintessences"), quints, kQuintSlots, tr("Masteries"), mastery_points(lo), kMasteryPoints);
        } else {
            const auto part = [&](LoadoutPart p, const std::string& label, const std::string& value) {
                if (loadout_part_on(p)) summary += (summary.empty() ? "" : "  ·  ") + label + ": " + value;
            };
            part(LoadoutPart::Keystone, tr("Keystone"), lo.keystone >= 0 ? tr(keystones()[std::size_t(lo.keystone)].name) : tr("none"));
            part(LoadoutPart::Tree, tr("Tree"), lo.tree >= 0 ? tr(spec_trees()[std::size_t(lo.tree)].name) : tr("none"));
            if (loadout_part_on(LoadoutPart::Aspects)) part(LoadoutPart::Aspects, tr("Aspects"), aspects_text(pick_champ_, lo.aspects));
        }
        const float tab_width = std::min(150.f, pw * .48f);
        if (button(ren_, ui_, px0, py, tab_width, 22, show_loadout_ ? tr("Loadout ▾") : tr("Loadout ▸"), show_loadout_)) show_loadout_ = !show_loadout_;
        const bool show_aspects = loadout_part_on(LoadoutPart::Aspects);
        if (show_aspects && button(ren_, ui_, px0 + tab_width + 6, py, std::min(120.f, pw - tab_width - 12), 22, tr("Aspects ▸"), show_loadout_ && setup_tab_ == 5)) show_loadout_ = true, setup_tab_ = 5;  // [U-680] [fin-aspects]
        const float inset = show_aspects ? 286.f : tab_width + 10;
        if (pw < inset + (classic ? 300.f : 209.f)) {
            py += 29;
            text_fit(ren_, px0, py + 4, summary, pw - 8, {162, 185, 197});
        } else text_fit(ren_, px0 + inset, py + 6, summary, pw - inset - 8, {200, 200, 215});  // [fin-lang] smaller before cut
        py += 30;
        // how far it can scroll
        const float content = py + pick_scroll_ - ptop;
        pick_panel_h_ = content + 12;
        pick_scroll_ = std::clamp(pick_scroll_, 0.f, std::max(0.f, content - (pbot - ptop)));
        SDL_SetRenderClipRect(ren_, nullptr);
        if (content > pbot - ptop) {  // scroll bar
            const float vis = (pbot - ptop) / content;
            fill_rect(ren_, right - 5, ptop, 4, pbot - ptop, {34, 54, 65});
            fill_rect(ren_, right - 5, ptop + (pbot - ptop) * (pick_scroll_ / content), 4, (pbot - ptop) * vis, {101, 208, 182});
        }
        ui_.clicked = saved_click && !in_panel ? saved_click : ui_.clicked;
    }

    // ---- chat (team = champion-select chat; lobby = server chat) [U-182]
    if (chrome::tab(ren_, ui_, 16, chat_y - 26, 120, 22, tr("Team chat"), chat_channel_ == net::Chat::Team)) chat_channel_ = net::Chat::Team, chat_log_.scroll = 0;
    if (chrome::tab(ren_, ui_, 140, chat_y - 26, 126, 22, tr("Lobby chat"), chat_channel_ == net::Chat::Lobby)) chat_channel_ = net::Chat::Lobby, chat_log_.scroll = 0;
    // (room for the companion button [U-429]; [cmp-lol] and for the League position picker: the chat box covered it, so nobody saw it)
    draw_chat_box(16, chat_y, 250, H - chat_y - (positions_allowed() && !net_.spectator ? 202 : 92), chat_channel_);

    // ---- ready / start / leave
    const float bx = W - 266;
    // [U-420][U-422] the map + rules: the owner changes them (a click = the next one); others see them
    // [U-423] queue mode: each player chooses map + mode for the queue and joins / leaves it
    {
        if (fixed_queue) queue_map_ = map_index(cur_map().id);
        queue_map_ = std::clamp(queue_map_, 0, int(maps().size()) - 1);
        const MapDef& md = net_.queue_mode ? maps()[std::size_t(queue_map_)] : cur_map();
        if (net_.queue_mode) {
            bool queued = false, playing = false;
            for (const auto& s : net_.lobby)
                if (s.id == net_.my_id) queued = s.queued, playing = s.plays;
            const bool can_queue = !fixed_queue || (!net_.spectator && !playing);
            if (button(ren_, ui_, bx, H - 278, 250, 26, std::format("{}: {}", tr("Queue map"), tr(md.name)), false, !queued && !fixed_queue))
                queue_map_ = (queue_map_ + 1) % int(maps().size());
            if (button(ren_, ui_, bx, H - 248, 250, 26, std::format("{}: {}", tr("Mode"), tr(kGameModeNames[queue_rules_])), false, !queued && can_queue))
                queue_rules_ = (queue_rules_ + 1) % int(GameMode::Count);  // [U-454] the queue is map + game mode
            int same = 0;
            for (const auto& s : net_.lobby) same += s.queued && s.q_map == queue_map_ && s.q_rules == queue_rules_;
            if (button(ren_, ui_, bx, H - 218, 250, 30, queued ? std::format("{} ({} {})", tr("Leave the queue"), same, tr("in it"))
                                                              : std::format("{} ({} {})", tr("Find a match"), same, tr("waiting")), queued, can_queue))
                net_.send_queue(!queued, queue_map_, queue_rules_);
        } else if (game.enabled()) {
            fill_rect(ren_,bx,H-308,250,116,{15,32,42,225});
            rect(ren_,bx,H-308,250,116,{65,116,124});
            text_fit(ren_,bx+10,H-298,game.game.name,230,{239,192,116},1.26f);
            text_fit(ren_,bx+10,H-269,game.version.name,230,{156,219,207},1.07f);
            text_fit(ren_,bx+10,H-242,tr(kRuleSetNames[net_.ruleset]),230,{215,224,233});
            if (button(ren_, ui_, bx+8, H-222, 234, 25, tr("Match settings"), setup_open)) lobby_tab_ = 1, setup_section_ = 1;
        } else {
            // [U-695] the League mode preset (a click: the next, a right click: the one before; it brings its own map) and its blocks
            const int np = int(mode_presets().size()), pr = std::min<int>(net_.preset, np - 1);
            if (button(ren_, ui_, bx, H - 308, 186, 26, fit_text(std::format("{}: {}", tr("Mode preset"), tr(mode_presets()[std::size_t(pr)].name)), 180), false, i_own))
                net_.send_lobby_config(map_index(md.id), net_.ruleset, net_.mode, -1, (pr + 1) % np);
            if (i_own && hover(ui_, bx, H - 308, 186, 26) && ui_.rclicked)
                ui_.rclicked = false, net_.send_lobby_config(map_index(md.id), net_.ruleset, net_.mode, -1, (pr + np - 1) % np);
            if (button(ren_, ui_, bx + 190, H - 308, 60, 26, tr("Blocks"), blocks_open_)) blocks_open_ = !blocks_open_;
            if (button(ren_, ui_, bx, H - 278, 250, 26, std::format("{}: {}", tr("Map"), tr(md.name)), false, i_own))
                net_.send_lobby_config((map_index(md.id) + 1) % int(maps().size()), net_.ruleset, net_.mode);
            // [U-454] the game mode (how champions are chosen) and — separately — which systems are on
            if (button(ren_, ui_, bx, H - 248, 250, 26, std::format("{}: {}", tr("Mode"), tr(kGameModeNames[std::min<int>(net_.mode, 2)])), false, i_own))
                net_.send_lobby_config(map_index(md.id), net_.ruleset, (net_.mode + 1) % int(GameMode::Count));
            if (button(ren_, ui_, bx, H - 218, 160, 26, std::format("{}: {}", tr("Systems"), tr(kRuleSetNames[std::min<int>(net_.ruleset, int(RuleSet::Count) - 1)])), false, i_own))
                net_.send_lobby_config(map_index(md.id), (net_.ruleset + 1) % int(RuleSet::Count), net_.mode);
            // [U-478] switchable features (all off by default; a map may switch some on): the owner toggles them
            int on = 0;
            for (int f = 0; f < kFeatureCount; ++f) on += (net_.features >> f) & 1;
            if (button(ren_, ui_, bx + 164, H - 218, 86, 26, std::format("{} {}", tr("Features"), on), features_open_))
                features_open_ = !features_open_;
        }
        {  // [U-596] the map and the mode in words, wrapped (two lines each), just above their buttons
            std::vector<std::string> d = wrap_lines(tr(md.desc), 250);
            d.resize(std::min<std::size_t>(d.size(), 2));
            // ([U-695] a mode preset: its own words instead of the pick mode's)
            const bool pr_on = !net_.queue_mode && net_.preset > 0 && net_.preset < mode_presets().size();
            std::vector<std::string> m = wrap_lines(pr_on ? tr(mode_presets()[net_.preset].desc) : tr(kGameModeDescs[std::min<int>(net_.queue_mode ? queue_rules_ : net_.mode, 2)]), 250);
            m.resize(std::min<std::size_t>(m.size(), 2));
            float dy = (net_.queue_mode ? H - 286 : H - 316) - float(d.size() + m.size()) * 13;
            for (const std::string& l : d) text(ren_, bx, dy, fit_text(l, 250), {170, 180, 200}), dy += 13;
            for (const std::string& l : m) text(ren_, bx, dy, fit_text(l, 250), {150, 160, 180}), dy += 13;
        }
        // [U-735] a server that shares development data: Invite, Friends and Shared data in one row
        const float rw = net_.dev_share ? 80 : 120, rs = net_.dev_share ? 85 : 130;
        // [U-422] invite: a join link to the clipboard (paste it into Multiplayer → Direct connect)
        if (button(ren_, ui_, bx, H - 186, rw, 30, fit_text(tr("Invite"), rw - 8))) {
            const bool mine = server_ != nullptr;  // [U-537] my own game: the public address, when there is one
            const std::string link = std::format("em-join://{}:{}", mine && !set_.host_public.empty() ? set_.host_public : invite_address(net_.address), net_.port);
            SDL_SetClipboardText(link.c_str());
            status_ = std::format("{} {}", tr("copied:"), link);
        }
        if (!status_.empty()) text_fit(ren_, banning ? 520 : gx, H - 29, status_, W - (banning ? 810 : 578), {200, 220, 160});
        else if (!banning) text_fit(ren_, gx, H - 29, tr("Right-click a champion to toggle favourites."), W - 578, {162, 185, 197});  // ([U-596] beside the ban button)
        // [fin-net][U-182] my friends on this server: online ones, requests (the count in red), chat from the list
        const std::string fl = net_.friend_requests.empty() ? std::format("{} ({})", tr("Friends"), net_.friends_online.size())
                                                            : std::format("{} (+{})", tr("Friends"), net_.friend_requests.size());
        if (button(ren_, ui_, bx + rs, H - 186, rw, 30, fit_text(fl, rw - 8), friends_open_ || !net_.friend_requests.empty())) friends_open_ = !friends_open_, dev_open_ = false, lobby_tab_ = 0;
        if (net_.dev_share && button(ren_, ui_, bx + 2 * rs, H - 186, rw, 30, fit_text(tr("Shared data"), rw - 8), dev_open_ || net_.dev.job != NetClient::DevJob::None))
            dev_open_ = !dev_open_, dev_confirm_ = false, friends_open_ = false, lobby_tab_ = 0, net_.dev_list();  // (opened: what the collection holds)
        dev_share_done();
    }
    if (button(ren_, ui_, bx, H - 140, 250, 40, ready_ ? tr("Ready!") : tr("Lock in / ready"), ready_, pick_champ_ >= 0)) {
        ready_ = !ready_;
        if (ready_) stage_anim_ = "attack", stage_anim_at_ = now_s_, preview_take_ = -1;
        send_pick();
        if (ready_ && pick_champ_ >= 0) {
            send_skin();
            const auto mine = load_own_emotes();       // [U-414] my own emotes (separate from the skin)
            for (std::size_t i = 0; i < mine.size(); ++i) net_.send_own_emote(std::uint8_t(i), mine[i].png, mine[i].wav);
        }
        set_.save();
    }
    if ((i_own || net_.practice) && !net_.queue_mode &&
        button(ren_, ui_, bx, H - 94, 250, 40, banning ? tr("End the ban phase") : tr("Start (bots fill empty slots)"))) {
        if (!net_.spectator) {  // ([U-584] a watching owner only starts it)
            if (!banning && (!known(pick_champ_) || !champion_available(pick_champ_))) {
                pick_champ_ = -1;
                for (int i=0; i<int(roster.size()); ++i) {
                    if (!champion_available(i)) continue;
                    const bool taken = std::ranges::any_of(net_.lobby, [&](const net::LobbySlot& seat) {
                        return seat.ban == i || (seat.id != net_.my_id && seat.champ == i);
                    });
                    if (taken) continue;
                    pick_champ_ = i;
                    apply_champion_defaults(i);
                    break;
                }
            }
            send_pick();
            if (!banning) send_skin();
        }
        set_.save();
        net_.send_start();
    }
    if (button(ren_, ui_, bx, H - 48, 250, 36, tr("Leave the lobby"))) {  // [U-422]
        net_.disconnect();
        stop_server();
        go(Screen::Menu);
    }
    if (in_social && !accept_open) ui_.clicked = click_under, ui_.rclicked = rclick_under, ui_.wheel = wheel_under, ui_.mx = mx_under, ui_.my = my_under;
    if (friends_open_ && !overlay) friends_panel(bx - 346, 86, 340, std::min(H - 150, 470.f));  // [fin-net][U-182]
    if (dev_open_ && net_.dev_share && !overlay && !friends_open_) dev_share_panel(bx - 346, 86, 340, std::min(H - 150, 470.f));  // [U-735]
    // [U-432] the full setup editor (runes · masteries · keystone · build · levelling) on a COPY for this match:
    // tweaks here never change the saved setups
    if (overlay) {
        ui_.targets.clear();
        if (in_overlay && !accept_open)  // [U-636][U-668] (its own)
            ui_.clicked = click_under, ui_.rclicked = rclick_under, ui_.wheel = wheel_under, ui_.mx = mx_under, ui_.my = my_under;
        const float ox = lox, oy = loy, ow = low, oh = loh;
        chrome::sheet(ren_, ox - 6, oy - 30, ow + 12, oh + 36, chrome::ink);

        bool all_parts = true;  // [U-698] the parts this match does not use are cleared when it starts (loadout.parts)
        for (int lp = 0; lp < int(LoadoutPart::Count); ++lp) all_parts = all_parts && loadout_part_on(LoadoutPart(lp));
        const float header_w = all_parts ? ow - 42 : ow * .53f;
        text_fit(ren_, ox + 4, oy - 22, tr("Loadout for this match (your saved setups stay as they are)"), header_w, {240, 194, 122}, 1.18f);
        if (!all_parts) {
            const auto parts = rune_era() ? rune_page::summary(match_setup_.loadout.league) : classic_loadout_only() ? tr("Classic runes · Quintessences · Masteries") : trf("This match uses only: {}", game_key(GK::LoadoutParts));
            text_fit(ren_, ox + header_w + 14, oy - 22, parts, ow - header_w - 48, {255, 170, 120});
        }
        if (button(ren_, ui_, ox + ow - 24, oy - 28, 24, 22, "X")) show_loadout_ = false;
        aspect_champ_ = pick_champ_;  // [U-680] [fin-aspects] the Aspects tab shows my champion's
        setup_editor(ox, oy, ow, oh, match_setup_);
        if (!(match_setup_.loadout == pick_loadout_)) pick_loadout_ = match_setup_.loadout, send_pick();
    }
    if (setup_open) {  // [U-698][U-700] (its own clicks)
        std::erase_if(ui_.targets, [&](const SDL_FRect& t) { return t.x >= gsx - 6 && t.x < gsx + gsw + 6 && t.y >= gsy - 6; });
        if (in_setup && !rules_open) ui_.clicked = click_under, ui_.rclicked = rclick_under, ui_.wheel = wheel_under, ui_.mx = mx_under, ui_.my = my_under;
        game_setup_page(gsx, gsy, gsw, gsh, i_own);
    }
    // [U-776] These lists used to extend above or to the right of the
    // window. Give them one scrolling dialog and isolate the underlying UI.
    if (rules_open) {
        ui_.focus = -1;
        ui_.mx = mx_under, ui_.my = my_under, ui_.clicked = click_under, ui_.wheel = wheel_under;
        ui_.targets.clear();
        const bool blocks = blocks_open_;
        const bool strict = game.enabled() && league_combat();
        std::vector<int> choices;
        for (int i = 0; i < (blocks ? int(MB::Count) : kFeatureCount); ++i) {
            if (game.enabled() && (blocks ? !games::editable_block(i) : !(allowed_features() & (1u << i)))) continue;
            if (strict && blocks && !mode_on(MB(i)) && !((net_.blocks >> (2 * i)) & 3)) continue;
            choices.push_back(i);
        }
        const int rows = int(choices.size());
        const float step = blocks ? 34 : 50, rw = std::min(W - 48, 720.f);
        const float rh = std::min(H - 48, 78 + rows * step), rx = (W - rw) / 2, ry = (H - rh) / 2;
        fill_rect(ren_, 0, 0, W, H, {4, 12, 21, 194});
        chrome::sheet(ren_, rx, ry, rw, rh);
        display_text(ren_, rx + 18, ry + 14, blocks ? tr("Blocks") : tr("Features"), rw - 152, chrome::paper, 23);
        if (button(ren_, ui_, rx + rw - 120, ry + 12, 104, 30, tr("Close")) || (ui_.clicked && !hover(ui_, rx, ry, rw, rh)))
            ui_.clicked = blocks_open_ = features_open_ = false;
        const float top = ry + 56, visible = rh - 70;
        static float scroll[2]{};
        auto& offset = scroll[blocks];
        offset = std::clamp(offset - ui_.wheel * step * 2, 0.f, std::max(0.f, step * rows - visible));
        const SDL_Rect clip{int(rx + 12), int(top), int(rw - 24), int(visible)};
        SDL_SetRenderClipRect(ren_, &clip);
        const auto mi = map_index(cur_map().id);
        for (int row = 0; row < rows; ++row) {
            const int i = choices[std::size_t(row)];
            const float by = top + row * step - offset;
            if (by + step <= top || by >= top + visible) continue;
            const int state = blocks ? int((net_.blocks >> (2 * i)) & 3) : int((net_.features >> i) & 1);
            const bool on = blocks ? mode_on(MB(i)) : state != 0;
            const auto title = blocks ? tr(kMechs[std::size_t(mode_mech(MB(i)))].title) : tr(kFeatureNames[i]);
            const auto value = blocks && !state ? tr("(preset)") : on ? tr("ON") : tr("OFF");
            fill_rect(ren_, rx + 12, by, rw - 30, step - 4, {22, 37, 48});
            text_fit(ren_, rx + 22, by + 7, title, rw - 178, {241, 238, 224}, 1.15f);
            if (!blocks) {
                std::string desc = tr(kFeatureDescs[i]);
                if ((1 << i) == kFeatTalents) {
                    std::string sys;
                    for (int r = 0; r < int(RuleSet::Count); ++r)
                        if (talents_in_system(std::uint8_t(r))) sys += (sys.empty() ? "" : ", ") + tr(kRuleSetNames[r]);
                    desc = trf("{} (on at the start: {})", desc, sys.empty() ? tr("none") : sys);
                }
                text_fit(ren_, rx + 22, by + 27, desc, rw - 178, {162, 185, 197});
            }
            if (button(ren_, ui_, rx + rw - 145, by + (step - 30) / 2, 122, 26, value, on, i_own && !net_.spectator)) {
                if (blocks) {
                    const auto next = std::uint64_t((state + 1) % (strict ? 2 : 3)) << (2 * i);
                    net_.send_lobby_config(mi, net_.ruleset, net_.mode, -1, net_.preset, std::int64_t((net_.blocks & ~(std::uint64_t(3) << (2 * i))) | next));
                } else net_.send_lobby_config(mi, net_.ruleset, net_.mode, net_.features ^ (1 << i));
            }
        }
        SDL_SetRenderClipRect(ren_, nullptr);
        chrome::scroll_mark(ren_, rx + rw - 11, top, visible, offset, step * rows - visible);
        ui_.clicked = false;
    }
    if (accept_open) {  // [U-623] like League: accept or decline in time; who does not answer leaves the queue
        ui_.targets.clear();
        ui_.clicked = click_under, ui_.mx = mx_under, ui_.my = my_under;
        const float bw2 = 480, bh2 = 190, ox = (W - bw2) / 2, oy = H / 2 - bh2 / 2;
        const int left = std::max(0, net_.accept_left_s - int(now_s_ - net_.accept_at));
        int asked = 0, yes = 0;
        for (const auto& s : net_.lobby) asked += s.accept != 0, yes += s.accept == 2;
        fill_rect(ren_, 0, 0, W, H, {0, 0, 0, 150});
        chrome::sheet(ren_, ox, oy, bw2, bh2);
        const std::string head = tr("MATCH FOUND");
        display_text(ren_, ox + 20, oy + 13, head, bw2 - 40, chrome::brass, 27);
        std::uint8_t qm = 0, qr = 0;
        for (const auto& s : net_.lobby)
            if (s.id == net_.my_id) qm = s.q_map, qr = s.q_rules;
        const std::string what = std::format("{} — {}", tr(maps()[std::min<std::size_t>(qm, maps().size() - 1)].name), tr(kGameModeNames[std::min<int>(qr, 2)]));
        text_fit(ren_, ox + 20, oy + 52, what, bw2 - 40, chrome::paper, 1.18f);
        fill_rect(ren_, ox + 20, oy + 74, bw2 - 40, 6, chrome::line);
        fill_rect(ren_, ox + 20, oy + 74, (bw2 - 40) * float(left) / float(std::max(1, net_.accept_left_s)), 6, {255, 200, 110, 255});
        const std::string st = trf("{} s left   ·   accepted {} / {}", left, yes, asked);
        text_fit(ren_, ox + 20, oy + 90, st, bw2 - 40, chrome::soft, 1.12f);
        if (my_accept == 1) {
            if (button(ren_, ui_, ox + 20, oy + 116, 260, 54, tr("ACCEPT"), true)) net_.send_accept(true);
            if (button(ren_, ui_, ox + 296, oy + 116, 164, 54, tr("Decline"))) net_.send_accept(false);
        } else {
            const std::string wt = tr("Accepted: waiting for the others");
            text(ren_, W / 2 - text_w(wt, 1.5f) / 2, oy + 132, wt, {140, 230, 140}, 1.5f);
        }
        ui_.clicked = false;
    }
    // autotest: pick and start at once
    if (opt_.autotest_s > 0 && net_.state == NetClient::State::Lobby) {
        if (!pending_practice_name_.empty()) return;
        if (!autotest_picked_) {
            // ([U-707] --practice-with: that champion; [U-769] --champ i counts in the roster as it is now: none with an empty roster)
            if (!named_pick) {
                pick_champ_ = roster.empty() ? -1 : std::abs(opt_.champ % int(roster.size()));
                pick_team_ = std::abs(opt_.champ % 2);
                apply_champion_defaults(pick_champ_);
            }
            if (const char* sk = SDL_getenv("EM_SKIN"); sk && pick_champ_ >= 0)  // [U-667] (a test: this skin, e.g. shadow; autotests never save the settings)
                set_.prefs(champions()[std::size_t(pick_champ_)].name).skin = sk;
            ready_ = true;
            send_pick();
            send_skin();  // [fin-ui] (as the Ready click does: the others get my skin picture)
            autotest_picked_ = true;
        }
        if (opt_.shot_select) {  // developer check of this screen's layout: picture after 1.5 s, quit
            show_loadout_ = !SDL_getenv("EM_SELECT_STAGE") && !SDL_getenv("EM_FRIENDS_OPEN") && !SDL_getenv("EM_DEV_SHARE_OPEN");  // [fin-lang] ([U-735] the same for Shared data) (the friends panel hides behind the overlay: EM_FRIENDS_OPEN=1 shows it without)  // ([U-667] EM_SELECT_STAGE=1: the stage with the champion's model instead)
            if (const char* tab = SDL_getenv("EM_PICK_LOADOUT")) setup_tab_ = std::clamp(std::atoi(tab), 0, 5);  // ([U-680] [fin-aspects] on that tab)
            if (const char* at = SDL_getenv("EM_PICK_HOVER"))  // ([U-680] [fin-aspects] the mouse rests there: its tooltip)
                ui_.mx = float(std::atoi(at)), ui_.my = float(std::atoi(std::strchr(at, ',') ? std::strchr(at, ',') + 1 : at));
            return;
        }
        // [final-net2] Start waits until every pick is in (at most 10 s): it went in the frame the second client joined, before that
        // client's own pick, and the server gave it the first free champion instead of its --champ
        if (!autotest_started_ && int(net_.lobby.size()) >= opt_.wait_players && opt_.starter && !net_.queue_mode) {
            if (autotest_full_t_ < 0) autotest_full_t_ = now_s_;
            if (std::ranges::all_of(net_.lobby, [](const net::LobbySlot& s) { return s.bot || !s.plays || s.champ >= 0; }) || now_s_ - autotest_full_t_ > 10) {
                net_.send_start();
                autotest_started_ = true;
            }
        }
        // (tests of a queue server: EM_AUTO_QUEUE=1 joins the queue; EM_AUTO_ACCEPT=1 accepts a found match, 0 declines it, unset: no answer)
        bool queued = false, plays = false, none = false;
        for (const auto& s : net_.lobby)
            if (s.id == net_.my_id) queued = s.queued, plays = s.plays, none = s.champ < 0;
        if (net_.queue_mode && SDL_getenv("EM_AUTO_QUEUE") && !queued && !plays && my_accept == 0 && now_s_ - autotest_queue_t_ > 2)
            net_.send_queue(true, queue_map_, queue_rules_), autotest_queue_t_ = now_s_;
        if (const char* a = SDL_getenv("EM_AUTO_ACCEPT"); a && my_accept == 1 && accept_open && now_s_ - autotest_queue_t_ > 1)
            net_.send_accept(std::atoi(a) != 0), autotest_queue_t_ = now_s_;
        if (net_.queue_mode && plays && none && autotest_picked_ && now_s_ - autotest_queue_t_ > 2)
            ready_ = true, pick_champion(pick_champ_), autotest_queue_t_ = now_s_;  // (picked before the queue popped: the server reset it; [U-769] the one picked above)
    }
}

// [U-636] (a test: EM_PICK_CYCLE=<frames>: every that many frames the next free champion is picked, as by a click, and the time of
//  every frame is kept with what was being done. EM_PICK_CYCLE_N = how many picks (default: every champion once), EM_PICK_CYCLE_START
//  = the first one, EM_PICK_LOADOUT=<tab 0…5>: with the loadout overlay open on that tab. 2 s after the last pick: the slowest frames and the lobby as this
//  client sees it are printed (EM_PICK_SHOT=<file.bmp>: and a picture of the screen; EM_PICK_CLICK=<x>,<y>: one click there before), then
//  it quits (EM_PICK_LINGER=<s>: that much later).)
void App::pick_cycle_test() {
    const char* every_s = SDL_getenv("EM_PICK_CYCLE");
    if (!every_s || net_.state != NetClient::State::Lobby || net_.lobby.empty() || pick_cycle_n_ == -1) return;
    const double linger = SDL_getenv("EM_PICK_LINGER") ? std::atof(SDL_getenv("EM_PICK_LINGER")) : 0;
    if (pick_cycle_n_ == -2) {  // (printed: still in the lobby for a while, so the others see me while they print)
        if (now_s_ - pick_cycle_end_ >= linger) pick_cycle_n_ = -1;
        return;
    }
    const int every = std::max(1, std::atoi(every_s)), count = int(champions().size());
    const int n = SDL_getenv("EM_PICK_CYCLE_N") ? std::atoi(SDL_getenv("EM_PICK_CYCLE_N")) : count;
    auto name = [&](int c) { return c >= 0 && c < count ? std::string(champions()[std::size_t(c)].name) : std::string("-"); };
    if (pick_cycle_next_ < 0) {  // the first frame: nothing counted yet
        pick_cycle_next_ = SDL_getenv("EM_PICK_CYCLE_START") ? std::atoi(SDL_getenv("EM_PICK_CYCLE_START")) % count : 0;
        if (const char* tab = SDL_getenv("EM_PICK_LOADOUT")) show_loadout_ = true, setup_tab_ = std::clamp(std::atoi(tab), 0, 5);  // ([U-680] [fin-aspects] 5 = Aspects)
        pick_sends_ = 0, net_.lobby_msgs = 0;
        pick_doing_ = "start";
        autotest_picked_ = true;              // (the autotest's own pick: not here, this test picks)
        if (n == 0) pick_cycle_end_ = now_s_;  // (no picks: only the click / the picture)
        return;
    }
    if (pick_cycle_n_ >= n && now_s_ - pick_cycle_end_ >= 2.0 && pick_sweep()) return;  // [U-668] (its frames are not timed)
    pick_frames_.push_back({frame_parts_ms_[0], frame_parts_ms_[1], frame_parts_ms_[2], pick_doing_});  // (the frame before this one)
    if (pick_cycle_n_ < n) {
        if (pick_frames_.size() % std::size_t(every) == 0) {
            int c = pick_cycle_next_;  // the next champion nobody else holds or banned (EM_PICK_CYCLE_FORCE: that one anyway, a race)
            for (int k = 0; k < count && !SDL_getenv("EM_PICK_CYCLE_FORCE"); ++k, c = (c + 1) % count)
                if (std::ranges::none_of(net_.lobby, [&](const net::LobbySlot& s) { return (s.id != net_.my_id && s.champ == c) || s.ban == c; })) break;
            pick_cycle_next_ = (c + 1) % count;
            ready_ = false;  // (unlocked: the autotest locks its first pick in)
            pick_champion(c);
            pick_doing_ = std::format("pick #{} {}", ++pick_cycle_n_, name(c));
            if (pick_cycle_n_ == n) pick_cycle_end_ = now_s_;
        } else {
            pick_doing_ = std::format("{} frame(s) after picking {}", pick_frames_.size() % std::size_t(every), name(pick_champ_));
        }
        return;
    }
    if (now_s_ - pick_cycle_end_ < 2.0) {
        pick_doing_ = "waiting after the last pick";
        if (const char* at = SDL_getenv("EM_PICK_CLICK"); at && now_s_ - pick_cycle_end_ > 1.0 && !pick_clicked_) {  // (one click there)
            ui_.mx = float(std::atoi(at)), ui_.my = float(std::atoi(std::strchr(at, ',') ? std::strchr(at, ',') + 1 : at));
            ui_.clicked = pick_clicked_ = true;
        }
        return;
    }
    std::vector<double> t;
    for (const PickFrame& f : pick_frames_) t.push_back(f.net + f.draw + f.present);
    std::vector<double> sorted = t;
    std::ranges::sort(sorted);
    double sum = 0;
    for (double v : t) sum += v;
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    std::println("[pick-cycle] {}x{}{}: {} picks, one every {} frames, {} frames: average {:.1f} ms, median {:.1f}, 95 % {:.1f}, slowest {:.1f}",
                 w, h, show_loadout_ ? " (loadout open)" : "", pick_cycle_n_, every, t.size(), sum / double(std::max<std::size_t>(1, t.size())),
                 sorted[sorted.size() / 2], sorted[sorted.size() * 95 / 100], sorted.back());
    std::println("[pick-cycle] pick messages sent {}, lobby messages received {}", pick_sends_, net_.lobby_msgs);
    int marks = 0;
    for (const auto& sec : pick_loadout_.classic)
        for (auto k : sec) marks += k;
    std::println("[pick-cycle] state: ready {}, Q {}, setup {}, keystone {}, classic runes {}, overlay {}", ready_, pick_q_, pick_setup_, int(pick_loadout_.keystone), marks, show_loadout_);
    std::vector<std::size_t> order(t.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::ranges::sort(order, std::greater{}, [&](std::size_t i) { return t[i]; });
    for (std::size_t k = 0; k < std::min<std::size_t>(12, order.size()); ++k) {
        const PickFrame& f = pick_frames_[order[k]];
        std::println("[pick-cycle] {:8.1f} ms (network {:.1f}, drawing {:.1f}, present {:.1f})  {}", t[order[k]], f.net, f.draw, f.present, f.doing);
    }
    int server_pick = -2;
    std::vector<int> held;
    for (const net::LobbySlot& s : net_.lobby) {
        if (s.id == net_.my_id) server_pick = s.champ;
        std::println("[pick-cycle] slot {} {}: {}{}", int(s.id), s.name, name(s.champ), s.id == net_.my_id ? " (me)" : "");
        if (s.champ >= 0) held.push_back(s.champ);
    }
    std::ranges::sort(held);
    const bool twice = std::ranges::adjacent_find(held) != held.end();
    std::println("[pick-cycle] my pick here {}, the server holds {} for me: {}{}", name(pick_champ_), name(server_pick),
                 server_pick == pick_champ_ ? "in sync" : "DIFFERENT", twice ? "; a champion is held TWICE" : "");
    pick_cycle_n_ = linger > 0 ? -2 : -1, pick_cycle_end_ = now_s_;  // (done: App::run takes the picture and quits, after EM_PICK_LINGER s)
}

// [U-668] (a test: EM_PICK_SWEEP=<step>[,<frames>], after the EM_PICK_CYCLE picks and their 2 s: the mouse goes row by row over the
//  screen (EM_PICK_SWEEP_AREA=x0,y0,x1,y1: only there) in steps of <step> pixels, <frames> frames at each place (default 2), once
//  for each state of EM_PICK_SWEEP_STATES (default c01234a: c = the loadout overlay closed, a digit = open on that tab, a = the Build
//  tab's item browser). Every frame's picture at a place is compared with the first one there (a colour channel more than 24 off:
//  the stage's champion shows ~4 % through the overlay); while the overlay is closed the stage is left out (its champion moves). The
//  places where it changed are printed, then the EM_PICK_CYCLE results. EM_PICK_SWEEP_SHOT=<prefix>: each state's picture at the
//  last place, <prefix>_<state>.bmp. EM_PICK_SWEEP_WHEEL=1: a wheel notch down in every frame; start with EM_PICK_SCROLL / EM_ITEM_SCROLL =
//  99999 so the panels are at their maximum.)
bool App::pick_sweep() {
    const char* spec = SDL_getenv("EM_PICK_SWEEP");
    PickSweep& s = sweep_;
    if (!spec || s.done) return false;
    if (!s.started) {
        s.started = true;
        int w = 0, h = 0;
        gfx::screen_size(ren_, &w, &h);
        const int step = std::max(1, std::atoi(spec));
        if (const char* f = std::strchr(spec, ',')) s.frames = std::max(2, std::atoi(f + 1));
        int x0 = 0, y0 = 0, x1 = w - 1, y1 = h - 1;
        if (const char* a = SDL_getenv("EM_PICK_SWEEP_AREA")) std::sscanf(a, "%d,%d,%d,%d", &x0, &y0, &x1, &y1);
        for (int y = y0; y <= y1; y += step)
            for (int x = x0; x <= x1; x += step) s.at.push_back({float(x), float(y)});
        s.states = SDL_getenv("EM_PICK_SWEEP_STATES") ? SDL_getenv("EM_PICK_SWEEP_STATES") : "c01234a";
    }
    if (s.state >= s.states.size() || s.at.empty()) return !(s.done = true);
    const char st = s.states[s.state];
    show_loadout_ = st != 'c', build_adding_ = st == 'a';
    if (show_loadout_) setup_tab_ = build_adding_ ? 3 : std::clamp(st - '0', 0, 4);
    ui_.mx = s.at[s.pos].x, ui_.my = s.at[s.pos].y;
    ui_.clicked = ui_.rclicked = false, ui_.wheel = SDL_getenv("EM_PICK_SWEEP_WHEEL") ? -1.f : 0.f;  // [fin-ui][U-673] (EM_PICK_SWEEP_WHEEL: a wheel notch down in every frame, as a person turning it at the maximum)
    return true;
}

void App::pick_sweep_check() {
    PickSweep& s = sweep_;
    if (!s.started || s.done || s.state >= s.states.size()) return;
    if (s.frame < 0) {  // (a moment for the new state: its pictures load)
        ++s.frame, s.stage_last = stage_champ_;
        return;
    }
    s.stage_swaps += stage_champ_ != s.stage_last, s.stage_last = stage_champ_;
    SDL_FlushRenderer(ren_);
    SDL_Surface* pic = SDL_RenderReadPixels(ren_, nullptr);
    if (!pic) return;
    const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> keep(pic, SDL_DestroySurface);
    const int w = pic->w, h = pic->h, bpp = SDL_BYTESPERPIXEL(pic->format), row = w * bpp;
    const auto* px = static_cast<const std::uint8_t*>(pic->pixels);
    if (s.frame == 0) {
        s.first.resize(std::size_t(row) * std::size_t(h));
        for (int y = 0; y < h; ++y) std::memcpy(s.first.data() + std::size_t(y) * std::size_t(row), px + std::size_t(y) * std::size_t(pic->pitch), std::size_t(row));
        s.here = 0;
    } else {
        const bool skip = !show_loadout_ && s.stage.w > 0;
        int n = 0, x0 = w, y0 = h, x1 = -1, y1 = -1;
        for (int y = 0; y < h; ++y) {
            const std::uint8_t* a = s.first.data() + std::size_t(y) * std::size_t(row);
            const std::uint8_t* b = px + std::size_t(y) * std::size_t(pic->pitch);
            const bool stage_row = skip && float(y) >= s.stage.y && float(y) < s.stage.y + s.stage.h;
            for (int x = 0; x < w; ++x) {
                if (stage_row && float(x) >= s.stage.x && float(x) < s.stage.x + s.stage.w) continue;
                bool diff = false;
                for (int k = 0; k < bpp; ++k) diff = diff || std::abs(int(a[x * bpp + k]) - int(b[x * bpp + k])) > 24;
                if (diff) ++n, x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
            }
        }
        if (n > s.here) s.here = n, s.here_box = {x0, y0, x1 - x0 + 1, y1 - y0 + 1};
    }
    if (++s.frame < s.frames) return;
    s.frame = 0;
    const SDL_FPoint at = s.at[s.pos];
    if (s.here > 0) {
        ++s.shaking;
        if (s.here > s.worst) s.worst = s.here, s.worst_box = s.here_box;
        if (s.lines.size() < 10)
            s.lines.push_back(std::format("[pick-sweep]   mouse at {},{}: {} px changed in x {}..{}, y {}..{}", at.x, at.y, s.here, s.here_box.x,
                                          s.here_box.x + s.here_box.w - 1, s.here_box.y, s.here_box.y + s.here_box.h - 1));
    }
    if (++s.pos < s.at.size()) return;
    const char st = s.states[s.state];
    if (const char* shot = SDL_getenv("EM_PICK_SWEEP_SHOT")) SDL_SaveBMP(pic, std::format("{}_{}.bmp", shot, st).c_str());  // (the last place's picture)
    std::println("[pick-sweep] {}x{} {}: {} places, {} frames each: the stage's champion changed {} times; the picture moved at {} place(s){}", w, h,
                 st == 'c' ? std::string("loadout overlay closed") : st == 'a' ? std::string("loadout overlay, item browser") : std::format("loadout overlay, tab {}", st),
                 s.at.size(), s.frames, s.stage_swaps, s.shaking,
                 s.worst ? std::format(", at most {} px (x {}..{}, y {}..{})", s.worst, s.worst_box.x, s.worst_box.x + s.worst_box.w - 1, s.worst_box.y,
                                       s.worst_box.y + s.worst_box.h - 1)
                         : std::string());
    for (const std::string& l : s.lines) std::println("{}", l);
    s.lines.clear(), s.shaking = s.worst = s.stage_swaps = 0, s.pos = 0, s.frame = -30, ++s.state;
}

std::string lan_address() { return tool::lan_address(); }  // [U-506]

}  // namespace em
