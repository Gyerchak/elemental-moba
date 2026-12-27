// [U-771] The phone layout of the menus (Settings::phone_layout: on by default on phones; Options → Window; docs/MOBILE.md): big
// buttons and letters for a finger — home, the saved servers (join, watch, their stored matches), direct connect (IP + password).
// Every other screen is the normal one, scaled to the screen (Options → Window → UI size).
#include <algorithm>
#include <format>

#include "client/app.hpp"
#include "client/locale.hpp"

namespace em {

using namespace gfx;

bool App::big_button(float x, float y, float w, float h, std::string_view label, bool active, bool enabled) {
    const bool hot = enabled && hover(ui_, x, y, w, h);
    fill_rect(ren_, x, y, w, h, active ? hex(hot ? 0xf8d598 : 0xeec47f) : hex(hot ? 0x254652 : 0x102736, 244));
    rect(ren_, x, y, w, h, active ? hex(0xf7deab) : hex(hot ? 0x8bc4bf : 0x456272));
    if (hot && ui_.down)
        fill_rect(ren_, x, y, w, h, hex(0x062130, 62));
    float sc = std::clamp(h / 29.f, 1.45f, 2.45f);
    while (sc > 1.24f && text_w(label, sc) > w - 24)
        sc -= .1f;
    const auto fitted = fit_text(std::string(label), w - 14, sc);
    text(ren_, x + (w - text_w(fitted, sc)) / 2, y + (h - 8 * sc) / 2, fitted, hex(!enabled ? 0x778893 : active ? 0x11232a : 0xf1efdf), sc);
    return control(ren_, ui_, x, y, w, h, enabled);
}

void App::phone_menu() {
    if (!version_offer_.empty())
        return menu(); // (a server's own game version: the normal question)
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float W = float(w), H = float(h), cx = W / 2;
    const float gap = std::clamp(H * .018f, 7.f, 16.f);
    const float bw = std::min(550.f, (W - 5 * gap) / 2), bh = std::min(102.f, (H * .84f - 8 * gap) / 4);
    const float x0 = cx - bw - gap / 2, x1 = cx + gap / 2;
    const float top = std::min(138.f, .16f * H);
    const auto at = [&](int i) { return top + float(i) * (bh + gap); };
    fill_rect(ren_, 0, 0, W, H, hex(0x051720, 72));
    display_text(ren_, x0, top * .22f, "ELEMENTAL MOBA", bw * 2, hex(0xffefd2), top * .54f);
    if (big_button(x0, at(0), bw, bh, tr("Servers"), true))
        back_ = Screen::Menu, go(Screen::Multiplayer);
    if (big_button(x1, at(0), bw, bh, tr("Direct connect")))
        open_server_edit(-2);
    const float half = (bw - gap) / 2; // [U-753]
    if (big_button(x0, at(1), half, bh, tr("Tutorial")))
        start_practice(false, true);
    if (big_button(x0 + half + gap, at(1), half, bh, tr("Practice")))
        start_practice(false);
    if (big_button(x1, at(1), half, bh, tr("OwnGames")))
        open_games();
    if (big_button(x1 + half + gap, at(1), half, bh, tr("Watch bots")))
        start_practice(true);
    if (big_button(x0, at(2), bw, bh, tr("Match history")))
        back_ = Screen::Menu, history_loaded_ = false, go(Screen::Replays);
    if (big_button(x1, at(2), bw, bh, tr("Options")))
        back_ = Screen::Menu, go(Screen::Options);
    if (big_button(x0, at(3), bw, bh, tr("Full menu")))
        set_.phone_layout = false, set_.save();
#if !defined(SDL_PLATFORM_IOS)
    if (big_button(x1, at(3), bw, bh, tr("Quit")))
        quit_ = true; // (an iPhone app is never closed by itself)
#endif
    if (!status_.empty()) {
        const std::string s = fit_text(status_, W - 20, 2);
        text(ren_, cx - text_w(s, 2) / 2, at(4), s, {255, 160, 120}, 2);
    }
}

void App::phone_servers() {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float W = float(w), H = float(h), rw = std::min(W - 32, 1320.f), x = (W - rw) / 2;
    const bool stacked = rw < 1030;
    const float hb = std::clamp(H / 9, 44.f, 72.f), top = hb + 28, bottom = H - 8;
    const float row = stacked ? hb + 94 : 120;
    const float unit = std::min(190.f, rw * .196f);
    poll_servers(false);
    if (big_button(x, 12, unit, hb, tr("Back")))
        return go(Screen::Menu);
    display_text(ren_, x + unit + 18, 12, tr("Servers"), rw - unit * 3.5f - 42, hex(0xf4deba), hb);
    if (big_button(x + rw - unit * 2.5f - 8, 12, unit * 1.5f, hb, tr("Add server"), true))
        return open_server_edit(-1);
    if (big_button(x + rw - unit, 12, unit, hb, tr("Refresh")))
        poll_servers(true);
    const bool in_view = hover(ui_, 0, top, W, bottom - top); // (a row scrolled under the top bar takes no tap)
    if (in_view)
        phone_scroll_ -= ui_.wheel * 60;
    phone_scroll_ = std::clamp(phone_scroll_, 0.f, std::max(0.f, float(set_.servers.size()) * row - (bottom - top)));
    const SDL_Rect clip{0, int(top), w, int(bottom - top)};
    SDL_SetRenderClipRect(ren_, &clip);
    float y = top - phone_scroll_;
    for (std::size_t i = 0; i < set_.servers.size(); ++i, y += row) {
        if (y < top - row || y > bottom)
            continue;
        const ServerEntry s = set_.servers[i]; // (a copy: a button below may change the list)
        const ServerInfo &in = infos_[i];
        fill_rect(ren_, x, y, rw, row - 8, hex(0x10212e, 248));
        rect(ren_, x, y, rw, row - 8, hex(0x415767));
        const float bw = stacked ? (rw - 40) / 4 : std::min(172.f, rw * .148f);
        const float bx = stacked ? x + 8 : x + rw - 4 * (bw + 8);
        const float info = stacked ? rw - 24 : bx - x - 24;
        text_fit(ren_, x + 12, y + 14, tr(s.name), info, hex(0xffecd0), stacked ? 1.82f : 2.36f);
        text_fit(ren_, x + 12, y + (stacked ? 40 : 52), server_status(in), info, hex(in.ok ? 0x87e2bc : 0xf1b894), stacked ? 1.44f : 1.64f);
        text_fit(ren_, x + 12, y + (stacked ? 61 : 82), in.ok ? in.motd : s.address, info, hex(0xa4bdc8), 1.22f);
        const float by = y + (stacked ? 78 : 12), bh = stacked ? hb : row - 32;
        if (big_button(bx, by, bw, bh, tr("Join"), true) && in_view) {
            SDL_SetRenderClipRect(ren_, nullptr);
            return net_.password = s.password, connect_to(s.address);
        }
        if (big_button(bx + bw + 8, by, bw, bh, tr("Watch")) && in_view) {
            SDL_SetRenderClipRect(ren_, nullptr);
            return net_.password = s.password, watch_next_ = true, connect_to(s.address);
        }
        if (big_button(bx + 2 * (bw + 8), by, bw, bh, tr("Replays")) && in_view) {
            SDL_SetRenderClipRect(ren_, nullptr);
            return back_ = Screen::Multiplayer, open_server_replays(s.address, s.password);
        }
        if (big_button(bx + 3 * (bw + 8), by, bw, bh, tr("Edit")) && in_view) {
            SDL_SetRenderClipRect(ren_, nullptr);
            return open_server_edit(int(i));
        }
    }
    SDL_SetRenderClipRect(ren_, nullptr);
    if (set_.servers.empty()) {
        text_fit(ren_, x, top + 20, tr("Add a server or use Direct connect."), rw, hex(0xcee2ed), 1.74f);
        if (big_button(x, top + 58, rw, hb, tr("Direct connect")))
            return open_server_edit(-2);
    }
}

void App::phone_edit() { // direct connect / add / edit, big
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float W = float(w), H = float(h), fw = std::min(W - 40, 960.f), x = (W - fw) / 2;
    const float bh = std::clamp(H * .117f, 43.f, 78.f), bw = (fw - 24) / 3;
    const float y = std::min(H - bh - 34, bh + 376);
    const float top = 22 + bh, step = (y - top) / 3, fs = std::min(2.1f, step / 49);
    const bool direct = edit_index_ == -2;
    if (big_button(x, 10, bw * .72f, bh, tr("Back")))
        return go(back_);
    display_text(ren_, x + bw * .72f + 18, 10,
                 direct            ? tr("Direct connect")
                 : edit_index_ < 0 ? tr("Add server")
                                   : tr("Edit server"),
                 fw - bw * .72f - 18, hex(0xf1ddb9), bh);
    float field_y = top + fs * 13;
    if (!direct)
        text_field(ren_, ui_, 31, x, field_y, fw, edit_name_, tr("Server name"), false, 40, fs), field_y += step;
    const bool go_now = text_field(ren_, ui_, 32, x, field_y, fw, edit_addr_, tr("Server address (host:port)"), false, 255, fs);
    field_y += step;
    text_field(ren_, ui_, 33, x, field_y, fw, edit_pass_, tr("Server password (optional)"), true, 40, fs);
    if (direct)
        text_field(ren_, ui_, 90, x, field_y + step, fw, acct_pass_, tr("Account password (optional)"), true, 40, fs);
    const bool valid = valid_server_address();
    if (valid && (go_now || ui_.clicked)) {
        const auto first = edit_addr_.find_first_not_of(' ');
        edit_addr_ = edit_addr_.substr(first, edit_addr_.find_last_not_of(' ') - first + 1);
    }
    if (!ui_.typed.empty() || ui_.backspace) confirm_server_delete_ = false;
    if (direct) {
        if (big_button(x, y, bw, bh, tr("Join"), valid, valid) || (valid && go_now))
            return direct_addr_ = edit_addr_, net_.password = edit_pass_, connect_to(edit_addr_);
        if (big_button(x + bw + 12, y, bw, bh, tr("Watch"), false, valid))
            return direct_addr_ = edit_addr_, net_.password = edit_pass_, watch_next_ = true, connect_to(edit_addr_);
        if (big_button(x + 2 * (bw + 12), y, bw, bh, tr("Server replays"), false, valid))
            return direct_addr_ = edit_addr_, back_ = Screen::ServerEdit, open_server_replays(edit_addr_, edit_pass_);
    } else {
        if (big_button(x, y, bw, bh, tr("Save"), valid, valid) || (valid && go_now)) return save_edited_server();
        if (edit_index_ >= 0 && big_button(x + bw + 12, y, bw, bh, confirm_server_delete_ ? tr("Confirm delete") : tr("Delete"))) {
            if (confirm_server_delete_) return save_edited_server(true);
            confirm_server_delete_ = true;
        }
    }
    if (!status_.empty())
        text_fit(ren_, x, y + bh + 10, status_, fw, hex(0xffbf93), 1.42f);
}

} // namespace em
