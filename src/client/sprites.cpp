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
                if (ls >> a.ortho) ls >> a.ay;  // [U-630] (optional)
                else a.ortho = 0;
                s->anims[name] = a;
                s->cols = std::max(s->cols, a.col + a.n);
            }
            else if (k == "page") {  // [U-639]
                SpriteSheet::Page pg;
                std::string flag;
                ls >> pg.file >> flag;
                pg.use_only = flag == "use_only";
                if (!pg.file.empty() && pg.file.find("..") == std::string::npos) s->pages.push_back(pg);
            }
            else if (k == "t") {  // [U-639]
                SpriteSheet::Tile t;
                int pg = 0;
                if (ls >> pg >> t.x >> t.y >> t.w >> t.h >> t.fx >> t.fy >> t.fw >> t.fh) t.page = std::uint16_t(std::clamp(pg, 0, 65'535));
                s->tiles.push_back(t);
            }
        }
    for (SpriteSheet::Tile& t : s->tiles)  // (a tile on a page that does not exist draws nothing)
        if (t.page >= s->pages.size()) t.w = t.h = 0;
    return s;
}

// [U-639] the box of every animation from its tiles (no pixels to scan); [U-663] per view too, like measure_boxes
void measure_tiles(SpriteSheet& s) {
    const float fp = float(std::max(1, s.px));
    const std::size_t views = std::size_t(std::max(1, s.views()));
    for (auto& [name, a] : s.anims) {
        float x0 = fp, y0 = fp, x1 = 0, y1 = 0;
        for (std::size_t v = 0; v < views; ++v) {
            float vx0 = fp, vy0 = fp, vx1 = 0, vy1 = 0;
            for (int fr = 0; fr < a.n; ++fr)
                if (const std::size_t i = std::size_t(std::max(0, a.col + fr)) * views + v; i < s.tiles.size() && s.tiles[i].w > 0) {
                    const SpriteSheet::Tile& t = s.tiles[i];
                    vx0 = std::min(vx0, t.fx), vy0 = std::min(vy0, t.fy), vx1 = std::max(vx1, t.fx + t.fw), vy1 = std::max(vy1, t.fy + t.fh);
                }
            if (vx1 > vx0) x0 = std::min(x0, vx0), y0 = std::min(y0, vy0), x1 = std::max(x1, vx1), y1 = std::max(y1, vy1);
            else vx0 = vy0 = 0, vx1 = vy1 = fp;  // (nothing in this view: the whole frame)
            a.at_view.push_back({vx0 / fp, vy0 / fp, vx1 / fp, vy1 / fp});
        }
        if (x1 > x0) a.x0 = x0 / fp, a.y0 = y0 / fp, a.x1 = x1 / fp, a.y1 = y1 / fp;
    }
}

// [U-639] the pictures of a paged sheet, decoded side by side (8192 px pages take a second each); `scale` < 1 = a smaller copy
std::vector<SDL_Surface*> decode_pages(const SpriteSheet& s, const std::string& folder, float scale) {
    std::vector<SDL_Surface*> out(s.pages.size(), nullptr);
    std::vector<std::thread> th;
    for (std::size_t p = 0; p < s.pages.size(); ++p)
        if (s.page_needed(p))
            th.emplace_back([&out, &s, &folder, p, scale] {
                SDL_Surface* pic = SDL_LoadPNG((folder + "/" + s.pages[p].file).c_str());
                if (pic && scale < 0.99f)
                    if (SDL_Surface* small = SDL_ScaleSurface(pic, std::max(1, int(float(pic->w) * scale)), std::max(1, int(float(pic->h) * scale)), SDL_SCALEMODE_LINEAR)) {
                        SDL_DestroySurface(pic);
                        pic = small;
                    }
                out[p] = pic;
            });
    for (std::thread& t : th) t.join();
    return out;
}

std::string folder_of(const std::string& file) { return std::filesystem::path(file).parent_path().string(); }

