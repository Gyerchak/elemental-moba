// [U-101][U-102][U-103][U-212][U-213] Multiplayer like Minecraft: a saved server list with live status,
// Add / Edit / Delete, Direct connect, Refresh; hosting a match or a server in a few clicks.
#include "net/ranking.hpp"
#include <algorithm>
#include <format>
#include <fstream>

#include "client/app.hpp"
#include "game/match/maps.hpp"
#include "client/locale.hpp"
#include "client/tool_shell.hpp"

namespace em {

using namespace gfx;

std::string lan_address();  // (champ_select.cpp)

namespace {
std::pair<std::string, std::uint16_t> split_address(std::string a) {
    if (a.starts_with("em-join://")) a = a.substr(10);  // [U-506] an Invite link pasted as it is
    while (!a.empty() && a.back() == ' ') a.pop_back();
    while (!a.empty() && a.front() == ' ') a.erase(a.begin());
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
    // [U-506] the public server (SERVER.txt in the game folder) is always in the list
    static bool added = false;
    if (std::ifstream pub("SERVER.txt"); pub && !added) {
        added = true;
        std::string addr;
        pub >> addr;
        if (!addr.empty() && std::ranges::none_of(set_.servers, [&](const ServerEntry& e) { return e.address == addr; }))
            set_.servers.push_back({"Public test server", addr});
    }
    if (infos_.size() < set_.servers.size()) infos_.resize(set_.servers.size());
}

// [U-771] a server's status line: players, ping, version, lobby / in a match (or why not)
std::string App::server_status(const ServerInfo& in) const {
    return !in.done ? tr("pinging…")
         : in.ok    ? std::format("{}/{}  {:.0f} ms  {}  {}", in.players, in.max_players, in.ping_ms, in.version, in.in_match ? tr("in a match") : tr("lobby"))
                    : std::format("{}: {}", tr("offline"), in.error);
}

void App::multiplayer() {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float x = float(w) / 2 - 420;
    text(ren_, x, 24, tr("Multiplayer"), {255, 200, 120}, 3);
    auto refresh = [&] { poll_servers(true); };
    poll_servers(false);
    float y = 70;
    for (std::size_t i = 0; i < set_.servers.size(); ++i, y += 58) {
        const ServerEntry& s = set_.servers[i];
        const ServerInfo& in = infos_[i];
        const bool sel = selected_server_ == int(i);
        fill_rect(ren_, x, y, 840, 54, sel ? Rgba{50, 50, 75, 255} : Rgba{28, 28, 40, 255});
        rect(ren_, x, y, 840, 54, sel ? Rgba{255, 210, 120} : Rgba{80, 80, 100});
        text(ren_, x + 10, y + 6, tr(s.name), {255, 255, 255}, 2);  // [fin-lang] ("My computer", "Public test server")
        text(ren_, x + 10, y + 26, in.ok ? in.motd : s.address, {170, 170, 190});
        text(ren_, x + 520, y + 8, server_status(in), in.ok ? Rgba{140, 230, 140} : Rgba{230, 120, 120});
        if (in.ok) text(ren_, x + 520, y + 26, platforms_text(in.platforms), {150, 150, 170});
        if (button(ren_, ui_, x + 776, y + 28, 58, 22, tr("Copy"))) {  // [U-506] the address, to send to somebody
            SDL_SetClipboardText(s.address.c_str());
            status_ = std::format("{} {}", tr("copied:"), s.address);
        }
        if (button(ren_, ui_, x + 706, y + 28, 66, 22, tr("Watch"))) {  // [U-584] join only to watch
            net_.password = s.password;
            watch_next_ = true;
            connect_to(s.address);
            return;
        }
        if (hover(ui_, x, y, 840, 54) && ui_.clicked) {
            if (sel) {  // double click = join
                net_.password = s.password;
                connect_to(s.address);
            }
            selected_server_ = int(i);
            ui_.clicked = false;
        }
    }
    // [U-276] the selected server's ranking (top 10); [U-182] my friends there under it
    if (selected_server_ >= 0 && selected_server_ < int(infos_.size()) && float(w) > x + 1'200) {
        const ServerInfo& in = infos_[std::size_t(selected_server_)];
        const auto [fh, fp] = split_address(set_.servers[std::size_t(selected_server_)].address);
        const float rx = x + 860;
        float ry = 70 + server_friends(rx, 70, 330, std::format("{}:{}", fh, fp), in);
        if (!in.ranking.empty()) {
            if (ry > 70) ry += 10;
            text(ren_, rx, ry, tr("Ranking on this server"), {255, 220, 140}, 1.5f);
            ry += 24;
            int place = 1;
            for (const auto& e : in.ranking) {
                text(ren_, rx, ry, fit_text(std::format("{:>2}. {}  {}  ({}W / {}L)", place++, e.name, tr_rank(net::tier_name(e.lp)), e.wins, e.losses), 330),
                     {220, 220, 230});
                ry += 16;
            }
        }
    }
    y = std::max(y + 10 + 50, float(h) - 172);  // ([U-771] a third row of buttons)
    account_fields(x, y - 42);  // [U-103] servers with registration: my account password (stars, never saved)
    const float bw = 205;
    if (button(ren_, ui_, x, y, bw, 34, tr("Join server"), false, selected_server_ >= 0)) net_.password = set_.servers[std::size_t(selected_server_)].password, connect_to(set_.servers[std::size_t(selected_server_)].address);
    if (button(ren_, ui_, x + 211, y, bw, 34, tr("Direct connect"))) open_server_edit(-2);
    if (button(ren_, ui_, x + 422, y, bw, 34, tr("Add server"))) open_server_edit(-1);
    if (button(ren_, ui_, x + 633, y, bw, 34, tr("Refresh"))) refresh();
    y += 42;
    if (button(ren_, ui_, x, y, bw, 34, tr("Edit"), false, selected_server_ >= 0)) open_server_edit(selected_server_);
    if (button(ren_, ui_, x + 211, y, bw, 34, tr("Delete"), false, selected_server_ >= 0)) {
        set_.servers.erase(set_.servers.begin() + selected_server_);
        selected_server_ = -1;
        set_.save();
        refresh();
    }
    if (button(ren_, ui_, x + 422, y, bw, 34, tr("Host a match"))) back_ = Screen::Multiplayer, go(Screen::HostMatch);
    if (button(ren_, ui_, x + 633, y, bw, 34, tr("Back"))) go(Screen::Menu);
    y += 42;
    if (button(ren_, ui_, x, y, bw, 34, tr("Server replays"), false, selected_server_ >= 0)) {  // [U-771]
        back_ = Screen::Multiplayer;
        open_server_replays(set_.servers[std::size_t(selected_server_)].address, set_.servers[std::size_t(selected_server_)].password);
    }
    if (!status_.empty()) text(ren_, x, y + 44, status_, {255, 160, 120});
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
    const float W = float(w), H = float(h), x = 20, rw = std::min(W - 40, 1200.f);
    const float k = set_.phone_layout ? 1.6f : 1.f;  // [U-771] the phone layout: all of it bigger (rows, letters, buttons)
    text(ren_, x, 14, tr("Server replays"), {255, 200, 120}, 3);
    const auto help = set_.phone_layout ? trf("Swipe to scroll. Tap Watch to play a match from {}.", sreplays_addr_)
                                        : trf("Choose a match from {} to download and watch.", sreplays_addr_);
    text(ren_, x, 50, fit_text(help, rw, k), {190, 195, 215}, k);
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
    const float top = 80, bottom = H - 70 * k, row = 64 * k;
    std::string note = !sreplays_.done ? tr("asking the server…") : !sreplays_.error.empty() ? std::format("{}: {}", tr("No list"), tr_server(sreplays_.error))
                     : sreplays_.list.empty() ? tr("This server keeps no replays yet.") : std::string();
    if (!note.empty()) text(ren_, x, top + 4, note, sreplays_.error.empty() ? Rgba{200, 200, 210} : Rgba{255, 160, 120}, 1.2f);
    if (hover(ui_, 0, top, W, bottom - top)) sreplays_scroll_ -= ui_.wheel * row;
    sreplays_scroll_ = std::clamp(sreplays_scroll_, 0.f, std::max(0.f, float(sreplays_.list.size()) * row - (bottom - top)));
    SDL_Rect clip{0, int(top), w, int(bottom - top)};
    SDL_SetRenderClipRect(ren_, &clip);
    const ServerReplay* watch = nullptr;
    float y = top - sreplays_scroll_;
    for (const ServerReplay& e : sreplays_.list) {
        if (y > top - row && y < bottom) {
            fill_rect(ren_, x, y, rw, row - 4, {24, 26, 38, 255});
            const std::string& s = e.stem;  // <date>-<time>_<map>: 20261109-222302 → 2026-11-09 22:23
            const std::string when = s.size() >= 13 ? std::format("{}-{}-{} {}:{}", s.substr(0, 4), s.substr(4, 2), s.substr(6, 2), s.substr(9, 2), s.substr(11, 2)) : s;
            const int mi = map_index(e.map_id);
            const std::string won = e.winner == 0 ? tr("Fire Nation won") : e.winner == 1 ? tr("Earth Nation won") : std::string();
            std::string what = std::format("{} · {}", mi >= 0 ? std::string(maps()[std::size_t(mi)].name) : e.map_id, tr(kGameModeNames[std::min<int>(e.mode, 2)]));
            if (e.ms > 0) what += std::format(" · {}:{:02}", e.ms / 60'000, e.ms / 1000 % 60);
            if (!won.empty()) what += " · " + won;
            text(ren_, x + 10, y + 6, when, {255, 225, 160}, 1.2f * k);
            text(ren_, x + 170 * k, y + 7, fit_text(what, rw - 330 * k, k), {210, 210, 225}, k);
            for (int t = 0; t < 2; ++t) {  // each team's champions (and who played them)
                std::string line;
                for (const ServerReplay::Champ& c : e.champs)
                    if (c.team == t) line += std::format("{}{} ({})", line.empty() ? "" : ", ", tr(c.champ), c.player);
                text(ren_, x + 10, y + (26 + 16 * float(t)) * k, fit_text(line, rw - 170 * k, k), t == 0 ? Rgba{255, 170, 140} : Rgba{170, 220, 150}, k);
            }
            const bool plays = e.playable();
            const bool fetching = sreplay_fetch_.valid();
            if (button(ren_, ui_, x + rw - 150 * k, y + 8, 140 * k, 30 * k, plays ? (sreplay_stem_ == e.stem ? tr("Downloading…") : tr("Watch")) : tr("another build"), false,
                       plays && !fetching) && plays && !fetching && hover(ui_, 0, top, W, bottom - top))
                watch = &e;
        }
        y += row;
    }
    SDL_SetRenderClipRect(ren_, nullptr);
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
    if (!status_.empty()) text(ren_, x, H - 84 * k, status_, {255, 160, 120}, k);
    if (button(ren_, ui_, x, H - 52 * k, 200 * k, 36 * k, tr("Back"))) go(back_);
    if (button(ren_, ui_, x + 210 * k, H - 52 * k, 200 * k, 36 * k, tr("Refresh"), false, !sreplays_job_.valid() && !sreplay_fetch_.valid())) open_server_replays(sreplays_addr_, sreplays_pass_);
}

// add (-1) / edit (its index) a saved server, or direct connect (-2) ([U-771] the phone layout's screens too)
void App::open_server_edit(int index) {
    edit_index_ = index;
    if (index >= 0) edit_name_ = set_.servers[std::size_t(index)].name, edit_addr_ = set_.servers[std::size_t(index)].address, edit_pass_ = set_.servers[std::size_t(index)].password;
    else edit_name_ = index == -1 ? tr("My server") : std::string(), edit_addr_ = index == -1 ? std::string("127.0.0.1:7777") : direct_addr_, edit_pass_.clear();
    go(Screen::ServerEdit);
}

// [U-771] the added / edited server into the list (edit_index_ -1 = a new one; remove: out of it), then back to the list
void App::save_edited_server(bool remove) {
    if (remove) set_.servers.erase(set_.servers.begin() + edit_index_);
    else if (edit_index_ < 0) set_.servers.push_back({edit_name_, edit_addr_, edit_pass_});
    else set_.servers[std::size_t(edit_index_)] = {edit_name_, edit_addr_, edit_pass_, set_.servers[std::size_t(edit_index_)].skin_mode};  // [fin-ui] (keeps its skin mode)
    set_.save();
    infos_.clear();
    go(Screen::Multiplayer);
}

void App::server_edit() {  // add / edit / direct connect
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float x = float(w) / 2 - 260;
    const bool direct = edit_index_ == -2;
    text(ren_, x, 60, direct ? tr("Direct connect") : edit_index_ < 0 ? tr("Add server") : tr("Edit server"), {255, 200, 120}, 3);
    float y = 140;
    if (!direct) {
        text_field(ren_, ui_, 31, x, y, 520, edit_name_, tr("Server name"));
        y += 60;
    }
    const bool go_now = text_field(ren_, ui_, 32, x, y, 520, edit_addr_, tr("Server address (host:port)"));
    y += 60;
    text_field(ren_, ui_, 33, x, y, 520, edit_pass_, tr("Password (if the server has one)"));  // [U-374]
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
    if (direct && button(ren_, ui_, x, y + 46, 250, 36, tr("Server replays"))) {  // [U-771]
        direct_addr_ = edit_addr_;
        back_ = Screen::ServerEdit;
        return open_server_replays(edit_addr_, edit_pass_);
    }
    if (direct && button(ren_, ui_, x + 270, y, 250, 36, tr("Only watch"))) {  // [X-20]
        direct_addr_ = edit_addr_;
        net_.password = edit_pass_;
        watch_next_ = true;
        connect_to(edit_addr_);
        return;
    }
    if (button(ren_, ui_, x, y, 250, 36, direct ? tr("Join server") : tr("Done")) || go_now) {
        if (direct) {
            direct_addr_ = edit_addr_;
            net_.password = edit_pass_;
            connect_to(edit_addr_);
            return;
        }
        save_edited_server();
    }
    if (button(ren_, ui_, x + 270, y, 250, 36, tr("Cancel"))) go(Screen::Multiplayer);
}

// [U-102][U-103][U-212] hosting: one screen, sensible defaults, "Start" and it runs
void App::host(bool dedicated) {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float x = float(w) / 2 - 330;
    float y = 30;
    text(ren_, x, y, dedicated ? tr("Host a server") : tr("Host a match"), {255, 200, 120}, 3);
    y += 70;
    text_field(ren_, ui_, 41, x, y, 420, host_name_, tr("Name in the server list"));
    text_field(ren_, ui_, 42, x + 440, y, 120, port_, tr("UDP port"));
    text_field(ren_, ui_, 43, x + 580, y, 90, tick_, tr("Tick rate (Hz)"));
    y += 54;
    {  // [U-537] the address it listens on, and the address others use from outside
        const std::string b0 = set_.host_bind, p0 = set_.host_public;
        text_field(ren_, ui_, 46, x, y, 240, set_.host_bind, tr("Listen on (empty = all)"));
        text_field(ren_, ui_, 47, x + 260, y, 200, set_.host_public, tr("Public address"));
        if (button(ren_, ui_, x + 470, y, 200, 28, tr("Find my public IP"))) {
            std::string why;
            if (const std::string ip = tool::public_address(&why); !ip.empty()) set_.host_public = ip, status_ = std::format("{} {}", tr("Public address"), ip);
            else status_ = tr(why);
        }
        if (set_.host_bind != b0 || set_.host_public != p0) set_.save();
    }
    y += 54;
    text_field(ren_, ui_, 44, x, y, 440, host_motd_, tr("Message of the day"));
    text_field(ren_, ui_, 45, x + 460, y, 210, host_pass_, tr("Password (empty = none)"));  // [U-374]
    y += 44;
    auto toggle = [&](std::string_view label, bool& v) {
        if (button(ren_, ui_, x, y, 670, 26, std::format("{}: {}", label, v ? tr("ON") : tr("OFF")), v)) v = !v;
        y += 30;
    };
    toggle(tr("Force server-only textures"), force_tex_);
    if (!dedicated) toggle(tr("Allow duplicate nicknames"), dup_names_);
    else toggle(tr("Unique nicknames with registration + login"), registration_);
    toggle(tr("Ban phase (draft)"), bans_);
    toggle(tr("Soft level cap after 30"), soft_cap_);
    // [U-416] the rule set: this game's own, or one that adds what LoL / Dota have (vamp, healing reduction, denies)
    if (button(ren_, ui_, x, y, 640, 26, std::format("{}: {}", tr("Systems"), tr(kRuleSetNames[std::clamp(set_.ruleset, 0, int(RuleSet::Count) - 1)])), false))
        set_.ruleset = (set_.ruleset + 1) % int(RuleSet::Count), set_.save();
    y += 30;
    toggle(tr("Players' own emotes are passed on (separate from skins)"), own_emotes_);  // [U-414]
    toggle(tr("Shared development data: players send their makers' files here and download them (lobby only)"), dev_share_);  // [U-735]
    toggle(tr("Last-hit marker: players may see which minion their next autoattack kills"), last_hit_);  // [U-765]
    // [U-420] the map (the lobby owner can still change it in the lobby)
    if (button(ren_, ui_, x, y, 640, 26, std::format("{}: {}", tr("Map"), maps()[std::size_t(std::clamp(set_.map, 0, int(maps().size()) - 1))].name), false))
        set_.map = (std::clamp(set_.map, 0, int(maps().size()) - 1) + 1) % int(maps().size()), set_.save();
    y += 30;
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
    // [U-213] systems that may join
    text(ren_, x, y + 6, tr("Allowed systems:"), {200, 200, 210});
    float px = x + 170;
    for (std::uint8_t b : {net::kLinux, net::kWindows, net::kMacOS}) {
        const bool on = platforms_ & b;
        if (button(ren_, ui_, px, y, 120, 26, net::platform_name(b), on)) platforms_ ^= b;
        px += 126;
    }
    y += 40;
    if (button(ren_, ui_, x, y, 300, 40, dedicated ? tr("Start server") : tr("Start hosting"))) {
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
    if (button(ren_, ui_, x + 320, y, 200, 40, tr("Back"))) go(back_);
    if (dedicated && button(ren_, ui_, x + 530, y, 240, 40, tr("Server app (no game)"))) {  // [U-511] the separate program
        std::string err;
        if (!tool::open_program("em_server", &err)) status_ = err;
    }
    if (!status_.empty()) text(ren_, x, y + 56, status_, {255, 160, 120}, 1.5f);
    {  // [U-506] my address, ready to copy
        const std::string mine = std::format("{}:{}", lan_address(), port_);
        text(ren_, x, y + 124, std::format("{}: {}", tr("Your LAN address"), mine), {230, 225, 170}, 1.5f);
        if (button(ren_, ui_, x + 420, y + 118, 70, 26, tr("Copy"))) {
            SDL_SetClipboardText(mine.c_str());
            status_ = std::format("{} {}", tr("copied:"), mine);
        }
    }
    if (!set_.host_public.empty()) {  // [U-537] the address for players outside
        const std::string pub = std::format("{}:{}", set_.host_public, port_);
        text(ren_, x, y + 150, std::format("{}: {}", tr("Your public address"), pub), {230, 225, 170}, 1.5f);
        if (button(ren_, ui_, x + 420, y + 144, 70, 26, tr("Copy") + " ")) {
            SDL_SetClipboardText(pub.c_str());
            status_ = std::format("{} {}", tr("copied:"), pub);
        }
    }
    text(ren_, x, y + 80, tr("Others join with your IP address and this port (open the UDP port in your router for the internet)."), {150, 150, 170});
    text(ren_, x, y + 98, tr("LAN: players in your local network join with your LAN address (the Invite button in the lobby copies it)."), {150, 150, 170});
}

void App::server_running() {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float x = float(w) / 2 - 260;
    text(ren_, x, 60, tr("Server running"), {255, 200, 120}, 3);
    if (server_) {
        text(ren_, x, 130, std::format("{} {}   {} {}   {}", tr("port"), server_->port(), tr("players"), server_->players.load(),
                                       server_->in_match ? tr("in a match") : tr("lobby")), {230, 230, 230}, 2);
        text(ren_, x, 160, std::format("{} {} s   {} {:.0f}%", tr("match time"), server_->match_ms.load() / 1000, tr("tick load"),
                                       server_->tick_load.load() * 100), {200, 200, 200}, 2);
    }
    if (button(ren_, ui_, x, 220, 260, 40, tr("Stop server"))) {
        stop_server();
        go(Screen::Menu);
    }
}

}  // namespace em
