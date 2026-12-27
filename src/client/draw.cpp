// Drawing primitives. See draw.hpp.
#include "client/draw.hpp"
#include "game/own_games.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

#include <SDL3_ttf/SDL_ttf.h>

namespace em::gfx {

void set_color(SDL_Renderer* r, Rgba c) { SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a); }

Rgba resource_colour(std::uint8_t kind, std::uint64_t t) {
    switch (kind) {
        case 0: return {60, 150, 255, 255};   // water
        case 1: return {255, 175, 60, 255};   // calm flame (fuel)
        case 5: {                              // rage: chaotic flame
            const float f = 0.5f + 0.5f * std::sin(float(t % 100'000) * 0.023f) * std::sin(float(t % 100'000) * 0.0071f);
            return mixc({200, 20, 40, 255}, {255, 110, 0, 255}, int(f * 100));
        }
        case 6: return {70, 110, 255, 255};    // [U-476] mana
        default: return {235, 225, 90, 255};  // energy / ammo
    }
}

// [U-467] whole-screen glitches: ONE triangle with a NaN / infinite / gigantic corner (a bad position, a zoom of 0, a
// huge radius) is stretched over the whole screen by the GPU. Every primitive checks its numbers first and skips such
// a shape (a missing circle for one frame is invisible; a screen-wide smear is not).
namespace {
constexpr float kSaneLimit = 60'000.f;
[[nodiscard]] bool sane(float v) { return std::isfinite(v) && std::abs(v) < kSaneLimit; }
[[nodiscard]] bool sane(float x, float y, float r = 0) { return sane(x) && sane(y) && sane(r) && r < kSaneLimit / 4; }
}  // namespace