// [U-639] textures of the decoded pages ([U-540] a page too big for this graphics card: half its size, not no model); frees the pictures
void upload_pages(SDL_Renderer* r, SpriteSheet& s, std::vector<SDL_Surface*>& pics, float scale) {
    for (std::size_t p = 0; p < pics.size() && p < s.pages.size(); ++p) {
        SDL_Surface* pic = pics[p];
        float ts = scale < 0.99f ? scale : 1.f;
        SDL_Texture* t = pic ? SDL_CreateTextureFromSurface(r, pic) : nullptr;
        for (int tries = 0; pic && !t && tries < 2; ++tries) {
            SDL_Surface* half = SDL_ScaleSurface(pic, std::max(1, pic->w / 2), std::max(1, pic->h / 2), SDL_SCALEMODE_LINEAR);
            if (!half) break;
            SDL_DestroySurface(pic);
            pic = half, ts /= 2;
            t = SDL_CreateTextureFromSurface(r, pic);
        }
        if (t) SDL_SetTextureScaleMode(t, ts < 0.99f ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
        s.pages[p].tex = t, s.pages[p].scale = ts;
        if (pic) SDL_DestroySurface(pic);
        pics[p] = nullptr;
    }
    s.tex = s.pages.empty() ? nullptr : s.pages[0].tex;  // (the first page holds the game's own animations)
    s.owned = false;                                     // (the pages are destroyed one by one)
}

void destroy(SpriteSheet& s) {
    if (s.owned && s.tex) SDL_DestroyTexture(s.tex);
    for (SpriteSheet::Page& pg : s.pages)
        if (pg.tex) SDL_DestroyTexture(pg.tex), pg.tex = nullptr;
    s.tex = nullptr;
}

// [U-627] the opaque box of every animation (all its frames and directions), from the decoded picture: a click picks a unit by the
// picture it really shows, not by the whole frame (a frame may be much wider than the model [U-630])
void measure_boxes(SpriteSheet& s, SDL_Surface* pic) {
    if (!s.pages.empty()) return measure_tiles(s);  // [U-639]
    SDL_Surface* rgba = SDL_ConvertSurface(pic, SDL_PIXELFORMAT_RGBA32);
    if (!rgba) return;
    const int fp = std::max(1, s.px);  // (always the original picture, before any scaling)
    for (auto& [name, a] : s.anims) {
        int x0 = fp, y0 = fp, x1 = -1, y1 = -1;
        for (int view = 0; view < s.views(); ++view) {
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

// [U-636][U-647] (on a thread) the front of a sheet with its idle / cast / attack, each frame made for `px_per_m`: a small picture
// laid out like a one-direction sheet (the drawing code reads it as it is)
std::pair<std::unique_ptr<SpriteSheet>, SDL_Surface*> cut_front(const std::string& txt, const std::string& png, int px_per_m) {
    std::unique_ptr<SpriteSheet> s = parse_sheet(txt);
    std::vector<std::pair<std::string, SpriteSheet::Anim>> keep;
    for (const char* name : {"idle", "cast", "attack"})
        if (const SpriteSheet::Anim* a = s->find(name)) keep.push_back({name, *a});
    if (keep.empty()) return {nullptr, nullptr};
    int frames = 0;
    for (const auto& k : keep) frames += k.second.n;
    const int fp = std::max(1, s->px), row = s->dirs > 2 ? 2 : 0;  // the front
    // [U-665] a sheet of trimmed tiles on pages [U-639] (Aatrox): each frame put together from its tile; the frame is cut to the square
    // round every tile shown (its 9.8 m frame held a small model). It cut grid cells of the first page instead: wild pieces of other frames.
    const bool paged = !s->pages.empty();
    const std::size_t view = std::size_t(s->view(row, 0)), views = std::size_t(std::max(1, s->views()));
    const auto tile_of = [&](const SpriteSheet::Anim& a, int fr) -> const SpriteSheet::Tile* {
        const std::size_t i = std::size_t(std::max(0, a.col + fr)) * views + view;
        return i < s->tiles.size() && s->tiles[i].w > 0 ? &s->tiles[i] : nullptr;
    };
    float x0 = 0, y0 = 0, side = float(fp);
    if (paged && std::ranges::none_of(keep, [](const auto& k) { return k.second.ortho > 0; })) {  // (an animation with its own frame: the whole frame)
        float bx0 = float(fp), by0 = float(fp), bx1 = 0, by1 = 0;
        for (const auto& [name, a] : keep)
            for (int fr = 0; fr < a.n; ++fr)
                if (const SpriteSheet::Tile* t = tile_of(a, fr))
                    bx0 = std::min(bx0, t->fx), by0 = std::min(by0, t->fy), bx1 = std::max(bx1, t->fx + t->fw), by1 = std::max(by1, t->fy + t->fh);
        if (bx1 > bx0 && by1 > by0)
            side = std::ceil(std::max(bx1 - bx0, by1 - by0)) + 2, x0 = std::floor((bx0 + bx1 - side) / 2), y0 = std::floor((by0 + by1 - side) / 2);
    }
    auto v = std::make_unique<SpriteSheet>();
    v->px = int(side), v->dirs = 1, v->ortho_m = s->ortho_m * side / float(fp), v->ax = (s->ax * float(fp) - x0) / side, v->ay = (s->ay * float(fp) - y0) / side;
    const int out = std::clamp(int(std::ceil(float(px_per_m) * v->ortho_m)), 16, v->px);  // (never bigger than drawn)
    const int wrap = std::clamp(8192 / out, 1, std::max(1, frames)), rows = (frames + wrap - 1) / wrap;
    v->wrap = wrap, v->tex_scale = float(out) / side;
    SDL_Surface* pic = SDL_CreateSurface(wrap * out, rows * out, SDL_PIXELFORMAT_RGBA32);
    if (!pic) return {nullptr, nullptr};
    int at = 0;
    for (auto& [name, a] : keep) {
        SpriteSheet::Anim na = a;
        na.col = at, at += a.n;
        v->anims[name] = na;
    }
    const auto cell_of = [&](int k) { return SDL_Point{(k % wrap) * out, (k / wrap) * out}; };
    if (paged) {  // page by page (each is decoded once, only when a frame shown here lies on it)
        const float k = float(out) / side;
        for (std::size_t pg = 0; pg < s->pages.size(); ++pg) {
            const auto on_page = [&](const auto& k) {
                for (int fr = 0; fr < k.second.n; ++fr)
                    if (const SpriteSheet::Tile* t = tile_of(k.second, fr); t && t->page == pg) return true;
                return false;
            };
            if (std::ranges::none_of(keep, on_page)) continue;
            SDL_Surface* page = SDL_LoadPNG((folder_of(txt) + "/" + s->pages[pg].file).c_str());
            if (!page) continue;
            SDL_SetSurfaceBlendMode(page, SDL_BLENDMODE_NONE);
            int n = 0;
            for (const auto& [name, a] : keep)
                for (int fr = 0; fr < a.n; ++fr, ++n) {
                    const SpriteSheet::Tile* t = tile_of(a, fr);
                    if (!t || t->page != pg) continue;
                    const SDL_Point c = cell_of(n);
                    const SDL_Rect src{int(t->x), int(t->y), int(t->w), int(t->h)};
                    SDL_Rect dst{c.x + int(std::lround((t->fx - x0) * k)), c.y + int(std::lround((t->fy - y0) * k)), std::max(1, int(std::lround(t->fw * k))), std::max(1, int(std::lround(t->fh * k)))};
                    SDL_Rect clip{c.x, c.y, out, out};  // (never into the neighbour frame)
                    SDL_SetSurfaceClipRect(pic, &clip);
                    SDL_BlitSurfaceScaled(page, &src, pic, &dst, SDL_SCALEMODE_LINEAR);
                }
            SDL_DestroySurface(page);
        }
        SDL_SetSurfaceClipRect(pic, nullptr);
        return {std::move(v), pic};
    }
    SDL_Surface* full = SDL_LoadPNG(png.c_str());
    if (!full) {
        SDL_DestroySurface(pic);
        return {nullptr, nullptr};
    }
    SDL_SetSurfaceBlendMode(full, SDL_BLENDMODE_NONE);  // (copied as it is, see-through parts too)
    int n = 0;
    for (const auto& [name, a] : keep)
        for (int fr = 0; fr < a.n; ++fr, ++n) {
            const SDL_Point c = s->cell(a.col + fr, row, 0), d = cell_of(n);
            const SDL_Rect src{c.x * fp, c.y * fp, fp, fp}, dst{d.x, d.y, out, out};
            if (out == fp) SDL_BlitSurface(full, &src, pic, &dst);
            else SDL_BlitSurfaceScaled(full, &src, pic, &dst, SDL_SCALEMODE_LINEAR);
        }
    SDL_DestroySurface(full);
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
                Decoded d{j.key, j.dir, parse_sheet(j.txt), nullptr, {}};
                if (d.sheet && !d.sheet->pages.empty()) {  // [U-639] a paged sheet: its pages side by side
                    measure_tiles(*d.sheet);
                    d.page_pics = decode_pages(*d.sheet, folder_of(j.txt), scale);
                    const std::scoped_lock lock(done_mutex_);
                    done_.push_back(std::move(d));
                    continue;
                }
                d.pic = SDL_LoadPNG(j.png.c_str());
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
        if (s && !s->pages.empty()) {  // [U-639]
            upload_pages(res_->renderer(), *s, d.page_pics, scale_);
            if (!s->tex) destroy(*s);
        } else if (d.pic) {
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
        if (!s->pages.empty()) {  // [U-639] a paged sheet
            measure_tiles(*s);
            std::vector<SDL_Surface*> pics = decode_pages(*s, folder_of(txt), scale_);
            upload_pages(res_->renderer(), *s, pics, scale_);
            if (!s->tex) destroy(*s);
        } else {  // the old grid of whole frames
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
        if (sh) destroy(*sh);
    cache_.clear();
}

double Sprites::vram_mib() const {
    double texels = 0;
    const auto add = [&texels](SDL_Texture* t) {
        if (float w = 0, h = 0; t && SDL_GetTextureSize(t, &w, &h)) texels += double(w) * double(h);
    };
    for (const auto& [k, sh] : cache_) {
        if (!sh) continue;
        if (sh->pages.empty()) add(sh->tex);
        for (const SpriteSheet::Page& pg : sh->pages) add(pg.tex);
    }
    return texels * 4 / (1024.0 * 1024.0);
}

bool SpriteSheet::page_needed(std::size_t p) const {
    if (p >= pages.size()) return false;
    if (!pages[p].use_only) return true;
    for (const auto& [key, to] : use)  // [U-639] extra animations: only when a `use` line plays one of them
        if (const Anim* a = used(key))
            for (std::size_t i = std::size_t(std::max(0, a->col)) * std::size_t(views()); i < std::size_t(std::max(0, a->col + a->n)) * std::size_t(views()) && i < tiles.size(); ++i)
                if (tiles[i].page == p) return true;
    return false;
}

// [U-639] a `use` line may name a key that is itself a `use` (the pack keeps one copy of identical animations): followed a few steps
const SpriteSheet::Anim* SpriteSheet::used(const std::string& key) const {
    std::string to = key;
    for (int step = 0; step < 4; ++step) {
        const auto u = use.find(to);
        if (u == use.end()) break;
        to = u->second;
        if (auto a = anims.find(to); a != anims.end()) return &a->second;
    }
    return nullptr;
}

const SpriteSheet::Anim* SpriteSheet::find(std::string key) const {
    for (int guard = 0; guard < 12 && !key.empty(); ++guard) {
        if (const Anim* a = used(key)) return a;
        if (auto a = anims.find(key); a != anims.end()) return &a->second;
        key = anim_fallback(key);
    }
    if (auto a = anims.find("idle"); a != anims.end()) return &a->second;
    return anims.empty() ? nullptr : &anims.begin()->second;
}

int SpriteSheet::view(int dir, int pitch) const {
    return std::clamp(pitch, 0, int(pitches.size()) - 1) * dirs + (dirs > 1 ? ((dir % dirs) + dirs) % dirs : 0);
}

SDL_Point SpriteSheet::cell(int col, int dir, int pitch) const {
    const int rows = views(), row = view(dir, pitch);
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
    // [U-665] ONE frame of the sheet, picked by the real time: never two blended into each other (that showed both poses at once,
    // a ghost); the sheet's own frame rate (`fps`, any number) plays exactly at every screen rate
    const int last = std::max(1, a.n);
    int f = int(std::max(0.0, t) * a.fps);
    f = hold ? std::min(f, last - 1) : f % last;
    const float size = s.ortho_of(a) * kUnitsPerMetre * scale, ay = s.ay_of(a);  // the frame width on screen ([U-630] this animation's frame)
    // [U-666] ONE placement for every model, whatever its sheet: the frame's box from its foot point and its size, and the picture inside
    // it (a whole frame of the grid or a trimmed tile [U-639]) at its own place in the frame, never rounded on its own. Only the foot
    // point may stand on whole pixels (`pixel`: the panels); the size is never rounded. The world draws with pixel 0: its pictures
    // stand exactly where the ground under them is drawn (rounding each one, its size, and each tile on its own made them jump by up
    // to a pixel against the ground as the camera moved and the zoom changed: shaking buildings).
    const float ox = pixel > 0 ? std::round(sx / pixel) * pixel - sx : 0.f, oy = pixel > 0 ? std::round(sy / pixel) * pixel - sy : 0.f;
    SDL_FRect dst{sx + ox - size * s.ax, sy + oy - size * ay, size, size};
    if (!std::isfinite(dst.x) || !std::isfinite(dst.y) || !(size > 0) || size > 60'000.f || std::abs(dst.x) > 60'000.f || std::abs(dst.y) > 60'000.f)
        return;  // [U-467] a bad position must never become a screen-wide texture
    // [U-663] sinking: the picture moves down by that part of its height and only what is still over the ground line shows
    const int view = s.view(dir, pitch);
    const SDL_FRect b = view < int(a.at_view.size()) ? a.at_view[std::size_t(view)] : SDL_FRect{a.x0, a.y0, a.x1, a.y1};  // [U-663] this view's (x0, y0, x1, y1)
    const float keep = sink > 0 ? std::clamp(ay - sink * std::max(0.f, ay - b.y), 0.f, 1.f) : 1.f;
    if (sink > 0) dst.y += (ay - keep) * size, dst.h *= keep;
    drawn = {dst.x + size * b.x, dst.y + size * b.y, size * (b.w - b.x), std::min(size * (b.h - b.y), dst.h - size * b.y)};  // [U-627]
    // the picture: its pixels in a texture, and the box it covers in the frame (frame pixels)
    SDL_Texture* tex = s.tex;
    SDL_FRect src{}, in{0, 0, float(s.px), float(s.px)};
    if (!s.tiles.empty()) {  // [U-639] a trimmed tile: only its own box of the frame
        const std::size_t i = std::size_t(a.col + f) * std::size_t(s.views()) + std::size_t(view);
        if (i >= s.tiles.size()) return;
        const SpriteSheet::Tile& t = s.tiles[i];
        if (t.w <= 0 || t.page >= s.pages.size() || !(tex = s.pages[t.page].tex)) return;
        const float ps = s.pages[t.page].scale;
        src = {t.x * ps, t.y * ps, t.w * ps, t.h * ps}, in = {t.fx, t.fy, t.fw, t.fh};
    } else {  // the whole frame; half a pixel inside it: the smooth filter must never read the NEIGHBOUR frame (thin lines / specks) [U-338]
        const SDL_Point c = s.cell(a.col + f, dir, pitch);
        const float fp = float(s.px) * s.tex_scale;  // [U-502] (the sheet may be a scaled copy)
        src = {float(c.x) * fp + 0.5f, float(c.y) * fp + 0.5f, fp - 1.f, fp - 1.f};
    }
    const float part = sink > 0 && in.h > 0 ? std::clamp((keep * float(s.px) - in.y) / in.h, 0.f, 1.f) : 1.f;  // [U-663] its part over the ground line
    if (!tex || part <= 0) return;
    const float k = size / float(std::max(1, s.px));
    src.h *= part;
    const SDL_FRect to{dst.x + in.x * k, dst.y + in.y * k, in.w * k, in.h * k * part};
    SDL_SetTextureColorMod(tex, tint.r, tint.g, tint.b);
    SDL_SetTextureAlphaMod(tex, tint.a);
    if (tilt != 0) {
        const SDL_FPoint pivot{dst.x + size * s.ax - to.x, dst.y + size * ay * 0.7f - to.y};  // (this animation's own anchor)
        SDL_RenderTextureRotated(r, tex, &src, &to, tilt, &pivot, SDL_FLIP_NONE);
    } else {
        SDL_RenderTexture(r, tex, &src, &to);
    }
    SDL_SetTextureColorMod(tex, 255, 255, 255);
    SDL_SetTextureAlphaMod(tex, 255);
}

int sprite_dir(float fx, float fy, bool flip) {
    if (fx == 0 && fy == 0) return 2;  // towards the camera
    if (flip) fx = -fx, fy = -fy;
    const float a = std::atan2(fy, fx);  // screen y grows downwards = world +y
    return (int(std::lround(a / 0.785398f)) + 8) % 8;
}

}  // namespace em
