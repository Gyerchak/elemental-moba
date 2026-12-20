// [fin-net] [U-103] Accounts on servers with registration: the password row of Multiplayer / Direct connect, what a join says, the
// remembered login key. [U-182] Friends per server: the list kept in settings.cfg, requests and answers through the server, who is
// online (champion select / lobby panel, the server list), chat from the list (whispers).
#include <algorithm>
#include <format>

#include "client/app.hpp"
#include "client/presentation.hpp"
#include "client/locale.hpp"

namespace em {

using namespace gfx;

std::string App::server_key() const { return std::format("{}:{}", net_.address, net_.port); }

bool App::account_reason(std::string_view why) {
    for (const char* k : {"account", "registered", "belongs to another player", "too many logins", "the login took"})
        if (why.find(k) != std::string_view::npos) return true;
    return false;
}

// [U-103] one row: the password (stars), Register (the first time on that server), Remember (keeps a login key, never the password)
void App::account_fields(float x, float y) {
    text_field(ren_, ui_, 90, x, y, 320, acct_pass_, tr("Account password (servers with registration)"), true);
    if (button(ren_, ui_, x + 330, y, 250, 28, std::format("{}: {}", tr("Register this nickname"), acct_register_ ? tr("ON") : tr("OFF")), acct_register_))
        acct_register_ = !acct_register_;
    if (button(ren_, ui_, x + 590, y, 250, 28, std::format("{}: {}", tr("Remember my login"), acct_remember_ ? tr("ON") : tr("OFF")), acct_remember_))
        acct_remember_ = !acct_remember_;
}

// [U-103] a typed password: log in (or register) with it; else a remembered key for this server and nickname; else none
void App::prepare_account(const std::string& server) {
    net_.account_password.assign(net_.account_password.size(), '\0'), net_.account_password.clear();
    net_.account_key.clear();
    net_.account = net::AccountMode::None;
    acct_used_key_ = false;
    if (!acct_pass_.empty()) {
        net_.account = acct_register_ ? net::AccountMode::Register : net::AccountMode::Login;
        net_.account_password = acct_pass_;
    } else if (const SavedLogin* l = set_.login_for(server, set_.name)) {
        net_.account = net::AccountMode::Login;
        net_.account_key = l->key;
        acct_used_key_ = true;
    }
}

void App::update_friends() {
    if (net_.state != NetClient::State::Lobby && net_.state != NetClient::State::Match) return;
    const std::string key = server_key();
    bool changed = false;
    if (welcome_seen_ != net_.welcome_seq) {  // just joined: the login key (if wanted), then my friend list for this server
        welcome_seen_ = net_.welcome_seq;
        if (!net_.account_key_got.empty()) {
            std::erase_if(set_.logins, [&](const SavedLogin& l) { return l.server == key && l.name == net_.account_name; });
            if (acct_remember_) set_.logins.push_back({key, net_.account_name, net_.account_key_got});
            net_.account_key_got.assign(net_.account_key_got.size(), '0'), net_.account_key_got.clear();
            acct_pass_.assign(acct_pass_.size(), '\0'), acct_pass_.clear();  // (done with it)
            acct_register_ = false;
            changed = true;
        }
        net_.send_friend_list(set_.friends_on(key));
    }
    if (!net_.friend_events.empty()) {
        for (const auto& [op, who] : net_.friend_events) {
            if (op == net::FriendOp::Accept) {
                if (std::ranges::none_of(set_.friends, [&](const Friend& f) { return (f.server == key || f.server == "*") && f.name == who; }))
                    set_.friends.push_back({key, who});
                status_ = trf("{} is your friend now", who);
            } else if (op == net::FriendOp::Remove) {
                std::erase_if(set_.friends, [&](const Friend& f) { return (f.server == key || f.server == "*") && f.name == who; });
                status_ = trf("{} removed you from their friends", who);
            } else if (op == net::FriendOp::Decline) {
                status_ = trf("{} declined your friend request", who);
            }
        }
        net_.friend_events.clear();
        net_.send_friend_list(set_.friends_on(key));
        changed = true;
    }
    if (changed) set_.save();
}

// [U-182] champion select / lobby: my friends on this server (online first), requests to answer, players here to add, a message
void App::friends_panel(float x, float y, float w, float h) {
    const std::string key = server_key();
    chrome::sheet(ren_, x, y, w, h);
    display_text(ren_, x + 10, y + 6, tr("Friends on this server"), w - 48, chrome::paper, 18);
    if (button(ren_, ui_, x + w - 26, y + 4, 22, 20, "X")) friends_open_ = false;
    // [U-777] A long list of requests used to cover the message fields.
    // Keep the text controls fixed, with their own space for lobby invites.
    const float top = y + 36, bottom = y + h - 8, visible = std::max(1.f, bottom - top - 143);
    static float scroll = 0, limit = 0;
    if (hover(ui_, x, top, w, visible)) scroll -= ui_.wheel * 48;
    scroll = std::clamp(scroll, 0.f, limit);
    const SDL_Rect clip{int(x + 2), int(top), int(w - 4), int(visible)};
    SDL_SetRenderClipRect(ren_, &clip);
    float ly = top - scroll;
    auto where_of = [&](const std::string& n) -> int {
        for (const auto& [f, wh] : net_.friends_online)
            if (f == n) return wh;
        return 0;
    };
    // requests waiting for my answer
    for (const std::string& r : std::vector<std::string>(net_.friend_requests)) {
        if (ly + 24 < top || ly > top + visible) { ly += 26; continue; }
        text_fit(ren_, x + 8, ly + 5, trf("{} wants to be your friend", r), w - 160, {255, 230, 150});
        if (button(ren_, ui_, x + w - 148, ly, 70, 22, tr("Accept"), true)) net_.send_friend(net::FriendOp::Accept, r);
        if (button(ren_, ui_, x + w - 74, ly, 66, 22, tr("Decline"))) net_.send_friend(net::FriendOp::Decline, r);
        ly += 26;
    }
    // my friends: online ones first; a click picks the one to write to
    std::vector<std::string> mine = set_.friends_on(key);
    std::ranges::stable_sort(mine, [&](const std::string& a, const std::string& b) { return (where_of(a) != 0) > (where_of(b) != 0); });
    if (mine.empty()) {  // [fin-lang] wrapped, not cut
        for (const std::string& part : wrap_lines(tr("No friends here yet: add a player below"), w - 16)) text(ren_, x + 8, ly + 4, part, {160, 160, 180}), ly += 14;
        ly += 8;
    }
    static constexpr const char* kWhere[] = {"offline", "in the lobby", "in a match", "watching"};
    for (const std::string& f : mine) {
        if (ly + 22 < top || ly > top + visible) { ly += 24; continue; }
        const int wh = std::clamp(where_of(f), 0, 3);
        const bool sel = friend_sel_ == f;
        if (sel) fill_rect(ren_, x + 4, ly, w - 8, 22, chrome::selected);
        fill_circle(ren_, x + 14, ly + 11, 4, wh ? chrome::jade : chrome::line, 10);
        text(ren_, x + 24, ly + 5, fit_text(std::format("{}  ({})", f, tr(kWhere[wh])), w - 110), wh ? chrome::paper : chrome::soft);
        if (control(ren_, ui_, x + 4, ly, w - 90, 22)) friend_sel_ = sel ? std::string() : f;
        if (button(ren_, ui_, x + w - 80, ly, 72, 20, tr("Remove"))) {
            std::erase_if(set_.friends, [&](const Friend& e) { return (e.server == key || e.server == "*") && e.name == f; });
            net_.send_friend(net::FriendOp::Remove, f);
            net_.send_friend_list(set_.friends_on(key));
            set_.save();
            if (sel) friend_sel_.clear();
            break;  // (the list changed under the loop)
        }
        ly += 24;
    }
    // chat from the list: a whisper to the picked friend (shown in the chat boxes)
    SDL_SetRenderClipRect(ren_, nullptr);
    limit = std::max(0.f, ly + scroll - top - visible);
    chrome::scroll_mark(ren_, x + w - 5, top, visible, scroll, limit);
    chrome::rule(ren_, x + 8, top + visible + 5, w - 16);
    float fy = bottom - 130;
    if (!friend_sel_.empty() && where_of(friend_sel_)) {
        if (text_field(ren_, ui_, 91, x + 8, fy + 14, w - 16, friend_msg_, trf("Message to {} (Enter sends)", friend_sel_)) && !friend_msg_.empty()) {
            net_.send_chat(net::Chat::Whisper, friend_msg_, friend_sel_);
            friend_msg_.clear();
        }
    } else {
        text_fit(ren_, x + 8, fy + 18, tr("Click an online friend to write to them"), w - 16, {150, 150, 170});
    }
    // add: a nickname, or a player in this lobby
    fy += 56;
    const bool send = text_field(ren_, ui_, 92, x + 8, fy + 14, w - 120, friend_add_, tr("Add a friend (nickname)"));
    if ((button(ren_, ui_, x + w - 106, fy + 14, 98, 28, tr("Send request"), false, !friend_add_.empty()) || send) && !friend_add_.empty()) {
        net_.send_friend(net::FriendOp::Request, friend_add_);
        friend_add_.clear();
    }
    float px = x + 8;
    for (const auto& s : net_.lobby) {  // the players here who are not my friends: one click asks them
        if (s.bot || s.id == net_.my_id || std::ranges::find(mine, s.name) != mine.end()) continue;
        const std::string label = "+ " + s.name;
        const float bw = std::min(text_w(label) + 12, w - 16);
        if (px + bw > x + w - 8) break;
        if (button(ren_, ui_, px, fy + 50, bw, 22, label)) net_.send_friend(net::FriendOp::Request, s.name);
        px += bw + 4;
    }
}

// [U-182] the server list: my friends on that server; online ones from its answer to the ping. Returns the height used.
float App::server_friends(float x, float y, float w, const std::string& server, const ServerInfo& in) {
    const std::vector<std::string> mine = set_.friends_on(server);
    if (mine.empty()) return 0;
    text(ren_, x, y, tr("Friends on this server"), {255, 220, 140}, 1.5f);
    float ly = y + 22;
    for (const std::string& f : mine) {
        const bool on = std::ranges::find(in.friends_online, f) != in.friends_online.end();
        fill_circle(ren_, x + 6, ly + 6, 4, on ? chrome::jade : chrome::line, 10);
        text(ren_, x + 16, ly, fit_text(std::format("{}  ({})", f, on ? tr("online") : tr("offline")), w - 16), on ? chrome::paper : chrome::soft);
        ly += 16;
    }
    return ly - y;
}

}  // namespace em
