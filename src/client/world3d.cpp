// [U-667] The world in 3D (docs/RENDER3D.md phase D): the one 3D renderer (src/render3d) draws the ground from the map's grid (it
// follows every cell change), the fog of war and the night from the game's own vision and sky clock, and the models that stand on
// the map. The 2D code keeps drawing what it always drew, into two layers:
//   - the GROUND layer: what lies on the ground (skill shapes, rings, the aim, marks, clouds …): a picture the terrain shader lays on
//     the ground under the models (classic view: the screen's own pixels; the turning cameras: from above around where they look);
//   - the TOP layer: what stands or flies in 2D (effects in the air, bars, names, damage numbers …): a picture laid over the 3D one.
// Per frame: camera → ground layer → renderer begin → top layer (the models go to the renderer meanwhile) → the 3D picture → the
// top layer over it.
#include <algorithm>
#include <cmath>
#include <filesystem>

#include "client/game_view.hpp"
#include "client/locale.hpp"
#include "core/world_clock.hpp"
#include "game/match/maps.hpp"

namespace em {

using namespace gfx;

namespace {

// the light of the moment: the sun and its colour from the sky clock (render3d sky_light); the night's darkness itself comes from the
// light map (the game's own night layer, as the 2D world lays it), so the sky light keeps the night's colour, not its darkness
r3d::Light scene_light(const SkyState& sky) {
    r3d::Light l = r3d::sky_light(sky);
    const float night = 1.f - float(sunlight1000(sky.second_of_day)) / 1000.f;
    if (night > 0) {
        l.sun_col = r3d::lerp(l.sun_col, r3d::Vec3{0.55f, 0.6f, 0.75f}, night);
        l.sky_col = r3d::lerp(l.sky_col, r3d::Vec3{0.34f, 0.37f, 0.46f}, night);
        l.ground_col = l.sky_col * r3d::Vec3{0.5f, 0.42f, 0.34f};
    }
    return l;
}

}  // namespace

bool GameView::world3d_ready() {
    if (!r3d_tried_) {
        r3d_tried_ = true;
        auto r = std::make_unique<r3d::Renderer>();
        if (r->init(r_)) r3d_ = std::move(r);
        else SDL_Log("3D world: %s (the 2D world is drawn)", SDL_GetError());
    }
    if (r3d_ && !r3d_ground_) {  // the surfaces' textures of this match's packs
        r3d_ground_ = true;
        const std::string f = res_.file("textures/grass.png");
        r3d_->set_ground(f.empty() ? std::string("resourcepacks/default/textures") : std::filesystem::path(f).parent_path().string());
        terrain_dirty_ = true;
    }
    return r3d_ != nullptr;
}

SDL_Texture* GameView::layer_target(SDL_Texture*& t, int& tw, int& th, int w, int h) {
    if (!t || tw != w || th != h) {
        if (t) SDL_DestroyTexture(t);
        t = SDL_CreateTexture(r_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, std::max(1, w), std::max(1, h));
        tw = w, th = h;
        if (t) SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR), SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    }
    if (t) {
        SDL_SetRenderTarget(r_, t);
        SDL_SetRenderDrawColor(r_, 0, 0, 0, 0);
        SDL_RenderClear(r_);
    }
    return t;
}

