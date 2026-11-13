// [U-258] See sprites.hpp.
#include "client/sprites.hpp"
#include "client/anim.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <thread>
#include <filesystem>
#include <format>
#include <tuple>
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
        for (int fr = 0; fr < a.n; ++fr) {
            const int i = a.col + fr, cx = s.wrap > 0 ? i % s.wrap : i, block = s.wrap > 0 ? i / s.wrap : 0;
            for (int row = 0; row < s.dirs; ++row) {
                const int ox = cx * fp, oy = (block * s.dirs + row) * fp;
                if (ox + fp > rgba->w || oy + fp > rgba->h) continue;
                for (int y = 0; y < fp; y += 2) {  // (every 2nd pixel: fast enough on the loading thread)
                    const auto* line = static_cast<const std::uint8_t*>(rgba->pixels) + std::size_t(oy + y) * std::size_t(rgba->pitch) + std::size_t(ox) * 4;
                    for (int x = 0; x < fp; x += 2)
                        if (line[x * 4 + 3] > 40) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
                }
            }
        }
        if (x1 >= x0) a.x0 = float(x0) / float(fp), a.y0 = float(y0) / float(fp), a.x1 = float(x1 + 2) / float(fp), a.y1 = float(y1 + 2) / float(fp);
    }
    SDL_DestroySurface(rgba);
}

