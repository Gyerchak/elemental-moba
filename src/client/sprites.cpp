// [U-258] See sprites.hpp.
#include "client/sprites.hpp"
#include "client/anim.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <thread>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace em {

namespace {
std::unique_ptr<SpriteSheet> parse_sheet(const std::string& txt) {
    std::unique_ptr<SpriteSheet> s;
    s = std::make_unique<SpriteSheet>();
        std::ifstream in(txt);
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream ls(line);
            std::string k;
            ls >> k;
            if (k == "frame_px") ls >> s->px;
            else if (k == "dirs") ls >> s->dirs;
            else if (k == "pitches") {  // [U-663]
                s->pitches.clear();
                for (float d; ls >> d;) s->pitches.push_back(d);
                if (s->pitches.empty()) s->pitches.push_back(51.7f);
            } else if (k == "grid") ls >> s->grid;
            else if (k == "ortho_m") ls >> s->ortho_m;
            else if (k == "anchor") ls >> s->ax >> s->ay;
            else if (k == "wrap") ls >> s->wrap;  // [U-486]
            else if (k == "hand") ls >> s->hand_fwd >> s->hand_up;  // [U-632]
            else if (k == "use") {
                std::string key, to;
                ls >> key >> to;
                s->use[key] = to;
            }
            else if (k == "anim") {
                std::string name;
                SpriteSheet::Anim a;
                ls >> name >> a.col >> a.n >> a.fps;
                s->anims[name] = a;
                s->cols = std::max(s->cols, a.col + a.n);
            }
        }
    return s;
}

// [U-627] the opaque box of every animation (all its frames and directions), from the decoded picture: a click picks a unit by the
// picture it really shows, not by the whole frame (a frame may be much wider than the model [U-630])
void measure_boxes(SpriteSheet& s, SDL_Surface* pic) {
    SDL_Surface* rgba = SDL_ConvertSurface(pic, SDL_PIXELFORMAT_RGBA32);
    if (!rgba) return;
    const int fp = std::max(1, s.px);  // (always the original picture, before any scaling)
    for (auto& [name, a] : s.anims) {
        int x0 = fp, y0 = fp, x1 = -1, y1 = -1;
        for (int view = 0; view < s.dirs * int(s.pitches.size()); ++view) {
            int px0 = fp, py0 = fp, px1 = -1, py1 = -1;
            for (int fr = 0; fr < a.n; ++fr) {
                const SDL_Point c = s.cell(a.col + fr, view % s.dirs, view / s.dirs);
                const int ox = c.x * fp, oy = c.y * fp;
                if (ox + fp > rgba->w || oy + fp > rgba->h) continue;
                for (int y = 0; y < fp; y += 2) {  // (every 2nd pixel: fast enough on the loading thread)
                    const auto* line = static_cast<const std::uint8_t*>(rgba->pixels) + std::size_t(oy + y) * std::size_t(rgba->pitch) + std::size_t(ox) * 4;
                    for (int x = 0; x < fp; x += 2)
                        if (line[x * 4 + 3] > 40) px0 = std::min(px0, x), px1 = std::max(px1, x), py0 = std::min(py0, y), py1 = std::max(py1, y);
                }
            }
            if (px1 < px0) px0 = py0 = 0, px1 = py1 = fp - 2;
            a.at_view.push_back({float(px0) / float(fp), float(py0) / float(fp), float(px1 + 2) / float(fp), float(py1 + 2) / float(fp)});
            x0 = std::min(x0, px0), y0 = std::min(y0, py0), x1 = std::max(x1, px1), y1 = std::max(y1, py1);
        }
        if (x1 >= x0) a.x0 = float(x0) / float(fp), a.y0 = float(y0) / float(fp), a.x1 = float(x1 + 2) / float(fp), a.y1 = float(y1 + 2) / float(fp);
    }
    SDL_DestroySurface(rgba);
}
}  // namespace

