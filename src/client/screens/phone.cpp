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
    const bool hit = button(ren_, ui_, x, y, w, h, "", active, enabled);
    const float sc = text_w(label, 3) <= w - 16 ? 3.f : 2.f;
    const std::string fitted = fit_text(std::string(label), w - 12, sc);
    text(ren_, x + (w - text_w(fitted, sc)) / 2, y + (h - 8 * sc) / 2, fitted, enabled ? Rgba{240, 240, 245} : Rgba{120, 120, 120}, sc);
    return hit;
}

void App::phone_menu() {
    if (!version_offer_.empty()) return menu();  // (a server's own game version: the normal question)
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float W = float(w), H = float(h), cx = W / 2;
    text(ren_, cx - text_w("ELEMENTAL MOBA", 4) / 2, 24, "ELEMENTAL MOBA", {255, 170, 70}, 4);
    const float gap = 16, bw = std::min(560.f, (W - 3 * gap) / 2), bh = std::clamp((H - 150 - 4 * gap) / 4, 60.f, 110.f);
    const float x0 = cx - bw - gap / 2, x1 = cx + gap / 2;
    const auto at = [&](int i) { return 92 + float(i) * (bh + gap); };
    if (big_button(x0, at(0), bw, bh, tr("Servers"))) back_ = Screen::Menu, go(Screen::Multiplayer);
    if (big_button(x1, at(0), bw, bh, tr("Direct connect"))) open_server_edit(-2);
    const float half = (bw - gap) / 2;  // [U-753]
    if (big_button(x0, at(1), half, bh, tr("Tutorial"))) start_practice(false, true);
    if (big_button(x0 + half + gap, at(1), half, bh, tr("Practice"))) start_practice(false);
    if (big_button(x1, at(1), bw, bh, tr("Watch bots"))) start_practice(true);
    if (big_button(x0, at(2), bw, bh, tr("Match history"))) back_ = Screen::Menu, history_loaded_ = false, go(Screen::Replays);
    if (big_button(x1, at(2), bw, bh, tr("Options"))) back_ = Screen::Menu, go(Screen::Options);
    if (big_button(x0, at(3), bw, bh, tr("All screens (the PC menu)"))) set_.phone_layout = false, set_.save();
#if !defined(SDL_PLATFORM_IOS)
    if (big_button(x1, at(3), bw, bh, tr("Quit"))) quit_ = true;  // (an iPhone app is never closed by itself)
#endif
    if (!status_.empty()) {
        const std::string s = fit_text(status_, W - 20, 2);
        text(ren_, cx - text_w(s, 2) / 2, at(4), s, {255, 160, 120}, 2);
    }
}

void App::phone_servers() {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float W = float(w), H = float(h), x = 16, rw = W - 32, top = 100, bottom = H - 8, row = 124;
    poll_servers(false);
    if (big_button(x, 14, 180, 70, tr("Back"))) return go(Screen::Menu);
    text(ren_, x + 200, 36, tr("Servers"), {255, 200, 120}, 3);
    if (big_button(W - x - 520, 14, 290, 70, tr("Add server"))) return open_server_edit(-1);
    if (big_button(W - x - 220, 14, 220, 70, tr("Refresh"))) poll_servers(true);
    const bool in_view = hover(ui_, 0, top, W, bottom - top);  // (a row scrolled under the top bar takes no tap)
    if (in_view) phone_scroll_ -= ui_.wheel * 60;
    phone_scroll_ = std::clamp(phone_scroll_, 0.f, std::max(0.f, float(set_.servers.size()) * row - (bottom - top)));
    const SDL_Rect clip{0, int(top), w, int(bottom - top)};
    SDL_SetRenderClipRect(ren_, &clip);
    float y = top - phone_scroll_;
    for (std::size_t i = 0; i < set_.servers.size(); ++i, y += row) {
        if (y < top - row || y > bottom) continue;
        const ServerEntry s = set_.servers[i];  // (a copy: a button below may change the list)
        const ServerInfo& in = infos_[i];
        fill_rect(ren_, x, y, rw, row - 8, {28, 28, 40, 255});
        rect(ren_, x, y, rw, row - 8, {80, 80, 100});
        const float bw = 170, bx = x + rw - 4 * (bw + 8);  // Join · Watch · Replays · Edit
        text(ren_, x + 12, y + 12, fit_text(tr(s.name), bx - x - 24, 3), {255, 255, 255}, 3);
        text(ren_, x + 12, y + 50, fit_text(server_status(in), bx - x - 24, 2), in.ok ? Rgba{140, 230, 140} : Rgba{230, 120, 120}, 2);
        text(ren_, x + 12, y + 80, fit_text(in.ok ? in.motd : s.address, bx - x - 24, 1.5f), {170, 170, 190}, 1.5f);
        const float by = y + 12, bh = row - 32;
        if (big_button(bx, by, bw, bh, tr("Join")) && in_view) return net_.password = s.password, connect_to(s.address);
        if (big_button(bx + bw + 8, by, bw, bh, tr("Watch")) && in_view) return net_.password = s.password, watch_next_ = true, connect_to(s.address);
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
    if (set_.servers.empty()) text(ren_, x + 12, top + 20, tr("No saved servers: Add server, or Direct connect on the home screen."), {200, 200, 210}, 2);
}

void App::phone_edit() {  // direct connect / add / edit, big
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    const float W = float(w), x = 16, fw = std::min(W - 32, 960.f), fs = 2.2f;
    const bool direct = edit_index_ == -2;
    if (big_button(x, 14, 180, 70, tr("Back"))) return go(direct ? Screen::Menu : Screen::Multiplayer);
    text(ren_, x + 200, 36, direct ? tr("Direct connect") : edit_index_ < 0 ? tr("Add server") : tr("Edit server"), {255, 200, 120}, 3);
    float y = 140;
    if (!direct) text_field(ren_, ui_, 31, x, y, fw, edit_name_, tr("Server name"), false, 40, fs), y += 96;
    const bool go_now = text_field(ren_, ui_, 32, x, y, fw, edit_addr_, tr("Server address (host:port)"), false, 80, fs);
    y += 96;
    text_field(ren_, ui_, 33, x, y, fw, edit_pass_, tr("Password (if the server has one)"), false, 40, fs);
    y += 96;
    if (direct) text_field(ren_, ui_, 90, x, y, fw, acct_pass_, tr("Account password (servers with registration)"), true, 40, fs), y += 96;
    const float bw = std::min(300.f, (W - 32 - 2 * 12) / 3), bh = 84;
    if (direct) {
        if (big_button(x, y, bw, bh, tr("Join")) || go_now) return direct_addr_ = edit_addr_, net_.password = edit_pass_, connect_to(edit_addr_);
        if (big_button(x + bw + 12, y, bw, bh, tr("Watch"))) return direct_addr_ = edit_addr_, net_.password = edit_pass_, watch_next_ = true, connect_to(edit_addr_);
        if (big_button(x + 2 * (bw + 12), y, bw, bh, tr("Server replays"))) return direct_addr_ = edit_addr_, back_ = Screen::ServerEdit, open_server_replays(edit_addr_, edit_pass_);
    } else {
        if (big_button(x, y, bw, bh, tr("Save")) || go_now) return save_edited_server();
        if (edit_index_ >= 0 && big_button(x + bw + 12, y, bw, bh, tr("Delete"))) return save_edited_server(true);
    }
    if (!status_.empty()) text(ren_, x, y + bh + 14, fit_text(status_, W - 32, 2), {255, 160, 120}, 2);
}

}  // namespace em
