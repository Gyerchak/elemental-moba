#pragma once
// [U-03][X-17] Placeholder renderer primitives on SDL3's 2D renderer: coloured circles, precise
// union outlines for fluid skills [U-131], font text. Immediate-mode widgets for menus.
#include <SDL3/SDL.h>

#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "core/hitbox.hpp"

namespace em::gfx {

struct Rgba {
    std::uint8_t r = 255, g = 255, b = 255, a = 255;
};
[[nodiscard]] constexpr Rgba hex(std::uint32_t c, std::uint8_t a = 255) {
    return {std::uint8_t(c >> 16), std::uint8_t(c >> 8), std::uint8_t(c), a};
}
[[nodiscard]] constexpr Rgba with_alpha(Rgba c, std::uint8_t a) { return {c.r, c.g, c.b, a}; }
[[nodiscard]] constexpr Rgba mixc(Rgba a, Rgba b, int pct) {
    auto m = [&](std::uint8_t x, std::uint8_t y) { return std::uint8_t((x * (100 - pct) + y * pct) / 100); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
}
[[nodiscard]] constexpr Rgba mulc(Rgba a, Rgba b) {  // [U-637] one colour as a filter over another (a tint × a light)
    auto m = [&](std::uint8_t x, std::uint8_t y) { return std::uint8_t(x * y / 255); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
}

void set_color(SDL_Renderer* r, Rgba c);
// [U-268] resource bar colours: calm flame (steady warm orange), rage (chaotic flame: flickers red ↔ orange)
[[nodiscard]] Rgba resource_colour(std::uint8_t kind, std::uint64_t ticks_ms);
void fill_circle(SDL_Renderer* r, float x, float y, float rad, Rgba c, int segments = 24);
void circle(SDL_Renderer* r, float x, float y, float rad, Rgba c, int segments = 32);
void fill_rect(SDL_Renderer* r, float x, float y, float w, float h, Rgba c);
void rect(SDL_Renderer* r, float x, float y, float w, float h, Rgba c);
void line(SDL_Renderer* r, float x0, float y0, float x1, float y1, Rgba c);
// [U-611] a filled triangle in screen space
void fill_tri(SDL_Renderer* r, SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, Rgba col);

// [U-776] Measured UTF-8 text with a symbol fallback. The game and standalone tools
// use the same type metrics. Display type is reserved for titles.
float display_text(SDL_Renderer* r, float x, float y, std::string_view s, float max_w, Rgba color, float height);
void release_text();
void text(SDL_Renderer* r, float x, float y, std::string_view s, Rgba c = {}, float scale = 1);
// [U-502] while on, text() only remembers: names and damage numbers are drawn after the world image is scaled, so they stay
// readable at every quality level
void defer_text(bool on);
void flush_text(SDL_Renderer* r);
[[nodiscard]] float text_w(std::string_view s, float scale = 1);
void init_text(SDL_Renderer* r);  // once, after the renderer exists
// Cut `s` (UTF-8 safe) so it fits in `max_w` pixels, ending with "…" when cut [U-250] (no text over other text).
[[nodiscard]] std::string fit_text(std::string s, float max_w, float scale = 1);
// [fin-lang] text that does not fit is drawn smaller first (down to `min_scale`), cut with "…" only after that; returns the scale used
float text_fit(SDL_Renderer* r, float x, float y, std::string_view s, float max_w, Rgba c = {}, float scale = 1, float min_scale = 0.75f);
// greedy word wrap at `max_w` pixels (the setup editor, the loadout cards [U-586])
[[nodiscard]] std::vector<std::string> wrap_lines(const std::string& s, float max_w);
// [U-444] a cooldown sweep: the part of the square [x, y, s] still on cooldown (fraction 0 … 1), clockwise from 12 o'clock
void cooldown_sweep(SDL_Renderer* r, float x, float y, float s, float fraction, Rgba c);
// a ring arc (progress 0 … 1, clockwise from 12 o'clock) around a centre
void ring_arc(SDL_Renderer* r, float cx, float cy, float rad, float progress, Rgba c, float thick = 2);
// [U-389] the first n CHARACTERS (UTF-8 safe: never half a Polish letter)
[[nodiscard]] inline std::string utf8_cut(std::string_view s, std::size_t n) {
    std::size_t i = 0, chars = 0;
    while (i < s.size() && chars < n) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        i += c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        ++chars;
    }
    return std::string(s.substr(0, std::min(i, s.size())));
}
void end_frame_text(bool prepare_menu = false);  // drop unused labels, optionally prime common menu sizes
// [U-626] small pictures inside text (stat icons): icon_tag("icons/stats/attack.png") = two private-use characters that
// text() draws as that picture (square, text height, two character cells wide, so monospace columns stay in line);
// text_w / fit_text / wrap_lines count it the same way. `fallback` = the picture to use when the first one is missing.
[[nodiscard]] std::string icon_tag(std::string_view picture, std::string_view fallback = {});
// how a picture is found: resource path → file path ("" = none). Set once by the app (resource packs).
void set_icon_source(std::function<std::string(const std::string&)> find);
// the picture of a tag at any size, without text (loadout cards); false = no picture
bool tag_picture(SDL_Renderer* r, std::string_view tag, float x, float y, float size, bool dim = false);

// World → screen transform [U-174][U-175].
//  flip: the Earth Nation sees the map turned 180°, so EVERY team has its base bottom-left.
//  gy:   ground squash of the tilted LoL-like camera (1 = top-down debug view).
//  hz:   how much height (units above the ground) moves things up the screen (0 = top-down).
inline constexpr float kViewMap = 16'384.f;
struct View {
    float cx = 0, cy = 0;  // world units at screen centre
    float zoom = 0.85f;    // pixels per unit
    float sw = 1280, sh = 720;
    bool flip = false;
    float gy = 1.f, hz = 0.f;
    [[nodiscard]] float fx(float w) const { return flip ? kViewMap - w : w; }
    [[nodiscard]] float sx(float wx) const { return (fx(wx) - fx(cx)) * zoom + sw / 2; }
    [[nodiscard]] float sy(float wy) const { return (fx(wy) - fx(cy)) * zoom * gy + sh / 2; }
    [[nodiscard]] float sy_h(float wy, float height) const { return sy(wy) - height * zoom * hz; }
    [[nodiscard]] float wx(float px) const { const float t = (px - sw / 2) / zoom + fx(cx); return flip ? kViewMap - t : t; }
    [[nodiscard]] float wy(float py) const { const float t = (py - sh / 2) / (zoom * gy) + fx(cy); return flip ? kViewMap - t : t; }
    [[nodiscard]] float rx(float r) const { return r * zoom; }
    [[nodiscard]] float ry(float r) const { return r * zoom * gy; }
};

// [U-501] a soft round light / shadow: fades out towards its edge; additive = glow, else a shadow / haze
void soft_disc(SDL_Renderer* r, float x, float y, float rx, float ry, Rgba c, bool additive = false);
void fill_ellipse(SDL_Renderer* r, float x, float y, float rx, float ry, Rgba c, int segments = 24);
void ellipse(SDL_Renderer* r, float x, float y, float rx, float ry, Rgba c, int segments = 32);
// a circle lying on the ground (an ellipse when the camera is tilted)
inline void ground_fill(SDL_Renderer* r, const View& v, float wx, float wy, float wr, Rgba c, int seg = 24) {
    fill_ellipse(r, v.sx(wx), v.sy(wy), v.rx(wr), v.ry(wr), c, seg);
}
inline void ground_ring(SDL_Renderer* r, const View& v, float wx, float wy, float wr, Rgba c, int seg = 48) {
    ellipse(r, v.sx(wx), v.sy(wy), v.rx(wr), v.ry(wr), c, seg);
}

// Filled union of circles + the exact outer edge (only arc parts not inside another circle) [U-131].
void fill_shape(SDL_Renderer* r, const View& v, const Shape& s, Rgba fill);
// [U-639] a skill's own picture on its EXACT hitbox: the picture spans the shape's box along (dx, dy) — a frame's left edge at the back,
// its right edge at the front — and only the shape (the union of its circles) shows it; frame f of n side by side
void fill_shape_picture(SDL_Renderer* r, const View& v, const Shape& s, SDL_Texture* t, float dx, float dy, int f, int n, Rgba tint = {});
void outline_shape(SDL_Renderer* r, const View& v, const Shape& s, Rgba edge, float thickness = 1.5f);
// [U-510] an exact polygon lying on the ground
void fill_poly(SDL_Renderer* r, const View& v, const Poly& p, Rgba fill);
void outline_poly(SDL_Renderer* r, const View& v, const Poly& p, Rgba edge, float thickness = 1.5f);
// [U-510] a picture lying on the ground: centred at (wx, wy), half_fwd along the direction, half_side across it; frame `f` of `n` side by side
void ground_picture(SDL_Renderer* r, const View& v, SDL_Texture* t, float wx, float wy, float dx, float dy, float half_fwd, float half_side, int f, int n, Rgba tint = {});

// ---- tiny immediate-mode UI
struct Ui {
    float mx = 0, my = 0;
    bool clicked = false, rclicked = false;  // this frame
    bool down = false;
    std::string typed;   // text typed this frame
    bool copy = false;  // [U-506] Ctrl+C this frame
    bool backspace = false, enter = false;
    int focus = -1;      // focused text field id
    int drag = -1;       // slider being dragged
    float wheel = 0;     // mouse wheel this frame (+ = up)
    int num_id = -1;     // [U-577] slider whose number box is being typed into (focus = kNumFocus + id)
    std::string num_buf;
    // [U-771] what a gamepad's focus can move to: every button and text field drawn in view this frame (targets), and last frame's (the app
    // swaps them at the start of a frame); pad_ring: the pad moved the focus (a ring shows it, until the mouse moves)
    std::vector<SDL_FRect> targets, last_targets;
    bool pad_ring = false;
    bool editor = false;  // [U-775] creator controls
};
// [U-771] the gamepad's focus: the pointer goes to the middle of the button / field (of last frame) nearest it in that way (dx, dy:
// −1 / 0 / 1); false = nothing that way
bool pad_focus(Ui& ui, int dx, int dy);
// [U-771] the size a screen (a menu, the match) is laid out in: with a UI size set (Options → Window) the logical size (SDL's output size calls ignore
// it), else the output's
void screen_size(SDL_Renderer* r, int* w, int* h);
inline constexpr int kNumFocus = 100'000;  // [U-577] ui.focus of a typed slider number (>= 0, so text input stays on)
// Register custom-drawn controls for keyboard, gamepad, touch and mouse input.
bool control(SDL_Renderer* r, Ui& ui, float x, float y, float w, float h, bool enabled = true);
bool button(SDL_Renderer* r, Ui& ui, float x, float y, float w, float h, std::string_view label, bool active = false,
            bool enabled = true);
// Drag a value between lo and hi; returns true while it changes. [U-577] The number on the right can be clicked and typed
// (Enter or a click elsewhere confirms; the value is kept inside lo..hi) — so EVERY slider also takes a typed number.
// [U-718] type_lo / type_hi: a typed number may go beyond what the bar drags (the bar stays handy for the usual numbers, the game's own
// limit is far wider); the defaults keep the typed number inside lo..hi.
inline constexpr int kNoTypedLimit = std::numeric_limits<int>::max();
bool slider(SDL_Renderer* r, Ui& ui, int id, float x, float y, float w, int& value, int lo, int hi, std::string_view label,
            int type_lo = kNoTypedLimit, int type_hi = -kNoTypedLimit);
// [U-577] the bar and its typed number box without a label (a bar of `sw` pixels, then a number box `nw` wide); slider() is a label + this
bool slider_bar(SDL_Renderer* r, Ui& ui, int id, float sx, float y, float sw, float nw, int& value, int lo, int hi,
                int type_lo = kNoTypedLimit, int type_hi = -kNoTypedLimit);
// Returns true when Enter is pressed in the field.
// ([U-103] masked: shows * for each character and never copies — passwords)
// [U-718] max_len: the most characters (a longer text shows its end); [U-771] scale: all of it bigger (the phone layout)
bool text_field(SDL_Renderer* r, Ui& ui, int id, float x, float y, float w, std::string& value, std::string_view label, bool masked = false,
                std::size_t max_len = 40, float scale = 1);
[[nodiscard]] inline bool hover(const Ui& ui, float x, float y, float w, float h) {
    return ui.mx >= x && ui.mx < x + w && ui.my >= y && ui.my < y + h;
}

// [U-737] a chat log in a box (the lobby chat, the server app's chat): every line wrapped to the box (a word longer than the box is
// cut), nothing drawn outside it, the newest at the bottom; the wheel over it scrolls back (with a bar on its right), and while
// scrolled back the rows in view stay put when new lines come
struct LogBox {
    using Line = std::pair<std::string, Rgba>;
    float scroll = 0;  // rows back from the newest
    // the lines again, only when they (`key`) or the width changed: wrapping every frame would measure every word every frame
    [[nodiscard]] bool stale(std::uint64_t key, float w) const { return key != key_ || w != width_; }
    void set(std::uint64_t key, float w, const std::vector<Line>& lines);
    void draw(SDL_Renderer* r, Ui& ui, float x, float y, float w, float h);

private:
    std::uint64_t key_ = ~0ull;
    float width_ = -1;
    std::vector<Line> rows_;
};

}  // namespace em::gfx