// [U-505] Decoding a sheet takes 75–400 ms: done on background threads BEFORE the match, never during play. The main
// thread only uploads the finished pictures, a few per frame (a texture can only be made there).
void Sprites::preload(const std::vector<std::string>& dirs) {
    if (!res_) return;
    std::vector<Job> jobs;
    for (const std::string& dir : dirs) {
        const std::string key = res_->pack() + "|" + dir;
        if (cache_.contains(key) || std::ranges::any_of(pending_, [&](const std::string& p) { return p == key; })) continue;
        const std::string txt = res_->file(dir + "/sheet.txt"), png = res_->file(dir + "/sheet.png");
        if (txt.empty() || png.empty()) continue;
        pending_.push_back(key);
        jobs.push_back({key, dir, txt, png});
    }
    if (jobs.empty()) return;
    auto queue = std::make_shared<std::vector<Job>>(std::move(jobs));
    auto next = std::make_shared<std::atomic<std::size_t>>(0);
    const float scale = scale_;
    const int workers = std::clamp(int(std::thread::hardware_concurrency()) - 2, 1, 6);
    for (int w = 0; w < workers; ++w)
        std::thread([this, queue, next, scale] {
            for (std::size_t i = (*next)++; i < queue->size(); i = (*next)++) {
                const Job& j = (*queue)[i];
                Decoded d{j.key, j.dir, parse_sheet(j.txt), SDL_LoadPNG(j.png.c_str())};
                if (d.pic && d.sheet) measure_boxes(*d.sheet, d.pic);  // [U-627]
                if (d.pic && scale < 0.99f)
                    if (SDL_Surface* small = SDL_ScaleSurface(d.pic, std::max(1, int(float(d.pic->w) * scale)), std::max(1, int(float(d.pic->h) * scale)), SDL_SCALEMODE_LINEAR)) {
                        SDL_DestroySurface(d.pic);
                        d.pic = small;
                    }
                const std::scoped_lock lock(done_mutex_);
                done_.push_back(std::move(d));
            }
        }).detach();
}

