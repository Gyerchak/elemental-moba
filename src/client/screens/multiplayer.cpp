// [U-101][U-102][U-103][U-212][U-213] Multiplayer like Minecraft: a saved server list with live status,
// Add / Edit / Delete, Direct connect, Refresh; hosting a match or a server in a few clicks.
#include "net/ranking.hpp"
#include <algorithm>
#include <format>
#include <fstream>
#include <map>
#include "client/presentation.hpp"

#include "client/app.hpp"
#include "game/match/maps.hpp"
#include "client/locale.hpp"
#include "client/tool_shell.hpp"

namespace em {

using namespace gfx;

std::string lan_address();  // (champ_select.cpp)

namespace {
constexpr auto kPanel = chrome::panel, kAmber = chrome::brass, kIvory = chrome::paper, kMint = chrome::jade, kMuted = chrome::soft;

std::pair<std::string, std::uint16_t> split_address(std::string a) {
    while (!a.empty() && a.back() == ' ') a.pop_back();
    while (!a.empty() && a.front() == ' ') a.erase(a.begin());
    if (a.starts_with("em-join://")) a = a.substr(10);  // [U-506] an Invite link pasted as it is
    const auto c = a.rfind(':');
    if (c == std::string::npos) return {a, net::kDefaultPort};
    return {a.substr(0, c), std::uint16_t(std::clamp(std::atoi(a.c_str() + c + 1), 1, 65'535))};
}
std::string platforms_text(std::uint8_t p) {
    std::string s;
    for (std::uint8_t b : {net::kLinux, net::kWindows, net::kMacOS})
        if (p & b) s += std::string(s.empty() ? "" : ", ") + net::platform_name(b);
    return s;
}
}  // namespace

// the saved servers' status: each pinged in the background (never blocks the screen); again = a new round ([U-771] the phone's list too)
void App::poll_servers(bool again) {
    // [U-506] the public server (SERVER.txt in the game folder) is always in the list
    static bool added = false;
    static Uint64 retry = 0;
    if (!added && (again || SDL_GetTicks() >= retry)) {  // [U-778] avoid opening the same file every frame
        retry = SDL_GetTicks() + 1'000;
        std::ifstream pub("SERVER.txt");
        std::string addr;
        if (pub >> addr) {
            added = true;
            if (std::ranges::none_of(set_.servers, [&](const ServerEntry& e) { return e.address == addr; }))
                set_.servers.push_back({"Public test server", addr, ""});
        }
    }
    if (again || infos_.size() != set_.servers.size()) {
        pings_.clear();
        infos_.assign(set_.servers.size(), {});
        for (const ServerEntry& s : set_.servers) {
            const auto [host, port] = split_address(s.address);
            std::vector<std::string> fr = set_.friends_on(std::format("{}:{}", host, port));  // [U-182] which of them are there?
            pings_.push_back(std::async(std::launch::async, [host, port, fr] { return ping_server(host, port, 800, fr); }));
        }
    }
    for (std::size_t i = 0; i < pings_.size() && i < infos_.size(); ++i)
        if (pings_[i].valid() && pings_[i].wait_for(std::chrono::seconds(0)) == std::future_status::ready) infos_[i] = pings_[i].get();
}

// [U-771] a server's status line: players, ping, version, lobby / in a match (or why not)
std::string App::server_status(const ServerInfo& in) const {
    return !in.done ? tr("pinging…")
         : in.ok    ? std::format("{}/{}  {:.0f} ms  {}  {}", in.players, in.max_players, in.ping_ms, in.version, in.in_match ? tr("in a match") : tr("lobby"))
                    : std::format("{}: {}", tr("offline"), in.error);
}

// [U-776] Keep connection controls pinned below the list. A large server
// collection or a long message of the day cannot push Join off the screen.
void App::multiplayer() {
    int w = 0, h = 0;
    screen_size(ren_, &w, &h);
    poll_servers(false);
    const float width = std::min(float(w) - 48, 1230.f), x = (w - width) / 2;
    const bool narrow = width < 840;
    const float top = 88, bottom = h - (narrow ? 210.f : 168.f);
    const float height = bottom - top;
    const bool selected = selected_server_ >= 0 && selected_server_ < int(set_.servers.size());
    const bool detail = selected && width >= 920;
    const float lw = detail ? width * .665f : width;
    static float scroll = 0, side_scroll = 0, side_limit = 0;
    static int deleting = -1;
    static double confirm_until = 0;
    if (now_s_ >= confirm_until || deleting != selected_server_) deleting = -1;
    const float action = std::min(145.f, width * .16f);
    chrome::rule(ren_, x, top - 8, width);
    display_text(ren_, x, 14, tr("Multiplayer"), width - action * 3 - 28, kIvory, 31);
    text_fit(ren_, x, 58, trf("{} servers online", std::ranges::count_if(infos_, &ServerInfo::ok)), width - action * 3 - 20, kMuted, 1.15f);
    if (button(ren_, ui_, x + width - 3 * action - 12, 26, action, 34, tr("Refresh"))) poll_servers(true);
    if (button(ren_, ui_, x + width - 2 * action - 6, 26, action, 34, tr("Add server"))) return open_server_edit(-1);
    if (button(ren_, ui_, x + width - action, 26, action, 34, tr("Host a match"))) {
        back_ = Screen::Multiplayer;
        return go(Screen::HostMatch);
    }
    const bool over = hover(ui_, x, top, lw, height);
    constexpr float step = 84;
    const float content = float(set_.servers.size()) * step;
    scroll = std::clamp(scroll - (over ? ui_.wheel * 56 : 0), 0.f, std::max(0.f, content - height));
    const SDL_Rect clip{int(x), int(top), int(lw), int(height)};
    SDL_SetRenderClipRect(ren_, &clip);
    fill_rect(ren_, x, top, lw, height, {12, 22, 32, 235});
    if (set_.servers.empty()) text_fit(ren_, x + 20, top + 24, tr("Add a server or use Direct connect."), lw - 40, kMuted, 1.45f);
    for (std::size_t i = 0; i < set_.servers.size(); ++i) {
        const float y = top + i * step - scroll;
        if (y + step < top || y >= bottom) continue;
        const ServerEntry& s = set_.servers[i];
        const ServerInfo& in = infos_[i];
        const bool sel = selected_server_ == int(i), hot = over && hover(ui_, x, y, lw - 8, step - 6);
        const Rgba state = !in.done ? kMuted : in.ok ? kMint : Rgba{240, 150, 126};
        fill_rect(ren_, x, y, lw - 8, step - 6, sel ? Rgba{30, 60, 67} : hot ? Rgba{35, 54, 68} : kPanel);
        if (sel) fill_rect(ren_, x, y, 3, step - 6, kMint);
        fill_circle(ren_, x + 19, y + 20, 4, state);
        const float split = lw * .56f;
        text_fit(ren_, x + 32, y + 10, tr(s.name), split - 46, kIvory, 1.58f);
        text_fit(ren_, x + 32, y + 36, in.ok && !in.motd.empty() ? in.motd : s.address, split - 46, kMuted, 1.06f);
        if (in.ok) text_fit(ren_, x + 32, y + 56, platforms_text(in.platforms), split - 46, kMuted);
        text_fit(ren_, x + split, y + 13, server_status(in), lw - split - 22, state, 1.12f);
        const float bw = std::min(102.f, (lw - split - 28) / 2);
        if (button(ren_, ui_, x + split, y + 38, bw, 29, tr("Watch")) && over) {
            SDL_SetRenderClipRect(ren_, nullptr);
            net_.password = s.password;
            watch_next_ = true;
            return connect_to(s.address);
        }
        if (button(ren_, ui_, x + split + bw + 6, y + 38, bw, 29, tr("Copy")) && over) {
            SDL_SetClipboardText(s.address.c_str());
            status_ = std::format("{} {}", tr("copied:"), s.address);
        }
        if (control(ren_, ui_, x, y, lw - 8, step - 6) && over) {
            if (sel) {
                SDL_SetRenderClipRect(ren_, nullptr);
                net_.password = s.password;
                return connect_to(s.address);
            }
            selected_server_ = int(i);
            side_scroll = 0;
        }
    }
    SDL_SetRenderClipRect(ren_, nullptr);
    chrome::scroll_mark(ren_, x + lw - 4, top, height, scroll, content - height);
    if (detail) {
        const auto& s = set_.servers[std::size_t(selected_server_)];
        const auto& in = infos_[std::size_t(selected_server_)];
        const auto [fh, fp] = split_address(s.address);
        const float dx = x + lw + 12, dw = width - lw - 12, rx = dx + 16, rw = dw - 32;
        chrome::sheet(ren_, dx, top, dw, height);
        text_fit(ren_, rx, top + 14, tr(s.name), rw, kAmber, 1.65f);
        text_fit(ren_, rx, top + 43, s.address, rw, kMuted, 1.1f);
        line(ren_, rx, top + 66, rx + rw, top + 66, {59, 87, 101});
        const float ty = top + 78, sh = bottom - ty - 8;
        const SDL_Rect side{int(dx), int(ty), int(dw), int(sh)};
        SDL_SetRenderClipRect(ren_, &side);
        if (hover(ui_, dx, ty, dw, sh)) side_scroll -= ui_.wheel * 40;
        side_scroll = std::clamp(side_scroll, 0.f, side_limit);
        float ry = ty - side_scroll;
        const auto body = in.ok ? in.motd : server_status(in);
        for (const auto& l : wrap_lines(body, rw)) text(ren_, rx, ry, l, kIvory), ry += 18;
        ry += 14;
        ry += server_friends(rx, ry, rw, std::format("{}:{}", fh, fp), in);
        if (!in.ranking.empty()) {
            ry += 16;
            text_fit(ren_, rx, ry, tr("Ranking on this server"), rw, kAmber, 1.4f);
            ry += 26;
            int place = 1;
            for (const auto& e : in.ranking) {
                text_fit(ren_, rx, ry, std::format("{}. {}", place++, e.name), rw * .49f, kIvory);
                text_fit(ren_, rx + rw * .5f, ry, std::format("{}  ({}W / {}L)", tr_rank(net::tier_name(e.lp)), e.wins, e.losses), rw * .5f, kMuted);
                ry += 22;
            }
        }
        side_limit = std::max(0.f, ry + side_scroll - ty - sh);
        if (side_limit > 0) fill_rect(ren_, dx + dw - 6, ty + sh * side_scroll / (sh + side_limit), 3, sh * sh / (sh + side_limit), kMint);
        SDL_SetRenderClipRect(ren_, nullptr);
    }

    const float ay = bottom + 24;
    if (narrow) {
        text_field(ren_, ui_, 90, x, ay, width, acct_pass_, tr("Account password (servers with registration)"), true);
        const float half = (width - 6) / 2;
        if (button(ren_, ui_, x, ay + 34, half, 28, tr("Register this nickname"), acct_register_)) acct_register_ = !acct_register_;
        if (button(ren_, ui_, x + half + 6, ay + 34, half, 28, tr("Remember my login"), acct_remember_)) acct_remember_ = !acct_remember_;
    } else account_fields(x, ay);
    const float by = h - 98.f, bw = (width - 30) / 6;
    if (button(ren_, ui_, x, by, bw, 36, tr("Join server"), selected, selected)) {
        const auto& s = set_.servers[std::size_t(selected_server_)];
        net_.password = s.password;
        return connect_to(s.address);
    }
    if (button(ren_, ui_, x + (bw + 6), by, bw, 36, tr("Direct connect"))) return open_server_edit(-2);
    if (button(ren_, ui_, x + (bw + 6) * 2, by, bw, 36, tr("Server replays"), false, selected)) {
        back_ = Screen::Multiplayer;
        const auto& s = set_.servers[std::size_t(selected_server_)];
        return open_server_replays(s.address, s.password);
    }
    if (button(ren_, ui_, x + (bw + 6) * 3, by, bw, 36, tr("Edit"), false, selected)) return open_server_edit(selected_server_);
    if (button(ren_, ui_, x + (bw + 6) * 4, by, bw, 36, deleting >= 0 ? tr("Confirm delete") : tr("Delete"), deleting >= 0, selected)) {
        if (deleting != selected_server_) deleting = selected_server_, confirm_until = now_s_ + 3;
        else {
            set_.servers.erase(set_.servers.begin() + selected_server_);
            selected_server_ = deleting = -1;
            set_.save();
            poll_servers(true);
        }
    }
    if (button(ren_, ui_, x + (bw + 6) * 5, by, bw, 36, tr("Back"))) go(Screen::Menu);
    if (!status_.empty()) text_fit(ren_, x, h - 40, status_, width, kAmber);
}

// [U-771] a server's stored matches, asked for in the background (the screen never waits)
void App::open_server_replays(const std::string& address, const std::string& password) {
    sreplays_addr_ = address, sreplays_pass_ = password;
    sreplays_ = {}, sreplays_scroll_ = 0, sreplay_stem_.clear();
    const auto [host, port] = split_address(address);
    sreplays_job_ = std::async(std::launch::async, [host, port, password] { return list_server_replays(host, port, password); });
    go(Screen::ServerReplays);
}

void App::server_replays() {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float W = float(w), H = float(h), rw = std::min(W - 44, 1240.f), x = (W - rw) / 2;
    const float k = set_.phone_layout ? 1.6f : 1.f;  // [U-771] the phone layout: all of it bigger (rows, letters, buttons)
    display_text(ren_, x, 11, tr("Server replays"), rw, kIvory, 32);
    chrome::rule(ren_, x, 82, rw);
    const auto help = set_.phone_layout ? trf("Swipe to scroll. Tap Watch to play a match from {}.", sreplays_addr_)
                                        : trf("Choose a match from {} to download and watch.", sreplays_addr_);
    text_fit(ren_, x, 53, help, rw, kMuted, 1.1f * k);
    if (sreplays_job_.valid() && sreplays_job_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) sreplays_ = sreplays_job_.get();
    if (sreplay_fetch_.valid() && sreplay_fetch_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const auto [path, why] = sreplay_fetch_.get();
        if (!path.empty()) history_loaded_ = false;
        // Reopening the browser clears the selection. A previous server's download may still finish.
        if (!sreplay_stem_.empty()) {
            sreplay_stem_.clear();
            if (!path.empty()) return start_replay(path);
            status_ = std::format("{}: {}", tr("Not downloaded"), tr_server(why));
        }
    }
    const float top = 94, bottom = H - 65 * k, row = 94 * k;
    const auto note = !sreplays_.done ? tr("Loading replays…") : !sreplays_.error.empty() ? tr_server(sreplays_.error)
                    : sreplays_.list.empty() ? tr("This server keeps no replays yet.") : std::string();
    if (!note.empty()) text_fit(ren_, x, top + 8, note, rw, sreplays_.error.empty() ? kIvory : chrome::vermilion, 1.25f * k);
    const auto limit = std::max(0.f, float(sreplays_.list.size()) * row - (bottom - top));
    if (hover(ui_, x, top, rw, bottom - top)) sreplays_scroll_ -= ui_.wheel * row;
    sreplays_scroll_ = std::clamp(sreplays_scroll_, 0.f, limit);
    const SDL_Rect clip{int(x), int(top), int(rw), int(bottom - top)};
    SDL_SetRenderClipRect(ren_, &clip);
    const ServerReplay* watch = nullptr;
    for (std::size_t n = std::size_t(sreplays_scroll_ / row); n < sreplays_.list.size(); ++n) {
        const auto& e = sreplays_.list[n];
        const float y = top + row * float(n) - sreplays_scroll_;
        if (y >= bottom) break;
        const chrome::Recording stamp(e.stem);
        const float height = row - 6, cy = y + height / 2;
        const float date_w = std::min(132.f * k, rw * .19f);
        const float bx = x + rw - std::min(162.f * k, rw * .25f), bw = x + rw - bx - 20;
        const float left = x + date_w + 26, room = bx - left - 12;
        const bool hot = hover(ui_, x, y, rw - 8, height);
        fill_rect(ren_, x, y, rw - 8, height, hot ? chrome::raised : n % 2 ? chrome::indigo : chrome::panel);
        stamp.draw(ren_, x + 14, cy, date_w, k);
        const int mi = map_index(e.map_id);
        const auto map = mi >= 0 ? tr(maps()[std::size_t(mi)].name) : e.map_id.empty() ? stamp.map : e.map_id;
        std::string what = std::format("{}   ·   {}", map, tr(kGameModeNames[std::min<int>(e.mode, 2)]));
        if (e.ms > 0) what += std::format("   ·   {}:{:02}", e.ms / 60'000, e.ms / 1000 % 60);
        if (e.winner != 255) what += "   ·   " + trf("{} wins", team_display_name(e.winner));
        text_fit(ren_, left, cy - 33 * k, what, room, kIvory, 1.24f * k);
        // Keep multi-team arenas readable too. The two rows contain the
        // first and second half of a larger field, grouped by team.
        std::map<int, std::string> teams;
        for (const auto& seat : e.champs) {
            auto& names = teams[seat.team];
            if (!names.empty()) names += ", ";
            names += std::format("{} ({})", tr(seat.champ), seat.player);
        }
        std::string rows[2];
        Rgba colours[] = {kMuted, kMuted};
        std::size_t i = 0;
        for (const auto& [team, names] : teams) {
            const int line = i++ >= (teams.size() + 1) / 2;
            if (teams.size() <= 2) colours[line] = mixc(team_colour_for(team, set_.colourblind), kIvory, 51);
            else {
                if (!rows[line].empty()) rows[line] += "    ";
                rows[line] += team_display_name(team) + " · ";
            }
            rows[line] += names;
        }
        for (int line = 0; line < 2; ++line)
            text_fit(ren_, left, cy + (line * 20 - 6) * k, rows[line], room, colours[line], k);
        const bool plays = e.playable(), busy = sreplay_fetch_.valid();
        const auto label = !plays ? tr("Unavailable") : sreplay_stem_ == e.stem ? tr("Downloading…") : tr("Watch");
        if (button(ren_, ui_, bx, cy - 28 * k, bw, 30 * k, label, false, plays && !busy)) watch = &e;
        const auto size = chrome::Recording::size_label(e.bytes);
        const auto detail = plays ? size : trf("Protocol {}", e.proto);
        const float padded = std::max(0.f, (bw - text_w(detail, k)) / 2);
        text_fit(ren_, bx + padded, cy + 14 * k, detail, bw - padded, kMuted, k);
    }
    SDL_SetRenderClipRect(ren_, nullptr);
    chrome::scroll_mark(ren_, x + rw - 3, top, bottom - top, sreplays_scroll_, limit);
    static bool test_watched = false;  // (a test: EM_SERVER_WATCH=<n> downloads and plays the n-th one, once)
    if (const char* n = SDL_getenv("EM_SERVER_WATCH"); n && !watch && !test_watched && std::size_t(std::atoi(n)) < sreplays_.list.size())
        watch = &sreplays_.list[std::size_t(std::atoi(n))], test_watched = true;
    if (watch && watch->playable() && !sreplay_fetch_.valid()) {  // downloaded in the background, then the normal replay player
        sreplay_stem_ = watch->stem, status_.clear();
        const auto [host, port] = split_address(sreplays_addr_);
        sreplay_fetch_ = std::async(std::launch::async, [host, port, pass = sreplays_pass_, stem = watch->stem] {
            std::string why;
            std::string path = fetch_server_replay(host, port, pass, stem, &why);
            return std::pair{path, why};
        });
    }
    const float bw = std::min(180 * k, (rw - 20) / 3);
    if (!status_.empty()) text_fit(ren_, x + bw * 2 + 22, H - 42 * k, status_, rw - bw * 2 - 22, chrome::vermilion, k);
    if (button(ren_, ui_, x, H - 52 * k, bw, 36 * k, tr("Back"))) go(back_);
    if (button(ren_, ui_, x + bw + 8, H - 52 * k, bw, 36 * k, tr("Refresh"), false, !sreplays_job_.valid() && !sreplay_fetch_.valid())) open_server_replays(sreplays_addr_, sreplays_pass_);
}

// add (-1) / edit (its index) a saved server, or direct connect (-2) ([U-771] the phone layout's screens too)
void App::open_server_edit(int index) {
    edit_index_ = index;
    confirm_server_delete_ = false;
    if (index >= 0) edit_name_ = set_.servers[std::size_t(index)].name, edit_addr_ = set_.servers[std::size_t(index)].address, edit_pass_ = set_.servers[std::size_t(index)].password;
    else edit_name_ = index == -1 ? tr("My server") : std::string(), edit_addr_ = index == -1 ? std::string("127.0.0.1:7777") : direct_addr_, edit_pass_.clear();
    go(Screen::ServerEdit);
}

// [U-771] the added / edited server into the list (edit_index_ -1 = a new one; remove: out of it), then back to the list
void App::save_edited_server(bool remove) {
    if (remove) set_.servers.erase(set_.servers.begin() + edit_index_);
    else if (edit_index_ < 0) set_.servers.push_back({edit_name_, edit_addr_, edit_pass_});
    else set_.servers[std::size_t(edit_index_)] = {edit_name_, edit_addr_, edit_pass_, set_.servers[std::size_t(edit_index_)].skin_mode};  // [fin-ui] (keeps its skin mode)
    selected_server_ = remove ? -1 : edit_index_ < 0 ? int(set_.servers.size()) - 1 : edit_index_;
    set_.save();
    infos_.clear();
    go(Screen::Multiplayer);
}

bool App::valid_server_address() {
    return edit_addr_.find_first_not_of(' ') != std::string::npos && !split_address(edit_addr_).first.empty();
}

void App::server_edit() {  // add / edit / direct connect
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float x = float(w) / 2 - 260;
    const bool direct = edit_index_ == -2;
    const float top = std::max(8.f, (h - (direct ? 450.f : 360.f)) / 2);
    chrome::sheet(ren_, x - 24, top, 568, direct ? 450 : 360);
    chrome::rule(ren_, x, top + 66, 520);
    display_text(ren_, x, top + 20, direct ? tr("Direct connect") : edit_index_ < 0 ? tr("Add server") : tr("Edit server"), 520, kAmber, 31);
    float y = top + 98;
    if (!direct) {
        text_field(ren_, ui_, 31, x, y, 520, edit_name_, tr("Server name"));
        y += 60;
    }
    const bool go_now = text_field(ren_, ui_, 32, x, y, 520, edit_addr_, tr("Server address (host:port)"), false, 255);
    y += 60;
    text_field(ren_, ui_, 33, x, y, 520, edit_pass_, tr("Password (if the server has one)"), true);  // [U-374]
    y += 60;
    if (direct) {  // [U-103] the account on a server with registration
        text_field(ren_, ui_, 90, x, y, 520, acct_pass_, tr("Account password (servers with registration)"), true);
        y += 34;
        if (button(ren_, ui_, x, y, 255, 28, std::format("{}: {}", tr("Register this nickname"), acct_register_ ? tr("ON") : tr("OFF")), acct_register_))
            acct_register_ = !acct_register_;
        if (button(ren_, ui_, x + 265, y, 255, 28, std::format("{}: {}", tr("Remember my login"), acct_remember_ ? tr("ON") : tr("OFF")), acct_remember_))
            acct_remember_ = !acct_remember_;
        y += 46;
    }
    const auto first = edit_addr_.find_first_not_of(' ');
    const bool valid = valid_server_address();
    if (valid && (go_now || ui_.clicked)) edit_addr_ = edit_addr_.substr(first, edit_addr_.find_last_not_of(' ') - first + 1);
    if (direct && button(ren_, ui_, x, y + 46, 250, 36, tr("Server replays"), false, valid)) {  // [U-771]
        direct_addr_ = edit_addr_;
        back_ = Screen::ServerEdit;
        return open_server_replays(edit_addr_, edit_pass_);
    }
    if (direct && button(ren_, ui_, x + 270, y, 250, 36, tr("Only watch"), false, valid)) {  // [X-20]
        direct_addr_ = edit_addr_;
        net_.password = edit_pass_;
        watch_next_ = true;
        connect_to(edit_addr_);
        return;
    }
    if (button(ren_, ui_, x, y, 250, 36, direct ? tr("Join server") : tr("Done"), valid, valid) || (valid && go_now)) {
        if (direct) {
            direct_addr_ = edit_addr_;
            net_.password = edit_pass_;
            connect_to(edit_addr_);
            return;
        }
        save_edited_server();
    }
    if (button(ren_, ui_, x + 270, y + (direct ? 46 : 0), 250, 36, tr("Cancel"))) go(back_);
}

// [U-102][U-103][U-212] hosting: one screen, sensible defaults, "Start" and it runs
void App::host(bool dedicated) {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    // [U-776] Fixed actions and a scrolling form. All options stay reachable
    // on a short screen even with matchmaking and every queue option active.
    const float width = std::min(970.f, float(w) - 56), x = (w - width) / 2;
    const float top = 72, bottom = float(h) - 101;
    float y = 20;
    display_text(ren_, x, y, dedicated ? tr("Host a server") : tr("Host a match"), width, kAmber, 31);
    static float scroll = 0, limit = 0;
    if (hover(ui_, x, top, width, bottom - top)) scroll -= ui_.wheel * 46;
    scroll = std::clamp(scroll, 0.f, limit);
    const SDL_Rect clip{int(x - 10), int(top), int(width + 20), int(bottom - top)};
    SDL_SetRenderClipRect(ren_, &clip);
    chrome::sheet(ren_, x - 10, top, width + 20, bottom - top);
    y = top + 26 - scroll;
    const auto& selected_game = games::active();
    const auto game_name = selected_game.enabled() ? selected_game.game.name + " / " + selected_game.version.name : std::string("Elemental MOBA");
    if (button(ren_, ui_, x, y, width, 31, tr("OwnGames") + "   ·   " + game_name + "   ▾")) {
        SDL_SetRenderClipRect(ren_, nullptr);
        return open_games(dedicated ? games::Route::Server : games::Route::Host);
    }
    y += 52;
    text_field(ren_, ui_, 41, x, y, width - 290, host_name_, tr("Name in the server list"));
    text_field(ren_, ui_, 42, x + width - 272, y, 114, port_, tr("UDP port"));
    text_field(ren_, ui_, 43, x + width - 140, y, 140, tick_, tr("Tick rate (Hz)"));
    y += 54;
    {  // [U-537] the address it listens on, and the address others use from outside
        const std::string b0 = set_.host_bind, p0 = set_.host_public;
        text_field(ren_, ui_, 46, x, y, width * .35f - 10, set_.host_bind, tr("Listen on (empty = all)"));
        text_field(ren_, ui_, 47, x + width * .35f, y, width * .35f - 10, set_.host_public, tr("Public address"));
        if (button(ren_, ui_, x + width * .7f, y, width * .3f, 28, tr("Find my public IP"))) {
            std::string why;
            if (const std::string ip = tool::public_address(&why); !ip.empty()) set_.host_public = ip, status_ = std::format("{} {}", tr("Public address"), ip);
            else status_ = tr(why);
        }
        if (set_.host_bind != b0 || set_.host_public != p0) set_.save();
    }
    y += 54;
    text_field(ren_, ui_, 44, x, y, width - 260, host_motd_, tr("Message of the day"));
    text_field(ren_, ui_, 45, x + width - 240, y, 240, host_pass_, tr("Password (empty = none)"), true);  // [U-374]
    y += 44;
    int row = 0;
    const float half = (width - 8) / 2;
    auto toggle = [&](std::string_view label, bool& v) {
        const float bx = x + (row % 2) * (half + 8);
        if (button(ren_, ui_, bx, y, half, 30, "", v)) v = !v;
        text_fit(ren_, bx + 10, y + 9, label, half - 68, kIvory, 1.04f);
        text_fit(ren_, bx + half - 48, y + 9, v ? tr("ON") : tr("OFF"), 40, v ? kMint : kMuted);
        if (++row % 2 == 0) y += 36;
    };
    auto finish = [&] { if (row % 2) y += 36; row = 0; };
    toggle(tr("Force server-only textures"), force_tex_);
    if (!dedicated) toggle(tr("Allow duplicate nicknames"), dup_names_);
    else toggle(tr("Unique nicknames with registration + login"), registration_);
    toggle(tr("Ban phase (draft)"), bans_);
    toggle(tr("Soft level cap after 30"), soft_cap_);
    finish();
    // [U-416] the rule set: this game's own, or one that adds what LoL / Dota have (vamp, healing reduction, denies)
    if (button(ren_, ui_, x, y, width, 28, std::format("{}: {}", tr("Systems"), tr(kRuleSetNames[std::clamp(set_.ruleset, 0, int(RuleSet::Count) - 1)])), false))
        set_.ruleset = (set_.ruleset + 1) % int(RuleSet::Count), set_.save();
    y += 36;
    if (loading_limits(x, y, width)) set_.save();
    if (slider(ren_, ui_, 9133, x, y, width, set_.replay_max_count, 0, 500, tr("Replay limit (0 unlimited)"), 0, 1000000)) set_.save();
    y += 30;
    if (slider(ren_, ui_, 9134, x, y, width, set_.replay_max_hours, 0, 720, tr("Replay lifetime in hours (0 unlimited)"), 0, 876000)) set_.save();
    y += 30;
    const bool moderated = set_.host_moderation;
    toggle(tr("Reports, match chat log and manual bans"), set_.host_moderation);
    if (moderated != set_.host_moderation) set_.save();
    const bool could_pause = set_.load_pauses;
    toggle(tr("Allow players to pause the start"), set_.load_pauses);
    if (could_pause != set_.load_pauses) set_.save();
    toggle(tr("Players' own emotes are passed on (separate from skins)"), own_emotes_);  // [U-414]
    toggle(tr("Shared development data: players send their makers' files here and download them (lobby only)"), dev_share_);  // [U-735]
    toggle(tr("Last-hit marker: players may see which minion their next autoattack kills"), last_hit_);  // [U-765]
    finish();
    // [U-420] the map (the lobby owner can still change it in the lobby)
    if (button(ren_, ui_, x, y, width, 28, std::format("{}: {}", tr("Map"), maps()[std::size_t(std::clamp(set_.map, 0, int(maps().size()) - 1))].name), false))
        set_.map = (std::clamp(set_.map, 0, int(maps().size()) - 1) + 1) % int(maps().size()), set_.save();
    y += 36;
    if (dedicated) toggle(tr("Matchmaking queue: players queue for map + mode, random teams"), queue_mode_);  // [U-423]
    if (dedicated && queue_mode_) toggle(tr("Queue: everyone accepts a found match in time (like League)"), match_accept_);  // [U-623]
    toggle(tr("Ranked: MMR + LP after every match"), ranked_);  // [U-276]
    if (ranked_) toggle(tr("Skill-based matchmaking (balanced teams)"), matchmaking_);
    if (dedicated) toggle(tr("Pick timer 90 s"), pick_timer_);
    if (dedicated) toggle(tr("Pick time over with a champion not picked: end the champion select (off: the time stops at 0, they can still pick)"), pick_ends_);  // [U-623]
    toggle(tr("Practice tools for every player (cheats, sizes, developer view)"), practice_tools_);  // [U-571]
    if (!dedicated) toggle(tr("I only watch (the others and bots play)"), host_watch_);  // [U-584]
    toggle(tr("Voice: the team radio"), voice_team_);  // [U-553] what voice this game allows
    toggle(tr("Voice: near (louder the closer, both teams)"), voice_near_);
    toggle(tr("Voice: one shared channel for everyone"), voice_all_);
    finish();
    // [U-213] systems that may join
    text_fit(ren_, x, y + 6, tr("Allowed systems:"), 162, kMuted);
    const float platform_w = (width - 162) / 3;
    float px = x + 166;
    for (std::uint8_t b : {net::kLinux, net::kWindows, net::kMacOS}) {
        const bool on = platforms_ & b;
        if (button(ren_, ui_, px, y, platform_w - 6, 26, net::platform_name(b), on)) platforms_ ^= b;
        px += platform_w;
    }
    y += 40;
    {  // [U-506] my address, ready to copy
        const std::string mine = std::format("{}:{}", lan_address(), port_);
        text_fit(ren_, x, y + 52, std::format("{}: {}", tr("Your LAN address"), mine), width - 94, kIvory, 1.2f);
        if (button(ren_, ui_, x + width - 80, y + 46, 70, 26, tr("Copy"))) {
            SDL_SetClipboardText(mine.c_str());
            status_ = std::format("{} {}", tr("copied:"), mine);
        }
    }
    if (!set_.host_public.empty()) {  // [U-537] the address for players outside
        const std::string pub = std::format("{}:{}", set_.host_public, port_);
        text_fit(ren_, x, y + 84, std::format("{}: {}", tr("Your public address"), pub), width - 94, kIvory, 1.2f);
        if (button(ren_, ui_, x + width - 80, y + 78, 70, 26, tr("Copy") + " ")) {
            SDL_SetClipboardText(pub.c_str());
            status_ = std::format("{} {}", tr("copied:"), pub);
        }
    }
    text_fit(ren_, x, y + 2, tr("Others join with your IP address and this port (open the UDP port in your router for the internet)."), width, kMuted);
    text_fit(ren_, x, y + 20, tr("LAN: players in your local network join with your LAN address (the Invite button in the lobby copies it)."), width, kMuted);
    limit = std::max(0.f, y + scroll + (set_.host_public.empty() ? 84 : 116) - bottom);
    if (limit > 0) {
        const float visible = bottom - top;
        fill_rect(ren_, x + width + 4, top + visible * scroll / (visible + limit), 3, visible * visible / (visible + limit), kMint);
    }
    SDL_SetRenderClipRect(ren_, nullptr);
    y = bottom + 14;
    if (button(ren_, ui_, x, y, width * .39f, 40, dedicated ? tr("Start server") : tr("Start hosting"), true)) {
        net::ServerConfig c;
        c.version = set_.version;  // [U-95]
        c.name = host_name_;
        c.motd = host_motd_;
        c.password = host_pass_;
        c.bind_ip = set_.host_bind;      // [U-537]
        c.voice_team = voice_team_, c.voice_near = voice_near_, c.voice_all = voice_all_;  // [U-553]
        c.practice_tools = practice_tools_;  // [U-571]
        c.public_ip = set_.host_public;
        c.port = std::uint16_t(std::clamp(std::atoi(port_.c_str()), 1024, 65'535));
        c.tick_hz = std::uint32_t(std::clamp(std::atoi(tick_.c_str()), 16, 256));
        c.force_server_textures = force_tex_;
        c.allow_duplicate_names = dup_names_;
        c.registration = registration_;
        c.soft_cap = soft_cap_;
        c.ruleset = std::uint8_t(std::clamp(set_.ruleset, 0, int(RuleSet::Count) - 1));  // [U-416]
        c.map = std::clamp(set_.map, 0, int(maps().size()) - 1);   // [U-420]
        c.queue_mode = dedicated && queue_mode_;                    // [U-423]
        c.match_accept = match_accept_, c.pick_timeout_ends = pick_ends_;  // [U-623]
        c.allow_own_emotes = own_emotes_;                          // [U-414]
        c.dev_share = dev_share_;                                  // [U-735]
        c.last_hit_marker = last_hit_;                             // [U-765]
        c.bans = bans_;
        c.ranked = ranked_;
        c.matchmaking = ranked_ && matchmaking_;
        c.pick_seconds = dedicated && pick_timer_ ? 90 : 0;
        c.allowed_platforms = platforms_ ? platforms_ : std::uint8_t(net::kAllPlatforms);
        c.host_secret = dedicated ? 0 : secret_;
        std::string err;
        if (!start_server(c, &err)) status_ = err;
        else if (dedicated) go(Screen::ServerRunning);
        else watch_next_ = host_watch_, connect_local(c.port);
    }
    if (button(ren_, ui_, x + width * .4f, y, width * .25f, 40, tr("Back"))) go(back_);
    if (dedicated && button(ren_, ui_, x + width * .66f, y, width * .34f, 40, tr("Server app (no game)"))) {  // [U-511] the separate program
        std::string err;
        if (!tool::open_program("em_server", &err)) status_ = err;
    }
    if (!status_.empty()) text_fit(ren_, x, y + 54, status_, width, kAmber, 1.15f);

}

void App::server_running() {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float width = std::min(630.f, w - 48.f), x = (w - width) / 2, y = std::max(10.f, (h - 285.f) / 2);
    chrome::sheet(ren_, x, y, width, 285);
    display_text(ren_, x + 22, y + 20, tr("Server running"), width - 210, kIvory, 29);
    chrome::rule(ren_, x + 22, y + 66, width - 44);
    if (server_) {
        fill_circle(ren_, x + width - 156, y + 35, 4, kMint);
        text_fit(ren_, x + width - 142, y + 29, server_->in_match ? tr("in a match") : tr("lobby"), 124, kMint, 1.3f);
        const float cell = (width - 44) / 4;
        const std::string labels[] = {tr("port"), tr("players"), tr("match time"), tr("tick load")};
        const auto seconds = server_->match_ms.load() / 1000;
        const std::string values[] = {std::to_string(server_->port()), std::to_string(server_->players.load()),
                                      std::format("{}:{:02}", seconds / 60, seconds % 60), std::format("{:.0f}%", server_->tick_load.load() * 100)};
        for (int i = 0; i < 4; ++i) {
            const float bx = x + 22 + cell * i;
            fill_rect(ren_, bx, y + 94, cell - 5, 80, kPanel);
            text_fit(ren_, bx + 12, y + 106, labels[i], cell - 24, kMuted, 1.13f);
            text_fit(ren_, bx + 12, y + 136, values[i], cell - 24, kAmber, 1.8f);
        }
    }
    if (button(ren_, ui_, x + 22, y + 215, width - 44, 44, tr("Stop server"))) {
        stop_server();
        net_.reload_own_champions = true;  // the dedicated roster excludes private files
        go(Screen::Menu);
    }
}

}  // namespace em
