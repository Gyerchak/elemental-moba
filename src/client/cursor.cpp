// [U-727] our own mouse cursor (cursor.hpp)
#include "client/cursor.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <sstream>
#include <string>

#include "client/draw.hpp"
#include "client/resources.hpp"

namespace em {

namespace {
constexpr const char* kLookNames[] = {"normal", "attack", "ally", "aim", "unavailable"};
static_assert(std::size(kLookNames) == std::size_t(CursorLook::Count));
constexpr int kSizes[] = {32, 48, 64, 96};  // (the pictures tools/art/cursors.py draws)
constexpr double kSparkS = 0.24;            // a click's spark: its 4 pictures in this time

SDL_Surface* load_png(const Resources& res, const std::string& relative) {
    const std::string f = res.file(relative);
    return f.empty() ? nullptr : SDL_LoadPNG(f.c_str());
}

// a look's picture of this size: its own file, else the nearest bigger (or any) one scaled to it (a pack may have only some sizes)
SDL_Surface* picture(const Resources& res, const char* look, int px) {
    if (SDL_Surface* s = load_png(res, std::format("cursors/{}_{}.png", look, px))) return s;
    for (const int other : kSizes)
        if (SDL_Surface* s = load_png(res, std::format("cursors/{}_{}.png", look, other))) {
            SDL_Surface* scaled = SDL_ScaleSurface(s, px, px, SDL_SCALEMODE_LINEAR);
            SDL_DestroySurface(s);
            return scaled;
        }
    return nullptr;
}
}  // namespace

Cursors::~Cursors() { drop(); }

void Cursors::drop() {
    if (own_on_) SDL_SetCursor(SDL_GetDefaultCursor());
    own_on_ = false, shown_ = CursorLook::Count;
    for (SDL_Cursor*& c : cur_)
        if (c) SDL_DestroyCursor(c), c = nullptr;
}

void Cursors::make(const Resources& res, int px) {
    drop();
    px_ = px, failed_ = false;
    hot_.fill(0.05f);
    if (std::ifstream in(res.file("cursors/cursors.txt")); in) {  // "<look> <x> <y>": the hotspot as fractions of the picture
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream ls(line);
            std::string name;
            float x = 0, y = 0;
            if (!(ls >> name >> x >> y)) continue;
            for (std::size_t k = 0; k < std::size(kLookNames); ++k)
                if (name == kLookNames[k]) hot_[2 * k] = std::clamp(x, 0.f, 1.f), hot_[2 * k + 1] = std::clamp(y, 0.f, 1.f);
        }
    }
    for (std::size_t k = 0; k < cur_.size() && !failed_; ++k) {
        SDL_Surface* s = picture(res, kLookNames[k], px);
        if (!s) {
            failed_ = true;
            break;
        }
        for (const int big : kSizes)  // HiDPI: the bigger pictures as the same cursor for a scaled screen
            if (big > px)
                if (SDL_Surface* b = load_png(res, std::format("cursors/{}_{}.png", kLookNames[k], big))) SDL_AddSurfaceAlternateImage(s, b), SDL_DestroySurface(b);
        const int hx = std::clamp(int(std::lround(hot_[2 * k] * float(px))), 0, px - 1), hy = std::clamp(int(std::lround(hot_[2 * k + 1] * float(px))), 0, px - 1);
        cur_[k] = SDL_CreateColorCursor(s, hx, hy);
        SDL_DestroySurface(s);
        failed_ = cur_[k] == nullptr;
    }
    if (failed_) {
        for (SDL_Cursor*& c : cur_)
            if (c) SDL_DestroyCursor(c), c = nullptr;
        SDL_Log("cursors: no pictures of size %d in the packs (cursors/<look>_<px>.png): the system's cursor", px);
    }
}

void Cursors::show(const Resources& res, SDL_Window* win, CursorLook look, bool own) {
    if (own) {
        int w = 0, h = 0;
        SDL_GetWindowSize(win, &w, &h);
        const int px = h > 1700 ? 64 : h > 1100 ? 48 : 32;  // (the window's size in points; HiDPI screens take the alternates)
        if (px != px_) make(res, px);
        own = !failed_;
        spark_px_ = 2.2f * float(px) * SDL_GetWindowPixelDensity(win);
    }
    if (!own) {
        if (own_on_) SDL_SetCursor(SDL_GetDefaultCursor()), own_on_ = false, shown_ = CursorLook::Count;
        return;
    }
    if (own_on_ && look == shown_) return;
    if (SDL_Cursor* c = cur_[std::size_t(look)]) SDL_SetCursor(c), own_on_ = true, shown_ = look;
}

void Cursors::click(float x, float y, double now_s) {
    if (!own_on_) return;
    if (sparks_.size() >= 8) sparks_.erase(sparks_.begin());
    sparks_.push_back({x, y, now_s});
}

void Cursors::draw(SDL_Renderer* r, Resources& res, double now_s) {
    std::erase_if(sparks_, [&](const Spark& s) { return now_s - s.t >= kSparkS || now_s < s.t; });
    for (const Spark& s : sparks_) {
        const int f = std::clamp(int((now_s - s.t) / kSparkS * 4), 0, 3);
        if (SDL_Texture* t = res.texture(std::format("cursors/click_{}.png", f))) {
            const SDL_FRect at{s.x - spark_px_ / 2, s.y - spark_px_ / 2, spark_px_, spark_px_};
            SDL_RenderTexture(r, t, nullptr, &at);
        }
    }
}

void Cursors::draw_sheet(SDL_Renderer* r, Resources& res) {
    float x = 40;
    for (std::size_t k = 0; k < cur_.size(); ++k) {
        float y = 120;
        for (const int px : {32, 48, 64}) {
            for (int side = 0; side < 2; ++side) {  // on a dark and on a light ground
                const float bx = x + float(side) * 76;
                gfx::fill_rect(r, bx - 4, y - 4, 72, float(px) + 8, side ? gfx::Rgba{205, 200, 185, 255} : gfx::Rgba{24, 26, 30, 255});
                if (SDL_Texture* t = res.texture(std::format("cursors/{}_{}.png", kLookNames[k], px))) {
                    const SDL_FRect at{bx, y, float(px), float(px)};
                    SDL_RenderTexture(r, t, nullptr, &at);
                }
                const float hx = bx + std::round(hot_[2 * k] * float(px)), hy = y + std::round(hot_[2 * k + 1] * float(px));
                gfx::fill_rect(r, hx - 3, hy, 7, 1, {255, 0, 255, 255}), gfx::fill_rect(r, hx, hy - 3, 1, 7, {255, 0, 255, 255});  // the hotspot
            }
            y += float(px) + 14;
        }
        x += 160;
    }
    for (int f = 0; f < 4; ++f)
        if (SDL_Texture* t = res.texture(std::format("cursors/click_{}.png", f))) {
            gfx::fill_rect(r, 40 + float(f) * 140, 340, 128, 128, {24, 26, 30, 255});
            const SDL_FRect at{40 + float(f) * 140, 340, 128, 128};
            SDL_RenderTexture(r, t, nullptr, &at);
        }
}

}  // namespace em