int Sprites::pump(int max_uploads) {
    for (int n = 0; n < max_uploads; ++n) {
        Decoded d;
        {
            const std::scoped_lock lock(done_mutex_);
            if (done_.empty()) break;
            d = std::move(done_.back());
            done_.pop_back();
        }
        std::erase(pending_, d.key);
        std::unique_ptr<SpriteSheet> s = std::move(d.sheet);
        if (d.pic) {
            if (s && !s->anims.empty())
            {
                float ts = scale_ < 0.99f ? scale_ : 1.f;
                SDL_Texture* t = SDL_CreateTextureFromSurface(res_->renderer(), d.pic);
                for (int tries = 0; !t && tries < 2 && d.pic; ++tries) {  // [U-540] too big for this graphics card: half the size, not no model
                    SDL_Surface* half = SDL_ScaleSurface(d.pic, std::max(1, d.pic->w / 2), std::max(1, d.pic->h / 2), SDL_SCALEMODE_LINEAR);
                    if (!half) break;
                    SDL_DestroySurface(d.pic);
                    d.pic = half, ts /= 2;
                    t = SDL_CreateTextureFromSurface(res_->renderer(), d.pic);
                }
                if (t) {
                    SDL_SetTextureScaleMode(t, ts < 0.99f ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
                    s->tex = t, s->owned = true, s->tex_scale = ts;
                }
            }
            SDL_DestroySurface(d.pic);
        }
        if (!s || !s->tex) {  // [U-499] bigger than the GPU allows …: say so instead of failing silently
            if (std::error_code ec; std::filesystem::create_directories("logs", ec), true)
                if (std::ofstream lg("logs/models.txt", std::ios::app); lg) lg << d.dir << "/sheet.png could not be loaded: " << SDL_GetError() << '\n';
            s.reset();
        }
        cache_[d.key] = std::move(s);
    }
    return int(pending_.size());
}

const SpriteSheet* Sprites::get_dir(const std::string& dir) {
    const std::string key = (res_ ? res_->pack() : std::string()) + "|" + dir;  // (a pack switch finds other files)
    if (auto it = cache_.find(key); it != cache_.end()) return it->second.get();
    while (std::ranges::any_of(pending_, [&](const std::string& p) { return p == key; })) {  // [U-505] (being decoded: wait for it)
        pump(8);
        if (auto it = cache_.find(key); it != cache_.end()) return it->second.get();
        SDL_Delay(1);
    }
    std::unique_ptr<SpriteSheet> s;
    const std::string txt = res_ ? res_->file(dir + "/sheet.txt") : std::string();
    if (!txt.empty()) {
        s = parse_sheet(txt);
        if (scale_ < 0.99f) {  // [U-502] a scaled-down copy of the original (the full size never goes to the GPU)
            const std::string png = res_->file(dir + "/sheet.png");
            if (SDL_Surface* full = png.empty() ? nullptr : SDL_LoadPNG(png.c_str())) {
                measure_boxes(*s, full);  // [U-627]
                if (SDL_Surface* small = SDL_ScaleSurface(full, std::max(1, int(float(full->w) * scale_)), std::max(1, int(float(full->h) * scale_)), SDL_SCALEMODE_LINEAR)) {
                    if (SDL_Texture* t = SDL_CreateTextureFromSurface(res_->renderer(), small)) {
                        SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
                        s->tex = t, s->owned = true, s->tex_scale = scale_;
                    }
                    SDL_DestroySurface(small);
                }
                SDL_DestroySurface(full);
            }
        }
        if (!s->tex) {
            s->tex = res_->texture(dir + "/sheet.png");
            if (s->tex)  // [U-627] (not preloaded: its picture once more, only to measure where the model is in the frames)
                if (SDL_Surface* full = SDL_LoadPNG(res_->file(dir + "/sheet.png").c_str())) {
                    measure_boxes(*s, full);
                    SDL_DestroySurface(full);
                }
        }
        if (!s->tex) {  // [U-540] too big for this graphics card: half the size, not no model
            const std::string png = res_->file(dir + "/sheet.png");
            if (SDL_Surface* full = png.empty() ? nullptr : SDL_LoadPNG(png.c_str())) {
                for (float ts = 0.5f; !s->tex && ts >= 0.25f; ts /= 2) {
                    if (SDL_Surface* small = SDL_ScaleSurface(full, std::max(1, int(float(full->w) * ts)), std::max(1, int(float(full->h) * ts)), SDL_SCALEMODE_LINEAR)) {
                        if (SDL_Texture* t = SDL_CreateTextureFromSurface(res_->renderer(), small)) {
                            SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
                            s->tex = t, s->owned = true, s->tex_scale = ts;
                        }
                        SDL_DestroySurface(small);
                    }
                }
                SDL_DestroySurface(full);
            }
        }
        if (!s->tex && !s->anims.empty())  // [U-499] e.g. bigger than the GPU allows: say so (logs/models.txt) instead of failing silently
            if (std::error_code ec; std::filesystem::create_directories("logs", ec), true)
                if (std::ofstream lg("logs/models.txt", std::ios::app); lg) lg << dir << "/sheet.png could not be loaded: " << SDL_GetError() << '\n';
        if (!s->tex || s->anims.empty()) s.reset();
    }
    const SpriteSheet* p = s.get();
    cache_[key] = std::move(s);
    return p;
}

void Sprites::set_scale(float s) {
    if (std::abs(s - scale_) < 0.001f) return;
    scale_ = s;
    for (auto& [k, sh] : cache_)
        if (sh && sh->owned && sh->tex) SDL_DestroyTexture(sh->tex);
    cache_.clear();
}

const SpriteSheet::Anim* SpriteSheet::find(std::string key) const {
    for (int guard = 0; guard < 12 && !key.empty(); ++guard) {
        if (auto u = use.find(key); u != use.end())
            if (auto a = anims.find(u->second); a != anims.end()) return &a->second;
        if (auto a = anims.find(key); a != anims.end()) return &a->second;
        key = anim_fallback(key);
    }
    if (auto a = anims.find("idle"); a != anims.end()) return &a->second;
    return anims.empty() ? nullptr : &anims.begin()->second;
}

SDL_Point SpriteSheet::cell(int col, int dir, int pitch) const {
    const int rows = dirs * int(pitches.size()), row = std::clamp(pitch, 0, int(pitches.size()) - 1) * dirs + (dirs > 1 ? ((dir % dirs) + dirs) % dirs : 0);
    if (grid > 0) {  // one after another, `grid` per row
        const int k = row * cols + col;
        return {k % grid, k / grid};
    }
    // [U-486] wrapped sheets: frame column i sits in block i / wrap (each block = all the rows), column i % wrap
    return {wrap > 0 ? col % wrap : col, (wrap > 0 ? col / wrap : 0) * rows + row};
}

int SpriteSheet::pitch_of(float deg) const {
    int best = 0;
    for (int i = 1; i < int(pitches.size()); ++i)
        if (std::abs(pitches[std::size_t(i)] - deg) < std::abs(pitches[std::size_t(best)] - deg)) best = i;
    return best;
}

void Sprites::draw(SDL_Renderer* r, const SpriteSheet& s, const std::string& anim, double t, int dir, float sx, float sy, float scale,
                   gfx::Rgba tint, bool hold, int pitch) {
    const SpriteSheet::Anim* ap = s.find(anim);
    if (!ap) return;
    const SpriteSheet::Anim& a = *ap;
    const double pos = std::max(0.0, t) * a.fps;
    int f = int(pos);
    const float mix = float(pos - double(f));  // [U-501] how far towards the next frame
    const int last = std::max(1, a.n);
    int next = f + 1;
    if (hold) f = std::min(f, last - 1), next = std::min(next, last - 1);
    else f %= last, next %= last;
    const float size = s.ortho_m * kUnitsPerMetre * scale;  // the frame width on screen
    // [U-389] whole pixels: fractional positions made thin lines shimmer while moving / zoomed out
    // [U-608] whole pixels of the TARGET (a lower quality draws into a smaller picture); none under the turning camera, where the ground
    // under a unit moves by fractions: a rounded picture jumped against it (shaking buildings) and its size popped by a pixel
    const float px = pixel;
    auto snap = [px](float v) { return px > 0 ? std::round(v / px) * px : v; };
    SDL_FRect dst{snap(sx - size * s.ax), snap(sy - size * s.ay), snap(size), snap(size)};
    if (!std::isfinite(dst.x) || !std::isfinite(dst.y) || !(size > 0) || size > 60'000.f || std::abs(dst.x) > 60'000.f || std::abs(dst.y) > 60'000.f)
        return;  // [U-467] a bad position must never become a screen-wide texture
    // [U-663] sinking: the picture moves down by that part of its height and only what is still over the ground line shows
    const int view = std::clamp(pitch, 0, int(s.pitches.size()) - 1) * s.dirs + (s.dirs > 1 ? (dir % s.dirs + s.dirs) % s.dirs : 0);
    const SDL_FRect b = view < int(a.at_view.size()) ? a.at_view[std::size_t(view)] : SDL_FRect{a.x0, a.y0, a.x1, a.y1};  // [U-663] this view's (x0, y0, x1, y1)
    const float keep = sink > 0 ? std::clamp(s.ay - sink * std::max(0.f, s.ay - b.y), 0.f, 1.f) : 1.f, drop = (s.ay - keep) * size;
    auto frame_rect = [&](int fr) {
        // half a pixel inside the frame: the smooth filter must never read the NEIGHBOUR frame (thin lines / specks) [U-338]
        const SDL_Point c = s.cell(a.col + fr, dir, pitch);
        const float k = s.tex_scale, fp = float(s.px) * k;  // [U-502] (the sheet may be a scaled copy)
        return SDL_FRect{float(c.x) * fp + 0.5f, float(c.y) * fp + 0.5f, fp - 1.f, (fp - 1.f) * (sink > 0 ? keep : 1.f)};
    };
    if (sink > 0) dst.y += drop, dst.h *= keep;
    drawn = {dst.x + size * b.x, dst.y + size * b.y, size * (b.w - b.x), std::min(size * (b.h - b.y), dst.h - size * b.y)};  // [U-627]
    SDL_SetTextureColorMod(s.tex, tint.r, tint.g, tint.b);
    SDL_SetTextureAlphaMod(s.tex, tint.a);
    const SDL_FRect src = frame_rect(f);
    const SDL_FPoint pivot{size * s.ax, size * s.ay * 0.7f};
    if (tilt != 0) SDL_RenderTextureRotated(r, s.tex, &src, &dst, tilt, &pivot, SDL_FLIP_NONE);
    else SDL_RenderTexture(r, s.tex, &src, &dst);
    if (smooth && next != f && mix > 0.02f) {  // [U-501] the next frame fades in over this one
        const SDL_FRect src2 = frame_rect(next);
        SDL_SetTextureAlphaMod(s.tex, std::uint8_t(float(tint.a) * mix));
        if (tilt != 0) SDL_RenderTextureRotated(r, s.tex, &src2, &dst, tilt, &pivot, SDL_FLIP_NONE);
        else SDL_RenderTexture(r, s.tex, &src2, &dst);
    }
    SDL_SetTextureColorMod(s.tex, 255, 255, 255);
    SDL_SetTextureAlphaMod(s.tex, 255);
}

int sprite_dir(float fx, float fy, bool flip) {
    if (fx == 0 && fy == 0) return 2;  // towards the camera
    if (flip) fx = -fx, fy = -fy;
    const float a = std::atan2(fy, fx);  // screen y grows downwards = world +y
    return (int(std::lround(a / 0.785398f)) + 8) % 8;
}

}  // namespace em
