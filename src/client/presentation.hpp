#pragma once
// [U-777] Front-end and maker surfaces. Reserve brass for headings and
// landmarks, jade for active navigation, and team colours for game data.
#include <algorithm>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include "client/draw.hpp"

namespace em::chrome {

using gfx::Rgba;
inline constexpr Rgba ink = gfx::hex(0x0b1621), indigo = gfx::hex(0x122334), panel = gfx::hex(0x192d3c);
inline constexpr Rgba raised = gfx::hex(0x213b49), selected = gfx::hex(0x1b4549), line = gfx::hex(0x365364);
inline constexpr Rgba paper = gfx::hex(0xf6efda), soft = gfx::hex(0xa6bfc7), brass = gfx::hex(0xecc17e);
inline constexpr Rgba jade = gfx::hex(0x75d7bb), vermilion = gfx::hex(0xf39b81);

// A small inlaid lozenge where a rule breaks. No dependence on symbol fonts.
inline void diamond(SDL_Renderer* r, float cx, float cy, float d, Rgba colour) {
    gfx::fill_tri(r, {cx-d, cy}, {cx, cy-d}, {cx+d, cy}, colour);
    gfx::fill_tri(r, {cx-d, cy}, {cx, cy+d}, {cx+d, cy}, colour);
}

inline void rule(SDL_Renderer* r, float x, float y, float w, Rgba colour = brass) {
    if (w < 28) return;
    const float end = x + std::min(w * .24f, 62.f);
    gfx::line(r, x, y, end - 4, y, gfx::with_alpha(colour, 160));
    diamond(r, end, y, 2.7f, colour);
    gfx::line(r, end + 5, y, x + w, y, gfx::with_alpha(colour, 77));
}

// A quiet field behind text with small brass corners on the leading edge.
inline void sheet(SDL_Renderer* r, float x, float y, float w, float h, Rgba background = indigo, Rgba accent = brass) {
    if (w <= 0 || h <= 0) return;
    gfx::fill_rect(r, x, y, w, h, background);
    gfx::rect(r, x, y, w, h, line);
    const float length = std::min({w * .14f, h * .18f, 24.f});
    for (float sign : {1.f, -1.f}) {
        const float left = sign > 0 ? x : x + w - 1;
        gfx::line(r, left, y, left + sign * length, y, accent);
        gfx::line(r, left, y, left, y + length * .5f, accent);
    }
}

// Use the home menu's baseline navigation for tabs. Retain the same SDL
// focus targets, clip tests and input consumption as normal buttons.
inline bool tab(SDL_Renderer* r, gfx::Ui& ui, float x, float y, float w, float h, std::string_view title,
                bool active, bool enabled = true) {
    if (w <= 0 || h <= 0) return false;
    const bool hot = enabled && gfx::hover(ui, x, y, w, h);
    const Rgba tone = !enabled ? soft : active ? jade : hot ? paper : soft;
    if (hot || active) gfx::fill_rect(r, x, y, w, h, gfx::with_alpha(hot ? raised : selected, hot ? 230 : 140));
    gfx::fill_rect(r, x, y + h - 2, w, active ? 2 : 1, active ? jade : hot ? brass : line);
    const float scale = std::clamp(h / 23.f, 1.f, 1.48f);
    const float space = std::max(1.f, w - 10);
    const float used = std::clamp(scale * space / std::max(1.f, gfx::text_w(title, scale)), .84f, scale);
    const auto fit = gfx::fit_text(std::string(title), space, used);
    gfx::text(r, x + (w - gfx::text_w(fit, used)) / 2, y + h / 2 - 4 * used - 1, fit, tone, used);
    return gfx::control(r, ui, x, y, w, h, enabled);
}

// A left-aligned menu row for long lists. The small check also identifies
// selected entries when the colour difference is hard to distinguish.
inline bool choice(SDL_Renderer* r, gfx::Ui& ui, float x, float y, float w, float h,
                   std::string_view title, bool active, bool enabled = true) {
    const bool hot = enabled && gfx::hover(ui, x, y, w, h);
    const auto face = active ? selected : hot ? raised : panel;
    gfx::fill_rect(r, x, y, w, h, face);
    gfx::fill_rect(r, x, y + h - 1, w, 1, line);
    const auto tone = active ? jade : enabled ? paper : soft;
    if (active) {
        gfx::fill_rect(r, x, y, 2, h, jade);
        gfx::line(r, x + w - 20, y + h / 2, x + w - 16, y + h / 2 + 4, jade);
        gfx::line(r, x + w - 16, y + h / 2 + 4, x + w - 9, y + h / 2 - 4, jade);
    }
    const float scale = std::clamp(h / 24.f, 1.f, 1.28f);
    gfx::text_fit(r, x + 10, y + h / 2 - 4 * scale, title, w - (active ? 38 : 20), tone, scale);
    return gfx::control(r, ui, x, y, w, h, enabled);
}

inline void scroll_mark(SDL_Renderer* r, float x, float y, float visible, float offset, float limit) {
    if (limit <= 0 || visible <= 0) return;
    const float grip = std::min(visible, std::max(16.f, visible * visible / (visible + limit)));
    gfx::fill_rect(r, x + 1, y, 1, visible, line);
    gfx::fill_rect(r, x, y + (visible - grip) * std::clamp(offset / limit, 0.f, 1.f), 3, grip, jade);
}

// Both local and server recordings use YYYYMMDD-HHMMSS_map. Preserve
// user-supplied filenames verbatim if they don't follow that pattern.
struct Recording {
    static std::string size_label(std::uintmax_t bytes) {
        return bytes < 1048576u ? std::format("{} KiB", (bytes + 1023u) / 1024u) : std::format("{:.1f} MiB", bytes / 1048576.);
    }
    std::string date, time, map;
    explicit Recording(const std::string& stem) {
        if (stem.size() <= 16 || stem[8] != '-' || stem[15] != '_' ||
            stem.substr(0, 8).find_first_not_of("0123456789") != std::string::npos ||
            stem.substr(9, 6).find_first_not_of("0123456789") != std::string::npos) {
            map = stem;
            return;
        }
        date = stem.substr(0, 4) + "-" + stem.substr(4, 2) + "-" + stem.substr(6, 2);
        time = stem.substr(9, 2) + ":" + stem.substr(11, 2) + ":" + stem.substr(13, 2);
        map = stem.substr(16);
    }
    void draw(SDL_Renderer* r, float x, float cy, float w, float scale = 1.f) const {
        gfx::text_fit(r, x, cy - 19 * scale, time, w - 8, paper, 1.37f * scale);
        gfx::text_fit(r, x, cy + 6 * scale, date, w - 8, soft, 1.04f * scale);
        gfx::line(r, x + w - 3, cy - 19 * scale, x + w - 3, cy + 19 * scale, line);
    }
};

}  // namespace em::chrome
