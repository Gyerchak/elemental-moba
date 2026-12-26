#pragma once
#include <format>
#include <string_view>
#include "client/draw.hpp"
#include "client/locale.hpp"
#include "client/net_client.hpp"

namespace em::gfx {
inline bool vote_options(SDL_Renderer* r, Ui& ui, float x, float& y, float width, int& loading, int& game, int& pct, int& opponents) {
    bool changed = false;
    auto selector = [&](std::string_view title, int& mode) {
        const auto label = mode == 0 ? tr("Individual") : mode == 1 ? tr("Team majority") :
                           mode == 2 ? tr("Match majority") : tr("Unanimous match");
        if (button(r, ui, x, y, width, 26, std::format("{} · {}", title, label)))
            mode = (mode + 1) % 4, changed = true;
        y += 30;
    };
    selector(tr("Pause start"), loading);
    selector(tr("Pause match"), game);
    changed |= slider(r, ui, 9121, x, y, width, pct, 1, 100, tr("Surrender · team agreement (%)"), 1, 100);
    y += 30;
    changed |= slider(r, ui, 9122, x, y, width, opponents, 0, 5, tr("Surrender · opponents needed"), 0, 32);
    y += 30;
    return changed;
}

inline bool vote_panel(SDL_Renderer* r, Ui& ui, NetClient& client, float x, float y, float width) {
    const auto& v = client.ballot;
    using enum net::Proposal;
    if (v.type == None) return false;
    const auto action = v.type == Load ? tr("Pause start") : v.type == Pause ? tr("Pause match") :
                        v.type == Accept ? tr("Accept surrender") : tr("Surrender");
    const auto tally = std::format("{} / {}   ·   {} s", v.yes, v.needed, v.left_s);
    fill_rect(r, x, y, width, 56, {9, 20, 31, 246});
    rect(r, x, y, width, 56, {196, 160, 94});
    text_fit(r, x + 8, y + 9, std::format("{} · {}", action, client.proposer), width - 16, {245, 222, 164});
    text_fit(r, x + 8, y + 34, tally, width - 148, {232, 241, 252});
    if (button(r, ui, x + width - 138, y + 25, 62, 25, tr("Yes"), v.choice == 1) && !v.choice) client.vote(true);
    if (button(r, ui, x + width - 70, y + 25, 62, 25, tr("No"), v.choice == 2) && !v.choice) client.vote(false);
    return hover(ui, x, y, width, 56);
}
}