void fill_circle(SDL_Renderer* r, float x, float y, float rad, Rgba c, int seg) {
    if (!sane(x, y, rad)) return;
    if (rad <= 0.3f) return;
    // [U-389] reused buffers: no heap allocation per shape (hundreds per frame used to hitch)
    thread_local std::vector<SDL_Vertex> v;
    thread_local std::vector<int> idx;
    v.resize(std::size_t(seg) + 1);
    idx.clear();
    const SDL_FColor fc{c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f};
    v[0] = {{x, y}, fc, {0, 0}};
    for (int i = 0; i < seg; ++i) {
        const float a = float(i) * 6.2831853f / float(seg);
        v[std::size_t(i) + 1] = {{x + std::cos(a) * rad, y + std::sin(a) * rad}, fc, {0, 0}};
        idx.insert(idx.end(), {0, i + 1, (i + 1) % seg + 1});
    }
    SDL_RenderGeometry(r, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
}

void circle(SDL_Renderer* r, float x, float y, float rad, Rgba c, int seg) {
    if (!sane(x, y, rad)) return;  // [U-467]
    thread_local std::vector<SDL_FPoint> p;  // [U-389] reused
    p.resize(std::size_t(seg) + 1);
    for (int i = 0; i <= seg; ++i) {
        const float a = float(i) * 6.2831853f / float(seg);
        p[std::size_t(i)] = {x + std::cos(a) * rad, y + std::sin(a) * rad};
    }
    set_color(r, c);
    SDL_RenderLines(r, p.data(), int(p.size()));
}

void soft_disc(SDL_Renderer* r, float x, float y, float rx, float ry, Rgba c, bool additive) {
    if (!sane(x, y, rx) || !sane(ry) || rx < 1 || ry < 1 || rx > 4'000.f || ry > 4'000.f) return;
    static SDL_Texture* tex = nullptr;  // white, alpha = a smooth falloff; made once
    static SDL_Renderer* owner = nullptr;
    if (!tex || owner != r) {
        constexpr int kS = 128;
        SDL_Surface* s = SDL_CreateSurface(kS, kS, SDL_PIXELFORMAT_RGBA32);
        if (!s) return;
        for (int j = 0; j < kS; ++j)
            for (int i = 0; i < kS; ++i) {
                const float dx = (float(i) + 0.5f) / kS * 2 - 1, dy = (float(j) + 0.5f) / kS * 2 - 1;
                const float q = std::max(0.f, 1.f - std::sqrt(dx * dx + dy * dy));
                auto* px = static_cast<std::uint8_t*>(s->pixels) + std::size_t(j) * std::size_t(s->pitch) + std::size_t(i) * 4;
                px[0] = px[1] = px[2] = 255;
                px[3] = std::uint8_t(255.f * q * q * (3 - 2 * q));
            }
        tex = SDL_CreateTextureFromSurface(r, s);
        SDL_DestroySurface(s);
        owner = r;
        if (!tex) return;
        SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
    }
    SDL_SetTextureBlendMode(tex, additive ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
    SDL_SetTextureColorMod(tex, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(tex, c.a);
    const SDL_FRect d{x - rx, y - ry, rx * 2, ry * 2};
    SDL_RenderTexture(r, tex, nullptr, &d);
}

void fill_ellipse(SDL_Renderer* r, float x, float y, float rx, float ry, Rgba c, int seg) {
    if (rx <= 0.3f || ry <= 0.2f) return;
    if (!sane(x, y, rx) || !sane(ry) || ry > kSaneLimit / 4) return;  // [U-467]
    // [U-389] reused buffers: no heap allocation per shape (hundreds per frame used to hitch)
    thread_local std::vector<SDL_Vertex> v;
    thread_local std::vector<int> idx;
    v.resize(std::size_t(seg) + 1);
    idx.clear();
    const SDL_FColor fc{c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f};
    v[0] = {{x, y}, fc, {0, 0}};
    for (int i = 0; i < seg; ++i) {
        const float a = float(i) * 6.2831853f / float(seg);
        v[std::size_t(i) + 1] = {{x + std::cos(a) * rx, y + std::sin(a) * ry}, fc, {0, 0}};
        idx.insert(idx.end(), {0, i + 1, (i + 1) % seg + 1});
    }
    SDL_RenderGeometry(r, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
}

void ellipse(SDL_Renderer* r, float x, float y, float rx, float ry, Rgba c, int seg) {
    if (!sane(x, y, rx) || !sane(ry) || ry > kSaneLimit / 4) return;  // [U-467]
    thread_local std::vector<SDL_FPoint> p;  // [U-389] reused
    p.resize(std::size_t(seg) + 1);
    for (int i = 0; i <= seg; ++i) {
        const float a = float(i) * 6.2831853f / float(seg);
        p[std::size_t(i)] = {x + std::cos(a) * rx, y + std::sin(a) * ry};
    }
    set_color(r, c);
    SDL_RenderLines(r, p.data(), int(p.size()));
}

void cooldown_sweep(SDL_Renderer* r, float x, float y, float s, float fraction, Rgba c) {
    fraction = std::clamp(fraction, 0.f, 1.f);
    if (fraction <= 0) return;
    // a fan from the centre: the cooled-down part (from 12 o'clock clockwise) is open, the rest is shaded — clipped to
    // the square by projecting each ray onto the square's border
    const float cx = x + s / 2, cy = y + s / 2, h = s / 2;
    const int steps = std::max(4, int(64 * fraction));
    thread_local std::vector<SDL_Vertex> v;
    thread_local std::vector<int> idx;
    v.clear(), idx.clear();
    const SDL_FColor fc{c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f};
    v.push_back({{cx, cy}, fc, {0, 0}});
    const float start = (1 - fraction) * 6.2831853f;  // the shaded part ends at 12 o'clock (it shrinks clockwise)
    for (int i = 0; i <= steps; ++i) {
        const float a = start + float(i) / float(steps) * fraction * 6.2831853f;
        const float dx = std::sin(a), dy = -std::cos(a);
        const float k = h / std::max(std::abs(dx), std::abs(dy));  // to the square's border
        v.push_back({{cx + dx * k, cy + dy * k}, fc, {0, 0}});
        if (i > 0) idx.insert(idx.end(), {0, i, i + 1});
    }
    SDL_RenderGeometry(r, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
}

void ring_arc(SDL_Renderer* r, float cx, float cy, float rad, float progress, Rgba c, float thick) {
    progress = std::clamp(progress, 0.f, 1.f);
    const int steps = std::max(3, int(40 * progress));
    set_color(r, c);
    for (float t = 0; t < thick; t += 1)
        for (int i = 0; i < steps; ++i) {
            const float a0 = float(i) / float(steps) * progress * 6.2831853f, a1 = float(i + 1) / float(steps) * progress * 6.2831853f;
            SDL_RenderLine(r, cx + std::sin(a0) * (rad + t), cy - std::cos(a0) * (rad + t), cx + std::sin(a1) * (rad + t), cy - std::cos(a1) * (rad + t));
        }
}

void fill_rect(SDL_Renderer* r, float x, float y, float w, float h, Rgba c) {
    if (!sane(x, y) || !sane(w, h)) return;  // [U-467]
    set_color(r, c);
    const SDL_FRect f{x, y, w, h};
    SDL_RenderFillRect(r, &f);
}
void rect(SDL_Renderer* r, float x, float y, float w, float h, Rgba c) {
    set_color(r, c);
    const SDL_FRect f{x, y, w, h};
    SDL_RenderRect(r, &f);
}
void line(SDL_Renderer* r, float x0, float y0, float x1, float y1, Rgba c) {
    if (!sane(x0, y0) || !sane(x1, y1)) return;  // [U-467]
    set_color(r, c);
    SDL_RenderLine(r, x0, y0, x1, y1);
}

namespace {
// [U-778] Probe using views of the label and its size (or the icon and
// fallback). Only a cache miss needs owning strings.
template<class Name, class Detail>
struct DrawKey {
    Name name;
    Detail detail;
    template<class N, class D>
    bool operator==(const DrawKey<N, D>& other) const { return detail == other.detail && name == other.name; }
};
struct DrawHash {
    using is_transparent = void;
    template<class N, class D>
    std::size_t operator()(const DrawKey<N, D>& k) const noexcept {
        return std::hash<std::string_view>{}(k.name) ^ (std::hash<D>{}(k.detail) * 0x9e3779b9u);
    }
};
template<class Detail, class Value>
using DrawCache = std::unordered_map<DrawKey<std::string, Detail>, Value, DrawHash, std::equal_to<>>;

struct Cached {
    TTF_Text* t = nullptr;
    std::uint32_t used = 0;
    int w = -1, h = 0;
};
struct TextState {
    TTF_TextEngine* engine = nullptr;
    std::unordered_map<int, TTF_Font*> fonts;  // pixel size → font
    DrawCache<int, Cached> cache;
    std::uint32_t frame = 0;
    std::size_t next_glyph = 0;
    bool ok = false;
} g_text;

int px_of(float scale) { return std::max(8, int(std::lround(11.25f * scale + 1.65f))); }

// Negative keys select display type. Symbol fallback has a separate cache entry.
TTF_Font* font_px(int px) {
    if (auto it = g_text.fonts.find(px); it != g_text.fonts.end()) return it->second;
    const auto size = float(std::abs(px));
    const auto fonts = games::home() / "resourcepacks" / "default" / "fonts";
    const auto path = fonts / (px < 0 ? "DejaVuSerif.ttf" : "AdwaitaSans-Regular.ttf");
    const auto mono = (fonts / "DejaVuSansMono.ttf").string();
    auto* f = TTF_OpenFont(path.string().c_str(), size);
    if (!f) f = TTF_OpenFont(mono.c_str(), size);
    else if (px > 0) {
        if (auto* symbols = TTF_OpenFont(mono.c_str(), size)) {
            TTF_AddFallbackFont(f, symbols);
            g_text.fonts[10000 + px] = symbols;
        }
    }
    if (f) TTF_SetFontHinting(f, TTF_HINTING_LIGHT);
    g_text.fonts[px] = f;
    return f;
}
enum class TextUse { Draw, Measure };
Cached* cached_px(std::string_view s, int px, TextUse use = TextUse::Draw) {
    auto it = g_text.cache.find(DrawKey{s, px});
    if (it == g_text.cache.end())
        it = g_text.cache.try_emplace(DrawKey{std::string(s), px}).first;
    auto& entry = it->second;
    entry.used = g_text.frame;
    if (use == TextUse::Measure) {
        // [U-778] A fitting pass can try several sizes. Only the chosen size
        // should populate the GPU atlas. Measure with the same font and hinting.
        if (entry.w < 0) {
            int w = 0, h = 0;
            TTF_Font* f = font_px(px);
            if (!f || !TTF_GetStringSize(f, s.data(), s.size(), &w, &h)) return nullptr;
            entry.w = w;
            entry.h = h;
        }
    } else if (!entry.t) {
        TTF_Font* f = font_px(px);
        if (!f || !(entry.t = TTF_CreateText(g_text.engine, f, s.data(), s.size()))) return nullptr;
    }
    return &entry;
}

// ---------------------------------------------------------------- [U-626] icons inside text
// A tag = U+E000 + U+E100 + id (two private-use characters, 3 UTF-8 bytes each). A lone half (cut by fit_text) is dropped.
constexpr char32_t kTagLead = 0xE000, kTagBase = 0xE100, kTagLast = 0xF8FF;
struct InlineIcon {
    std::string picture, fallback;
    std::string file;  // where it was found last ("" = nowhere)
    std::uint32_t found_at = 0;
    bool looked = false;
};
std::vector<InlineIcon> g_icons;
DrawCache<std::string, int> g_icon_ids;
std::function<std::string(const std::string&)> g_icon_find;
DrawCache<int, SDL_Texture*> g_icon_tex;

void put_utf8(std::string& s, char32_t c) {  // (only the 3-byte range is used here)
    s += char(0xE0 | (c >> 12)), s += char(0x80 | ((c >> 6) & 0x3F)), s += char(0x80 | (c & 0x3F));
}
// the private-use character at s[i] (0 = something else)
char32_t tag_char(std::string_view s, std::size_t i) {
    if (i + 2 >= s.size() || (static_cast<unsigned char>(s[i]) & 0xF0) != 0xE0) return 0;
    const char32_t c = (char32_t(static_cast<unsigned char>(s[i]) & 0x0F) << 12) | (char32_t(static_cast<unsigned char>(s[i + 1]) & 0x3F) << 6) |
                       char32_t(static_cast<unsigned char>(s[i + 2]) & 0x3F);
    return c >= kTagLead && c <= kTagLast ? c : 0;
}
// [U-778] Keep both halves of an inline icon together at a line break.
std::size_t next_character(std::string_view s, std::size_t i) {
    if (tag_char(s, i) == kTagLead && tag_char(s, i + 3) >= kTagBase) return i + 6;
    ++i;
    while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) ++i;
    return i;
}
struct Piece {
    std::string_view text;
    int icon = -1;
};
// splits text and icons; false (and nothing done) when the string has no tag characters
bool split_icons(std::string_view s, auto visit) {
    if (s.find('\xEE') == std::string_view::npos && s.find('\xEF') == std::string_view::npos) return false;
    std::size_t start = 0, i = 0;
    bool any = false;
    while (i < s.size()) {
        const char32_t c = tag_char(s, i);
        if (!c) {
            ++i;
            continue;
        }
        any = true;
        if (i > start) visit(Piece{s.substr(start, i - start)});
        const char32_t n = c == kTagLead ? tag_char(s, i + 3) : 0;
        if (n >= kTagBase && int(n - kTagBase) < int(g_icons.size())) visit(Piece{{}, int(n - kTagBase)}), i += 6;
        else i += 3;  // a lone half
        start = i;
    }
    if (any && start < s.size()) visit(Piece{s.substr(start)});
    return any;
}
const std::string& icon_file(int id) {
    InlineIcon& ic = g_icons[std::size_t(id)];
    if (!ic.looked || g_text.frame - ic.found_at > 120) {  // looked up again now and then: a pack may change
        ic.file = g_icon_find(ic.picture);
        if (ic.file.empty() && !ic.fallback.empty()) ic.file = g_icon_find(ic.fallback);
        ic.looked = true, ic.found_at = g_text.frame;
    }
    return ic.file;
}
// the picture made for this pixel size (halved step by step: a clean small icon, not a sparkly one)
SDL_Texture* icon_texture(SDL_Renderer* r, int id, int px) {
    if (!g_icon_find) return nullptr;
    const auto& file = icon_file(id);
    if (file.empty()) return nullptr;
    if (auto it = g_icon_tex.find(DrawKey{std::string_view(file), px}); it != g_icon_tex.end()) return it->second;
    SDL_Texture* t = nullptr;
    if (SDL_Surface* s0 = file.ends_with(".png") ? SDL_LoadPNG(file.c_str()) : SDL_LoadBMP(file.c_str())) {
        SDL_Surface* s = SDL_ConvertSurface(s0, SDL_PIXELFORMAT_RGBA32);
        SDL_DestroySurface(s0);
        while (s && s->w / 2 >= px && s->h / 2 >= px) {
            SDL_Surface* h = SDL_ScaleSurface(s, s->w / 2, s->h / 2, SDL_SCALEMODE_LINEAR);
            SDL_DestroySurface(s);
            s = h;
        }
        if (s && (s->w != px || s->h != px)) {
            SDL_Surface* h = SDL_ScaleSurface(s, px, px, SDL_SCALEMODE_LINEAR);
            SDL_DestroySurface(s);
            s = h;
        }
        if (s) {
            t = SDL_CreateTextureFromSurface(r, s);
            SDL_DestroySurface(s);
            if (t) SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
        }
    }
    g_icon_tex.emplace(DrawKey{file, px}, t);  // failures too (no retry every frame)
    return t;
}
float icon_cell(float scale) { return g_text.ok ? float(px_of(scale)) * 1.2f : 16 * scale; }  // two cells of the monospace font
void draw_inline_icon(SDL_Renderer* r, int id, float x, float y, float scale, Rgba c) {
    const int px = px_of(scale);
    SDL_Texture* t = icon_texture(r, id, px);
    if (!t) return;
    const SDL_FRect d{std::round(x + (icon_cell(scale) - float(px)) / 2), std::round(y + 4.f * scale - float(px) / 2), float(px), float(px)};
    const SDL_FRect sh{d.x + 1, d.y + 1, d.w, d.h};
    SDL_SetTextureColorMod(t, 0, 0, 0);  // the same dark outline as the letters
    SDL_SetTextureAlphaMod(t, std::uint8_t(c.a * 9 / 16));
    SDL_RenderTexture(r, t, nullptr, &sh);
    const std::uint8_t dim = std::max({c.r, c.g, c.b}) < 140 ? 150 : 255;  // greyed-out text: a greyed-out icon
    SDL_SetTextureColorMod(t, dim, dim, dim);
    SDL_SetTextureAlphaMod(t, c.a);
    SDL_RenderTexture(r, t, nullptr, &d);
    SDL_SetTextureAlphaMod(t, 255);
    SDL_SetTextureColorMod(t, 255, 255, 255);
}
}  // namespace

std::string icon_tag(std::string_view picture, std::string_view fallback) {
    auto it = g_icon_ids.find(DrawKey{picture, fallback});
    if (it == g_icon_ids.end()) {
        if (g_icons.size() > std::size_t(kTagLast - kTagBase)) return {};
        it = g_icon_ids.emplace(DrawKey{std::string(picture), std::string(fallback)}, int(g_icons.size())).first;
        g_icons.push_back({std::string(picture), std::string(fallback)});
    }
    std::string s;
    put_utf8(s, kTagLead);
    put_utf8(s, kTagBase + char32_t(it->second));
    return s;
}
void set_icon_source(std::function<std::string(const std::string&)> find) {
    g_icon_find = std::move(find);
    for (auto& icon : g_icons) icon.looked = false;
}
bool tag_picture(SDL_Renderer* r, std::string_view tag, float x, float y, float size, bool dim) {
    bool drawn = false;
    split_icons(tag, [&](const Piece& p) {
        if (drawn || p.icon < 0) return;
        if (SDL_Texture* t = icon_texture(r, p.icon, std::max(4, int(std::lround(size))))) {
            const SDL_FRect d{x, y, size, size};
            if (dim) SDL_SetTextureColorMod(t, 110, 110, 110);
            SDL_RenderTexture(r, t, nullptr, &d);
            if (dim) SDL_SetTextureColorMod(t, 255, 255, 255);
            drawn = true;
        }
    });
    return drawn;
}

void init_text(SDL_Renderer* r) {
    if (g_text.engine) return;
    if (!TTF_WasInit() && !TTF_Init()) return;
    g_text.engine = TTF_CreateRendererTextEngine(r);
    g_text.ok = g_text.engine && font_px(11);
    // [U-338] open the usual sizes now: opening a font mid-game reads the disk → a visible hitch
    for (float sc : {1.f, 1.1f, 1.2f, 1.3f, 1.4f, 1.5f, 2.f, 2.5f, 3.f, 3.9f, 5.f}) (void)font_px(px_of(sc));
}

void release_text() {
    for (auto& [key, entry] : g_text.cache)
        if (entry.t) TTF_DestroyText(entry.t);
    if (g_text.engine) TTF_DestroyRendererTextEngine(g_text.engine);
    for (auto& [px, f] : g_text.fonts)
        if (f && px < 10000) TTF_CloseFont(f);
    for (auto& [px, f] : g_text.fonts)
        if (f && px >= 10000) TTF_CloseFont(f);
    g_text = {};
    for (auto& [key, t] : g_icon_tex)
        if (t) SDL_DestroyTexture(t);
    g_icon_tex.clear();
    g_icon_find = {};
}

float display_text(SDL_Renderer* r, float x, float y, std::string_view s, float max_w, Rgba color, float height) {
    if (s.empty() || max_w <= 0) return 0;
    int px = std::max(10, int(std::lround(height)));
    if (g_text.ok) {
        for (int pass = 0; pass < 3; ++pass) {
            auto* entry = cached_px(s, -px, TextUse::Measure);
            if (!entry) break;
            if (float(entry->w) > max_w) {
                px = std::max(10, int(float(px) * max_w / float(entry->w)));
                continue;
            }
            if (!cached_px(s, -px)) break;
            auto* t = entry->t;
            TTF_SetTextColor(t, color.r, color.g, color.b, color.a);
            TTF_DrawRendererText(t, std::round(x), std::round(y + (height - float(entry->h)) * .5f));
            return float(entry->w);
        }
    }
    return text_fit(r, x, y, s, max_w, color, height / 12.f);
}

void end_frame_text(bool prepare_menu) {
    ++g_text.frame;
    // [U-778] The roster, shop and loading cards share these sizes. Spread
    // their first glyph uploads across menu frames. Uncommon glyphs and
    // language-specific letters still load normally when requested.
    if (prepare_menu && g_text.ok) {
        constexpr std::string_view chars = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-. :,";
        constexpr int sizes[] = {13, 14, 16, 20, 17, 15, 12, 10, 11, 22, 24, 19, -24, -23};
        auto& next = g_text.next_glyph;
        if (next < chars.size() * std::size(sizes)) {
            const auto part = chars.substr(next % chars.size(), 6);
            if (auto* entry = cached_px(part, sizes[next / chars.size()])) TTF_UpdateText(entry->t);
            next += part.size();
        }
    }
    if (g_text.frame % 120 != 0 && g_text.cache.size() < 8192) return;
    const unsigned keep = g_text.cache.size() >= 8192 ? 3 : 180;
    std::erase_if(g_text.cache, [keep](auto& kv) {
        if (g_text.frame - kv.second.used < keep) return false;
        if (kv.second.t) TTF_DestroyText(kv.second.t);
        return true;
    });
}

float text_w(std::string_view s, float scale) {
    if (s.empty()) return 0;
    float w = 0;
    if (split_icons(s, [&](const Piece& p) { w += p.icon >= 0 ? icon_cell(scale) : text_w(p.text, scale); })) return w;
    if (!g_text.ok) return float(s.size()) * 8 * scale;
    auto* entry = cached_px(s, px_of(scale), TextUse::Measure);
    return entry ? float(entry->w) : 0;
}

std::string fit_text(std::string s, float max_w, float scale) {
    if (s.empty() || max_w <= 0) return {};
    if (text_w(s, scale) <= max_w) return s;
    const float room = max_w - text_w("…", scale);
    if (room < 0) return {};
    // Avoid creating and caching every progressively shorter prefix. A private-use
    // icon is an indivisible pair of UTF-8 code points.
    if (g_text.ok && s.find('\xEE') == s.npos && s.find('\xEF') == s.npos) {
        std::size_t n = 0;
        int width = 0;
        auto* font = font_px(px_of(scale));
        if (room < 1.f) return "…";
        if (font && TTF_MeasureString(font, s.data(), s.size(), int(room), &width, &n)) {
            n = std::min(n, s.size());
            while (n && n < s.size() && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
            s.resize(n);
            s += "…";
            if (text_w(s, scale) <= max_w) return s;
            s.resize(n);
        }
    }
    while (!s.empty()) {
        auto n = s.size() - 1;
        while (n && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
        if (n >= 3 && tag_char(s,n) >= kTagBase && tag_char(s,n-3) == kTagLead) n -= 3;
        s.resize(n);
        s += "…";
        if (text_w(s, scale) <= max_w) return s;
        s.resize(n);
    }
    return "…";
}

float text_fit(SDL_Renderer* r, float x, float y, std::string_view s, float max_w, Rgba c, float scale, float min_scale) {
    float sc = scale;
    while (sc > min_scale && text_w(s, sc) > max_w) sc = std::max(min_scale, sc - 0.07f);
    std::string fitted;
    if (sc <= min_scale && text_w(s, sc) > max_w) {
        fitted = fit_text(std::string(s), max_w, sc);
        s = fitted;
    }
    text(r, x, y + (scale - sc) * 4, s, c, sc);  // (centred on the line of the full size)
    return sc;
}

std::vector<std::string> wrap_lines(const std::string& s, float max_w) {
    std::vector<std::string> out;
    std::string cur;
    // [U-778] Borrow each word from the source and build only one candidate line.
    std::string_view rest = s;
    while (!rest.empty()) {
        const auto start = rest.find_first_not_of(' ');
        if (start == rest.npos) break;
        rest.remove_prefix(start);
        auto word = rest.substr(0, rest.find(' '));
        rest.remove_prefix(word.size());
        if (!cur.empty()) {
            const auto prior = cur.size();
            cur.push_back(' ');
            cur.append(word);
            if (text_w(cur) <= max_w) continue;
            out.emplace_back(cur, 0, prior);
            cur.clear();
        }
        // [U-737] A word wider than the whole line splits at a character boundary.
        while (word.size() > 1 && text_w(word) > max_w) {
            std::size_t cut = next_character(word, 0);
            if (cut == word.size()) break;
            for (;;) {
                const auto n = next_character(word, cut);
                if (n == word.size() || text_w(word.substr(0, n)) > max_w) break;
                cut = n;
            }
            out.emplace_back(word.substr(0, cut));
            word.remove_prefix(cut);
        }
        cur.assign(word);
    }
    if (!cur.empty()) out.push_back(std::move(cur));
    return out;
}

// [U-737] the chat log box (draw.hpp)
namespace {
constexpr float kLogRow = 13;  // one row of text (scale 1)
}

void LogBox::set(std::uint64_t key, float w, const std::vector<Line>& lines) {
    const std::size_t before = rows_.size();
    const bool more = key != key_ && w == width_;  // (new lines came: the view back in the log keeps its rows)
    key_ = key, width_ = w;
    rows_.clear();
    for (const auto& [s, col] : lines)
        for (std::string& row : wrap_lines(s, w)) rows_.emplace_back(std::move(row), col);
    if (more && scroll > 0 && rows_.size() > before) scroll += float(rows_.size() - before);
}

void LogBox::draw(SDL_Renderer* r, Ui& ui, float x, float y, float w, float h) {
    const int shown = std::max(1, int((h - 4) / kLogRow));
    const float most = float(std::max(0, int(rows_.size()) - shown));
    if (ui.wheel != 0 && hover(ui, x, y, w, h)) scroll += ui.wheel * 3, ui.wheel = 0;  // (taken: nothing under it scrolls too)
    scroll = std::clamp(std::round(scroll), 0.f, most);
    // drawn only inside the box (and inside a clip already set: a scrolled panel)
    SDL_Rect old{};
    const bool had = SDL_RenderClipEnabled(r) && SDL_GetRenderClipRect(r, &old);
    SDL_Rect box{int(x), int(y), int(w), int(h)};
    if (had) {
        SDL_Rect both{};
        if (!SDL_GetRectIntersection(&box, &old, &both)) both = {int(x), int(y), 0, 0};
        box = both;
    }
    SDL_SetRenderClipRect(r, &box);
    float ly = y + h - kLogRow - 2;
    for (int i = int(rows_.size()) - 1 - int(scroll); i >= 0 && ly > y - kLogRow; --i, ly -= kLogRow) text(r, x + 4, ly, rows_[std::size_t(i)].first, rows_[std::size_t(i)].second);
    if (most > 0) {  // the scroll bar: where the rows in view are in the whole log
        const float bar = std::max(12.f, h * float(shown) / float(rows_.size()));
        const float at = (h - bar) * (1 - scroll / most);
        fill_rect(r, x + w - 4, y, 3, h, {40, 40, 55, 255});
        fill_rect(r, x + w - 4, y + at, 3, bar, {200, 180, 120, 255});
    }
    SDL_SetRenderClipRect(r, had ? &old : nullptr);
}

namespace {
struct LaterText {
    float x, y;
    std::string s;
    Rgba c;
    float scale;
};
std::vector<LaterText> g_later;
bool g_defer = false;
}  // namespace
void defer_text(bool on) { g_defer = on; }
void flush_text(SDL_Renderer* r) {
    g_defer = false;
    for (const LaterText& t : g_later) text(r, t.x, t.y, t.s, t.c, t.scale);
    g_later.clear();
}

void text(SDL_Renderer* r, float x, float y, std::string_view s, Rgba c, float scale) {
    if (s.empty()) return;
    if (g_defer) {
        g_later.push_back({x, y, std::string(s), c, scale});
        return;
    }
    if (split_icons(s, [&](const Piece& p) {
            if (p.icon >= 0) draw_inline_icon(r, p.icon, x, y, scale, c), x += icon_cell(scale);
            else text(r, x, y, p.text, c, scale), x += text_w(p.text, scale);
        })) return;
    if (!g_text.ok) {  // fallback: SDL debug font (ASCII only)
        float sx = 1, sy = 1;
        SDL_GetRenderScale(r, &sx, &sy);
        SDL_SetRenderScale(r, scale, scale);
        set_color(r, c);
        std::string str(s);
        SDL_RenderDebugText(r, x / scale, y / scale, str.c_str());
        SDL_SetRenderScale(r, sx, sy);
        return;
    }
    const auto px = px_of(scale);
    auto* entry = cached_px(s, px);
    if (!entry) return;
    TTF_Text* t = entry->t;
    // Place the cap centre on the legacy logical line, consistently at all scales.
    const float ty = std::round(y + 4.f * scale + .36f * float(px) - float(TTF_GetFontAscent(font_px(px)))), tx = std::round(x);
    TTF_SetTextColor(t, 0, 0, 0, std::uint8_t(c.a * 9 / 16));  // outline for contrast on the map
    TTF_DrawRendererText(t, tx + 1, ty + 1);
    TTF_SetTextColor(t, c.r, c.g, c.b, c.a);
    TTF_DrawRendererText(t, tx, ty);
}

// [U-522] the union of a shape's circles as screen rows (each pixel exactly once: overlapping see-through circles showed every part
// darker on top of the others); [U-639] also the area a skill's picture fills
static const std::vector<SDL_FRect>& shape_rows(SDL_Renderer* r, const View& v, const Shape& s) {
    static thread_local std::vector<SDL_FRect> rows;
    rows.clear();
    int sw = 0, sh = 0;
    SDL_GetCurrentRenderOutputSize(r, &sw, &sh);
    float top = 1e9f, bottom = -1e9f;
    struct E { float x, y, rx, ry; };
    std::array<E, kMaxCircles> es{};
    int n = 0;
    for (int i = 0; i < s.n; ++i) {
        const E e{v.sx(float(s.c[i].x)), v.sy(float(s.c[i].y)), v.rx(float(s.c[i].r)), v.ry(float(s.c[i].r))};
        if (!sane(e.x, e.y) || !(e.rx > 0) || !(e.ry > 0) || !std::isfinite(e.rx) || !std::isfinite(e.ry)) continue;
        es[std::size_t(n++)] = e;
        top = std::min(top, e.y - e.ry), bottom = std::max(bottom, e.y + e.ry);
    }
    if (n == 0) return rows;
    const int y0 = std::max(0, int(std::floor(top))), y1 = std::min(sh > 0 ? sh - 1 : 100'000, int(std::ceil(bottom)));
    std::array<std::pair<float, float>, kMaxCircles> spans{};
    for (int y = y0; y <= y1; ++y) {
        const float py = float(y) + 0.5f;
        int m = 0;
        for (int i = 0; i < n; ++i) {
            const E& e = es[std::size_t(i)];
            const float t = (py - e.y) / e.ry;
            if (t <= -1 || t >= 1) continue;
            const float half = e.rx * std::sqrt(1 - t * t);
            spans[std::size_t(m++)] = {e.x - half, e.x + half};
        }
        if (m == 0) continue;
        std::sort(spans.begin(), spans.begin() + m);
        float a = spans[0].first, b = spans[0].second;
        for (int i = 1; i <= m; ++i) {
            if (i < m && spans[std::size_t(i)].first <= b) {
                b = std::max(b, spans[std::size_t(i)].second);
                continue;
            }
            if (b > 0 && (sw <= 0 || a < float(sw))) rows.push_back({std::max(a, 0.f), float(y), (sw > 0 ? std::min(b, float(sw)) : b) - std::max(a, 0.f), 1.f});
            if (i < m) a = spans[std::size_t(i)].first, b = spans[std::size_t(i)].second;
        }
    }
    return rows;
}

void fill_shape(SDL_Renderer* r, const View& v, const Shape& s, Rgba fill) {
    if (s.n == 0) return;
    if (s.n == 1) {
        fill_ellipse(r, v.sx(float(s.c[0].x)), v.sy(float(s.c[0].y)), v.rx(float(s.c[0].r)), v.ry(float(s.c[0].r)), fill);
        return;
    }
    const std::vector<SDL_FRect>& rows = shape_rows(r, v, s);
    if (rows.empty()) return;
    set_color(r, fill);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_RenderFillRects(r, rows.data(), int(rows.size()));
}

void fill_shape_picture(SDL_Renderer* r, const View& v, const Shape& s, SDL_Texture* t, float dx, float dy, int f, int n, Rgba tint) {
    if (!t || s.n == 0) return;
    const float dl = std::hypot(dx, dy);
    if (dl > 0) dx /= dl, dy /= dl;
    else dx = 1, dy = 0;
    // the shape's box in its own direction (forward along dx, dy; side across), in world units
    float f0 = 1e9f, f1 = -1e9f, s0 = 1e9f, s1 = -1e9f;
    for (int i = 0; i < s.n; ++i) {
        const float cx = float(s.c[i].x), cy = float(s.c[i].y), cr = float(s.c[i].r);
        const float fw = cx * dx + cy * dy, sd = -cx * dy + cy * dx;
        f0 = std::min(f0, fw - cr), f1 = std::max(f1, fw + cr), s0 = std::min(s0, sd - cr), s1 = std::max(s1, sd + cr);
    }
    if (!(f1 > f0) || !(s1 > s0)) return;
    const std::vector<SDL_FRect>& rows = shape_rows(r, v, s);
    if (rows.empty()) return;
    n = std::max(1, n);
    f = ((f % n) + n) % n;
    const float u0 = float(f) / float(n), du = 1.f / float(n);
    const SDL_FColor col{float(tint.r) / 255.f, float(tint.g) / 255.f, float(tint.b) / 255.f, float(tint.a) / 255.f};
    auto vert = [&](float px, float py) {  // (the screen ↔ world mapping is linear: corner texture positions are exact inside)
        const float wx = v.wx(px), wy = v.wy(py);
        return SDL_Vertex{{px, py}, col, {u0 + du * ((wx * dx + wy * dy) - f0) / (f1 - f0), ((-wx * dy + wy * dx) - s0) / (s1 - s0)}};
    };
    static thread_local std::vector<SDL_Vertex> vs;
    static thread_local std::vector<int> idx;
    vs.clear(), idx.clear();
    for (const SDL_FRect& q : rows) {
        const int b = int(vs.size());
        vs.push_back(vert(q.x, q.y)), vs.push_back(vert(q.x + q.w, q.y)), vs.push_back(vert(q.x + q.w, q.y + q.h)), vs.push_back(vert(q.x, q.y + q.h));
        for (int k : {0, 1, 2, 0, 2, 3}) idx.push_back(b + k);
    }
    SDL_RenderGeometry(r, t, vs.data(), int(vs.size()), idx.data(), int(idx.size()));
}

void outline_shape(SDL_Renderer* r, const View& v, const Shape& s, Rgba edge, float thickness) {
    set_color(r, edge);
    for (int i = 0; i < s.n; ++i) {
        const Circle& c = s.c[i];
        constexpr int kSeg = 48;
        SDL_FPoint prev{};
        bool prev_out = false;
        for (int k = 0; k <= kSeg; ++k) {
            const float a = float(k) * 6.2831853f / kSeg;
            const float wx = float(c.x) + std::cos(a) * float(c.r), wy = float(c.y) + std::sin(a) * float(c.r);
            bool out = true;  // edge point not inside any other circle = a real edge of the skill
            for (int j = 0; j < s.n && out; ++j) {
                if (j == i) continue;
                const float dx = wx - float(s.c[j].x), dy = wy - float(s.c[j].y);
                out = dx * dx + dy * dy > float(s.c[j].r) * float(s.c[j].r);
            }
            const SDL_FPoint p{v.sx(wx), v.sy(wy)};
            if (!sane(p.x, p.y)) {  // [U-467]
                prev_out = false;
                continue;
            }
            if (out && prev_out) {
                SDL_RenderLine(r, prev.x, prev.y, p.x, p.y);
                if (thickness > 1.2f) SDL_RenderLine(r, prev.x + 1, prev.y, p.x + 1, p.y);
            }
            prev = p;
            prev_out = out;
        }
    }
}

// [U-771] a place the pad's focus can go to (not one scrolled out of its list's clip)
static void add_target(SDL_Renderer* r, Ui& ui, SDL_FRect t) {
    SDL_Rect c;
    const float cx = t.x + t.w / 2, cy = t.y + t.h / 2;
    if (SDL_RenderClipEnabled(r) && SDL_GetRenderClipRect(r, &c) && (cx < float(c.x) || cx > float(c.x + c.w) || cy < float(c.y) || cy > float(c.y + c.h))) return;
    ui.targets.push_back(t);
}

// [U-775] Scrolled-off controls must not take clicks from the header or footer.
static bool pointer_in_clip(SDL_Renderer* r, const Ui& ui) {
    SDL_Rect clip;
    return !SDL_RenderClipEnabled(r) || (SDL_GetRenderClipRect(r, &clip) && hover(ui, float(clip.x), float(clip.y), float(clip.w), float(clip.h)));
}

bool control(SDL_Renderer* r, Ui& ui, float x, float y, float w, float h, bool enabled) {
    if (!enabled || w <= 0 || h <= 0) return false;
    add_target(r, ui, {x, y, w, h});
    if (!hover(ui, x, y, w, h) || !pointer_in_clip(r, ui)) return false;
    if (ui.pad_ring) rect(r, x - 2, y - 2, w + 4, h + 4, {255, 227, 151});
    if (!ui.clicked) return false;
    ui.clicked = false;
    return true;
}

bool button(SDL_Renderer* r, Ui& ui, float x, float y, float w, float h, std::string_view label, bool active, bool enabled) {
    if (w <= 0 || h <= 0) return false;
    const bool hv = enabled && hover(ui, x, y, w, h) && pointer_in_clip(r, ui);
    const Rgba base = !enabled ? hex(0x15212b, 239) : active ? hex(hv ? 0x23615d : 0x1d4b4d) : hv ? hex(0x264452) : hex(0x162a36, 245);
    const Rgba rim = !enabled ? hex(0x2a3a43) : active ? hex(0x5ca992) : hv ? hex(0x78a4ad) : hex(0x354f60);
    fill_rect(r, x, y, w, h, base);
    rect(r, x, y, w, h, rim);
    if (active && w > 16 && h > 10) fill_rect(r, x + 1, y + 1, 2, h - 2, hex(0x8cdfc4));
    if (hv && ui.down) fill_rect(r, x+1, y+1, w-2, h-2, {3, 10, 17, 74});
    // [U-250] the label always fits: big text if there is room, else normal size, else cut with "…"
    float sc = h >= 40 ? 1.85f : h >= 32 ? 1.60f : h >= 24 ? 1.29f : h >= 20 ? 1.13f : 1.f;
    while (sc > 1 && text_w(label, sc) > w - 10) sc = sc > 1.6f ? 1.6f : sc > 1.3f ? 1.3f : 1.f;  // [fin-ui] (a long Polish label: a smaller big size first, not at once the small one)
    while (sc <= 1.f && sc > 0.7f && text_w(label, sc) > w - 8) sc = std::max(0.7f, sc - 0.07f);  // [fin-lang] smaller before cutting
    std::string fitted;
    float width = text_w(label, sc);
    if (width > w - 8) {
        fitted = fit_text(std::string(label), w - 8, sc);
        label = fitted;
        width = text_w(label, sc);
    }
    text(r, x + (w - width) / 2, y + (h - 8 * sc) / 2, label,
         !enabled ? hex(0x8398a4) : active ? hex(0xc8f3e5) : hv ? hex(0xffefd2) : hex(0xe4e9e9), sc);
    return control(r, ui, x, y, w, h, enabled);
}

void screen_size(SDL_Renderer* r, int* w, int* h) {  // [U-771]
    SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
    if (SDL_GetRenderLogicalPresentation(r, w, h, &mode) && mode != SDL_LOGICAL_PRESENTATION_DISABLED) return;
    SDL_GetRenderOutputSize(r, w, h);
}

bool pad_focus(Ui& ui, int dx, int dy) {  // [U-771]
    float px = ui.mx, py = ui.my;
    bool on_one = false;
    for (const SDL_FRect& t : ui.last_targets)  // from the middle of the one under the pointer
        if (hover(ui, t.x, t.y, t.w, t.h)) px = t.x + t.w / 2, py = t.y + t.h / 2, on_one = true;
    const SDL_FRect* best = nullptr;
    float best_score = 0;
    for (const SDL_FRect& t : ui.last_targets) {
        const float ox = t.x + t.w / 2 - px, oy = t.y + t.h / 2 - py;
        const float along = ox * float(dx) + oy * float(dy), across = std::abs(ox * float(dy) - oy * float(dx));
        if (on_one && along < 4) continue;  // (the pointer on none: the first press goes to the nearest one, whichever way)
        const float score = on_one ? along + across * 2.5f  // (straight on first: a row's next button, a column's next one)
                                   : std::hypot(std::max({t.x - px, px - t.x - t.w, 0.f}), std::max({t.y - py, py - t.y - t.h, 0.f}));
        if (!best || score < best_score) best = &t, best_score = score;
    }
    if (!best) return false;
    ui.mx = best->x + best->w / 2, ui.my = best->y + best->h / 2, ui.pad_ring = true;
    return true;
}

bool slider(SDL_Renderer* r, Ui& ui, int id, float x, float y, float w, int& value, int lo, int hi, std::string_view label, int type_lo, int type_hi) {
    // [U-775] Leave room to drag even in narrow inspector sidebars.
    const float label_w = std::clamp(w * .43f, 16.f, 300.f);
    const float number_w = std::clamp(w * .18f, 30.f, 54.f);
    text(r, x, y + 7, fit_text(std::string(label), label_w - 8), {210, 210, 220});
    return slider_bar(r, ui, id, x + label_w, y, std::max(1.f, w - label_w - number_w - 6), number_w, value, lo, hi, type_lo, type_hi);
}

bool slider_bar(SDL_Renderer* r, Ui& ui, int id, float sx, float y, float sw, float nw, int& value, int lo, int hi, int type_lo, int type_hi) {
    const float h = 22;
    if (sw <= 0.f) return false;
    fill_rect(r, sx, y + 9, sw, 4, {51, 74, 87, 255});
    const float f = std::clamp(float(value - lo) / float(std::max(1, hi - lo)), 0.f, 1.f);  // ([U-718] a typed number may lie beyond the bar)
    fill_rect(r, sx, y + 9, sw * f, 4, {102, 195, 171, 255});
    fill_rect(r, sx + sw * f - 5, y + 3, 10, 16, {240, 240, 240, 255});
    // [U-577] the typed-number box
    const float nx = sx + sw + 6;
    const bool editing = ui.num_id == id;
    const bool changed_typed = [&] {
        if (!editing) return false;
        if (ui.focus == kNumFocus + id && !ui.enter) {
            for (char c : ui.typed)
                if ((std::isdigit(static_cast<unsigned char>(c)) || (c == '-' && ui.num_buf.empty())) && ui.num_buf.size() < 9) ui.num_buf += c;
            if (ui.backspace && !ui.num_buf.empty()) ui.num_buf.pop_back();
            return false;
        }
        ui.num_id = -1;  // Enter or focus lost: confirm
        if (ui.focus == kNumFocus + id) ui.focus = -1;
        const int v = ui.num_buf.empty() || ui.num_buf == "-" ? value : std::clamp(std::atoi(ui.num_buf.c_str()), std::min(lo, type_lo), std::max(hi, type_hi));
        const bool ch = v != value;
        value = v;
        return ch;
    }();
    if (ui.clicked && hover(ui, nx, y, nw, h) && pointer_in_clip(r, ui)) {
        ui.focus = kNumFocus + id, ui.num_id = id, ui.num_buf = std::to_string(value);
        ui.clicked = false;
    }
    const bool now_editing = ui.num_id == id;
    fill_rect(r, nx, y + 2, nw, 18, now_editing ? Rgba{30, 30, 45, 240} : Rgba{20, 20, 28, 160});
    rect(r, nx, y + 2, nw, 18, now_editing ? Rgba{255, 200, 120} : Rgba{90, 90, 110});
    const bool blink = (SDL_GetTicks() / 500) % 2 == 0;
    text(r, nx + 4, y + 7, now_editing ? ui.num_buf + (blink ? "_" : "") : std::to_string(value), {255, 255, 255});
    if (ui.clicked && hover(ui, sx - 6, y, sw + 12, h) && pointer_in_clip(r, ui)) {
        ui.drag = id;
        ui.clicked = false;
    }
    if (!ui.down && ui.drag == id) ui.drag = -1;
    if (ui.drag == id) {
        const int v = lo + int(std::lround(std::clamp((ui.mx - sx) / sw, 0.f, 1.f) * float(hi - lo)));
        if (v != value) {
            value = v;
            return true;
        }
    }
    return changed_typed;
}

void fill_tri(SDL_Renderer* r, SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, Rgba col) {
    const SDL_FColor fc{float(col.r) / 255.f, float(col.g) / 255.f, float(col.b) / 255.f, float(col.a) / 255.f};
    const SDL_Vertex v[3] = {{a, fc, {}}, {b, fc, {}}, {c, fc, {}}};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r, nullptr, v, 3, nullptr, 0);
}

bool text_field(SDL_Renderer* r, Ui& ui, int id, float x, float y, float w, std::string& value, std::string_view label, bool masked, std::size_t max_len, float scale) {
    const float h = 28 * scale;
    text(r, x, y - 12 * scale, label, {200, 200, 210}, scale);
    const bool hv = hover(ui, x, y, w, h) && pointer_in_clip(r, ui);
    add_target(r, ui, {x, y, w, h});  // [U-771]
    if (ui.clicked && hv) {
        ui.focus = id;
        ui.clicked = false;
    }
    const bool f = ui.focus == id;
    fill_rect(r, x, y, w, h, f ? hex(0x182f3a) : hex(0x0b1923, 238));
    rect(r, x, y, w, h, f ? hex(0x74d5bc) : hex(0x435f70));
    bool enter = false;
    if (f) {
        value += ui.typed;
        if (ui.copy && !value.empty() && !masked) SDL_SetClipboardText(value.c_str());  // [U-506] Ctrl+C (Ctrl+V arrives in ui.typed)
        // The serialized limits are bytes, but a deletion must consume a complete UTF-8 character.
        const auto boundary = [&](std::size_t end) {
            while (end && (static_cast<unsigned char>(value[end]) & 0xC0) == 0x80) --end;
            return end;
        };
        if (ui.backspace && !value.empty()) value.resize(boundary(value.size() - 1));
        if (value.size() > max_len) value.resize(boundary(max_len));
        enter = ui.enter;
    }
    const bool blink = (SDL_GetTicks() / 500) % 2 == 0;
    std::string shown = (masked ? std::string(value.size(), '*') : value) + (f && blink ? "_" : "");  // ([U-103] a password: stars)
    std::string_view tail = shown;
    while (tail.size() > 1 && text_w(tail, 2 * scale) > w - 12 * scale) {  // [U-718] a long text shows its end (whole letters)
        const auto n = next_character(tail, 0);
        if (n == tail.size()) break;
        tail.remove_prefix(n);
    }
    text(r, x + 6 * scale, y + 6 * scale, tail, {240, 240, 240}, 2 * scale);
    return enter;
}

}  // namespace em::gfx

namespace em::gfx {

void fill_poly(SDL_Renderer* r, const View& v, const Poly& p, Rgba fill) {
    if (p.n < 3) return;
    float cx = 0, cy = 0;
    for (int i = 0; i < p.n; ++i) cx += float(p.x[std::size_t(i)]), cy += float(p.y[std::size_t(i)]);
    cx /= float(p.n), cy /= float(p.n);
    const SDL_FColor col{float(fill.r) / 255.f, float(fill.g) / 255.f, float(fill.b) / 255.f, float(fill.a) / 255.f};
    SDL_Vertex vs[25];
    int idx[72];
    vs[0] = {{v.sx(cx), v.sy(cy)}, col, {0, 0}};
    for (int i = 0; i < p.n; ++i) vs[i + 1] = {{v.sx(float(p.x[std::size_t(i)])), v.sy(float(p.y[std::size_t(i)]))}, col, {0, 0}};
    for (int i = 0; i < p.n; ++i) idx[i * 3] = 0, idx[i * 3 + 1] = i + 1, idx[i * 3 + 2] = (i + 1) % p.n + 1;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r, nullptr, vs, p.n + 1, idx, p.n * 3);
}

void outline_poly(SDL_Renderer* r, const View& v, const Poly& p, Rgba edge, float thickness) {
    for (int i = 0, j = p.n - 1; i < p.n; j = i++) {
        const float x0 = v.sx(float(p.x[std::size_t(j)])), y0 = v.sy(float(p.y[std::size_t(j)])), x1 = v.sx(float(p.x[std::size_t(i)])), y1 = v.sy(float(p.y[std::size_t(i)]));
        line(r, x0, y0, x1, y1, edge);
        if (thickness > 1.2f) line(r, x0, y0 + 1, x1, y1 + 1, edge), line(r, x0 + 1, y0, x1 + 1, y1, edge);
    }
}

void ground_picture(SDL_Renderer* r, const View& v, SDL_Texture* t, float wx, float wy, float dx, float dy, float half_fwd, float half_side, int f, int n, Rgba tint) {
    if (!t || half_fwd <= 0 || half_side <= 0) return;
    n = n > 0 ? n : 1;
    f = ((f % n) + n) % n;
    const float u0 = float(f) / float(n), u1 = float(f + 1) / float(n);
    const float sx_ = -dy, sy_ = dx;  // across the direction
    const SDL_FColor col{float(tint.r) / 255.f, float(tint.g) / 255.f, float(tint.b) / 255.f, float(tint.a) / 255.f};
    auto vert = [&](float fw, float sd, float uu, float vv) {
        return SDL_Vertex{{v.sx(wx + dx * fw + sx_ * sd), v.sy(wy + dy * fw + sy_ * sd)}, col, {uu, vv}};
    };
    const SDL_Vertex vs[4] = {vert(half_fwd, -half_side, u1, 0), vert(half_fwd, half_side, u1, 1), vert(-half_fwd, half_side, u0, 1), vert(-half_fwd, -half_side, u0, 0)};
    const int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(r, t, vs, 4, idx, 6);
}

}  // namespace em::gfx