void GameView::draw_world3d(NetClient& net, double now_s, Ui& ui) {
    const View keep = view_;
    const float W = view_.sw, H = view_.sh;
    SDL_Texture* screen = SDL_GetRenderTarget(r_);
    float rs = 1, rs_y = 1;  // the picture's pixels per window pixel ([U-502] the quality's scaled world)
    SDL_GetRenderScale(r_, &rs, &rs_y);
    // ---- the camera: the classic view's own numbers (its ground = the 2D layers' ground: the tilt from its squash), or camera_begin's
    r3d::CamMode mode = r3d::CamMode::Classic;
    r3d::CamInput ci = cam_in_;
    if (cam3d_.on) mode = set_.camera_mode == 1 ? r3d::CamMode::Turning : set_.camera_mode == 2 ? r3d::CamMode::Behind : r3d::CamMode::FirstPerson;
    else ci = {}, ci.focus = {view_.cx, 0, view_.cy}, ci.zoom = view_.zoom, ci.flip = view_.flip, ci.tilt = std::asin(std::clamp(view_.gy, 0.05f, 1.f));
    cam3_ = r3d::make_camera(mode, ci, W, H);
    // ---- the turning cameras: what the player aims at (the cross in the middle, or the cursor) on the ground
    const bool cross = cam3d_.on && set_.camera_mode >= 2;
    float ax = cross ? W / 2 : ui.mx, ay = cross ? H / 2 : ui.my;
    if (cross && set_.aim_eyes(set_.camera_mode) && face_.ok()) ax += face_.gaze_x * W / 2 * 0.8f, ay += face_.gaze_y * H / 2 * 0.8f;  // [U-555]
    if (cam3d_.on) {
        const r3d::Ray ray = cam3_.ray(ax, ay);
        const float t = ray.d.y < -0.02f ? std::min(-ray.o.y / ray.d.y, 3600.f) : 3600.f;
        aim_x_ = std::clamp(ray.o.x + ray.d.x * t, 0.f, float(kMapUnits)), aim_y_ = std::clamp(ray.o.z + ray.d.z * t, 0.f, float(kMapUnits));
    }
    // ---- 1. the ground layer: the usual 2D drawing of what lies on the ground (ground_pass_), then the aim's shapes (draw_indicator)
    float su, sv, ou, ov;  // where it lies: uv = (x * su + ou, y * sv + ov)
    if (!cam3d_.on) {  // the screen's own pixels: the classic view maps the ground onto the screen
        layer_target(layer_rt_, layer_w_, layer_h_, int(W), int(H));
        const float s = view_.flip ? -1.f : 1.f;
        su = s * view_.zoom / W, sv = s * view_.zoom * view_.gy / H, ou = 0.5f - su * view_.cx, ov = 0.5f - sv * view_.cy;
    } else {  // from above, around where the camera looks (like the turning cameras' ground picture)
        constexpr int kRt = 2048;
        const float span = set_.camera_mode == 1 ? 5200.f : 3600.f;
        const float gcx = cam3d_.ex + cam3d_.cyw * span * 0.42f, gcy = cam3d_.ey + cam3d_.syw * span * 0.42f;
        layer_target(layer_rt_, layer_w_, layer_h_, kRt, kRt);
        view_.flip = false, view_.gy = 1.f, view_.hz = 0.f, view_.zoom = float(kRt) / span, view_.sw = view_.sh = float(kRt), view_.cx = gcx, view_.cy = gcy;
        su = sv = 1.f / span, ou = -(gcx - span / 2) / span, ov = -(gcy - span / 2) / span;
    }
    {
        const float keep_mx = ui.mx, keep_my = ui.my;
        if (cam3d_.on) ui.mx = view_.sx(aim_x_), ui.my = view_.sy(aim_y_);  // (range circles and skill shapes follow the aim)
        ground_pass_ = true;
        draw_world(net, now_s);
        draw_indicator(net);
        ground_pass_ = false;
        ui.mx = keep_mx, ui.my = keep_my;
        view_ = keep;
    }
    // ---- 2. the renderer: this frame's camera (at the picture's own size), the light, the ground, the fog of war / night
    if (r3d_quality_ != set_.render_quality) r3d_quality_ = set_.render_quality, r3d_->set_quality(set_.render_quality);
    if (terrain_dirty_) terrain_dirty_ = false, r3d_->set_terrain(net.seen);
    if (!dir_.fog) {  // [U-549] the director's fog switch
        if (light_sent_.second != -3) r3d_->set_light_map({}), light_sent_ = {-1, -3};
    } else if (const std::pair<double, int> at{fog_fade_from_, fog_fade_t_}; at != light_sent_) {
        r3d_->set_light_map(fog_shown_px_.size() == fog_px_.size() ? fog_shown_px_ : fog_px_);
        light_sent_ = at;
    }
    r3d_->set_ground_overlay(layer_rt_, su, sv, ou, ov);
    r3d::Camera rc = cam3_;
    rc.w = std::max(1.f, std::round(W * rs)), rc.h = std::max(1.f, std::round(H * rs_y));
    const SkyState sky = map_sky(net.start_ms + net.cur.now_ms);
    r3d_->begin(rc, scene_light(sky), now_s);
    // ---- 3. the top layer: what stands and flies in 2D (the units between them)
    layer_target(top_rt_, top_w_, top_h_, int(W), int(H));
    if (!cam3d_.on) {
        draw_units(net, now_s);  // (the terrain rows between them)
        draw_skill_objects_over(net, now_s);  // [U-614] held and falling things
        if (dir_.particles) particles_.draw(r_, view_);
        if (dir_.effects) draw_flying(now_s), draw_hits(net, now_s);
        draw_world_over(net, now_s);
        draw_comet(sky.real_ms, -1.f, now_s);  // [U-565]
    } else {
        Cam3D& c = cam3d_;
        const float span = set_.camera_mode == 1 ? 5200.f : 3600.f;
        collect_uprights(net, c.ex + c.cyw * span * 0.42f, c.ey + c.syw * span * 0.42f);
        draw_units(net, now_s);
        view_ = keep;
        if (dir_.effects) draw_flying(now_s), draw_hits(net, now_s);
        view_ = keep;
        for (const auto& cl : net.cur.clouds)  // [U-350][U-663] someone coming through a portal: its beam stands
            if (cl.kind == 6) {
                const std::uint8_t a = std::uint8_t(60 + 90 * (0.5f + 0.5f * float(std::sin(tick_f_ * 0.06))));
                light_column(float(cl.x), float(cl.y), 22, {200, 230, 255, a}, {235, 245, 255, a});
            }
        if (dir_.particles)
            for (const Particle& q : particles_.all()) {
                const float life = std::clamp(q.life / q.max, 0.f, 1.f);
                real_puff(q.x, q.y, q.h, q.size, with_alpha(q.c, std::uint8_t(float(q.c.a) * life)), q.add);
            }
        const float horizon = std::clamp(c.cy - std::tan(c.pitch) * c.f, -c.cy, view_.sh * 2);
        draw_comet(sky.real_ms, std::max(0.f, horizon), now_s);  // [U-565] in the sky, one direction of the world
    }
    draw_comet_tint();  // [U-558]
    draw_wheels();
    view_ = keep;
    // ---- 4. the 3D picture, then the top layer over it
    SDL_Texture* pic = r3d_->end();
    SDL_SetRenderTarget(r_, screen);
    const SDL_FRect full{0, 0, W, H};
    if (pic) SDL_RenderTexture(r_, pic, nullptr, &full);
    if (top_rt_) SDL_RenderTexture(r_, top_rt_, nullptr, &full);
    // ---- 5. the turning cameras: the cross, and a flat view for everything after this (the panels; the orders go to what I aim at)
    if (cam3d_.on) {
        if (cross) {
            const Rgba wc{255, 255, 255, 220};
            fill_rect(r_, ax - 12, ay - 1, 8, 2, wc), fill_rect(r_, ax + 4, ay - 1, 8, 2, wc), fill_rect(r_, ax - 1, ay - 12, 2, 8, wc), fill_rect(r_, ax - 1, ay + 4, 2, 8, wc);
        }
        view_.flip = false, view_.gy = 1, view_.hz = 0, view_.zoom = 0.85f;
        view_.cx = aim_x_ - (ui.mx - view_.sw / 2) / view_.zoom, view_.cy = aim_y_ - (ui.my - view_.sh / 2) / view_.zoom;
    }
}

}  // namespace em