// [U-636][U-647] (on a thread) the front of a sheet with its idle / cast / attack, each frame made for `px_per_m`: a small picture
// laid out like a one-direction sheet (the drawing code reads it as it is)
std::pair<std::unique_ptr<SpriteSheet>, SDL_Surface*> cut_front(const std::string& txt, const std::string& png, int px_per_m) {
    std::unique_ptr<SpriteSheet> s = parse_sheet(txt);
    SDL_Surface* full = s->anims.empty() ? nullptr : SDL_LoadPNG(png.c_str());
    if (!full) return {nullptr, nullptr};
    SDL_SetSurfaceBlendMode(full, SDL_BLENDMODE_NONE);  // (copied as it is, see-through parts too)
    std::vector<std::pair<std::string, SpriteSheet::Anim>> keep;
    for (const char* name : {"idle", "cast", "attack"})
        if (const SpriteSheet::Anim* a = s->find(name)) keep.push_back({name, *a});
    int frames = 0;
    for (const auto& k : keep) frames += k.second.n;
    const int fp = std::max(1, s->px), out = std::clamp(int(std::ceil(float(px_per_m) * s->ortho_m)), 16, fp);  // (never bigger than drawn)
    const int wrap = std::clamp(8192 / out, 1, std::max(1, frames)), rows = (frames + wrap - 1) / wrap;
    SDL_Surface* pic = SDL_CreateSurface(wrap * out, rows * out, SDL_PIXELFORMAT_RGBA32);
    auto v = std::make_unique<SpriteSheet>();
    v->px = fp, v->dirs = 1, v->ortho_m = s->ortho_m, v->ax = s->ax, v->ay = s->ay, v->wrap = wrap, v->tex_scale = float(out) / float(fp);
    const int row = s->dirs > 2 ? 2 : 0;  // the front
    int at = 0;
    for (auto& [name, a] : keep) {
        SpriteSheet::Anim na = a;
        na.col = at;
        for (int fr = 0; fr < a.n && pic; ++fr, ++at) {
            const int i = a.col + fr, cx = s->wrap > 0 ? i % s->wrap : i, block = s->wrap > 0 ? i / s->wrap : 0;
            const SDL_Rect src{cx * fp, (block * s->dirs + row) * fp, fp, fp}, dst{(at % wrap) * out, (at / wrap) * out, out, out};
            if (out == fp) SDL_BlitSurface(full, &src, pic, &dst);
            else SDL_BlitSurfaceScaled(full, &src, pic, &dst, SDL_SCALEMODE_LINEAR);
        }
        v->anims[name] = na;
    }
    SDL_DestroySurface(full);
    if (!pic) v.reset();
    return {std::move(v), pic};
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

const SpriteSheet* Sprites::preview(const std::string& dir, int px_per_m, double now_s, double& waited) {
    waited = -1;
    if (!res_) return nullptr;
    // a finished one → its texture (only here: the render thread), one slice of rows a frame
    if (const auto it = std::ranges::find_if(preview_jobs_, [](const auto& j) { return j->done.load(); }); it != preview_jobs_.end() && slice_s_ != now_s) {
        PreviewJob& j = **it;
        slice_s_ = now_s;
        if (j.pic && j.sheet && !j.tex)
            if ((j.tex = SDL_CreateTexture(res_->renderer(), j.pic->format, SDL_TEXTUREACCESS_STATIC, j.pic->w, j.pic->h)))
                SDL_SetTextureBlendMode(j.tex, SDL_BLENDMODE_BLEND), SDL_SetTextureScaleMode(j.tex, SDL_SCALEMODE_LINEAR);
        if (j.tex && j.rows_done < j.pic->h) {
            const SDL_Rect rows{0, j.rows_done, j.pic->w, std::min(j.pic->h - j.rows_done, std::max(16, 1'200'000 / j.pic->w))};  // (~5 MB)
            SDL_UpdateTexture(j.tex, &rows, static_cast<const std::uint8_t*>(j.pic->pixels) + std::size_t(j.rows_done) * std::size_t(j.pic->pitch), j.pic->pitch);
            j.rows_done += rows.h;
        }
        if (!j.tex || j.rows_done >= j.pic->h) {
            Preview& p = previews_[j.key];
            p.used = now_s;
            if (j.tex) j.sheet->tex = j.tex, j.sheet->owned = true, p.sheet = std::move(j.sheet);
            if (j.pic) SDL_DestroySurface(j.pic);
            preview_jobs_.erase(it);
        }
    }
    const std::string key = std::format("{}|{}|{}", res_->pack(), dir, px_per_m);
    if (auto it = previews_.find(key); it != previews_.end()) {
        it->second.used = now_s;
        return it->second.sheet.get();
    }
    for (const auto& j : preview_jobs_)
        if (j->key == key) {
            waited = now_s - j->started;
            return nullptr;
        }
    waited = 0;
    if (preview_jobs_.size() >= 3) return nullptr;  // (a few at a time: what is still wanted is asked again next frame)
    const std::string txt = res_->file(dir + "/sheet.txt"), png = res_->file(dir + "/sheet.png");
    if (txt.empty() || png.empty()) {
        previews_[key] = {nullptr, now_s};
        waited = -1;
        return nullptr;
    }
    if (previews_.size() >= 32) {  // the one not drawn the longest goes (its texture too)
        auto old = std::ranges::min_element(previews_, {}, [](const auto& kv) { return kv.second.used; });
        if (old->second.sheet && old->second.sheet->tex) SDL_DestroyTexture(old->second.sheet->tex);
        previews_.erase(old);
    }
    auto job = std::make_shared<PreviewJob>();
    job->key = key, job->started = now_s;
    preview_jobs_.push_back(job);
    std::thread([job, txt, png, px_per_m] {
        std::tie(job->sheet, job->pic) = cut_front(txt, png, px_per_m);
        job->done = true;
    }).detach();
    return nullptr;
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

void Sprites::draw(SDL_Renderer* r, const SpriteSheet& s, const std::string& anim, double t, int dir, float sx, float sy, float scale,
                   gfx::Rgba tint, bool hold) {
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
    const int row = s.dirs > 1 ? ((dir % s.dirs) + s.dirs) % s.dirs : 0;
    const float size = s.ortho_m * kUnitsPerMetre * scale;  // the frame width on screen
    // [U-389] whole pixels: fractional positions made thin lines shimmer while moving / zoomed out
    // [U-608] whole pixels of the TARGET (a lower quality draws into a smaller picture); none under the turning camera, where the ground
    // under a unit moves by fractions: a rounded picture jumped against it (shaking buildings) and its size popped by a pixel
    const float px = pixel;
    auto snap = [px](float v) { return px > 0 ? std::round(v / px) * px : v; };
    const SDL_FRect dst{snap(sx - size * s.ax), snap(sy - size * s.ay), snap(size), snap(size)};
    if (!std::isfinite(dst.x) || !std::isfinite(dst.y) || !(size > 0) || size > 60'000.f || std::abs(dst.x) > 60'000.f || std::abs(dst.y) > 60'000.f)
        return;  // [U-467] a bad position must never become a screen-wide texture
    auto frame_rect = [&](int fr) {
        // half a pixel inside the frame: the smooth filter must never read the NEIGHBOUR frame (thin lines / specks) [U-338]
        // [U-486] wrapped sheets: frame i sits in block i / wrap (each block = `dirs` rows), column i % wrap
        const int i = a.col + fr, cx = s.wrap > 0 ? i % s.wrap : i, block = s.wrap > 0 ? i / s.wrap : 0;
        const float k = s.tex_scale, fp = float(s.px) * k;  // [U-502] (the sheet may be a scaled copy)
        return SDL_FRect{float(cx) * fp + 0.5f, float(block * s.dirs + row) * fp + 0.5f, fp - 1.f, fp - 1.f};
    };
    drawn = {dst.x + dst.w * a.x0, dst.y + dst.h * a.y0, dst.w * (a.x1 - a.x0), dst.h * (a.y1 - a.y0)};  // [U-627]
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
