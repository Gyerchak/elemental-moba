#include "net/innate_markers.hpp"
// In-match view. See game_view.hpp.
#include "game/match/pipeline.hpp"
#include "client/player_label.hpp"
#include "client/votes.hpp"
#include "client/game_view.hpp"
#include "client/classic_camera.hpp"
#include "client/kite_target.hpp"
#include "client/innate_controls.hpp"
#include "client/skill_indicators.hpp"
#include "client/rvc_catalog.hpp"
#include "client/fog_filter.hpp"
#include "game/match/maps.hpp"
#include "game/mobs/mob_looks.hpp"
#include "client/auto_play.hpp"

#include <algorithm>
#include <utility>
#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include <cmath>
#include <format>

#include <fstream>
#include "client/custom_champions.hpp"
#include "game/champions/custom.hpp"  // [U-734] champion_file_path
#include "client/locale.hpp"
#include "client/modifiers.hpp"
#include "core/modifiers.hpp"
#include "game/mobs/monsters.hpp"
#include "game/own_games.hpp"
#include "game/sweet_region.hpp"
#include "game/mobs/rules.hpp"
#include "game/mechanics/element_rules.hpp"
#include "game/match/dota_rules.hpp"  // [U-695] dota_item_price
#include "game/match/layout.hpp"
#include "game/loadout/inspiration.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]
#include "game/champions/talents.hpp"  // [U-732]

#include "game/mechanics/item_actives.hpp"

namespace em {

using namespace gfx;

namespace {

constexpr std::uint32_t pack(Rgba c) {  // SDL_PIXELFORMAT_RGBA32 = bytes R,G,B,A in memory
    return std::uint32_t(c.r) | std::uint32_t(c.g) << 8 | std::uint32_t(c.b) << 16 | std::uint32_t(c.a) << 24;
}

Rgba cell_colour(Cell c) {
    Rgba col;
    switch (c.surface()) {
        case Surface::Land: col = {112, 162, 70}; break;
        case Surface::Dryland: col = {186, 160, 104}; break;
        case Surface::Glacier: col = {218, 236, 248}; break;
        case Surface::Water: col = {92, 165, 228}; break;
        case Surface::Sand: col = {228, 208, 148}; break;
        case Surface::Stone: col = {138, 134, 126}; break;
        case Surface::Wood: col = {150, 100, 60}; break;
        case Surface::DeepWater: col = {26, 64, 138}; break;
        case Surface::Magma: col = {242, 92, 22}; break;
        case Surface::Metal: col = {170, 175, 185}; break;
        case Surface::Platinum: col = {225, 228, 235}; break;
        case Surface::StoneRoad: col = {160, 152, 140}; break;
        case Surface::ForestPath: col = {128, 112, 76}; break;
        case Surface::Mud: col = {92, 70, 48}; break;  // [U-527]
        case Surface::Count: col = {255, 0, 255}; break;
    }
    if (const int down = c.elevation() - c.effective_elevation(); down > 0) col = mixc(col, {18, 14, 10}, 28 * down);  // [U-352] a dent is dark, a raised rock is not
    if (c.tree() == Tree::Alive) col = {34, 90, 40};
    else if (c.tree() == Tree::Burned) col = {58, 46, 38};
    else if (c.tree() == Tree::Destroyed && c.tree_bare()) col = {70, 112, 58};  // [U-741] a young tree
    if (c.bush() == Bush::Alive) col = mixc(col, {158, 178, 70}, 75);  // [U-634] light yellow-green long grass (trees: dark)
    else if (c.bush() == Bush::Burned) col = mixc(col, {80, 70, 50}, 60);
    if (c.wall() == Wall::Stone) col = {96, 88, 80};
    else if (c.wall() == Wall::Ice) col = {196, 238, 252};
    else if (c.wall() == Wall::Metal) col = {150, 156, 168};  // [U-288]
    if (c.vision_fog() == SenseBlock::Full && c.tree() != Tree::Alive && c.wall() == Wall::None)
        col = mixc(col, {215, 215, 222}, 70);  // steam / smoke cloud
    const int e = c.effective_elevation();
    if (e > 0) col = mixc(col, {255, 255, 255}, std::min(60, 18 * e));
    if (e < 0) col = mixc(col, {0, 0, 0}, std::min(60, -18 * e));
    return col;
}

std::string mmss(std::int64_t ms) {
    ms = std::max<std::int64_t>(0, ms);
    return std::format("{:02}:{:02}", ms / 60'000, ms / 1'000 % 60);
}

}  // namespace

GameView::GameView(SDL_Renderer* r, Settings& s, Resources& res, Audio& audio) : r_(r), set_(s), res_(res), audio_(audio) {
    fog_tex_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, kGridSize, kGridSize);
    SDL_SetTextureScaleMode(fog_tex_, SDL_SCALEMODE_LINEAR);
    SDL_SetTextureBlendMode(fog_tex_, SDL_BLENDMODE_BLEND);
    // [U-669] the minimap's ground: one pixel per cell (the 3D world paints the real ground itself)
    map_tex_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, kGridSize, kGridSize);
    if (map_tex_) SDL_SetTextureScaleMode(map_tex_, SDL_SCALEMODE_LINEAR);
    map_px_.assign(std::size_t(kGridSize) * kGridSize, 0);
    map_raw_.assign(std::size_t(kGridSize) * kGridSize, 0xffffffffu);
    fog_px_.resize(std::size_t(kGridSize) * kGridSize);
}

GameView::~GameView() {
    SDL_DestroyTexture(map_tex_);
    SDL_DestroyTexture(fog_tex_);
    SDL_DestroyTexture(layer_rt_), SDL_DestroyTexture(top_rt_);  // [U-667]
    SDL_DestroyTexture(tip_rt_);  // [U-747]
}

// [U-669] a cell of the minimap's ground: its colour mixed with the mean colour of the texture the 3D ground draws it with (render3d
// ground_layer: a swamp's water, a volcano's black rock and ash their own)
void GameView::paint_cell(int x, int y, Cell c) {
    const std::uint8_t place = place_at(PlaceKind::Swamp, x, y) ? r3d::kPlaceSwamp : place_at(PlaceKind::Volcano, x, y) ? r3d::kPlaceVolcano : 0;
    Rgba col = cell_colour(c);
    if (r3d_)
        if (const r3d::FxColor m = r3d_->ground_mean(r3d::ground_layer(c, place)); m.a) col = mixc(col, {m.r, m.g, m.b, 255}, 70);
    const auto at = std::size_t(y) * kGridSize + std::size_t(x);
    if (at < map_art_.size()) {
        const auto pixel = map_art_[at];
        const int weight = map_frame_.paint * int(pixel.a) / 255;
        const bool blocked = c.walk() == Walk::Blocked || c.tree_stands();
        if (weight) {
            col = mixc(col, {pixel.r, pixel.g, pixel.b, 255}, weight);
            if (blocked) col = mixc(col, {10, 14, 24, 255}, 61);
            else if (c.bush() == Bush::Alive) col = mixc(col, {44, 131, 109, 255}, 60);
            else col = mixc(col, {176, 187, 198, 255}, 13);
        }
    }
    map_px_[at] = pack(col);
}

void GameView::reset() {
    release_controls(nullptr);
    touch_cam_set_ = pad_cam_set_ = false;
    lesson_ = {};  // [U-753]
    leave = false;
    pending_ = -1;
    show_shop_ = show_score_ = chat_open_ = false;
    shop_opened_ = false;
    if (std::getenv("EM_OPEN_SHOP")) show_shop_ = true;  // [U-619] (a test: the shop open from the start)
    if (const char* it = std::getenv("EM_SHOP_ITEM")) shop_.selected = shop_.tree_root = item_index(it);  // [U-626] (a test: that item's tooltip in the shop)
    if (const char* tc = std::getenv("EM_CAST"))  // [U-639] (a test: casts at set times)
        for (std::string_view rest = tc; !rest.empty();) {
            const std::string one(rest.substr(0, rest.find(',') == std::string_view::npos ? rest.size() : rest.find(',')));
            rest.remove_prefix(std::min(rest.size(), one.size() + 1));
            TestCast c{0, 0, 400, 0, false};
            if (std::sscanf(one.c_str(), "%d@%lf:%f;%f", &c.slot, &c.at, &c.dx, &c.dy) >= 2) test_casts_.push_back(c);
        }
    test_says_.clear(), say_t0_ = -1;  // [U-722] (EM_SAY)
    if (const char* say = std::getenv("EM_SAY"))
        for (std::string_view rest = say; !rest.empty();) {
            const std::string one(rest.substr(0, std::min(rest.find(';'), rest.size())));
            rest.remove_prefix(std::min(rest.size(), one.size() + 1));
            if (const auto colon = one.find(':'); colon != std::string::npos) test_says_.push_back({std::atof(one.c_str()), one.substr(colon + 1)});
        }
    if (const char* a = std::getenv("EM_SHOT_ON_AUTO")) auto_shot_n_ = std::atoi(a), auto_seen_ = 0, auto_frame_ = -1, auto_ids_.clear();  // [final-look]
    if (std::getenv("EM_DEV_MODE")) set_.dev_mode = true;  // [final-look] (a test: the developer view from the start, as with Ctrl+Shift+D)
    if (std::getenv("EM_HITBOX_LINE")) set_.show_hitboxes_real = true;  // [U-720] (a test: the real hitbox's edge over the best look, to see how the picture fills it)
    if (std::getenv("EM_STATS_OPEN")) expand_stats_ = true;  // [U-626] (a test: the stats panel open, as with C)
    last_fog_ = -1;
    corpses_.clear(), mob_seen_.clear(), corpse_snap_ = -1;  // [U-713]
    wasd_camera_ = set_.wasd;
    look_x_ = look_y_ = 0;
    cam_lock_ = wasd_camera_ || std::getenv("EM_CAM_LOCK") != nullptr;
    cam_started_ = false;
    auto_sent_ = false;
    selected_ = 0, selected_last_ = {}, loadout_shown_ = 0;
    spell_swap_slot_=-1;  // [U-586]
    selecting_units_ = false, groups_ = {};
    // a new match: sounds, banners and animation memory start over
    snd_level_ = 0, snd_items_ = -1, snd_notice_ = -1;
    snd_recall_ = snd_welcome_ = snd_end_ = false;
    last_contact_audio_ = -1;
    next_attack_audio_.clear();
    audio_.reset_champion_audio();
    fx_seen_.clear(), alive_seen_.clear(), emote_seen_.clear();
    last_landscape_ms_ = last_step_ms_ = -1000;
    last_stride_ = -1;
    step_take_ = 0;
    soundscape_.clear();
    announce_next_ = 0;
    announce_t_ = -100;
    sky_prev_.clear();
    sky_seen_once_ = false;
    sky_banners_.clear();
    anim_mem_.clear();
    auto_fx_seen_.clear(), auto_impacts_.clear();
    feel_hit_ = -10, feel_target_ = 0;
    terrain_job_ = {};
    // This view survives rematches. Even identical model IDs can now resolve
    // to another pack, variant or quality. Retire the entire world renderer
    // and its handles before preload, leaving the independent lobby intact.
    r3d_.reset();
    r3d_quality_ = -1;
    r3d_retry_at_ = 0;
    res_.refresh_match_paths();
    m3d_.clear(), m3d_id_.clear(), ph3d_.fill(-1);
    lod3d_.clear(), stride3d_.clear(), hand_bone_.clear();
    landmarks_.clear(), hands3d_.clear(), rows3d_.clear();
    fx_pics3d_.clear(), fx_style_pack_.clear(), thunder_heard_.clear();
    pic_box_.clear();
    motion_clock_ = {};
    terrain_started_ = initial_fog_ready_ = false;
    map_frame_ = {};
    map_art_.clear();
    scenery_next_ = 0;
    shop_next_ = shop_warmed_ = 0;
    preload_started_ = false;
    first_paint_ = false;
    r3d_ground_ = false, ground_retry_at_ = 0, terrain_dirty_ = true, light_sent_ = {-2, -2}, cells3d_.clear(), walls3d_.clear(), u3d_.clear();  // [U-667] this map's pack, ground, models
    skin3d_.clear();
    sent_companion_ = -1;
    my_emotes_ = load_own_emotes();  // [U-414]
    map_raw_.assign(std::size_t(kGridSize) * kGridSize, 0xffffffffu);  // [U-420] the minimap of THIS map (and its pack's colours): painted again
    fog_from_px_.clear(), fog_shown_px_.clear(), fog_changed_.clear(), fog_fade_from_ = -1;  // [U-703] the fog starts over too (the last match's showed)
    // [U-389] nothing of the last match may leak into the next one
    companion_last_x_.clear(), companion_last_y_.clear(), companion_face_.clear();
    cc_max_.clear(), cc_last_.clear(), pings_seen_.clear(), fx_marks_.clear();
    drawing_slot_ = -1, draw_path_.clear(), src_x_ = src_y_ = -1;
    show_recap_ = show_events_ = false;
}

Rgba team_colour_for(int team, bool colourblind) {
    if (team == 2) return hex(0x9a5ad0);
    // [U-695] the teams after the second (Team3 … Team8: a mode with more teams): gold, sky, rose, teal, white, orange
    static constexpr std::uint32_t kMore[] = {0xe0c040, 0x40b0f0, 0xe060a0, 0x30c0b0, 0xe8e8e8, 0xf08030};
    if (team > 2) return hex(kMore[std::size_t(std::min(team, 8) - 3)]);
    if (colourblind) return team == 0 ? hex(0xe08a1a) : hex(0x2a7ad8);  // [U-99]
    if (games::active().game.editions) return team == 0 ? hex(0x55bdf2) : hex(0xe086e2);
    return team == 0 ? hex(0xd8402a) : hex(0x4f9a35);
}

Rgba GameView::team_colour(int team) const { return team_colour_for(team, set_.colourblind); }

std::string team_display_name(int team) {
    if (league_combat() && (team == 0 || team == 1)) return trf("Team {}", team + 1);
    return team == 0 ? tr("Fire Nation") : team == 1 ? tr("Earth Nation") : trf("Team {}", team);
}

const SkillDef* GameView::skill_of(const NetClient& net, int slot) const {
    const auto it = net.roster.find(net.my_unit);
    if (it == net.roster.end()) return nullptr;
    const RosterEntry& e = it->second;
    const ChampionDef& d = champions()[std::size_t(std::clamp<int>(e.champ, 0, int(champions().size()) - 1))];
    if (slot >= 0 && slot < kSkillSlots && net.cur.me.lent[slot] > 0)  // [U-614] a borrowed or stolen skill on this key ([fin-sections] a scepter's,
        if (const SkillDef* s = skill_by_ref(net.cur.me.lent[slot] - 1)) {  // [fin-kits] my evolved one)
            // [final-net2] my evolved skill: with my aspects on it, as the server has it (the HUD showed it without them)
            if (slot >= int(Slot::Q) && slot <= int(Slot::R) && s == &d.evolved[std::size_t(slot - int(Slot::Q))])
                if (const SkillDef* a = aspect_skill(e.champ, slot, e.loadout.aspects, true, talents_on(net) ? talent_bits(std::to_array(net.cur.me.talents)) : 0)) return a;
            return s;
        }
    // [U-296] awakened at the planetary alignment: Q W E R are the new bender's set
    if (slot >= 1 && slot <= 4)
        for (const LocalAnnounce& la : net.announces)
            if (la.a.kind == std::uint8_t(AnnounceKind::Awakened) && la.a.a == net.my_unit)
                if (const SkillDef* s = awakened_skill(d, Element(std::min<std::uint32_t>(la.a.b, 4)), slot)) return s;
    if (slot >= int(Slot::Q) && slot <= int(Slot::R) && d.form[std::size_t(slot - int(Slot::Q))].kind != SkillKind::None)  // [U-614] in the second form
        for (const net::NetUnit& u : net.cur.units)
            if (u.id == net.my_unit && (u.anim_flags & 1)) return &d.form[std::size_t(slot - int(Slot::Q))];
    // [U-680] [fin-aspects] changed by my aspects ([U-732] and my talents, as the server has it)
    if (const SkillDef* a = aspect_skill(e.champ, slot, e.loadout.aspects, false, talents_on(net) ? talent_bits(std::to_array(net.cur.me.talents)) : 0)) return a;
    switch (Slot(slot)) {
        case Slot::P: return &d.p;
        case Slot::Q: return e.q >= 0 && e.q < int(q_options().size()) ? &q_options()[std::size_t(e.q)] : nullptr;
        case Slot::W: return &d.w;
        case Slot::E: return &d.e;
        case Slot::R: return &d.r;
        case Slot::T: return &d.t;
        case Slot::Y: return &d.y;  // [U-289]
        case Slot::F: return e.f >= 0 ? &specials()[std::size_t(e.f)] : nullptr;
        case Slot::G: return e.g >= 0 ? &specials()[std::size_t(e.g)] : nullptr;
        default: return nullptr;
    }
}

// [U-303] the unit whose body is NEAREST to the cursor (inside it = distance below 0), within an 18-unit grace.
// enemies_only really skips my team now (it compared with a team number that never exists before).
// [U-627] Order: a click INSIDE a hitbox; else a click on a unit's PICTURE (the box it was really drawn in, any camera; the one
// standing in front wins); else the nearest hitbox within the grace. Right clicks, A / D and targeted skills all ask here.
const GameView::DrawUnit* GameView::unit_at(float wx, float wy, bool enemies_only, bool champions_only) const {
    if (set_.pick_by_picture) {  // [U-667][U-627] the ray through the cursor (or the cross) meets the bodies as drawn — the nearest wins
        const r3d::Ray ray = cam3_.ray(pick_sx_, pick_sy_);
        const DrawUnit* hit = nullptr;
        float nearest = 1e30f;
        for (const DrawUnit& d : draw_) {
            if (!innate_controls::pickable(d.u) || (enemies_only && d.u.team == my_team_) || (champions_only && d.u.kind != std::uint8_t(UnitKind::Champion))) continue;
            const auto it = u3d_.find(d.u.id);
            if (it == u3d_.end() || it->second.drawn != frame3d_) continue;
            if (const float t = r3d::ray_capsule(ray, it->second.foot, it->second.top, it->second.radius); t >= 0 && t < nearest) nearest = t, hit = &d;
        }
        if (hit) return hit;
    }
    const DrawUnit* best = nullptr;
    float best_d = 18.f;
    // [U-569] a click on what is SEEN counts: in the tilted view a unit stands up from its feet, so the click on its body (above the ground
    // point) picks it too. Small units (minions) were missed when the click was on their picture and not on their feet.
    const float msx = view_.sx(wx), msy = view_.sy(wy);
    float front = -1e9f;
    const DrawUnit* best_seen = nullptr;
    for (const DrawUnit& d : draw_) {
        if (!innate_controls::pickable(d.u) || (enemies_only && d.u.team == my_team_)) continue;
        if (champions_only && d.u.kind != std::uint8_t(UnitKind::Champion)) continue;  // [U-162]
        const Shape s = place_body(body_by_index(d.u.body), std::int32_t(d.x), std::int32_t(d.y), {d.u.fx, d.u.fy}, d.u.walk, d.u.size_pct);
        for (int i = 0; i < s.n; ++i) {
            const float dist = std::hypot(wx - float(s.c[i].x), wy - float(s.c[i].y)) - float(s.c[i].r);
            if (dist < best_d) best_d = dist, best = &d;
        }
        if (set_.pick_by_picture)  // [U-616] the picture counts as well (Options; on by default)
            if (const auto it = pic_box_.find(d.u.id); it != pic_box_.end()) {
                const SDL_FRect& b = it->second;
                const float feet = b.y + b.h;  // (lower on the screen = nearer the camera = drawn over the others)
                if (msx >= b.x && msx <= b.x + b.w && msy >= b.y && msy <= feet && feet > front) front = feet, best_seen = &d;
            }
    }
    if (best && best_d < 0) return best;
    return best_seen ? best_seen : best;
}

void GameView::rebuild_textures(NetClient& net, std::int64_t now_ms, bool force) {
    // vision of my team, computed locally from allied units (same code as the server) [X-10]
    const SkyState sky = map_sky(net.start_ms + now_ms);
    const int ambient = vision_range_pct(sky);
    const bool comet = unlimited_fuel(sky);  // the comet window
    auto night_tint = [&](std::uint8_t a) -> Rgba {
        if (comet) return {50, 6, 4, a};                                   // reddish
        const int m = sky.moon_light_pct;                                  // 0 new … 100 full
        return {std::uint8_t(4 + m / 4), std::uint8_t(8 + m / 4), std::uint8_t(30 + m / 5), a};  // whiter with the moon
    };
    // [U-790] The local light layer only depends on the grid and the sources.
    if (force || net.grid_dirty || !std::ranges::equal(fog_lights_, net.cur.lights, [](const auto& a, const auto& b) {
            return a.x == b.x && a.y == b.y && a.radius == b.radius && a.strength == b.strength;
        })) {
        light_.clear();
        fog_lights_ = net.cur.lights;
        for (const auto& l : fog_lights_) light_.add(LightSource{l.x, l.y, l.radius, l.strength}, net.grid);
    }
    std::vector<Viewer> vs;
    const MapRules rules = cur_rules();  // [U-578]
    for (const auto& u : net.cur.units)
        if (u.alive && u.team == net.my_team) {
            Viewer v{u.x, u.y, std::max<std::int32_t>(64, u.sight * rules.vision_pct / 100)};
            const UnitKind k = UnitKind(u.kind);
            if (k != UnitKind::Turret && k != UnitKind::Inhibitor && k != UnitKind::Nexus) {  // [U-150] eyes
                const std::int32_t eo = eye_offset(u.body == 4, u.size_pct);  // [U-152] see from the head
                v.x += u.fx * eo / kOne;
                v.y += u.fy * eo / kOne;
                v.fx = u.fx;
                v.fy = u.fy;
                v.fov_cos = fov_cos_of_shape(int(rules.vision_shape));  // [U-578]
                v.near = kBodySense;
                v.flying = (status_mask(u) >> int(StatusKind::Flying)) & 1;  // [U-696]
            }
            vs.push_back(v);
        }
    std::vector<Cloud> cl;
    for (const auto& c : net.cur.clouds) cl.push_back({c.x, c.y, c.radius, 0, CloudKind(c.kind)});
    cloud_mask(cl, cloud_cells_);
    const auto& visibility = vis_.compute(net.grid, vs, light_, ambient, cloud_cells_, rules.elevation.system, force || net.grid_dirty);
    // terrain: what I see now, what I saw before elsewhere [X-92]
    bool changed = force || net.grid_dirty;
    const auto full_light = comet ? pack({90, 10, 0, 40}) : 0u;
    const auto moonlight = pack(night_tint(std::uint8_t((100 - ambient) * 135 / 100)));
    paint_fog(fog_px_, visibility, pack({8, 10, 22, 165}), [&](int x, int y) {
        if (net.seen.at(x, y) != net.grid.at(x, y)) {
            net.seen.at(x, y) = net.grid.at(x, y);
            changed = true;
        }
        // [U-237] The comet makes the night reddish, the moon gives a whiter light.
        const int local = light_.at(x, y);
        if (local >= 100 || ambient >= 100) return full_light;
        if (local > ambient) return pack({60, 30, 0, std::uint8_t((100 - local) * 120 / 100)});
        return moonlight;
    });
    net.grid_dirty = false;
    terrain_dirty_ = terrain_dirty_ || changed;  // [U-667] the 3D ground follows what my team has seen
    if (changed) {  // [U-257][U-669] the minimap: repaint only the cells that changed; upload only that rectangle
        int x0 = kGridSize, y0 = kGridSize, x1 = -1, y1 = -1;
        for (int y = 0; y < kGridSize; ++y)
            for (int x = 0; x < kGridSize; ++x) {
                const Cell c = net.seen.at(x, y);
                std::uint32_t& old = map_raw_[std::size_t(y) * kGridSize + std::size_t(x)];
                if (old == c.raw()) continue;
                old = c.raw();
                paint_cell(x, y, c);
                x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
            }
        if (x1 >= 0) {
            const SDL_Rect rr{x0, y0, x1 - x0 + 1, y1 - y0 + 1};
            SDL_UpdateTexture(map_tex_, &rr, map_px_.data() + std::size_t(rr.y) * kGridSize + std::size_t(rr.x), kGridSize * 4);
        }
    }
    // [U-204] smooth fog edges: a 3 × 3 blur of the alpha (off in the developer view)
    if (set_.smooth_fog && !set_.dev_mode) smooth_fog_alpha(fog_px_);
    // [U-290] the fog shown now becomes the start of the fade; the new one is its end (mixed per frame in draw_world)
    const bool first = fog_from_px_.size() != fog_px_.size();
    if (first) fog_shown_px_ = fog_from_px_ = fog_px_;
    // [U-592] what will fade: the differing pixels and their rectangle (the first time: the whole picture, once)
    fog_changed_.clear();
    int x0 = first ? 0 : kGridSize, y0 = first ? 0 : kGridSize, x1 = first ? kGridSize - 1 : -1, y1 = x1;
    for (std::uint32_t i = 0; i < std::uint32_t(fog_px_.size()); ++i)
        if (fog_shown_px_[i] != fog_px_[i]) {
            fog_from_px_[i] = fog_shown_px_[i];  // only the changing pixels need a fade origin
            fog_changed_.push_back(i);
            const int x = int(i % kGridSize), y = int(i / kGridSize);
            x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
        }
    fog_rect_ = x1 >= x0 ? SDL_Rect{x0, y0, x1 - x0 + 1, y1 - y0 + 1} : SDL_Rect{0, 0, 0, 0};
    // [U-703] the whole picture goes up at once the first time (and when forced): the fade uploads only the changed rectangle, and the first
    // rebuild (behind the loading bar) came before any fade ran — the minimap's texture kept nothing (or the last match) outside the
    // rectangles that changed later: fog only in a square around the units
    if (first || force) SDL_UpdateTexture(fog_tex_, nullptr, fog_shown_px_.data(), kGridSize * 4);
}

// ------------------------------------------------------------------ input
int GameView::auto_shot() {  // [final-look]
    if (auto_frame_ < 0) return -1;
    return auto_frame_ >= 4 ? (auto_frame_ = -1) : auto_frame_++;
}

void GameView::run_test_casts(NetClient& net, double now_s) {  // [U-639] see test_casts_
    const DrawUnit* me = me_unit();
    if (!me) return;
    const double t = now_s - test_t0_;
    if (t >= 1 && !test_ready_) {
        test_ready_ = true;
        for (int l = 0; l < 17; ++l) net.send_cmd({.kind = CmdKind::CheatLevel});
        for (int round = 0; round < 6; ++round)
            for (int sl = int(Slot::Q); sl <= int(Slot::Y); ++sl)
                if (const auto* d = skill_of(net, sl); d && skill_rankable(*d) && net.cur.me.rank[sl] + round < skill_max_rank(*d, 18))
                    net.send_cmd({.kind = CmdKind::LevelUp, .slot = std::uint8_t(sl)});
        net.send_cmd({.kind = CmdKind::CheatNoCooldowns});
    }
    for (TestCast& c : test_casts_)
        if (!c.sent && test_ready_ && t >= c.at) {
            c.sent = true;
            net.send_cmd({.kind = CmdKind::Cast, .slot = std::uint8_t(c.slot), .item = cast_flags(c.slot), .x = std::int32_t(me->x + c.dx), .y = std::int32_t(me->y + c.dy)});
        }
}

void GameView::cast_at_cursor(NetClient& net, int slot) {
    const float wx = view_.wx(ui_ ? ui_->mx : 0), wy = view_.wy(ui_ ? ui_->my : 0);
    Cmd c{.kind = CmdKind::Cast, .slot = std::uint8_t(slot), .item = cast_flags(slot), .x = std::int32_t(wx), .y = std::int32_t(wy), .sx = src_x_, .sy = src_y_};
    src_x_ = src_y_ = -1;
    const SkillDef* d = skill_of(net, slot);
    if (slot == int(Slot::P) && d && (innate_action(d->innate) || d->disguise_ms)) {
        if (d->innate == Innate::TimeBank || d->disguise_ms)
            if (const auto* ally = unit_at(wx, wy, false, true); ally && ally->u.team == net.my_team)
                c.target = ally->u.id;
        c.item = 0;
        return net.send_cmd(c);
    }
    if (d && d->targeted) {
        // [cmp-lol] [U-688] the side it may be cast on (SkillDef target_side, as the server checks it): allies where it makes sense, either
        // side in the League section, only me (it used to take enemies only, so no player could cast one on an ally)
        const int side = target_side_of(*d);
        const bool ally_ok = side == 1 || side == 3 || (side == 2 && allows(Mech::AllyTargets));
        const DrawUnit* t = side == 3 ? me_unit() : unit_at(wx, wy, !ally_ok, champs_only());  // X held: champions only [U-162]
        if (t && t->u.team == net.my_team && ally_ok) {
            c.target = t->u.id;
            return net.send_cmd(c);
        }
        if (side == 1 || side == 3) return hint(side == 1 ? "click on an ally" : "click on yourself");
        if (!t || t->u.team == net.my_team) {
            // [U-431] no visible enemy: a fresh sense wave (seismic / heat / sound) under the cursor = a sensed enemy;
            // the server checks if this skill may target sensed enemies
            bool wave = false;
            for (const LocalWave& lw : net.waves)
                if (last_frame_ - lw.born < 1.0 && (float(lw.w.x) - wx) * (float(lw.w.x) - wx) + (float(lw.w.y) - wy) * (float(lw.w.y) - wy) <= 110.f * 110.f)
                    wave = true;
            if (!wave) return hint("click on a visible (or sensed) enemy");
            c.target = 0;  // the server picks the sensed enemy nearest the click
            net.send_cmd(c);
            return;
        }
        c.target = t->u.id;
    }
    net.send_cmd(c);
}

// [U-340] is there water to bend at this point? (river / sea / glacier, an ice wall, a puddle / ice patch, [U-638] rain)
bool GameView::source_at(const NetClient& net, float wx, float wy, const SkillDef* d) const {
    const int cx = int(wx) / kCellUnits, cy = int(wy) / kCellUnits;
    if (d && d->kind == SkillKind::StonePush) {  // [U-406] a lifted stone (a boulder) near the cursor
        for (const auto& f : net.cur.fx)
            if (f.kind == std::uint8_t(FxKind::Boulder) && (float(f.x) - wx) * (float(f.x) - wx) + (float(f.y) - wy) * (float(f.y) - wy) <= 100.f * 100.f)
                return true;
        return false;
    }
    if (d && d->sub == SubElement::Earth) {  // [U-378] earth: a rock (any stone wall); [U-513] mud, shallow water
        if (wx >= 0 && wy >= 0 && Grid::in_bounds(cx, cy) &&
            (net.seen.at(cx, cy).wall() == Wall::Stone || net.seen.at(cx, cy).surface() == Surface::Water || net.seen.at(cx, cy).surface() == Surface::Mud))  // ([U-638] the map's mud too, as the server takes it)
            return true;
        for (const auto& c : net.cur.clouds)
            if (c.kind == std::uint8_t(CloudKind::Mud) && (c.x - wx) * (c.x - wx) + (c.y - wy) * (c.y - wy) <= float(c.radius) * float(c.radius)) return true;
        return false;
    }
    if (wx >= 0 && wy >= 0 && Grid::in_bounds(cx, cy)) {
        const Cell c = net.seen.at(cx, cy);
        const Surface s = c.surface();
        if (c.wall() == Wall::Ice || s == Surface::Water || s == Surface::DeepWater || s == Surface::Glacier) return true;
    }
    for (const auto& c : net.cur.clouds)
        if ((c.kind == std::uint8_t(CloudKind::Puddle) || c.kind == std::uint8_t(CloudKind::IcePatch) || c.kind == std::uint8_t(CloudKind::Mud)) &&
            (c.x - wx) * (c.x - wx) + (c.y - wy) * (c.y - wy) <= float(c.radius) * float(c.radius))
            return true;
    return wx >= 0 && wy >= 0 && in_rain(std::int32_t(wx), std::int32_t(wy));  // [U-638] rain: any point of a stormy place
}

// [U-402] steering (control 1): while the key of a steerable skill is held, the cursor goes to the server ~20× a
// second. Drawing (control 2): the mouse path is recorded while the key is held and sent on release, then cast.
void GameView::update_controls(NetClient& net, double now_s) {
    if (!ui_) return;
    const bool* ks = SDL_GetKeyboardState(nullptr);
    const float wx = view_.wx(ui_->mx), wy = view_.wy(ui_->my);
    auto held = [&](int slot) { return slot >= 1 && slot <= 8 && (ks[set_.keys[std::size_t(Action(slot - 1))]] || pad_held_ == slot || touch_held_ == slot) && !wants_text(); };  // ([U-745] typing: no key is held; [U-771] or its pad button / finger)
    if (drawing_slot_ >= 0) {
        if (held(drawing_slot_)) {
            const auto [lx, ly] = draw_path_.back();
            if ((wx - lx) * (wx - lx) + (wy - ly) * (wy - ly) >= 24.f * 24.f && draw_path_.size() < 40) draw_path_.push_back({wx, wy});
        } else {  // released: send the path, then cast at its end
            for (std::size_t i = 0; i < draw_path_.size(); ++i)
                net.send_cmd({.kind = CmdKind::DrawPoint, .slot = std::uint8_t(drawing_slot_), .item = std::int16_t(i == 0 ? 1 : 0),
                              .x = std::int32_t(draw_path_[i].first), .y = std::int32_t(draw_path_[i].second)});
            net.send_cmd({.kind = CmdKind::Cast, .slot = std::uint8_t(drawing_slot_), .item = cast_flags(drawing_slot_), .x = std::int32_t(draw_path_.back().first),
                          .y = std::int32_t(draw_path_.back().second)});
            drawing_slot_ = -1;
            draw_path_.clear();
        }
    }
    if (now_s - steer_sent_ < 0.05) return;
    const auto mine = net.roster.find(net.my_unit);
    const ChampionDef* cd = mine != net.roster.end() && mine->second.champ >= 0 ? &champions()[std::size_t(mine->second.champ)] : nullptr;
    for (int sl = 1; sl <= 8; ++sl) {
        const SkillDef* d = skill_of(net, sl);
        // [U-579] a combination with this key may be steered too (the server knows which one is out)
        const bool combo_steers = cd && std::ranges::any_of(cd->combos, [&](const ChampionDef::Combo& k) {
            return k.skill.control == 1 && std::ranges::find(k.keys, std::uint8_t(sl)) != k.keys.end();
        });
        if (((d && (d->control == 1 || d->charge_up_ms > 0)) || combo_steers) && held(sl)) {  // ([U-614] a charge-up skill: held = charging)
            net.send_cmd({.kind = CmdKind::Steer, .slot = std::uint8_t(sl), .x = std::int32_t(wx), .y = std::int32_t(wy)});
            steer_sent_ = now_s;
            break;
        }
    }
}

// [U-646] the minimap's place: bottom right over the panel; in a small window (640 x 360) smaller, left of the portrait column
GameView::MiniRect GameView::mini_rect() const {
    // Wide or tall arenas get a rectangular panel. The playable region
    // remains uniformly scaled, with the original bottom and right anchors.
    const bool small = view_.sh < 480;
    const float limit = small ? std::clamp(view_.sh - 236, 96.f, 200.f) : 200.f;
    float w = limit, h = limit;
    if (map_frame_.custom()) {
        const float cap = std::min(view_.sw * .34f, limit * 1.45f);
        // The objective ribbon ends at 114. Reserve a gap on short screens.
        const float max_h = small && map_frame_.sites ? std::clamp(view_.sh - 268.f, 64.f, limit) : limit;
        const float scale = std::min(cap / float(map_frame_.width), max_h / float(map_frame_.height));
        w = float(map_frame_.width) * scale;
        h = float(map_frame_.height) * scale;
    }
    return {view_.sw - w - (small ? 52.f : 8.f), view_.sh - h - 150, w, h};
}

void GameView::hint(std::string h) {
    hint_ = tr_server(h);  // [U-508] (the server's messages too; [fin-lang] with a name before the reason too)
    hint_t_ = last_frame_;
}

// [U-517] saved for real: an own champion's file gets the changes; a built-in champion gets its own tuned copy (a file in
// custom_champions/, on from the next match). Q and the specials are shared by many champions: they stay a temporary test.
std::string GameView::key_of_slot(int slot) const {
    if (!slot) return "P";
    if (slot < 1 || slot > 8) return "?";
    if (set_.wasd && set_.movement.right_skill && slot == 1) return "M2";
    const auto k = set_.keys[std::size_t(slot - 1)];
    if (k == SDL_SCANCODE_LSHIFT || k == SDL_SCANCODE_RSHIFT) return "Shift";
    return SDL_GetScancodeName(k);
}

void GameView::save_practice_sizes() {
    const DrawUnit* mu = me_unit();
    if (!mu || mu->u.champ < 0) return;
    const ChampionDef& c = champions()[std::size_t(mu->u.champ)];
    std::string lines;
    const std::pair<int, const SkillDef*> list[] = {{int(Slot::P), &c.p}, {int(Slot::W), &c.w}, {int(Slot::E), &c.e}, {int(Slot::R), &c.r}, {int(Slot::T), &c.t}, {int(Slot::Y), &c.y}};
    static constexpr const char* kNames = "p.w.e.r.t.y.";
    int i = 0;
    for (const auto& [slot, sk] : list) {
        const int g = size_pct_[std::size_t(slot) % size_pct_.size()];
        const char letter = kNames[i++ * 2];
        if (!g) continue;
        const std::string mult = std::format("*{:.2f}", 1.0 + g / 100.0);
        if (sk->radius > 0) lines += std::format("{}.radius = {}\n", letter, mult);
        if (sk->width > 0) lines += std::format("{}.width = {}\n", letter, mult);
        if (sk->range > 0 && (sk->kind == SkillKind::Cone || sk->geo == Geo::Line || sk->geo == Geo::Arc || sk->geo == Geo::Cone)) lines += std::format("{}.range = {}\n", letter, mult);
    }
    if (model_pct_) lines += std::format("hitbox_size = {:+}\n", model_pct_);  // [U-536]
    if (lines.empty()) return hint(tr("nothing to save: Q and specials stay a test (shared skills)"));
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories("custom_champions", ec);
    std::string file;  // ([U-769] an own champion: its file)
    for (const CustomChampionFile& f : scan_custom_champions())
        if (f.name == c.name) file = f.file;
    std::string text;
    if (file.empty()) {  // a pack's champion: its own tuned copy (the name must stay short)
        const std::string name = std::string(c.name).substr(0, 18) + " Tuned";
        file = name + ".champ";
        if (champion_file_path(file).empty()) text = std::format("base = {}\nname = {}\n", c.name, name);
    }
    const std::string at = champion_file_path(file);  // [U-734] the file where it is (custom_champions/ or custom_makers/champions/)
    std::ofstream out(at.empty() ? fs::path("custom_champions") / file : fs::path(at), std::ios::app);
    out << text << "# saved from the practice tool\n" << lines;
    if (!out) return hint(tr("could not save the sizes"));
    hint(trf("saved in {} (from the next match)", at.empty() ? "custom_champions/" + file : at));
}

void GameView::cast_key(NetClient& net, int slot, bool from_click) {
    const SkillDef* d = skill_of(net, slot);
    if (!d || d->kind == SkillKind::None) return;
    if (slot == int(Slot::P) && (innate_action(d->innate) || d->disguise_ms)) {
        src_x_ = src_y_ = -1;
        attack_move_ = 0;
        pending_ = -1;
        if (from_click && d->innate != Innate::Arsenal) pending_ = slot;
        else cast_at_cursor(net, slot);
        return;
    }
    size_slot_ = slot;  // [U-517]
    if (pending_ == slot && src_x_ >= 0 && (set_.quick(slot) || force_quick_)) {  // [U-450] quick cast: 2nd press = throw at the cursor
        cast_at_cursor(net, slot);
        pending_ = -1;
        return;
    }
    src_x_ = src_y_ = -1;
    if (d->kind == SkillKind::Passive && (slot < int(Slot::Q) || slot > int(Slot::Y) || !skill_rankable(*d) || net.cur.me.rank[slot]))
        return hint(trf("{} is a passive (always on)", tr(d->name)));
    const auto& me = net.cur.me;
    if (net.have_snapshot && me.rank[slot] == 0) {
        if (!me.skill_points) return hint(tr("no skill points (one per level)"));
        if (slot < int(Slot::Q) || slot > int(Slot::G)) return;
        const auto action = std::size_t(slot - 1);
        if (pad_active_) {
            const auto button = set_.pad[action];
            // An explicitly mapped LB chord wins over the shortcut in pad_input.cpp.
            const auto learn = std::uint8_t(button | kPadWithLB);
            if (button != kPadNone && !std::ranges::contains(set_.pad, learn))
                return hint(trf("Press {} to learn {}.", pad_chord_label(learn), tr(d->name)));
        } else if (touch_on()) {
            return hint(trf("Tap the + above {} to learn it.", tr(d->name)));
        } else if (set_.keys[action] != SDL_SCANCODE_UNKNOWN) {
            return hint(trf("{} not learned: Ctrl+{} or the + button ({} skill points)", tr(d->name), SDL_GetScancodeName(set_.keys[action]), me.skill_points));
        }
        return hint(trf("Select the + above {} to learn it.", tr(d->name)));
    }
    if (net.have_snapshot && me.respawn_ms > 0) return hint("you are dead");
    if (net.have_snapshot && me.stolen_ms > 0 && (me.stolen_slot & 0x7f) == slot)  // ([avl-b2] [U-719] E2 bit 128: its bending was taken)
        return hint(me.stolen_slot & 0x80 ? "its bending was taken: an ally Avatar's energybending gives it back" : "the Face Stealer took this skill");
    const bool returning = d->snapback_ms && me.recast_left_ms[slot] > 0;
    const bool recast = (returning && me.cd_left_ms[slot] <= d->snapback_queue_ms) || (d->casts > 1 && me.recast[slot] > 0);
    if (net.have_snapshot && me.cd_left_ms[slot] > 0 && !recast && !me.no_cd)
        return hint(trf("{} on cooldown ({:.1f} s)", tr(d->name), me.cd_left_ms[slot] / 1000.0));
    if (net.have_snapshot && me.s_cost[slot] > 0 && me.res < me.s_cost[slot] * 100 && !(me.res_max > 0 && me.res == me.res_max))
        return hint(trf("not enough resource for {}", tr(d->name)));
    if (sky_enabled() && d->full_moon_only && !bloodbending_allowed(map_sky(net.start_ms + net.cur.now_ms)))
        return hint("bloodbending only works at full moon");
    const bool self = returning || (d->kind == SkillKind::Shield && !d->ally) || (d->kind == SkillKind::Haste && !d->decoy_arm_ms) || d->kind == SkillKind::Flight || d->kind == SkillKind::Transform ||
                      d->kind == SkillKind::SelfFreeze || d->kind == SkillKind::WindSense ||
                      (d->kind == SkillKind::Burst && d->range == 0) || (d->kind == SkillKind::Heal && d->range == 0);
    const bool quick = (set_.quick(slot) || force_quick_) && !from_click;
    if (d->control == 2 && !from_click && ui_) {  // [U-402] hold the key and move the mouse: the wall follows the path
        drawing_slot_ = slot;
        draw_path_ = {{view_.wx(ui_->mx), view_.wy(ui_->my)}};
        pending_ = -1;
        return hint(trf("{}: hold the key and draw with the mouse, release to raise", tr(d->name)));
    }
    if (source_first(*d) && quick && ui_ && source_at(net, view_.wx(ui_->mx), view_.wy(ui_->my), d)) {
        src_x_ = std::int32_t(view_.wx(ui_->mx)), src_y_ = std::int32_t(view_.wy(ui_->my));  // [U-340] quick cast on water: source picked
        pending_ = slot;
        hint(trf("{}: source picked, now click where it goes", tr(d->name)));
    } else if (self || quick) {  // [U-163] quick cast per ability / all
        cast_at_cursor(net, slot);
        pending_ = -1;
    } else {
        pending_ = slot;  // normal cast: show the exact shape, click to cast
    }
}

void GameView::handle_event(const SDL_Event& e, NetClient& net) {
    // Release even when chat or another text input acquired focus after keydown.
    if ((e.type == SDL_EVENT_KEY_UP && e.key.scancode == set_.keys[std::size_t(Action::Score)]) ||
        e.type == SDL_EVENT_WINDOW_FOCUS_LOST) show_score_ = false;
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP || e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) return pad_event(e, net);  // [U-771]
    if (e.type == SDL_EVENT_FINGER_DOWN || e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_MOTION || e.type == SDL_EVENT_FINGER_CANCELED) return touch_event(e, net);
    if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_WHEEL) pad_active_ = pad_cam_set_ = false;  // [U-771] the mouse and keys again
    if (e.type == SDL_EVENT_MOUSE_MOTION && cam_captured_) {  // [U-552] the mouse looks around
        const float k = 0.0022f * float(set_.mouse_look) / 100.f;
        cam_yaw_ += e.motion.xrel * k;
        const CamTune& t = cam_tune();  // [U-706] as far up / down as this camera's Options allow
        cam_pitch_ = std::clamp(cam_pitch_ + e.motion.yrel * k, float(t.pitch_lo) * 0.0174533f, float(t.pitch_hi) * 0.0174533f);
        return;
    }
    // [U-743] the director's own 3D camera (watching, replays, the practice tool's director): a drag with the middle button (watching:
    // the right one too) turns it round and up / down within its limits; the wheel brings it closer. It glides there (director_camera).
    if (e.type == SDL_EVENT_MOUSE_MOTION && dir_.cam >= 1 && !mouse_on_hud_ &&
        ((e.motion.state & SDL_BUTTON_MMASK) || (net.spectator && (e.motion.state & SDL_BUTTON_RMASK)))) {
        dir_.drag_x += e.motion.xrel * 0.3f, dir_.drag_y += e.motion.yrel * 0.3f;
        const int dx = int(dir_.drag_x), dy = int(dir_.drag_y);  // (whole degrees; the rest waits for the next move)
        dir_.drag_x -= float(dx), dir_.drag_y -= float(dy);
        dir_.tune.yaw = int(std::lround(std::remainder(float(dir_.tune.yaw - dx), 360.f))), dir_.tune.pitch += dy;
        clamp_cam_tune(dir_.tune, cam_bit(dir_.cam, true));
        return;
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL && dir_.cam >= 1 && !mouse_on_hud_) {
        dir_.tune.dist = int(std::lround(float(dir_.tune.dist) * (e.wheel.y > 0 ? 0.89f : 1.12f)));
        clamp_cam_tune(dir_.tune, cam_bit(dir_.cam, true));
        return;
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL && show_shop_ && mouse_on_hud_) return;  // [U-619] the shop list scrolls
    if (e.type == SDL_EVENT_MOUSE_WHEEL && cam_mode() >= 1 && !set_.dev_mode) {  // [U-552] closer or farther ([U-706] within the Options' range)
        const CamTune& t = dir_.cam >= 1 ? set_.cam_tune[1] : cam_tune();  // (the director's cameras: the turning camera's range)
        cam_zoom_ = std::clamp(cam_zoom_ * (e.wheel.y > 0 ? 1.12f : 0.89f), float(t.zoom_far) / 100.f, float(std::max(t.zoom_near, t.zoom_far)) / 100.f);
        return;
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL) {  // [U-584] the wheel sets where the zoom goes; frame() glides there (finer wheels: finer steps)
        const bool far = dir_.open || dir_.on || net.spectator;  // [U-549] the director and watching may look from far away
        const float closest = float(set_.cam_tune[0].zoom_near) / 100.f;  // [U-706] the closest zoom (Options)
        const float lo = far ? 0.05f : 1.f / float(std::clamp(set_.zoom_out_max, 2, 20)), hi = far ? std::max(3.f, closest) : closest;
        zoom_goal_ = std::clamp((zoom_goal_ > 0 ? zoom_goal_ : view_.zoom) * std::pow(1.12f, std::clamp(e.wheel.y, -3.f, 3.f)), lo, hi);
        zoom_seen_ = view_.zoom;
        return;
    }
    if (chat_open_) {
        if (e.type == SDL_EVENT_KEY_DOWN) {
            if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER) {
                // [U-182] team chat by default; "/all text" = everyone; "/w name text" = friend whisper
                if (chat_text_.starts_with("/all ")) net.send_chat(net::Chat::All, chat_text_.substr(5));
                else if (chat_text_.starts_with("/w ")) {
                    const std::string rest = chat_text_.substr(3);
                    const auto sp = rest.find(' ');
                    if (sp != std::string::npos) net.send_chat(net::Chat::Whisper, rest.substr(sp + 1), rest.substr(0, sp));
                } else if (!chat_text_.empty()) net.send_chat(net::Chat::Team, chat_text_);
                chat_text_.clear();
                chat_open_ = false;
                SDL_StopTextInput(SDL_GetKeyboardFocus());
            } else if (e.key.key == SDLK_ESCAPE) {
                chat_open_ = false;
                SDL_StopTextInput(SDL_GetKeyboardFocus());
            } else if (e.key.key == SDLK_BACKSPACE && !chat_text_.empty()) {
                chat_text_.pop_back();
            }
        } else if (e.type == SDL_EVENT_TEXT_INPUT) {
            chat_text_ += e.text.text;
        }
        return;
    }
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
        const bool ctrl = (e.key.mod & SDL_KMOD_CTRL) != 0;
        const bool shift = (e.key.mod & SDL_KMOD_SHIFT) != 0;
        const bool alt = (e.key.mod & SDL_KMOD_ALT) != 0;
        const SDL_Scancode sc = e.key.scancode;
        const auto key = [&](Action a) { return sc == set_.keys[std::size_t(a)]; };  // [U-571] every one of these keys is set in Options
        if (show_shop_ && ctrl && (sc == SDL_SCANCODE_TAB || sc == SDL_SCANCODE_L)) {  // [U-745] League: Ctrl+Tab the shop's tabs, Ctrl+L its search
            if (sc == SDL_SCANCODE_TAB) shop_.recommended_on = !shop_.recommended_on && !shop_.recommended.empty();
            else shop_.focus_search = true;
            return;
        }
        const bool tools = net.practice || net.practice_tools;
        if (net.spectator || tools) {  // [U-549] the director
            if (key(Action::Director)) return void(dir_.open = !dir_.open);
            if (key(Action::RecordVideo)) return director_record(net);
        }
        if (net.spectator) {  // [X-20] watching: whose vision, speed, pause; [U-584] camera, ±10 s, follow, panels (a watching key does nothing else)
            const bool replay = replay_total_ms > 0;
            if (key(Action::WatchVision)) return net.cycle_vision();
            if (key(Action::WatchReset)) return director_reset();
            if (key(Action::WatchFollow)) return watch_follow_next();
            if (key(Action::WatchPanels)) return watch_panels(!dir_.hud);
            if (replay && key(Action::WatchPause)) return void((replay_before_pause_ = net.replay_speed ? net.replay_speed : replay_before_pause_, net.replay_speed = net.replay_speed ? 0 : std::max(25, replay_before_pause_), net.send_spectate()));
            if (replay && key(Action::WatchSlower)) return void((net.replay_speed = std::max(25, net.replay_speed / 2), net.send_spectate()));
            if (replay && key(Action::WatchFaster)) return void((net.replay_speed = std::min(800, std::max(25, net.replay_speed) * 2), net.send_spectate()));
            if (replay && (key(Action::WatchBack) || key(Action::WatchForward)))
                return void(dir_.target_ms = std::max(0.0, double(net.cur.now_ms) + (key(Action::WatchBack) ? -10'000.0 : 10'000.0)));
        }
        // practice cheats [U-100]: Ctrl+Shift + the keys set in Options
        if (ctrl && shift && tools) {
            if (key(Action::PracticeDevView)) {  // [U-507] developer view, in the practice tool only
                set_.dev_mode = !set_.dev_mode;
                set_.save();
                hint(set_.dev_mode ? "developer view on" : "developer view off");
                return;
            }
            if (key(Action::PracticeSaveSizes)) return save_practice_sizes();  // [U-517]
            if (key(Action::PracticeResetSizes)) {  // [U-517] back to normal
                for (std::size_t i = 0; i < size_pct_.size(); ++i)
                    if (size_pct_[i]) net.send_cmd({.kind = CmdKind::PracticeSize, .slot = std::uint8_t(i), .y = 1});
                net.send_cmd({.kind = CmdKind::PracticeSize, .slot = 255, .y = 1});
                net.send_cmd({.kind = CmdKind::PracticeSize, .slot = 254, .y = 1});
                size_pct_ = {}, model_pct_ = 0;
                hint(tr("practice sizes: back to normal"));
                return;
            }
            if (key(Action::PracticeNoCooldowns)) net.send_cmd({.kind = CmdKind::CheatNoCooldowns});
            if (key(Action::PracticeGold)) net.send_cmd({.kind = CmdKind::CheatGold});
            if (key(Action::PracticeLevel)) net.send_cmd({.kind = CmdKind::CheatLevel});
            return;
        }
        // [U-517] practice tool: − / _ smaller, = / + bigger, 5 % at a time: the last skill used; with Ctrl: the model
        if (tools && (key(Action::PracticeSmaller) || key(Action::PracticeBigger) || sc == SDL_SCANCODE_KP_MINUS || sc == SDL_SCANCODE_KP_PLUS)) {
            const int step = key(Action::PracticeSmaller) || sc == SDL_SCANCODE_KP_MINUS ? -5 : 5;
            if (ctrl) {
                model_pct_ = std::clamp(model_pct_ + step, -80, 400);  // [U-536] the hitbox alone: the model keeps its size and its animations
                net.send_cmd({.kind = CmdKind::PracticeSize, .slot = 255, .x = step});
                hint(trf("hitbox size {:+} % (Ctrl+Shift+S saves, Ctrl+Shift+R resets)", model_pct_));
            } else {
                std::int16_t& g = size_pct_[std::size_t(size_slot_) % size_pct_.size()];
                g = std::int16_t(std::clamp(g + step, -80, 400));
                net.send_cmd({.kind = CmdKind::PracticeSize, .slot = std::uint8_t(size_slot_), .x = step});
                hint(trf("skill {} size {:+} % (Ctrl+Shift+S saves, Ctrl+Shift+R resets)", key_of_slot(size_slot_), int(g)));
            }
            return;
        }
        // [U-246] Ctrl+1…6 = emotes (laugh, taunt, dance, joke, wave, cheer)
        if (!net.controllers.empty() && !show_shop_) {
            if (sc == SDL_SCANCODE_F1 && !ctrl && !shift && !alt) return net.select_units({net.player_unit});
            if (sc == SDL_SCANCODE_F2 && !ctrl && !shift && !alt) return net.select_all_units();
            if (sc == SDL_SCANCODE_TAB && shift && net.selection.size() > 1) {
                auto group = net.selection;
                std::rotate(group.begin(), group.begin() + 1, group.end());
                return net.select_units(group);
            }
            if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_6 && (ctrl || alt)) {
                auto& group = groups_[std::size_t(sc - SDL_SCANCODE_1)];
                if (ctrl) group = net.selection;
                else if (!group.empty()) net.select_units(group);
                return;
            }
        }
        if (ctrl && sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_6) {
            net.send_cmd({.kind = CmdKind::Emote, .slot = std::uint8_t(sc - SDL_SCANCODE_1)});
            return;
        }
        // [U-231] F1…F12 = camera on my teammates in order
        // (a key bound to an action in the options wins over this)
        if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12 && std::ranges::find(set_.keys, sc) == set_.keys.end()) {
            const int want = int(sc - SDL_SCANCODE_F1);
            int n = 0;
            for (const auto& s2 : net.cur.scores) {
                const auto r = net.roster.find(s2.id);
                if (r == net.roster.end() || r->second.team != net.my_team || s2.id == net.my_unit) continue;
                if (n++ != want) continue;
                for (const DrawUnit& d : draw_)
                    if (d.u.id == s2.id) center_on(d.x, d.y);
            }
            return;
        }
        // [U-165] key bindings; a key matches by position (scancode) or, for letters, by what the layout
        // says it is — works with any layout / input method
        if (set_.wasd && !net.spectator && std::ranges::find(set_.movement.key, sc) != set_.movement.key.end()) return;
        const SDL_Scancode by_key = set_.wasd ? sc : SDL_GetScancodeFromKey(e.key.key, nullptr);
        for (int i = 0; i < kActions; ++i) {
            const SDL_Scancode k = set_.keys[std::size_t(i)];
            if (!(k == sc || (k == by_key && k >= SDL_SCANCODE_A && k <= SDL_SCANCODE_Z))) continue;
            const Action a = Action(i);
            if (a == Action::KiteNearest && (ctrl || shift || alt || show_shop_ || show_score_ || wants_text())) return;
            if (a == Action::Stance && !ctrl) continue;       // [U-231] Ctrl+Space = stance
            if (a == Action::CenterSelf && ctrl) continue;   //          Space = camera on me
            // [U-654] the practice-tool and watching keys are handled above: here they only hid the playing keys that share
            // a key with them (, and . = replay ±10 s took skill queueing and the out-of-range switch: they never worked)
            if (a >= Action::PracticeNoCooldowns && a <= Action::WatchPanels) continue;
            if (alt && a <= Action::G) {                      // [U-243] Alt + skill = self-cast
                self_cast(net, int(a) + 1);
                return;
            }
            on_action(a, ctrl && a <= Action::G, net);
            return;
        }
        if (sc == SDL_SCANCODE_ESCAPE) {
            if (pending_ >= 0 || attack_move_) pending_ = -1, attack_move_ = 0;
            else if (show_shop_ || show_score_ || selected_) show_shop_ = show_score_ = false, selected_ = 0;
            else wants_menu = true;  // [U-207] the in-game menu (live options) — not leaving
        }
    }
    // [U-246] ping wheel: hold Ctrl, press the left button, drag towards a ping, release
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT && (SDL_GetModState() & SDL_KMOD_CTRL)) {
        ping_wheel_ = true;
        ping_x_ = e.button.x;
        ping_y_ = e.button.y;
        if (ui_) ui_->clicked = false;
        return;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT && ping_wheel_) {
        ping_wheel_ = false;
        const float dx = e.button.x - ping_x_, dy = e.button.y - ping_y_;
        PingKind k = PingKind::Generic;
        if (dx * dx + dy * dy > 30 * 30) {  // up danger, right on my way, down assist, left missing, up-left bait
            const float a = std::atan2(dy, dx);
            k = a < -2.36f ? PingKind::Missing : a < -1.96f ? PingKind::Bait : a < -0.78f ? PingKind::Danger
              : a < 0.78f ? PingKind::OnMyWay : a < 2.36f ? PingKind::AssistMe : PingKind::Missing;
        }
        net.send_cmd({.kind = CmdKind::Ping, .slot = std::uint8_t(k), .x = std::int32_t(view_.wx(ping_x_)), .y = std::int32_t(view_.wy(ping_y_))});
        return;
    }
    // [U-414] emote wheel: hold Ctrl ([U-333] the key set in Options), press the RIGHT button, drag towards an emote, release
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_RIGHT && key_held(Action::EmoteWheel)) {
        emote_wheel_ = true;
        ping_x_ = e.button.x;
        ping_y_ = e.button.y;
        if (ui_) ui_->rclicked = false;
        return;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_RIGHT && emote_wheel_) {
        emote_wheel_ = false;
        if (ui_) ui_->rclicked = false;
        const float dx = e.button.x - ping_x_, dy = e.button.y - ping_y_;
        if (dx * dx + dy * dy > 30 * 30) {  // N sectors (6 official + my own), the first one straight up, clockwise
            const int n = wheel_count();
            const float a = std::atan2(dx, -dy);  // 0 = up
            const int k = (int(std::lround(a / (6.2831853f / float(n)))) % n + n) % n;
            net.send_cmd({.kind = CmdKind::Emote, .slot = std::uint8_t(k < 6 ? k : net::kOwnEmoteSlot0 + (k - 6))});
        }
        return;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {  // [U-164] left + right together = camera on me
        const SDL_MouseButtonFlags b = SDL_GetMouseState(nullptr, nullptr);
        if (!set_.wasd && set_.both_buttons_center && (b & SDL_BUTTON_LMASK) && (b & SDL_BUTTON_RMASK)) both_down_ = true;
    }
}

// [U-243] Alt + skill key: cast on myself (my position / me as the target)
void GameView::self_cast(NetClient& net, int slot) {
    const DrawUnit* me = nullptr;
    for (const DrawUnit& d : draw_)
        if (d.u.id == net.my_unit) me = &d;
    if (!me) return;
    net.send_cmd({.kind = CmdKind::Cast, .slot = std::uint8_t(slot), .item = cast_flags(slot), .target = net.my_unit, .x = std::int32_t(me->x), .y = std::int32_t(me->y)});
}

// [U-333] the key of an action held now (the keyboard's state or the key events seen); a modifier counts on either side
bool GameView::key_held(Action a) const {
    const bool* ks = SDL_GetKeyboardState(nullptr);
    const auto down = [&](SDL_Scancode s) { return s > SDL_SCANCODE_UNKNOWN && s < SDL_SCANCODE_COUNT && (keys_down_[std::size_t(s)] || ks[s]); };
    const SDL_Scancode k = set_.keys[std::size_t(a)];
    for (const auto& [l, r] : {std::pair{SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT}, {SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL}, {SDL_SCANCODE_LALT, SDL_SCANCODE_RALT}})
        if (k == l || k == r) return down(l) || down(r);
    return down(k);
}

// [U-333] a move order from a right click: plain = a new way (the plan is gone), append = one more point at the end of the planned
// way (while I walk a plain move, its point comes first, like the server does). The plan shows at once; draw_plan takes the
// server's list once it can have answered.
void GameView::plan_click(NetClient& net, float wx, float wy, bool append, double now_s) {
    net.send_cmd({.kind = CmdKind::Move, .item = move_flags(append ? kMoveAppend : 0), .x = std::int32_t(wx), .y = std::int32_t(wy)});  // ([U-765] finish the swing)
    if (!append) pad_walking_ = touch_walking_ = false;  // [U-771] a new click replaces a held move
    if (append) {
        const DrawUnit* me = me_unit();
        if (plan_.empty() && now_s - click_t_ < 30 && me && std::hypot(me->x - click_x_, me->y - click_y_) > 40) plan_.push_back({click_x_, click_y_});
        if (plan_.size() < kMaxWaypoints) plan_.push_back({wx, wy});
    } else {
        plan_.clear();
    }
    plan_t_ = now_s;
    click_x_ = wx, click_y_ = wy, click_t_ = now_s;
}

// [sec-dota] [U-692] a Dota-like map object a right click uses (an Eye of Wan Shi Tong, a Watchtower Camp, a Spirit Lotus Pond)
bool GameView::dota_object(const net::NetUnit& u) {
    if (u.kind != std::uint8_t(UnitKind::Minion) || u.name_id >= std::size(net::kMobNames)) return false;
    const std::string_view n = net::kMobNames[u.name_id];
    return n == "Eye of Wan Shi Tong" || n == "Watchtower Camp" || n == "Spirit Lotus Pond";
}

bool GameView::champs_only() const {  // [U-162] X held (or switched on)
    if (set_.champs_only_toggle) return champs_toggle_on_;
    const bool* ks = SDL_GetKeyboardState(nullptr);
    return ks[set_.keys[std::size_t(Action::ChampsOnly)]];
}

bool GameView::portal_action_available() const {
    const auto& map = cur_map();
    return map.portal.first >= 0 || (allows(Mech::SmiteTeleporters) && !map.teleporters.empty());
}

void GameView::on_action(Action a, bool ctrl, NetClient& net) {
    if (spell_swap_slot_>=0) {
        const auto slot=std::uint8_t(spell_swap_slot_);
        spell_swap_slot_=-1;
        if (a>=Action::Item1 && a<=Action::Item9) {
            net.send_cmd({.kind=CmdKind::Cast,.slot=slot,.item=std::int16_t(inspiration::swap_order+1+int(a)-int(Action::Item1))});
            return;
        }
    }
    if (ctrl && (a==Action::F || a==Action::G)) {
        const auto mine=net.roster.find(net.my_unit);
        if (mine!=net.roster.end() && rune_page::has(mine->second.loadout.league,8360)) {
            spell_swap_slot_=int(a)+1;
            hint(tr("Spellbook · 1 Flash  2 Ignite  3 Heal  4 Exhaust  5 Barrier  6 Cleanse  7 Ghost  8 Teleport  9 Smite"));
            return;
        }
    }
    const float wx = view_.wx(ui_ ? ui_->mx : 0), wy = view_.wy(ui_ ? ui_->my : 0);
    if (a <= Action::G) {
        const int sl = int(a) + 1;  // Q = slot 1
        if (ctrl) {
            // [U-301] only this skill: blocked → a notice, never another skill instead
            const SkillDef* sd = skill_of(net, sl);
            const DrawUnit* mine = me_unit();
            // [U-452] nothing to level here → Ctrl + skill = a QUICK cast of it (a hold shortcut, whatever the setting)
            if (!sd || sd->kind == SkillKind::None) return;
            const bool can_level = sl < int(Slot::F) && net.have_snapshot && net.cur.me.skill_points > 0 && skill_rankable(*sd) && mine &&
                                   net.cur.me.rank[sl] < skill_max_rank(*sd, mine->u.level);
            if (can_level) net.send_cmd({.kind = CmdKind::LevelUp, .slot = std::uint8_t(sl)});
            else if (sd && net.cur.me.rank[sl] > 0) force_quick_ = true, cast_key(net, sl), force_quick_ = false;
            else if (net.have_snapshot && net.cur.me.skill_points <= 0) hint(tr("no skill points (one per level)"));
            else hint(std::format("{}: {}", sd ? tr(sd->name) : std::string("?"), tr("cannot level up now — pick another skill")));
        } else {
            cast_key(net, sl);
        }
        return;
    }
    if (a >= Action::Item1 && a <= Action::Item9) {  // keys 1…9 = slots 0…8 (the boots slot has no key) [U-322]
        const std::uint8_t slot = std::uint8_t(int(a) - int(Action::Item1));
        if (innate_controls::virtual_trinket(net.cur.me, slot)) {
            if (!(SDL_GetModState() & SDL_KMOD_ALT)) cast_key(net, int(Slot::P));
            return;  // A virtual slot has nothing to drop.
        }
        if (!held_item_visible(net.cur.me.items[slot])) return;
        if (SDL_GetModState() & SDL_KMOD_ALT) {  // [U-657] Alt + item key: drop it at the cursor (Dota-like)
            // [U-692] Explicit ally target for a handoff. Empty ground still drops the whole stack.
            const auto item = net.cur.me.items[slot];
            const DrawUnit* a = item >= 0 && dota_shareable(kItems[std::size_t(item)]) ? unit_at(wx, wy, false, true) : nullptr;
            const auto ally = a && a->u.team == net.my_team && a->u.id != net.my_unit ? a->u.id : 0u;
            net.send_cmd({.kind = CmdKind::DropItem, .slot = slot, .target = ally, .x = std::int32_t(wx), .y = std::int32_t(wy)});
            return;
        }
        const auto& d = kItems[std::size_t(net.cur.me.items[slot])];
        const bool ally = gear::links_ally(d);
        const bool champion = ally || gear::nemesis(d) || (d.active == ItemActive::Use && d.use_enemy_range > 0);
        const DrawUnit* t = unit_at(wx, wy, !ally, champion);
        if (ally && (!t || t->u.team != net.my_team || t->u.id == net.my_unit))
            return hint(tr("Target another allied champion."));
        if (champion && !t) return hint(tr("Target an enemy champion."));
        // Walk towards the selected unit, even if the click hit its silhouette.
        net.send_cmd({.kind = CmdKind::UseItem, .slot = slot, .item = cast_flags(-1), .target = t ? t->u.id : 0u,
                      .x = champion ? t->u.x : std::int32_t(wx), .y = champion ? t->u.y : std::int32_t(wy)});
        return;
    }
    switch (a) {
        case Action::QuickCastAll:  // [U-447]
            set_.quick_cast_all = !set_.quick_cast_all;
            set_.save();
            hint(set_.quick_cast_all ? tr("quick cast: ALL skills") : tr("quick cast: per skill (Options)"));
            return;
        case Action::CastQueue:  // [U-580]
            set_.cast_queue = !set_.cast_queue;
            set_.save();
            hint(set_.cast_queue ? tr("skill queueing: ON") : tr("skill queueing: OFF"));
            return;
        case Action::CastRangeMode: {  // [U-581]
            set_.cast_walk_in = !set_.cast_walk_in;
            set_.save();
            // [U-654] keys with their own setting (Options, Quick cast) keep it
            const int own = int(std::ranges::count_if(set_.cast_range, [](int m) { return m != 0; })) + (set_.cast_range_items != 0);
            hint((set_.cast_walk_in ? tr("out of range: walk into range first") : tr("out of range: cast at the farthest point")) +
                 (own ? " " + trf("({} keys keep their own setting: Options, Quick cast)", own) : std::string()));
            return;
        }
        case Action::Stop: net.send_cmd({.kind = CmdKind::Stop}); pending_ = -1; break;  // [U-265] the cast goes on
        case Action::CancelCast: net.send_cmd({.kind = CmdKind::CancelCast}); pending_ = -1; break;  // [U-265] Z
        case Action::Stance: {
            const auto* passive = skill_of(net, int(Slot::P));
            if (passive && (innate_action(passive->innate) || passive->disguise_ms)) cast_key(net, int(Slot::P), false);
            else net.send_cmd({.kind = CmdKind::Stance});
            break;
        }
        case Action::Recall: net.send_cmd({.kind = CmdKind::Recall}); break;  // [U-491] calls the companion; again = cancels
        case Action::Portal:  // [X-54] ([U-690] (sec-smite) the cursor: which lane a base teleporter goes to)
            if (!portal_action_available()) {
                hint("this map has no spirit portals");
                break;
            }
            net.send_cmd({.kind = CmdKind::Portal, .x = std::int32_t(view_.wx(ui_ ? ui_->mx : 0)), .y = std::int32_t(view_.wy(ui_ ? ui_->my : 0))});
            break;
        case Action::Shop: attack_move_ = 0; show_shop_ = !show_shop_; break;
        case Action::TalentTree: talents_open_ = talents_on(net) && !talents_open_; break;  // [U-732]
        case Action::CourierDeliver: net.send_cmd({.kind = CmdKind::Courier, .slot = 0}); break;  // [U-657]
        case Action::CourierHome: net.send_cmd({.kind = CmdKind::Courier, .slot = 1}); break;
        case Action::CourierBurst: net.send_cmd({.kind = CmdKind::Courier, .slot = 2}); break;
        case Action::Score: attack_move_ = 0; show_score_ = true; break;
        case Action::CamLock:
            if (set_.camera_mode >= 2) {  // [U-677] behind me / first person: the camera is always on me
                hint(tr("this camera always follows you (the classic and the turning map camera can be free)"));
                break;
            }
            cam_lock_ = !cam_lock_;
            hint(cam_lock_ ? tr("camera locked on you") : set_.camera_mode == 1 ? tr("camera free: mouse at the screen edge") : tr("camera free: mouse at the edge / arrows"));
            break;
        case Action::CenterSelf: cam_started_ = false; break;  // [U-231] Space
        case Action::ExpandStats: expand_stats_ = !expand_stats_; break;  // [U-238]
        case Action::AttackRange:  // [U-289] Ctrl + ` = always on / off (holding alone is read every frame)
            if (SDL_GetModState() & SDL_KMOD_CTRL) {
                set_.show_attack_range = !set_.show_attack_range;
                set_.save();
                hint(set_.show_attack_range ? tr("attack range: always shown") : tr("attack range: hold ` to see it"));
            }
            break;
        case Action::AttackNearest:
            if (!net.spectator && !show_shop_ && !show_score_ && !wants_text()) attack_nearest(net, 0, 0);
            break;
        case Action::TargetLock:
            if (!net.spectator && !show_shop_ && !show_score_ && !wants_text()) toggle_lock(net, 0, 0);
            break;
        case Action::KiteNearest: {
            if (net.spectator || show_shop_ || show_score_ || wants_text() || !net.have_snapshot) break;
            const auto& units = net.cur.units;
            const auto actor = std::ranges::find(units, net.my_unit, &net::NetUnit::id);
            if (actor == units.end()) break;
            if (const auto* target = kite_target(*actor, units, net.cur.me.attack_range)) {
                pending_ = -1;
                attack_move_ = 0;
                net.send_cmd({.kind = CmdKind::Attack, .target = target->id});
                click_x_ = float(target->x), click_y_ = float(target->y), click_t_ = last_frame_;
            }
            break;
        }
        case Action::AttackMoveChamp:
        case Action::AttackMoveAny:
            if (net.spectator || show_shop_ || show_score_ || wants_text()) break;
            pending_ = -1;
            if (set_.attack_move_style == 3) return on_action(Action::KiteNearest, false, net);
            if (set_.attack_move_style == 0 || set_.attack_move_style == 2) {
                attack_move_ = 1;
                break;
            }
            net.send_cmd({.kind = CmdKind::AttackMove, .slot = amove_bits(a == Action::AttackMoveChamp), .x = std::int32_t(wx), .y = std::int32_t(wy)});
            click_x_ = wx, click_y_ = wy, click_t_ = last_frame_;
            break;
        case Action::ChampsOnly:
            if (set_.champs_only_toggle) {
                champs_toggle_on_ = !champs_toggle_on_;
                hint(champs_toggle_on_ ? "targeting champions only: ON" : "targeting champions only: off");
            }
            break;
        case Action::ToggleAutoAttack:  // [U-158]
            set_.auto_attack = !set_.auto_attack;
            net.send_cmd({.kind = CmdKind::SetAutoAttack, .slot = std::uint8_t(set_.auto_attack)});
            hint(set_.auto_attack ? "autoattack: ON" : "autoattack: OFF");
            break;
        case Action::Chat:
            attack_move_ = 0;
            chat_open_ = true;
            SDL_StartTextInput(SDL_GetKeyboardFocus());
            break;
        default: break;
    }
}

void GameView::center_on(float x, float y) {
    cam_lock_ = false;
    cam_started_ = true;
    cam_free_x_ = x, cam_free_y_ = y, cam_free_set_ = true;  // [U-677]
    view_.cx = classic_view_.cx = x;  // ([U-706] the turning cameras' panels see an aiming view: the camera's own place is classic_view_)
    view_.cy = classic_view_.cy = y;
}


Shape GameView::fx_shape_now(FxKind kind, std::int32_t ux, std::int32_t uy, std::int32_t radius, std::int32_t width, std::int32_t length, Dir dir,
                              Flow flow, std::uint32_t seed, std::uint8_t geo, std::int32_t inner) const {
    FxScript s;  // [U-726] the shared script, at the server's tick of this frame
    s.kind = kind, s.x = ux, s.y = uy, s.radius = radius, s.width = width, s.length = length, s.dir = dir, s.flow = flow, s.seed = seed;
    s.geo = Geo(geo), s.inner = inner;
    return script_shape_at(s, tick_f_);
}

// [U-505][U-669][U-721] everything the match can show is read BEFORE it is shown, behind the one loading screen: the 3D models on worker
// threads (the .glb files and their pictures), made on the GPU a slice a frame; the match's sounds a slice a frame; then the first full
// paint of the map. A model asked for later comes the same way (never a long frame: its far model or the placeholder meanwhile).
float GameView::preload(NetClient& net, double now_s) {
    constexpr double kModelMs = 6.0, kSoundMs = 2.0;  // a frame's share, so the loading screen stays smooth
    const bool grid_ok = net.grid_ready();  // [leftovers] the map's grid is built on a worker (net_client.cpp): the first paint below waits for it
    if (!preload_started_ && !net.roster.empty()) {
        preload_started_ = true;
        load_from_ = now_s;
        preload_shown_ = 0;
        std::vector<std::string> roster_dirs;
        for (const auto& [id, r] : net.roster) roster_dirs.push_back(Resources::champion_id(r.champ));
        sounds_total_ = res_.preload_sounds(roster_dirs);
        if (world3d_ready()) {  // [U-667] the roster's champions (their skins, far models), everything else but the other champions
            std::vector<std::string> champion_dirs;
            for (int c = 0; c < int(champions().size()); ++c) champion_dirs.push_back(Resources::champion_id(c));
            for (const auto& [id, r] : net.roster) {
                const std::string cid = Resources::champion_id(r.champ);
                (void)model3d(cid), (void)model3d(cid + "_lod");
                net::NetUnit as_seen{};  // ([U-721] before the first snapshot: the skin goes by the roster)
                as_seen.id = id, as_seen.team = r.team, as_seen.champ = r.champ;
                if (const std::string sk = skin3d(net, as_seen); !sk.empty()) {
                    const auto skin = cid + "__" + sk;
                    if (model3d(skin) >= 0) (void)model3d(skin + "_lod");
                }
            }
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator("resourcepacks/default/models3d", ec))
                if (const std::string n = e.path().stem().string(); std::ranges::find(champion_dirs, n.substr(0, n.find("__"))) == champion_dirs.end() &&
                                                                    !(n.ends_with("_lod") && std::ranges::find(champion_dirs, n.substr(0, n.size() - 4)) != champion_dirs.end()))
                    (void)model3d(n);
            preload_total_ = r3d_->pump(0);
        }
    }
    const int left = r3d_ ? r3d_->pump(first_paint_ ? 2.0 : kModelMs) : 0;
    if (!preload_started_ || first_paint_) return first_paint_ ? 1.f : 0.f;
    if (!terrain_started_ && grid_ok && r3d_) {
        // Copies of the listener's terrain and place mask are owned by the
        // worker. The game thread remains free to receive new snapshots.
        terrain_started_ = true;
        terrain_job_ = std::async(std::launch::async, [terrain = r3d_->terrain().for_new_grid(), grid = net.seen]() mutable {
            terrain.build(grid);
            // Pack once, in the same chunk order as the renderer. The main
            // thread owns the GPU submission and all subsequent updates.
            std::vector<r3d::TerrainVertex> vertices, chunk;
            constexpr int count = r3d::kChunks * r3d::kChunks;
            vertices.reserve(std::size_t(count) * r3d::kChunkVerts);
            for (int c = 0; c < count; ++c) {
                terrain.chunk_vertices(c, chunk);
                vertices.insert(vertices.end(), chunk.begin(), chunk.end());
            }
            return PreparedTerrain{std::move(terrain), std::move(vertices)};
        });
    }
    if (terrain_job_.valid() && terrain_job_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        auto prepared = terrain_job_.get();
        r3d_->adopt_terrain(std::move(prepared.mesh), prepared.vertices);
    }

    const int sounds_left = res_.preload_sounds_step(kSoundMs);
    // Warm a bounded set of purchasable icons before the first shop visit.
    // Every lookup still goes through the active version and resource packs.
    if (!net.spectator && shop_warmed_ < 96 && shop_next_ < kItems.size()) {
        const auto start = SDL_GetTicksNS();
        while (shop_next_ < kItems.size() && shop_warmed_ < 96) {
            const ItemDef& item = kItems[shop_next_++];
            if (item_available(item, net.features, net.ruleset)) {
                (void)res_.item_icon(item.icon.empty() ? item.name : item.icon);
                ++shop_warmed_;
            }
            if (SDL_GetTicksNS() - start >= 1'000'000) break;
        }
    }

    if (left == 0 && sounds_left == 0 && net.have_snapshot && grid_ok && !terrain_job_.valid()) {
        if (!initial_fog_ready_) {
            rebuild_textures(net, net.cur.now_ms, true);
            initial_fog_ready_ = true;
            last_fog_ = now_s;
            if (r3d_) {
                r3d_->set_terrain(net.seen);
                terrain_dirty_ = false;
            }
            // Let the loading display present before starting the scenery.
            preload_shown_ = .99f;
            return preload_shown_;
        }
        if (r3d_) {
            if (!preload_scenery(net)) return preload_shown_;
            // Public cells may have changed between slices. Do a single
            // reconciliation against the grid used by the initial mesh.
            r3d_->set_terrain(net.seen);
            cells3d_update(net);
            if (r3d_->pump(0) > 0) return preload_shown_;
        }
        first_paint_ = true;
        SDL_Log("match loaded in %.2f s: %.0f MiB of 3D models on the GPU, %d sounds", now_s - load_from_, r3d_ ? double(r3d_->vram()) / 1048576.0 : 0.0, sounds_total_);  // [U-639][U-669]
        return 1.f;
    }
    const float m = preload_total_ > 0 ? float(preload_total_ - left) / float(preload_total_) : 1.f;
    const float s = sounds_total_ > 0 ? float(sounds_total_ - sounds_left) / float(sounds_total_) : 1.f;
    preload_shown_ = std::max(preload_shown_, std::min(0.99f, 0.85f * m + 0.1f * s + (net.have_snapshot ? 0.05f : 0.f)));
    return preload_shown_;
}

// ------------------------------------------------------------------ frame
namespace {
// An effect can change owner, stage or shape without changing id. Never
// blend the old footprint with a new slot's picture or the armed frame.
constexpr bool same_phase(const net::NetFx& a, const net::NetFx& b) {
    return a.kind == b.kind && a.team == b.team && a.geo == b.geo && a.armed == b.armed &&
           a.vchamp == b.vchamp && a.vslot == b.vslot && a.vstage == b.vstage;
}

constexpr int dash_distance(int range, int distance) {
    return distance == 0 ? range : std::min(range, std::max(distance, 120));
}

static_assert(dash_distance(400, 0) == 400 && dash_distance(400, 20) == 120 &&
              dash_distance(90, 40) == 90 && dash_distance(400, 270) == 270);
static_assert([] {
    net::NetFx a{}, b{};
    if (!same_phase(a, b)) return false;
    b.armed = 1;
    if (same_phase(a, b)) return false;
    b.armed = 0, b.vstage = 2;
    return !same_phase(a, b);
}());
} // namespace

void GameView::frame(NetClient& net, double now_s, Ui& ui) {
    ui_ = &ui;
    tip_used_ = false;  // [U-747] (a frame that ended early never showed its tooltips: they are not this frame's)
    frame_ms_ = (now_s - last_frame_) * 1000;
    last_frame_ = now_s;
    int w = 0, h = 0;
    gfx::screen_size(r_, &w, &h);  // [U-771] (with a UI size: the logical size, all of the match drawn in it)
    view_.sw = float(w);
    view_.sh = float(h);
    if (!test_casts_.empty() && test_t0_ < 0) test_t0_ = now_s;  // [U-639] (the test's clock starts with the match, after the loading screen)
    (void)preload(net, now_s);  // [U-721] (all done behind the loading screen: here only a model asked for later, a slice a frame)
    if (!net.have_snapshot) {
        fill_rect(r_, 0, 0, float(w), float(h), {10, 10, 16, 255});
        text(r_, float(w) / 2 - 160, float(h) / 2, tr("Waiting for the server..."), {230, 230, 230}, 2);
        return;
    }
    update_controls(net, now_s);  // [U-402]
    run_auto_play(net, set_, now_s, &match_setup, match_setup_champ);  // [U-323][U-324] auto-buy / auto-levelling from my setup (Options: off by default)
    if (!test_casts_.empty()) run_test_casts(net, now_s);  // [U-639]
    if (!test_says_.empty()) {  // [U-722] (EM_SAY)
        if (say_t0_ < 0) say_t0_ = now_s;
        std::erase_if(test_says_, [&](const auto& s) { return now_s - say_t0_ >= s.first && (net.send_chat(net::Chat::Team, s.second), true); });
    }
    if (auto_shot_n_ > 0 && now_s - auto_last_cmd_ > 0.5) {  // [final-look] EM_SHOT_ON_AUTO: my champion attacks the nearest enemy (a minion, a totem …) all the time
        auto_last_cmd_ = now_s;
        const net::NetUnit* me = nullptr;
        for (const net::NetUnit& u : net.cur.units)
            if (u.id == net.my_unit) me = &u;
        const net::NetUnit* best = nullptr;
        for (const net::NetUnit& u : net.cur.units)
            if (me && u.alive && u.team != net.my_team && u.team != std::uint8_t(Team::Neutral) && (!best || std::hypot(double(u.x - me->x), double(u.y - me->y)) < std::hypot(double(best->x - me->x), double(best->y - me->y)))) best = &u;
        if (best) net.send_cmd({.kind = CmdKind::Attack, .target = best->id});
    }
    if (sent_companion_ != set_.companion) {  // [U-407] my travel companion (again whenever the option changes)
        net.send_cmd({.kind = CmdKind::SetCompanion, .slot = std::uint8_t(set_.companion)});
        sent_companion_ = set_.companion;
    }
    const Snapshot& cur = net.cur;
    // [X-02][U-338] interpolation: positions are drawn 50 ms in the past, between the two snapshots around that moment.
    // A late packet then never shows as a freeze-and-jump (the old way blended only the last two and waited).
    draw_.clear();
    my_team_ = net.my_team;
    watching_ = net.spectator;  // [U-710]
    // [U-608][U-597] the picture runs on a steady clock in the SERVER's time: the snapshots are placed by their own tick, not by when a
    // packet happened to arrive (that jitter shook every moving unit and, with the camera on my champion, the whole map and its
    // buildings). The clock follows the newest snapshot 0.1 s behind ([U-389] one late packet never freezes the picture) and keeps its
    // pace between packets, so every rendered frame (240 Hz too) gets its own position.
    {
        const double newest = double(cur.now_ms) / 1000.0 + std::clamp(now_s - cur.arrived, 0.0, 0.25);
        const double target = newest - 0.1, dt = std::clamp(frame_ms_, 0.0, 100.0) / 1000.0;
        if (net.paused()) play_rate_ = 0;  // [U-722] paused: the picture stands still at the last moment (and runs on from there)
        if (play_rate_ <= 0 || std::abs(target - play_s_) > 0.3) play_s_ = target, play_rate_ = 1;  // (start, a jump in a replay)
        else {
            play_s_ += dt * play_rate_;
            const double err = target - play_s_;  // a gentle second-order follow: the pace (replay speed) and the place
            play_rate_ = std::clamp(play_rate_ + err * 1.5 * dt, 0.05, 10.0);
            play_s_ += err * 2.5 * dt;
        }
        ping_smooth_ += (net.ping_ms - ping_smooth_) * (1 - std::exp(-dt / 0.5));
    }
    const double render_t = play_s_;
    const NetClient::PosFrame* fa = nullptr;
    const NetClient::PosFrame* fb = nullptr;
    for (std::size_t i = 0; i + 1 < net.pos_hist.size(); ++i)
        if (net.pos_hist[i].t <= render_t && render_t <= net.pos_hist[i + 1].t) fa = &net.pos_hist[i], fb = &net.pos_hist[i + 1];
    if (!fa && !net.pos_hist.empty()) fa = fb = render_t < net.pos_hist.front().t ? &net.pos_hist.front() : &net.pos_hist.back();
    const float alpha = fa && fb && fb->t > fa->t ? float(std::clamp((render_t - fa->t) / (fb->t - fa->t), 0.0, 1.0)) : 1.f;
    // [U-716] (a test: EM_HIT_SHOWCASE=x,y in cells — seven dummies in a row, hit by me every 0.3 s: a hit, a big one, a crit, a sweet
    // spot, a burn, a combined ability's hit, a combined crit; [U-723] mud and steam forming among them, over and over)
    if (const char* at = SDL_getenv("EM_HIT_SHOWCASE"); at && net.my_unit)
        if (int cx = 0, cy = 0; std::sscanf(at, "%d,%d", &cx, &cy) == 2) {
            static constexpr std::int16_t kPad[] = {0, 0, 8, 1, 4, 16, 16 | 8};
            static constexpr std::int32_t kAmount[] = {84, 640, 212, 131, 18, 236, 455};
            static constexpr std::uint8_t kSub[] = {12, 7, 21, 0, 12, 12, 6};  // fire, earth, physical, water, fire, fire, air
            if (std::ranges::none_of(net.cur.units, [](const net::NetUnit& n) { return n.id >= 990'300 && n.id < 990'310; }))
                for (std::uint32_t k = 0; k < 7; ++k) {
                    net::NetUnit d{};
                    d.id = 990'300 + k, d.kind = std::uint8_t(UnitKind::Monster), d.team = std::uint8_t(Team::Neutral), d.champ = -1, d.alive = 1;
                    d.name_id = 2, d.x = cx * kCellUnits + (std::int32_t(k) - 3) * 170, d.y = cy * kCellUnits, d.fx = 0, d.fy = kOne;
                    d.size_pct = d.model_pct = 100, d.hp = d.hp_max = 2'000'00, d.cc_kind = d.emote = 255;
                    net.cur.units.push_back(d);
                }
            if (now_s - hit_showcase_at_ > 0.3) {
                hit_showcase_at_ = now_s;
                for (std::uint32_t k = 0; k < 7; ++k)
                    net.hits.push_back({{net.my_unit, 990'300 + k, kAmount[k] + std::int32_t(std::lround(now_s * 7)) % 9, 0, kSub[k], kPad[k], 0}, now_s});
                if (net.mixes.size() < 8)  // ([U-723] mud forming on the left, steam on the right, again and again: merged, placed off the row)
                    for (const auto& [rule, dx] : {std::pair{5, -300}, std::pair{8, 340}})
                        net.mixes.push_back({{cx * kCellUnits + dx, cy * kCellUnits, 0, 0, std::uint8_t(rule), std::uint8_t(kMixRules[rule].level), 2, std::uint8_t(kMixRules[rule].fx), 0, -1}, now_s});
            }
        }
    (void)drawn_fx();  // Load pack flags before building the shared list for drawing, picking and bars.
    for (net::NetUnit u : cur.units) {
        if (innate_controls::enemy_mimic(u, net.my_team, net.spectator))
            innate_controls::forget_inspection(u.id, selected_, selected_last_, loadout_shown_);
        // The server keeps an untargetable unit for ownership and sight. Its public
        // point record drives the entire floor indicator, including under fog.
        if (ground_altars_ && u.kind == std::uint8_t(UnitKind::Minion) && u.name_id < std::size(net::kMobNames) &&
            std::string_view(net::kMobNames[u.name_id]) == kObjUnitNames[std::size_t(ModeObjKind::Altar)] &&
            std::ranges::find(cur.points, u.id, &net::NetModePoint::unit) != cur.points.end()) continue;
        float x = float(u.x), y = float(u.y);
        if (fa && fb) {
            const auto ia = fa->pos.find(u.id), ib = fb->pos.find(u.id);
            if (ia != fa->pos.end() && ib != fb->pos.end() && std::abs(ia->second.x - ib->second.x) < 400 && std::abs(ia->second.y - ib->second.y) < 400) {
                x = float(ia->second.x) + float(ib->second.x - ia->second.x) * alpha;
                y = float(ia->second.y) + float(ib->second.y - ia->second.y) * alpha;
                // [U-597] the step phase between the two snapshots too (it wraps): the walk pictures change every frame, not 64× a second
                u.walk = std::uint16_t(ia->second.walk + int(std::lround(float(std::int16_t(std::uint16_t(ib->second.walk - ia->second.walk))) * alpha)));
            } else if (ib != fb->pos.end()) {
                x = float(ib->second.x), y = float(ib->second.y);
            }
        }
        // [X-02] my own champion is not shown in the past: it stands where the server says now, carried on by its speed for half the ping and a little
        // anticipation of a fresh order; corrections melt in over a few frames, big jumps (blink, knock, death) at once
        if (u.id == net.my_unit && set_.predict_move && !net.spectator && u.alive && fa && fb) {
            float nx = float(u.x), ny = float(u.y);
            const auto ia = fa->pos.find(u.id), ib = fb->pos.find(u.id);
            if (ia != fa->pos.end() && ib != fb->pos.end() && fb->t > fa->t) {
                const double dt = fb->t - fa->t;
                const float vx = float(double(ib->second.x - ia->second.x) / dt), vy = float(double(ib->second.y - ia->second.y) / dt);
                // [U-608] how far past the newest snapshot "now" is, from the steady clock (the arrival time and the raw ping jumped)
                const double since = std::max(0.0, render_t + 0.1 - double(cur.now_ms) / 1000.0);
                const float ahead = float(std::min(0.12, since + ping_smooth_ / 2000.0));
                nx += vx * ahead, ny += vy * ahead;
            }
            if (!pred_on_ || std::hypot(nx - pred_x_, ny - pred_y_) > 260.f) pred_x_ = nx, pred_y_ = ny, pred_on_ = true;
            const float follow = 1.f - float(std::exp(-frame_ms_ / 45.0));  // [U-597] the same melt at every frame rate
            pred_x_ += (nx - pred_x_) * follow, pred_y_ += (ny - pred_y_) * follow;
            x = pred_x_, y = pred_y_;
        }
        draw_.push_back({u, x, y});
    }
    track_corpses(net, now_s);  // [U-713]
    // [U-389] effects + companions on the same delayed timeline as the units (they ran ahead of their casters)
    fx_draw_ = cur.fx;
    comp_draw_ = cur.companions;
    if (const char* at = SDL_getenv("EM_PICKUP_SHOWCASE"))  // [U-663] (a test: x,y in cells — every rune, a dropped item, a neutral item, my courier, every companion)
        if (int cx = 0, cy = 0; std::sscanf(at, "%d,%d", &cx, &cy) == 2) {
            const std::int32_t x = cx * kCellUnits, y = cy * kCellUnits;
            if (std::ranges::none_of(net.cur.pickups, [](const net::NetPickup& p) { return p.id >= 990'000; })) {
                for (int k = 0; k < int(RuneKind::Count); ++k)
                    net.cur.pickups.push_back({990'000u + std::uint32_t(k), x + (k % 5 - 2) * 110, y - 260 + (k / 5) * 110, std::int16_t(k), 2, 0});
                net.cur.pickups.push_back({990'100, x - 220, y + 10, 0, 0, 1});
                net.cur.pickups.push_back({990'101, x - 60, y + 10, 0, 1, 0});
                net.cur.pickups.push_back({990'102, x + 60, y + 90, 0, 4, 0});  // [final-look] a spirit chime
                net.cur.pickups.push_back({net.my_unit, x + 160, y + 10, -1, 3, 16});
            }
            for (int k = 0; k < int(CompanionKind::Count); ++k)
                comp_draw_.push_back({990'200u + std::uint32_t(k), x + (k - 4) * 190, y + 330, std::uint8_t(k), 0, {}});
        }
    if (fa && fb) {
        // Autos appear with the current release and disappear with the current
        // hit. Interpolate over one snapshot. Switching to the 100 ms history
        // mid-flight used to send a new projectile backwards over its shooter.
        const auto& prev = net.pos_hist[net.pos_hist.size() > 1 ? net.pos_hist.size() - 2 : 0];
        const double gap = net.pos_hist.back().t - prev.t;
        const double pace = net.paused() ? 0. : net.spectator ? net.replay_speed * .01 : 1.;
        const double flight = pace > 0 && gap > 0 && gap <= .15 ? std::clamp((now_s - cur.arrived) * pace / gap, 0., 1.) : 1.;
        for (auto& f : fx_draw_) {  // [U-597] place, size, turn and life of each effect glide every frame (its shape grew in 64 Hz steps)
            if (FxKind(f.kind) == FxKind::Auto || FxKind(f.kind) == FxKind::TowerShot) {
                // Homing shots advance toward a live target without updating
                // Effect::dir. Their round collision footprint is independent
                // of yaw. Only infer heading from two visible positions.
                const auto it = prev.fx.find(f.id);
                if (it != prev.fx.end() && same_phase(it->second, f) && gap > 0 && gap <= .15) {
                    const auto& a = it->second;
                    const float dx = float(f.x - a.x), dy = float(f.y - a.y);
                    if (const float distance = std::hypot(dx, dy); distance > .5f) {
                        f.dx = std::int16_t(std::lround(dx * kOne / distance));
                        f.dy = std::int16_t(std::lround(dy * kOne / distance));
                    } else f.dx = f.dy = 0;
                    f.x = std::int32_t(std::lround(std::lerp(double(a.x), double(f.x), flight)));
                    f.y = std::int32_t(std::lround(std::lerp(double(a.y), double(f.y), flight)));
                } else f.dx = f.dy = 0;
                continue;
            }
            // The live list is the visibility gate. A new shot is already
            // in that list before the delayed unit history reaches its birth.
            // Use one complete pair of samples throughout its flight.
            const bool flying = FxKind(f.kind) == FxKind::Bolt || FxKind(f.kind) == FxKind::Wave;
            const auto& left = flying ? prev : *fa;
            const auto& right = flying ? net.pos_hist.back() : *fb;
            const auto ia = left.fx.find(f.id), ib = right.fx.find(f.id);
            if (ib == right.fx.end()) continue;
            const net::NetFx& b = ib->second;
            if (!same_phase(f, b)) continue;
            f = b;
            if (ia == left.fx.end() || !same_phase(ia->second, b)) continue;
            const net::NetFx& a = ia->second;
            const float blend = flying ? float(flight) : alpha;
            const auto mix = [blend](auto x, auto y) { return decltype(x)(std::lround(float(x) + float(y - x) * blend)); };
            f.x = mix(a.x, b.x), f.y = mix(a.y, b.y), f.radius = mix(a.radius, b.radius), f.width = mix(a.width, b.width), f.length = mix(a.length, b.length);
            f.inner = mix(a.inner, b.inner), f.life = mix(a.life, b.life);
            // [U-726] the phase of its keys glides too; a repeating one goes on round its loop (255 → 0), never back through it
            f.keyq = std::uint8_t(int(a.keyq) + int(std::lround(float(std::int8_t(std::uint8_t(b.keyq - a.keyq))) * blend)));
            const float dx = float(mix(a.dx, b.dx)), dy = float(mix(a.dy, b.dy)), n = std::hypot(dx, dy), nb = std::hypot(float(b.dx), float(b.dy));
            // A returning shot reverses abruptly. Averaging opposite
            // directions can point the picture sideways for a whole frame.
            if (std::int64_t(a.dx) * b.dx + std::int64_t(a.dy) * b.dy < 0) {
                if (blend < .5f) f.dx = a.dx, f.dy = a.dy;
            } else if (n > 1.f) f.dx = std::int16_t(std::lround(dx / n * nb)), f.dy = std::int16_t(std::lround(dy / n * nb));
        }
        for (auto& c : comp_draw_) {
            const auto ia = fa->comp.find(c.owner), ib = fb->comp.find(c.owner);
            if (ib == fb->comp.end()) continue;
            if (ia == fa->comp.end()) c.x = ib->second.first, c.y = ib->second.second;
            else {
                const auto mix = [alpha](auto a, auto b) { return decltype(a)(std::lround(float(a) + float(b - a) * alpha)); };
                c.x = mix(ia->second.first, ib->second.first), c.y = mix(ia->second.second, ib->second.second);
            }
        }
    }
    if (!auto_sent_) {  // [U-158] my autoattack setting → server, once per match
        net.send_cmd({.kind = CmdKind::SetAutoAttack, .slot = std::uint8_t(set_.auto_attack)});
        auto_sent_ = true;
    }
    if (net.notice_seq != notice_seen_) {  // the server says why an order did nothing [X-103]
        notice_seen_ = net.notice_seq;
        hint(net.notice);
    }
    const std::int64_t now_ms = cur.now_ms + std::int64_t((now_s - cur.arrived) * 1000);
    tick_f_ = std::max(double(cur.tick), (render_t + 0.1) * double(net.tick_hz));  // [U-597] on the steady clock (no arrival jitter)
    // [U-552] the flat view of the classic camera comes back (the turning one left an aiming view for the orders and the panels).
    // [U-706] Here, before any camera work: restored later, it threw away what this frame did (the director's follow, the camera lock)
    if (cam3d_was_) view_ = classic_view_;
    // camera [U-174] my base is always bottom-left; [U-175] tilted (game) or top-down (debug) view
    view_.flip = classic_flip(net.my_team, set_.map_side, cur_map().turn_for_team);  // [U-532]
    // [U-706] the classic camera's angle (Options): the ground squashed by its sine, heights by its cosine (51° ≈ the old 0.78 / 0.62)
    const float tilt = classic_tilt(set_.cam_tune[0].pitch, set_.cam_tune[0].pitch_tenths);
    view_.gy = set_.tilted() ? std::sin(tilt) : 1.f;
    view_.hz = set_.tilted() ? std::cos(tilt) : 0.f;
    const DrawUnit* mine = nullptr;
    for (const DrawUnit& d : draw_)
        if (d.u.id == net.my_unit) mine = &d;
    if (view_.cx == cam_snap_x_ && view_.cy == cam_snap_y_) view_.cx = cam_exact_x_, view_.cy = cam_exact_y_;  // [U-608] (unless moved since)
    if (mine && !cam_started_) {
        view_.cx = mine->x;
        view_.cy = mine->y;
        cam_started_ = true;
    } else if (net.spectator && !cam_started_) {  // [U-584] watching: the middle of the map first (it stood in a corner, over the void)
        view_.cx = view_.cy = float(kMapUnits) / 2;
        cam_started_ = true;
    }
    // [U-251] holding Space (or both mouse buttons) keeps the camera on me
    const bool* held = SDL_GetKeyboardState(nullptr);
    const bool space_held = held[set_.keys[std::size_t(Action::CenterSelf)]] && !(SDL_GetModState() & SDL_KMOD_CTRL) && !wants_text();
    const SDL_MouseButtonFlags mb = SDL_GetMouseState(nullptr, nullptr);
    const bool both_held = set_.both_buttons_center && (mb & SDL_BUTTON_LMASK) && (mb & SDL_BUTTON_RMASK);
    if (SDL_getenv("EM_DIRECTOR")) dir_.open = true;  // (to check it without a person)
    if (const char* cam = SDL_getenv("EM_CAM"))  // (x,y in cells: to look at a place without a person)
        if (int cx = 0, cy = 0; std::sscanf(cam, "%d,%d", &cx, &cy) == 2) view_.cx = float(cx * kCellUnits), view_.cy = float(cy * kCellUnits), cam_started_ = true, dir_.seq_play = true;
    if (const char* zm = SDL_getenv("EM_ZOOM"))  // [U-639] (a test: this zoom — the classic view's, or the turning cameras' closeness)
        if (const float zv = float(std::atof(zm)); zv > 0.04f) (cam_mode() >= 1 ? cam_zoom_ : view_.zoom) = zv;
    // [U-666] (a test: EM_CAM_PATH=<vx>,<vy>,<swing>[,<period s>] with EM_CAM: the place moves vx, vy units a second and the zoom
    // swings smoothly by ± that part once a period (1.5 s), on the frame clock (EM_FRAME_DT): consecutive --shots of a camera that pans
    // and zooms; no panels, bars or names over the world)
    if (const char* path = SDL_getenv("EM_CAM_PATH")) {
        float vx = 0, vy = 0, swing = 0, period = 1.5f;
        if (std::sscanf(path, "%f,%f,%f,%f", &vx, &vy, &swing, &period) >= 3) {
            dir_.hud = dir_.bars = dir_.names = false;
            static const double from = now_s;
            const double t = now_s - from;
            view_.cx += vx * float(t), view_.cy += vy * float(t);
            float& zoom = cam_mode() >= 1 ? cam_zoom_ : view_.zoom;
            static const float base = zoom;
            zoom = base * (1 + swing * float(std::sin(t * 2 * 3.14159265 / std::max(0.05f, period))));
        }
    }
    director_camera(net, now_ms);  // [U-549]
    if (zoom_goal_ > 0) {  // [U-584] the smooth zoom (Options → Camera: how smooth; 0 = at once)
        if (view_.zoom != zoom_seen_) {
            zoom_goal_ = -1;  // something else set the zoom meanwhile (the director, a sequence): it wins
        } else {
            const int sm = net.spectator ? set_.watch_zoom_smooth : set_.zoom_smooth;
            const float k = sm <= 0 ? 1.f : 1.f - std::exp(-float(frame_ms_) / (4.f * float(sm)));
            view_.zoom += (zoom_goal_ - view_.zoom) * k;
            if (std::abs(zoom_goal_ - view_.zoom) < 0.0005f) view_.zoom = zoom_goal_, zoom_goal_ = -1;
        }
        zoom_seen_ = view_.zoom;
    }
    {  // [avl-b2] [U-719] E7 a size bonus of mine (a giant form) pulls the classic / turning camera back, gliding; the player's zoom stays under it
        float want = 1.f;
        if (mine && mine->u.alive && !net.spectator && allows(StatKey::ModelSize))
            for (int i = 0; i < net.cur.me.nstatus && i < int(std::size(net.cur.me.status)); ++i)
                if (net.cur.me.status[i].kind == kModWireBase + std::uint8_t(ModKind::Bigger)) want = std::clamp(1.f + float(net.cur.me.status[i].value) / 100.f * 0.75f, 1.f, 3.f);
        giant_k_ += (want - giant_k_) * glide_k(8);
        if (std::abs(giant_k_ - giant_used_) > 1e-4f) {
            const float r = giant_used_ / giant_k_;
            view_.zoom *= r;
            if (cam_mode() == 1) cam_zoom_ *= r;  // (behind / the eyes: they follow the body's size already)
            if (zoom_goal_ > 0) zoom_goal_ *= r, zoom_seen_ = view_.zoom;
            giant_used_ = giant_k_;
        }
    }
    if (set_.wasd != wasd_camera_) {
        wasd_camera_ = set_.wasd;
        if (wasd_camera_ && !net.spectator) cam_lock_ = true;
    }
    const bool scout = set_.wasd && !net.spectator && cam_mode() == 0 && (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_MMASK);
    cam_follow_ = ((cam_lock_ && !scout) || space_held || (both_held && !set_.wasd)) && mine && !dir_.follow && !dir_.seq_play;
    cam_edge_x_ = cam_edge_y_ = 0;
    if (cam_mode() == 1 && !cam_follow_ && !dir_.follow && !dir_.seq_play) {  // [U-677] the edges of the screen, for the turning camera ([U-706] and the director's orbit)
        SDL_Window* focus = SDL_GetMouseFocus();
        if (focus && focus == SDL_GetKeyboardFocus() && ui.mx >= 0 && ui.my >= 0 && ui.mx <= float(w) && ui.my <= float(h)) {
            cam_edge_x_ = ui.mx < 6 ? -1 : ui.mx > float(w) - 6 ? 1 : 0;
            cam_edge_y_ = ui.my < 6 ? -1 : ui.my > float(h) - 6 ? 1 : 0;
        }
        cam_edge_pan_ = 1400.f * float(std::min(frame_ms_, 50.0)) / 1000.f / std::max(0.2f, cam_zoom_);
    }
    if (cam_follow_) {  // ([U-706] gliding after me as smoothly as the Options say; a jump across the map comes at once)
        const float k = std::hypot(mine->x - view_.cx, mine->y - view_.cy) > 2500.f ? 1.f : glide_k(set_.cam_tune[0].smooth);
        float tx = 0, ty = 0;
        if (set_.wasd && set_.movement.look_ahead && !space_held && !pad_active_ && !touch_walking_ && !menu_open && !show_shop_ &&
            !net.spectator && cam_mode() == 0 && SDL_GetMouseFocus() && SDL_GetMouseFocus() == SDL_GetKeyboardFocus()) {
            const auto offset = [](float t) { return std::copysign(std::clamp((std::abs(t) - .55f) / .45f, 0.f, 1.f), t); };
            const float scale = (view_.flip ? -.01f : .01f) * float(set_.movement.look_ahead) / std::max(view_.zoom, .1f);
            tx = offset(2.f * ui.mx / view_.sw - 1.f) * view_.sw * scale;
            ty = offset(2.f * ui.my / view_.sh - 1.f) * view_.sh * scale / view_.gy;
        }
        const float glide = space_held || !set_.wasd ? 1.f : glide_k(14);
        look_x_ += (tx - look_x_) * glide, look_y_ += (ty - look_y_) * glide;
        view_.cx += (mine->x + look_x_ - view_.cx) * k;
        view_.cy += (mine->y + look_y_ - view_.cy) * k;
    } else if (!dir_.follow && !dir_.seq_play && cam_mode() != 1) {  // ([U-706] the turning cameras pan in their own turned directions: camera_begin)
        const float pan = 1400.f * float(std::min(frame_ms_, 50.0)) / 1000.f / std::max(0.2f, view_.zoom * 1.6f);
        const bool* ks = SDL_GetKeyboardState(nullptr);
        const float sg = view_.flip ? -1.f : 1.f;  // pan in SCREEN directions
        // [U-446] edge panning only while THIS window has the mouse and the keyboard: a mouse outside the window (another
        // screen, alt-tab, the window corner) left the last position at an edge and the camera slid away to a map
        // corner — the whole screen showed the void
        SDL_Window* focus = SDL_GetMouseFocus();
        const bool edge_ok = focus && focus == SDL_GetKeyboardFocus() && ui.mx >= 0 && ui.my >= 0 && ui.mx <= float(w) && ui.my <= float(h);
        const bool apan = !set_.wasd && !set_.arrow_move && !cam3d_.on && cam_mode() == 0;
        if ((edge_ok && ui.mx < 6) || (apan && ks[SDL_SCANCODE_LEFT])) view_.cx -= pan * sg;
        if ((edge_ok && ui.mx > float(w) - 6) || (apan && ks[SDL_SCANCODE_RIGHT])) view_.cx += pan * sg;
        if ((edge_ok && ui.my < 6) || (apan && ks[SDL_SCANCODE_UP])) view_.cy -= pan * sg / view_.gy;
        if ((edge_ok && ui.my > float(h) - 6) || (apan && ks[SDL_SCANCODE_DOWN])) view_.cy += pan * sg / view_.gy;
        view_.cx = std::clamp(view_.cx, 0.f, float(kMapUnits));
        view_.cy = std::clamp(view_.cy, 0.f, float(kMapUnits));
    }
    // [U-467] a broken camera (NaN / infinite from any source) would smear every layer over the screen: reset it
    if (!std::isfinite(view_.cx) || !std::isfinite(view_.cy)) view_.cx = view_.cy = float(kMapUnits) / 2;
    if (!std::isfinite(view_.zoom) || view_.zoom < 0.05f) view_.zoom = 0.85f;
    // [U-389] terrain changes are shown quickly, but at most 30× a second (fire / wall fights rebuilt every frame → hitches)
    if (!initial_fog_ready_ || now_s - last_fog_ > 0.1 || (net.grid_dirty && now_s - last_fog_ > 0.033)) {
        rebuild_textures(net, now_ms, !initial_fog_ready_ || last_fog_ < 0);
        initial_fog_ready_ = true;
        fog_fade_from_ = now_s;
        fog_fade_t_ = -1;
        last_fog_ = now_s;
    }
    // [U-501][U-502] the world image: scaled by the QUALITY (resolution only); shaders by the EFFECTS. HUD + aiming preview stay crisp on top.
    if (!post_tried_) post_tried_ = true, post_.init(r_);
    static constexpr float kScaleLoad[] = {1.f / 3.f, 0.5f, 0.75f, 1.f};
    const float rscale = set_.dev_mode ? 1.f : kScaleLoad[std::clamp(set_.render_quality, 0, 3)];
    const bool post_on = dir_.post && post_.ready() && !set_.dev_mode && (rscale < 1.f || set_.fx_bloom || set_.fx_grade || set_.fx_vignette || set_.fx_sharpen);
    stick_dir_ = {};
    pad_frame(net, now_s);         // [U-771] the gamepad's sticks (walk, aim, the camera)
    touch_update(net, now_s);      // [U-771] the touch joystick, a skill aimed by a finger
    camera_input(net, now_s, ui);  // [U-550][U-552]
    classic_view_ = view_;
    cam3d_.on = false;
    if (cam_mode() >= 1 && !set_.dev_mode) {
        const DrawUnit* followed = nullptr;  // [U-706] the director's cameras look at the followed champion (else at the camera's place)
        for (const DrawUnit& d : draw_)
            if (dir_.follow && d.u.id == dir_.follow) followed = &d;
        camera_begin(net, dir_.cam >= 1 ? followed : mine);
    } else if (cam_captured_) {
        if (SDL_Window* cw = SDL_GetRenderWindow(r_)) SDL_SetWindowRelativeMouseMode(cw, false);
        cam_captured_ = false;
    }
    // [U-608] the flat camera stands on whole pixels of the target (the ground is crisp while it pans)
    if (!cam3d_.on) {
        const float px = post_on && rscale < 1.f ? 1.f / rscale : 1.f;
        cam_exact_x_ = view_.cx, cam_exact_y_ = view_.cy;
        const float ox = std::round((view_.sw / 2 - view_.fx(view_.cx) * view_.zoom) / px) * px;
        const float oy = std::round((view_.sh / 2 - view_.fx(view_.cy) * view_.zoom * view_.gy) / px) * px;
        view_.cx = view_.fx((view_.sw / 2 - ox) / view_.zoom), view_.cy = view_.fx((view_.sh / 2 - oy) / (view_.zoom * view_.gy));
        cam_snap_x_ = view_.cx, cam_snap_y_ = view_.cy;
    }
    if (post_on) post_.begin(w, h, rscale);
    gfx::defer_text(post_on && rscale < 1.f);  // [U-502] world text stays readable at every quality
    if (world3d_ready()) {  // [U-667] the world: the one 3D renderer
        draw_world3d(net, now_s, ui);
    } else {  // [U-670] (it could not start — no GPU memory: it is tried again every 3 s)
        fill_rect(r_, 0, 0, view_.sw, view_.sh, {10, 12, 20, 255});
        text(r_, view_.sw / 2 - text_w(tr("Starting the 3D world…")) / 2, view_.sh / 2, tr("Starting the 3D world…"), {220, 220, 230});
    }
    if (post_on) {
        const SkyState psky = map_sky(net.start_ms + cur.now_ms);
        PostParams pp;
        pp.grade = set_.fx_grade || set_.fx_vignette || set_.fx_sharpen;
        if (set_.fx_grade) {
            const float night = !sky_enabled() || psky.is_day ? 0.f : 1.f;  // warm day, cool night
            pp.tint[0] = 1.03f - 0.11f * night, pp.tint[1] = 1.0f - 0.05f * night, pp.tint[2] = 0.97f + 0.09f * night;
            pp.contrast = 1.05f, pp.saturation = 1.10f;
        }
        if (set_.fx_vignette) pp.vignette = 0.22f;
        if (set_.fx_bloom) pp.bloom = 0.7f;
        if (set_.fx_sharpen) pp.sharpen = 0.3f;
        post_.end(pp);
    }
    gfx::flush_text(r_);
    play_sounds(net);
    if (dir_.hud) {  // ([U-584] watching too: the spectator boards take the place of my panel)
        draw_hud(net, now_s, ui);
        if (net.practice && &cur_map() == &map_at(kTutorialMap)) draw_lesson(net, ui);  // [U-753]
    } else {
        mouse_on_hud_ = false;
    }
    draw_scoreboard(net, ui);  // [U-583] (watching and replays have no panels, but Tab works there too)
    draw_director(net, now_ms, ui);  // [U-549]
    {  // [U-553][U-554] voice: em_voice runs on its own; here: when I talk, who I mute, who speaks
        const bool want = net.state==NetClient::State::Match && net.voice_port != 0 && !net.spectator && (set_.voice_on || set_.voice_mic != 0);
        const bool convert = set_.voice_rvc != 0;
        if (voice_.running() && (!want || voice_.replacing()!=convert)) voice_.stop();
        if (want && !voice_.running() && voice_.can_start(now_s))
            voice_.start(net.address, net.voice_port, net.my_id, net.voice_token, convert);
        voice_.poll(now_s);
        if (want && !voice_.running() && convert && !voice_.problem().empty())
            text(r_, view_.sw/2-160,44,fit_text(tr(voice_.problem()),420),{255,160,120},1.5f);
        if (voice_.running()) {
            const bool* kb = SDL_GetKeyboardState(nullptr);
            const bool k_near = !wants_text() && kb[set_.keys[std::size_t(Action::PushToTalk)]], k_radio = !wants_text() && kb[set_.keys[std::size_t(Action::TeamRadio)]];
            const bool by_face = set_.voice_mic == 3 && face_.mouth_moving();
            const bool team_ok = net.voice_allows & 1, near_ok = net.voice_allows & 2, all_ok = net.voice_allows & 4;
            const int ch = k_radio ? 1 : near_ok ? 0 : all_ok ? 2 : 1;
            // Do not redirect a denied radio request to a public channel, even in voice-activated mode.
            const int mode = ch==1 && !team_ok ? 0 : set_.voice_mic==3 ? 1 : set_.voice_mic;
            const bool talk = mode!=0 && (k_near || k_radio || by_face);
            const auto pick = convert ? rvc::select(set_,net) : rvc::Selection{};
            // One line switches the microphone, channel and local model together.
            std::string state = std::format("capture {} {} {} {} {} {} {} {}\nmaster {}\ndeaf {}\nbeeps {}",
                                            mode,int(talk),ch,pick.slot,pick.pitch,pick.revision,pick.preset,pick.seed,
                                            set_.voice_volume,set_.voice_on ? 0 : 1,int(set_.voice_beeps));
            for (const auto& sl : net.lobby)
                if (sl.id != net.my_id) state += std::format("\nvol {} {}\nmute {} {}", int(sl.id), set_.gain_of(sl.name), int(sl.id), set_.muted_voice(sl.name) ? 1 : 0);
            if (state != voice_.last_state) {
                // A failed release or mute command must never leave the old
                // microphone state active. Restart with capture closed.
                if (voice_.say(state)) voice_.last_state = state;
                else voice_.stop();
            }
            if (voice_.self_talking)
                text(r_, view_.sw / 2 - 60, 44, convert ? (pick.native() ? (voice_.self_channel==1 ? tr("Filtered radio") : tr("Voice effect")) : (voice_.self_channel==1 ? tr("RVC team radio") : tr("RVC speaking"))) : (voice_.self_channel == 1 ? tr("Radio: talking...") : tr("Talking...")), {120, 240, 140}, 1.5f);
            else if ((talk || (convert && set_.voice_mic!=0)) && !voice_.problem().empty())
                text(r_, view_.sw/2-160,44,fit_text(tr(voice_.problem()),420),{255,160,120},1.5f);
            else if (convert && set_.voice_mic!=0 && !voice_.rvc_status().empty() &&
                     (talk || (voice_.rvc_status()!="Voice effect" && voice_.rvc_status()!="RVC ready" && voice_.rvc_status()!="RVC starts when you speak")))
                text(r_, view_.sw/2-160,44,fit_text(tr(voice_.rvc_status()),420),{255,205,125},1.35f);
            float vy = 66;
            for (const auto& s2 : net.lobby)
                if (const auto it = voice_.speaking.find(s2.id); it != voice_.speaking.end() && now_s - it->second.first < 0.5) {
                    constexpr const char* kCh[] = {"near", "radio", "all"};
                    text(r_, view_.sw / 2 - 60, vy, std::format("{} {} ({})", tr("Speaks:"), s2.name, tr(kCh[std::clamp(it->second.second, 0, 2)])), {200, 230, 255});
                    vy += 16;
                }
        }
    }

    const bool touch_tap = touch_tap_;
    touch_frame(net, now_s, ui);  // A ground tap can become a move order, never a mouse skill binding.
    flush_tips();  // [U-747] the hover info over everything drawn this frame
    if (smite_mouse(net, ui)) {}  // [U-690] (sec-smite) the option: left click autoattacks where I aim (client/smite_input.cpp)
    else if (!set_.wasd && cam_captured_ && !mouse_on_hud_ && pending_ < 0 && ui.clicked) ui.rclicked = true, ui.clicked = false;
    cam3d_was_ = cam3d_.on;
    // mouse orders (after the HUD had its chance to eat the click)
    if (mouse_on_hud_) ui.clicked = ui.rclicked = false;
    if (!net.controllers.empty() && !cam_captured_ && !show_shop_ && !scan_arm_ && pending_ < 0 && !attack_move_) {
        if (ui.clicked && ui.down && !mouse_on_hud_) {
            selecting_units_ = true;
            box_x_ = ui.mx, box_y_ = ui.my;
            ui.clicked = false;
        }
        if (selecting_units_) {
            const float bx = std::min(box_x_, ui.mx), by = std::min(box_y_, ui.my);
            const float bw = std::abs(ui.mx - box_x_), bh = std::abs(ui.my - box_y_);
            const bool drag = bw > 6 || bh > 6;
            if (drag) {
                fill_rect(r_, bx, by, bw, bh, {68, 208, 168, 32});
                rect(r_, bx, by, bw, bh, {110, 231, 184});
            }
            if (!ui.down) {
                selecting_units_ = false;
                if (!drag) ui.clicked = !mouse_on_hud_;
                else {
                    std::vector<std::uint32_t> ids;
                    if (SDL_GetModState() & SDL_KMOD_SHIFT) ids = net.selection;
                    for (const auto& du : draw_) {
                        if (!net.controllers.contains(du.u.id)) continue;
                        const auto pt = world_pt(du.x, du.y, 0);
                        if (pt.ok && pt.x >= bx && pt.x <= bx+bw && pt.y >= by && pt.y <= by+bh) ids.push_back(du.u.id);
                    }
                    if (!ids.empty()) net.select_units(ids);
                    ui.clicked = false;
                }
            }
        }
        for (const auto& du : draw_) {
            if (std::ranges::find(net.selection, du.u.id) == net.selection.end()) continue;
            const auto pt = world_pt(du.x, du.y, 0);
            if (pt.ok) rect(r_, pt.x - 12, pt.y + 2, 24, 4, du.u.id == net.selection.front() ? Rgba{255, 207, 100} : Rgba{100, 233, 190});
        }
    } else selecting_units_ = false;
    const float wx = view_.wx(ui.mx), wy = view_.wy(ui.my);
    if (both_down_) {  // [U-164]
        both_down_ = false;
        cam_started_ = false;
        ui.clicked = ui.rclicked = false;
    }
    if (ui.clicked && scan_arm_) {  // [sec-dota] [U-692] Spirit Sight: where it looks
        net.send_cmd({.kind = CmdKind::Scan, .x = std::int32_t(wx), .y = std::int32_t(wy)});
        scan_arm_ = false, ui.clicked = false;
    }
    if (ui.rclicked && scan_arm_) scan_arm_ = false, ui.rclicked = false;
    if (set_.wasd && !touch_tap && !menu_open && !net.spectator && !wants_text() && !mouse_on_hud_ && !show_shop_ && !show_score_ &&
        !ping_wheel_ && !emote_wheel_ && pending_ < 0 && !attack_move_ && !scan_arm_ && !selecting_units_) {
        if (ui.rclicked && set_.movement.right_skill && !key_held(Action::WaypointQueue)) {
            ui.rclicked = false;
            if (SDL_GetModState() & SDL_KMOD_ALT) self_cast(net, 1);
            else on_action(Action::Q, bool(SDL_GetModState() & SDL_KMOD_CTRL), net);
        } else if (set_.movement.left_attack && !(set_.smite_click_attack && allows(Mech::MouseAttack) && (cam_captured_ || set_.smite_flat_aim)) &&
                   (ui.clicked || (ui.down && now_s >= attack_next_s_ &&
                   net.cur.me.windup_left_ms <= 0 && net.cur.me.recover_left_ms <= 80))) {
            const DrawUnit* t = unit_at(wx, wy, true, champs_only());
            if (t && t->u.alive && t->u.team != net.my_team) {
                if (dota_object(t->u)) {
                    if (ui.clicked) net.send_cmd({.kind = CmdKind::Interact, .target = t->u.id});
                } else {
                    net.send_cmd({.kind = CmdKind::Attack, .target = t->u.id});
                    selected_ = t->u.id;
                    walking_keys_ = false;
                    walk_next_ms_ = (now_s + .09) * 1000;
                    attack_next_s_ = now_s + .15;
                }
                ui.clicked = false;
            } else if (ui.clicked) {
                if (const auto* pickup = pickup_at(net, wx, wy)) {
                    net.send_cmd({.kind = CmdKind::PickUp, .target = pickup->id});
                    ui.clicked = false;
                }
            }
        }
    }
    if (ui.clicked) {
        const SkillDef* pd = pending_ >= 0 ? skill_of(net, pending_) : nullptr;
        if (pd && source_first(*pd) && src_x_ < 0 && source_at(net, wx, wy, pd)) {  // [U-340] first click: the source
            src_x_ = std::int32_t(wx), src_y_ = std::int32_t(wy);
            hint(trf("{}: source picked, now click where it goes", tr(pd->name)));
        } else if (pending_ >= 0) {
            cast_at_cursor(net, pending_);
            pending_ = -1;
        } else if (!attack_move_ && shop_clicked(wx, wy, ui.mx, ui.my)) {  // [U-617] the shop building: a click opens the shop
            show_shop_ = true;
            selected_ = 0;
        } else if (!attack_move_) {  // [U-161] left click = select → info panel
            const DrawUnit* t = unit_at(wx, wy, false);
            selected_ = t ? t->u.id : 0;
            if (net.controllers.contains(selected_)) {
                auto ids = (SDL_GetModState() & SDL_KMOD_SHIFT) ? net.selection : std::vector<std::uint32_t>{};
                if (!std::erase(ids, selected_)) ids.push_back(selected_);
                net.select_units(ids);
            }
        } else if (const DrawUnit* own = attack_move_ && allows(Mech::Denies) ? unit_at(wx, wy, false) : nullptr;
                   own && own->u.team == net.my_team && own->u.id != net.my_unit && own->u.kind != std::uint8_t(UnitKind::Champion)) {
            net.send_cmd({.kind = CmdKind::Attack, .target = own->u.id});  // [U-657] A + click on an own unit: attack it (a deny, Dota-like)
            attack_move_ = 0;
        } else if (attack_move_) {
            net.send_cmd({.kind = CmdKind::AttackMove, .slot = amove_bits(attack_move_ == 2 || key_held(Action::AttackMoveChampsHold)), .x = std::int32_t(wx), .y = std::int32_t(wy)});
            attack_move_ = 0;
            click_x_ = wx, click_y_ = wy, click_t_ = now_s;
        }
        ui.clicked = false;
    }
    if (ui.rclicked) {  // [U-73] right click = attack / move
        const bool append = key_held(Action::WaypointQueue);  // [U-333] Shift + right click: one more point of the planned way
        if (!append && pending_ < 0 && !attack_move_) plan_.clear(), plan_t_ = now_s;  // (a plain right click ends the plan)
        if (pending_ >= 0 || attack_move_) {
            pending_ = -1;
            attack_move_ = 0;
        } else if (append) {
            plan_click(net, wx, wy, true, now_s);
        // [U-609] only enemies count for the attack click: my own minions standing in front of theirs used to win the pick → a Move into the bodies
        } else if (const net::NetPickup* pk = pickup_at(net, wx, wy)) {  // [U-657] an item / a rune on the ground: walk there and take it
            net.send_cmd({.kind = CmdKind::PickUp, .target = pk->id});
        } else if (const DrawUnit* mo = unit_at(wx, wy, false); mo && mo->u.alive && dota_object(mo->u)) {  // [sec-dota] [U-692] a map object: use it
            net.send_cmd({.kind = CmdKind::Interact, .target = mo->u.id});
        } else if (const DrawUnit* t = unit_at(wx, wy, true, champs_only()); t && t->u.team != net.my_team && t->u.alive) {
            net.send_cmd({.kind = CmdKind::Attack, .target = t->u.id});
        } else if (const auto mine = net.roster.find(net.my_unit);  // [U-393] a wall under the cursor + autos that hit walls
                   mine != net.roster.end() && mine->second.champ >= 0 && wx >= 0 && wy >= 0 && Grid::in_bounds(int(wx) / kCellUnits, int(wy) / kCellUnits) &&
                   ((champions()[std::size_t(mine->second.champ)].autos.hits_walls && net.seen.at(int(wx) / kCellUnits, int(wy) / kCellUnits).wall() != Wall::None) ||
                    (champions()[std::size_t(mine->second.champ)].autos.hits_bushes && net.seen.at(int(wx) / kCellUnits, int(wy) / kCellUnits).bush() == Bush::Alive))) {  // ([U-614] or a bush)
            net.send_cmd({.kind = CmdKind::AttackWall, .x = std::int32_t(wx), .y = std::int32_t(wy)});
        } else {
            plan_click(net, wx, wy, false, now_s);
        }
        ui.rclicked = false;
    }
}

void GameView::draw_indicator(NetClient& net) {
    if (drawing_slot_ >= 0) {  // [U-402][U-436] the wall being drawn: my range, the length used, red where it would not reach
        const auto& me = net.cur.me;
        const float rng = float(me.s_range[drawing_slot_]), maxlen = float(me.s_width[drawing_slot_]);
        const DrawUnit* mu = me_unit();
        if (mu && rng > 0) ground_ring(r_, view_, mu->x, mu->y, rng, {255, 230, 140, 120}, 72);
        float used = 0;
        for (std::size_t i = 1; i < draw_path_.size(); ++i) {
            const auto [ax, ay] = draw_path_[i - 1];
            const auto [bx, by] = draw_path_[i];
            used += std::hypot(bx - ax, by - ay);
            const bool reach = mu && std::hypot(bx - mu->x, by - mu->y) <= rng + 50 && used <= maxlen;
            const Rgba c = reach ? Rgba{255, 230, 140, 235} : Rgba{255, 90, 80, 200};
            line(r_, view_.sx(ax), view_.sy(ay), view_.sx(bx), view_.sy(by), c);
            line(r_, view_.sx(ax), view_.sy(ay) + 1, view_.sx(bx), view_.sy(by) + 1, c);
        }
        if (ui_ && maxlen > 0) {
            const std::string t = std::format("{:.0f} / {:.0f}", std::min(used, maxlen), maxlen);
            text(r_, ui_->mx + 14, ui_->my - 14, t, used <= maxlen ? Rgba{255, 230, 140} : Rgba{255, 110, 100});
        }
    }
    // [U-289] my autoattack range like LoL: hold ` ; Ctrl + ` keeps it on. Edge-to-edge range → from my body's edge.
    {
        const bool* ks = SDL_GetKeyboardState(nullptr);
        const bool held = ks[set_.keys[std::size_t(Action::AttackRange)]] && !(SDL_GetModState() & SDL_KMOD_CTRL) && !wants_text();
        if ((held || set_.show_attack_range) && net.have_snapshot) {
            const bool water_user = [&] {
                const auto it = net.roster.find(net.my_unit);
                if (it == net.roster.end()) return false;
                const ChampionDef& c = champions()[std::size_t(std::max<int>(0, it->second.champ))];
                return !league_combat() && (c.element == Element::Water || c.avatar);
            }();
            for (const auto& f : fx_draw_) {  // [U-453] every visible skill's hitbox: mine / allies' blue, enemies' red
                if (FxKind(f.kind) == FxKind::Bolt &&
                    indicators::landing_travel(fx_def(f), FxKind(f.kind), f.vstage)) continue;
                const auto colour = f.team == net.my_team ? Rgba{110, 190, 255, 200} : Rgba{255, 90, 80, 220};
                const net::NetFxPoly* poly = nullptr;
                if (Geo(f.geo) == Geo::Custom) {
                    const auto it = std::ranges::find(net.cur.fx_polys, f.id, &net::NetFxPoly::id);
                    if (it == net.cur.fx_polys.end()) continue;
                    poly = &*it;
                }
                const auto hit = net::fx_script(f, poly);
                if (geo_is_poly(hit.geo)) outline_poly(r_, view_, script_poly(hit), colour, 1.5f);
                else if (const auto fs = script_shape_at(hit, tick_f_); !fs.empty()) outline_shape(r_, view_, fs, colour, 1.5f);
            }
            for (const DrawUnit& du : draw_) {
                if (!du.u.alive) continue;
                const float reach = float(body_reach(body_by_index(du.u.body), du.u.size_pct));
                const UnitKind k = UnitKind(du.u.kind);
                if (du.u.id == net.my_unit) {  // my autoattack range (edge to edge → from my body's edge)
                    const float r = float(net.cur.me.attack_range) + reach;
                    ground_ring(r_, view_, du.x, du.y, r, {255, 255, 255, 170}, 72);
                    ground_ring(r_, view_, du.x, du.y, r + 2, {80, 80, 80, 90}, 72);
                    // [U-354] XP range: enemies dying inside it give me experience (dashed look: a thin gold ring)
                    ground_ring(r_, view_, du.x, du.y, float(rules::kXpRange), {235, 200, 90, 110}, 96);
                    if (water_user)  // [U-348] how far I can draw water from a puddle / ice / a water source
                        ground_ring(r_, view_, du.x, du.y, float(elements::kWaterSourceCells * kCellUnits), {90, 170, 255, 150}, 64);
                } else if (k == UnitKind::Champion && du.u.team == net.my_team) {  // [U-307] allies
                    ground_ring(r_, view_, du.x, du.y, float(du.u.range) + reach, {120, 190, 255, 90}, 48);
                } else if (k == UnitKind::Turret || k == UnitKind::Nexus) {  // [U-307] turrets (both teams)
                    ground_ring(r_, view_, du.x, du.y, float(du.u.range) + reach,
                                du.u.team == net.my_team ? Rgba{120, 190, 255, 120} : Rgba{255, 90, 80, 160}, 80);
                } else if (k == UnitKind::Monster || k == UnitKind::Boss) {  // [U-307] how far it chases (patience)
                    const int mi = monster_index(net::kMobNames[std::min<int>(du.u.name_id, int(std::size(net::kMobNames)) - 1)]);
                    const float patience = float(mi >= 0 ? kMonsters[std::size_t(mi)].patience : rules::kMonsterLeash);  // [U-308]
                    ground_ring(r_, view_, du.x, du.y, patience, {255, 220, 90, 110}, 72);
                }
            }
        }
    }
    if (pending_ < 0) src_x_ = src_y_ = -1;
    if (pending_ < 0 || !ui_) return;
    const SkillDef* d = skill_of(net, pending_);
    if (d && source_first(*d)) {  // [U-340] highlight the picked source / a source under the cursor
        const float cxw = view_.wx(ui_->mx), cyw = view_.wy(ui_->my);
        if (src_x_ >= 0) ground_ring(r_, view_, float(src_x_), float(src_y_), 48.f, {120, 210, 255, 230}, 32);
        else if (source_at(net, cxw, cyw, d)) ground_ring(r_, view_, cxw, cyw, 40.f, {120, 210, 255, 140}, 32);
    }
    const DrawUnit* mine = nullptr;
    for (const DrawUnit& du : draw_)
        if (du.u.id == net.my_unit) mine = &du;
    if (!d || !mine) return;
    const auto& me = net.cur.me;
    float range = float(me.s_range[pending_]);
    float width = float(me.s_width[pending_]), radius = float(me.s_radius[pending_]);
    // [U-461][U-462] a multicast: preview the NEXT cast (its own kind / size / shape / sweet spot), sized like the server does
    SkillDef staged = *d;
    if (const SkillDef::CastStage* stp = cast_stage_of(*d, std::size_t(me.recast[pending_]))) {
        const SkillDef::CastStage& st = *stp;
        staged.kind = st.kind;
        std::int64_t r = me.s_range[pending_], w = me.s_width[pending_], rd = me.s_radius[pending_];
        stage_sized(*d, st, r, w, rd);  // [U-726] the sim's rule (World::cast_sized)
        range = float(r), width = float(w), radius = float(rd);
        if (st.sweet_pct >= 0) staged.sweet_pct = st.sweet_pct;
        if (st.geo != Geo::Auto) staged.geo = st.geo;
        if (st.inner >= 0) staged.inner = st.inner;
        if (st.sweet_zone != SweetZone::Auto) staged.sweet_zone = st.sweet_zone;
        if (st.sweet_size > 0) staged.sweet_size = st.sweet_size;
    }
    d = &staged;
    const float mx = view_.wx(ui_->mx), my = view_.wy(ui_->my);
    std::int32_t ux = std::int32_t(mine->x), uy = std::int32_t(mine->y);
    // [U-450] a picked source: the skill starts THERE with +25 % range (as the server casts it)
    if (src_x_ >= 0 && (d->kind == SkillKind::Bolt || d->kind == SkillKind::Wave || d->kind == SkillKind::Cone)) {
        ux = src_x_, uy = src_y_;
        range *= 1.25f;
        line(r_, view_.sx(mine->x), view_.sy(mine->y), view_.sx(float(ux)), view_.sy(float(uy)), {120, 210, 255, 160});
    }
    auto label = [&](float wx, float wy, std::string_view t, Rgba c) {  // [U-451] what each part of the skill is
        const float lx = view_.sx(wx) - text_w(t) / 2, ly = view_.sy(wy) - 18;
        text(r_, lx + 1, ly + 1, t, {0, 0, 0});  // (a shadow: readable on any ground)
        text(r_, lx, ly, t, c);
    };
    auto tx = std::int32_t(mx), ty = std::int32_t(my);
    const Dir facing{mine->u.fx, mine->u.fy};
    if (d->aim == Aim::Facing) {
        const auto reach = std::max<std::int64_t>(1, isqrt(dist2(tx, ty, ux, uy)));
        tx = ux + std::int32_t(facing.x * reach / kOne);
        ty = uy + std::int32_t(facing.y * reach / kOne);
    }
    const auto dist = isqrt(dist2(tx, ty, ux, uy));
    const Dir dir = snap_dir(dist == 0 ? facing : dir_of(tx - ux, ty - uy), d->base_dirs);
    const float clamped = range > 0 ? std::min(float(dist), range) : 0;
    // Keep an in-range point exact. Casting only projects it when the
    // direction is snapped or the aim is clamped to maximum reach.
    const bool project = d->base_dirs || (float(dist) > range && !targeted_flip(*d));
    const auto px = range <= 0 ? ux : project ? ux + std::int32_t(std::int64_t(dir.x) * int(clamped) / kOne) : tx;
    const auto py = range <= 0 ? uy : project ? uy + std::int32_t(std::int64_t(dir.y) * int(clamped) / kOne) : ty;
    const Flow flow = flow_of(d->sub);
    const Rgba edge{255, 255, 255, 230};
    if (range > 0) ground_ring(r_, view_, float(ux), float(uy), range, {255, 255, 255, 90}, 72);
    if (pending_ == int(Slot::P) && (innate_action(d->innate) || d->disguise_ms)) {
        const Rgba gold{247, 206, 120, 236};
        if (d->disguise_ms) {
            label(mx, my, tr("Choose an ally or yourself"), gold);
        } else if (d->innate == Innate::DualPath) {
            label(mx, my, tr(mx < float(ux) ? "Melee" : "Ranged"), gold);
        } else if (d->innate == Innate::Effigy) {
            ground_ring(r_, view_, float(px), float(py), 32.f, gold, 32);
        } else if (d->innate == Innate::Possession || d->innate == Innate::TimeBank) {
            if (d->innate == Innate::Possession)
                ground_ring(r_, view_, float(ux), float(uy), float(me.attack_range + 100), {178,218,249,195}, 56);
            ground_ring(r_, view_, mx, my, 150.f, gold, 40);
        } else if (d->innate == Innate::SunDisc) {
            for (const auto& entry : draw_)
                if (entry.u.pad_model == std::uint16_t(net::InnateMarker::Ruin))
                    ground_ring(r_, view_, entry.x, entry.y, 120.f, gold, 40);
        }
        return;
    }
    if (pending_ == int(Slot::Q) && me.innate_kind == std::uint8_t(Innate::Arsenal)) {
        const int weapon = net::innate_value(me.innate_value) >> 8;
        if (weapon == Arsenal::Siphon) {
            ground_ring(r_, view_, float(ux), float(uy), 550.f, {156,242,219,223}, 64);
            return;
        }
        if (weapon == Arsenal::Gravity) {
            for (const auto& entry : draw_)
                if (net::owns_mark(entry.u.pad_model, net::kMarkGravity))
                    ground_ring(r_, view_, entry.x, entry.y, 75.f, {204,161,250,245}, 32);
            return;
        }
        if (weapon == Arsenal::Disc) {
            ground_ring(r_, view_, float(px), float(py), 55.f, edge, 32);
            ground_ring(r_, view_, float(px), float(py), 550.f, {146,224,255,190}, 56);
            return;
        }
        if (weapon == Arsenal::Flame) {
            // Same tan(half-angle) and radius as the cone contact test.
            const float axis = std::atan2(float(dir.y),float(dir.x));
            const float half = std::atan(.36f);
            const auto corner = [&](float angle) {
                return std::pair{view_.sx(float(ux)+650.f*std::cos(angle)), view_.sy(float(uy)+650.f*std::sin(angle))};
            };
            const auto center = std::pair{view_.sx(float(ux)),view_.sy(float(uy))};
            auto last = center;
            for (int j = 0; j <= 24; ++j) {
                const auto point = corner(axis + half * (float(j) / 12.f - 1.f));
                line(r_, last.first, last.second, point.first, point.second, edge);
                last = point;
            }
            line(r_, last.first, last.second, center.first, center.second, edge);
            return;
        }
    }

    // [U-720] the numbers the cast will give its effect: the sim's own rule (cast_shape), not a minimum of the preview's
    const CastShape cs = cast_shape(d->kind, d->beam_length > 0 ? d->beam_length : std::int64_t(range), std::int64_t(width), std::int64_t(radius));
    if (d->kind == SkillKind::Dash && d->dash_landing && radius > 0) {
        const auto landing = fx_shape_now(FxKind::Burst, px, py, int(radius), 0, 0, dir, flow, 1, std::uint8_t(Geo::Circle));
        fill_shape(r_, view_, landing, {255, 255, 255, 40});
        outline_shape(r_, view_, landing, edge, 2);
        return;
    }
    if (d->targeted && ((d->kind == SkillKind::Dash && d->dash_target_only) ||
                        (league_combat() && d->kind == SkillKind::Bolt && !d->ally))) {
        // Target-locked delivery has no free-aim corridor. Mark only the
        // visible body under the cursor, using the same picking rules as cast.
        const int side = target_side_of(*d);
        const bool allies = side == 1 || side == 3 || (side == 2 && allows(Mech::AllyTargets));
        const auto* t = side == 3 ? mine : unit_at(mx, my, !allies, champs_only());
        if (t && !(t->u.vis & (net::kVisShimmer | net::kVisObscured)) &&
            (side != 1 || t->u.team == net.my_team)) {
            const auto body = place_body(body_by_index(t->u.body), int(t->x), int(t->y),
                                         {t->u.fx, t->u.fy}, t->u.walk, t->u.size_pct);
            outline_shape(r_, view_, body, edge, 2);
        }
        return;
    }
    Shape s;
    switch (d->kind) {
        case SkillKind::Bolt: case SkillKind::Dash: case SkillKind::Tornado: case SkillKind::Lantern: {
            const float len = d->kind == SkillKind::Dash ? float(dash_distance(int(range), int(dist))) :
                              d->kind == SkillKind::Lantern ? clamped : range;
            const std::int32_t ex = ux + std::int32_t(float(dir.x) / kOne * len), ey = uy + std::int32_t(float(dir.y) / kOne * len);
            const float hw = float(cs.radius);
            const Dir side{-dir.y, dir.x};
            for (float sg : {-1.f, 1.f})
                line(r_, view_.sx(float(ux) + sg * hw * float(side.x) / kOne), view_.sy(float(uy) + sg * hw * float(side.y) / kOne),
                     view_.sx(float(ex) + sg * hw * float(side.x) / kOne), view_.sy(float(ey) + sg * hw * float(side.y) / kOne), {255, 255, 255, 140});
            s = fx_shape_now(cs.kind, ex, ey, cs.radius, 0, 0, dir, flow, 1);
            break;
        }
        case SkillKind::Wave: {
            const std::int32_t ex = ux + std::int32_t(float(dir.x) / kOne * range), ey = uy + std::int32_t(float(dir.y) / kOne * range);
            s = fx_shape_now(FxKind::Wave, ex, ey, cs.radius, cs.width, 0, dir, flow, 1);
            const Shape start = fx_shape_now(FxKind::Wave, ux, uy, cs.radius, cs.width, 0, dir, flow, 1);
            outline_shape(r_, view_, start, {255, 255, 255, 120});
            break;
        }
        case SkillKind::Cone: {
            s = fx_shape_now(FxKind::Cone, ux, uy, 0, std::int32_t(width), std::int32_t(range), dir, flow, 1);
            // [U-451] fire cones leave burning ground (and burn trees): show that second part too
            const bool burns = d->burns_ground >= 0 ? d->burns_ground > 0 : base_element(d->sub) == Element::Fire || d->sub == SubElement::Lava;
            if (burns && !league_combat()) {
                if (d->geo == Geo::Auto) fill_shape(r_, view_, s, {255, 120, 40, 50});
                label(float(ux) + float(dir.x) / kOne * range * 0.7f, float(uy) + float(dir.y) / kOne * range * 0.7f,
                      d->cc == StatusKind::Burn ? tr("burning ground + burn") : tr("burning ground"), {255, 170, 90, 255});
            }
            break;
        }
        case SkillKind::Burst: case SkillKind::Field: case SkillKind::Heal: case SkillKind::Pillar: case SkillKind::MoveWater:
            s = fx_shape_now(cs.kind, range > 0 ? px : ux, range > 0 ? py : uy,
                             d->kind == SkillKind::Pillar || d->kind == SkillKind::MoveWater ? std::int32_t(std::max(radius, 48.f)) : cs.radius, 0, 0, dir, flow, 1);
            if (d->kind == SkillKind::Pillar) label(float(px), float(py), tr("pillar: enemies thrown up (allies never)"), {230, 210, 160, 255});
            if (!league_combat() && d->kind == SkillKind::MoveWater) label(float(px), float(py), tr("the water lands here (a source)"), {140, 210, 255, 255});
            if (!league_combat() && d->kind == SkillKind::Field && d->sub == SubElement::Lava) label(float(px), float(py), tr("lava pool"), {255, 150, 80, 255});
            break;
        case SkillKind::Boulder: {
            // [U-450][U-451] where the stone is lifted (beside me / at the cursor) and how far it can be thrown from there
            std::int32_t bx = px, by = py;
            if (d->lift_beside) {
                const float off = 40.f + width / 2;
                bx = ux + std::int32_t(float(dir.x) / kOne * off), by = uy + std::int32_t(float(dir.y) / kOne * off);
            }
            s = fx_shape_now(cs.kind, bx, by, cs.radius, 0, 0, dir, flow, 1);
            if (d->casts > 1) {
                ground_ring(r_, view_, float(bx), float(by), range, {255, 210, 150, 110}, 64);
                label(float(bx), float(by), tr("lift — then throw within the ring"), {255, 220, 160, 255});
            } else {
                label(float(bx), float(by), tr("a lifted stone (pushable)"), {255, 220, 160, 255});
            }
            break;
        }
        case SkillKind::StonePush: {  // [U-450] from the stone that will fly (the picked / nearest lifted one) to the cursor
            float sx0 = src_x_ >= 0 ? float(src_x_) : -1, sy0 = float(src_y_);
            if (sx0 < 0) {
                float best = 1e18f;
                for (const auto& f : fx_draw_)
                    if (f.kind == std::uint8_t(FxKind::Boulder)) {
                        const float dd = (float(f.x) - mine->x) * (float(f.x) - mine->x) + (float(f.y) - mine->y) * (float(f.y) - mine->y);
                        if (dd < best && dd <= range * range) best = dd, sx0 = float(f.x), sy0 = float(f.y);
                    }
            }
            if (sx0 >= 0) {
                line(r_, view_.sx(sx0), view_.sy(sy0), view_.sx(mx), view_.sy(my), edge);
                ground_ring(r_, view_, sx0, sy0, width / 2 + 6, edge, 24);
                label(sx0, sy0, tr("this stone flies"), {255, 220, 160, 255});
            } else {
                label(mx, my, tr("no lifted stone in reach"), {255, 140, 120, 255});
            }
            break;
        }
        case SkillKind::Wall: {
            const Dir along{-dir.y, dir.x};
            const float L = radius > 0 ? radius : width;
            if (radius > 0) {
                ground_ring(r_, view_, float(px), float(py), L, edge, 48);
            } else {  // [U-450] the real pieces: 100 long, their thickness (metal: one thin piece; drawn walls: thin)
                const bool metal = d->sub == SubElement::Metal || d->sub == SubElement::MetalArmor;
                const int n = d->wall_segs ? d->wall_segs : metal ? 1 : std::max(1, int((L + 50) / 100));
                const float thick = float(d->wall_thick ? d->wall_thick : (metal || d->control == 2) ? 1 : 2) * 33.f;
                for (int i = 0; i < n; ++i) {
                    const float off = float(2 * i - (n - 1)) * 50.f;
                    const float cx = float(px) + float(along.x) / kOne * off, cy = float(py) + float(along.y) / kOne * off;
                    Shape seg;
                    for (int k = -2; k <= 2; ++k)
                        seg.add(Circle{std::int32_t(cx + float(along.x) / kOne * float(k) * 22), std::int32_t(cy + float(along.y) / kOne * float(k) * 22),
                                       std::int32_t(thick / 2)});
                    fill_shape(r_, view_, seg, {255, 255, 255, 40});
                    outline_shape(r_, view_, seg, edge, 1.5f);
                }
                label(float(px), float(py), std::format("{} × 100 · {} {}", n, int(thick), tr("thick")), {230, 230, 230, 255});
            }
            break;
        }
        case SkillKind::Shield:  // [U-508] an ally shield: where it lands
            if (d->ally) ground_ring(r_, view_, float(px), float(py), radius > 0 ? radius : 40.f, {120, 220, 255, 230}, 48);
            break;
        case SkillKind::Blink: ground_ring(r_, view_, float(px), float(py), 30, edge); break;
        case SkillKind::Bloodbend: text(r_, ui_->mx + 12, ui_->my, tr("click an enemy"), edge); break;
        default: break;
    }
    // [U-462] a chosen shape rule replaces the kind's usual shape (from the caster or at the aimed point)
    const FxKind fk = cs.kind;
    const bool caster = fk == FxKind::Cone || from_caster(fk, d->geo);
    const std::int32_t ax = caster || range <= 0 ? ux : px, ay = caster || range <= 0 ? uy : py;
    if (d->geo != Geo::Auto)
        s = fx_shape_now(fk, ax, ay, cs.radius, std::int32_t(width), std::int32_t(range), dir, flow, 1, std::uint8_t(d->geo), d->inner);
    if (geo_is_poly(d->geo)) {  // [U-510] the exact polygon
        const Poly pl = fx_poly(fk, ax, ay, cs.radius, std::int32_t(width), std::int32_t(range), dir, d->geo, d->poly.data(), d->npoly, d->inner);
        fill_poly(r_, view_, pl, {255, 255, 255, 40});
        outline_poly(r_, view_, pl, edge, 2);
        if ((d->sweet_pct > 0 || d->cc_sweet_only) && from_caster(fk, d->geo) && d->sweet_zone != SweetZone::Tip) {
            const auto sw = sweet_band(pl, sweet_zone_for(fk, d->geo, d->sweet_zone), d->sweet_size, d->sweet_from, ax, ay, dir, std::int32_t(range));
            if (sw.n) {
                fill_poly(r_, view_, sw, {255, 152, 64, 60});
                outline_poly(r_, view_, sw, {255, 196, 114, 230}, 1.5f);
                float cx = 0, cy = 0;
                for (int i = 0; i < sw.n; ++i) cx += float(sw.x[i]), cy += float(sw.y[i]);
                label(cx/sw.n, cy/sw.n, d->sweet_pct ? std::format("+{}%", d->sweet_pct) : tr("Control zone"), {255, 212, 150, 255});
            }
            return;
        }
    } else if (!s.empty()) {
        fill_shape(r_, view_, s, {255, 255, 255, 40});
        outline_shape(r_, view_, s, edge, 2);  // exact edges of the skill [U-131]
        if (d->geo == Geo::Ring && d->inner > 0) ground_ring(r_, view_, float(ax), float(ay), float(d->inner), {255, 255, 255, 160}, 40);
    }
    if ((d->sweet_pct > 0 || d->cc_sweet_only) && !s.empty()) {
        const SweetZone z = sweet_zone_for(fk, d->geo, d->sweet_zone);
        const int sz = sweet_size_for(z, d->sweet_size);
        Shape sw;
        float lx = float(ax), ly = float(ay);
        if (z == SweetZone::Tip) {  // a projectile: the last part of its flight
            const float from = range * float(100 - sz) / 100.f;
            sw = fluid_line(ux + std::int32_t(float(dir.x) / kOne * from), uy + std::int32_t(float(dir.y) / kOne * from), dir,
                            std::max(1, std::int32_t(range * float(sz) / 100.f)), std::max(16, std::int32_t(width)), Flow::Plain, 0, 0);
            lx = float(ux) + float(dir.x) / kOne * (range - range * float(sz) / 200.f), ly = float(uy) + float(dir.y) / kOne * (range - range * float(sz) / 200.f);
        } else {
            sw = sweet_shape(fk, d->geo, z, sz, ax, ay, cs.radius, std::int32_t(width), std::int32_t(range), dir, d->sweet_from);
            if (!sw.empty()) lx = float(sw.c[sw.n / 2].x), ly = float(sw.c[sw.n / 2].y);
        }
        if (!sw.empty()) {
            fill_shape(r_, view_, sw, {255, 80, 220, 60});
            outline_shape(r_, view_, sw, {255, 120, 230, 230}, 1.5f);
            label(lx, ly, d->sweet_pct ? std::format("+{}%", d->sweet_pct) : tr("Control zone"), {255, 140, 235, 255});
        }
    }
}

void GameView::draw_hud(NetClient& net, double now_s, Ui& ui) {
    draw_smite_hud(net);  // [U-690] (sec-smite) the Smite section's numbers
    const Snapshot& cur = net.cur;
    const auto& me = cur.me;
    const float W = view_.sw, H = view_.sh;
    const double since = now_s - cur.arrived;
    const std::int64_t now_ms = cur.now_ms + std::int64_t(since * 1000);
    const SkyState sky = map_sky(net.start_ms + now_ms);
    const auto it = net.roster.find(net.my_unit);
    const ChampionDef* cd = it != net.roster.end() ? &champions()[std::size_t(it->second.champ)] : nullptr;
    const Element my_el = cd ? cd->element : Element::None;

    sky_mods_ = env_modifiers(my_el, sky);
    // top-right: time, sky, score [U-30..U-35][U-107][U-122..U-126][U-206]
    const float bx0 = W - 480;
    const bool show_sky = sky_enabled();
    const float top_h = show_sky ? 65.f : 46.f;
    fill_rect(r_, bx0, 0, 480, top_h, hex(0x0b1a25, 238));
    fill_rect(r_, bx0, top_h - 1, 480, 1, hex(0x486878));
    const bool two_teams = !cur.has_mode || cur.mode.teams <= 2;
    const auto clock = mmss(now_ms);
    text(r_, bx0+10, 7, clock, hex(0xf6edd8), 1.65f);
    if (two_teams) {
        const float bar = bx0 + 26 + text_w(clock, 1.65f);
        fill_rect(r_, bar, 4, 1, 17, hex(0x57747f));
        const auto fire = std::format("{}  {}", league_combat() ? team_display_name(0) : tr("Fire"), cur.kills[0]);
        text_fit(r_, bar+14, 7, fire, 120, mixc(team_colour(0), hex(0xffedcd), 48), 1.5f);
        const float sep = bar + 26 + std::min(120.f, text_w(fire, 1.5f));
        fill_circle(r_, sep, 13, 1.6f, hex(0xdac6a0));
        text_fit(r_, sep+13, 7, std::format("{}  {}", cur.kills[1], league_combat() ? team_display_name(1) : tr("Earth")), W-sep-112,
                 mixc(team_colour(1), hex(0xdafff4), 48), 1.5f);
    }
    if (show_sky) {
        const NextEvent nx = next_sky_event(net.start_ms + now_ms);
        const auto outlook = std::format("{} {:02}:{:02}   ·   {} {}%{}", sky.is_day ? tr("day") : tr("night"), sky.minute_of_day / 60,
                                        sky.minute_of_day % 60, tr("sight"), vision_range_pct(sky),
                                        nx.name.empty() ? std::string() : std::format("   ·   {} {} {}", tr("next"), nx.name, mmss(nx.in_ms)));
        text_fit(r_, bx0+10, 28, outlook, 460, hex(0xb9cfd2), 1.06f);
    }
    {
        // Reserve separate spans for sky effects and performance counters.
        float cx = bx0 + 10;
        std::string stats;
        for (const auto& score : cur.scores)
            if (score.id == net.my_unit) stats = std::format("CS {}", score.cs);
        if (set_.show_perf || set_.dev_mode)
            stats = std::format("{:.0f} ms   {} {:.2f} ms   {:.0f} fps   {}", net.ping_ms, tr("server"), cur.server_tick_cs / 100.0,
                                frame_ms_ > 0 ? 1000.0 / frame_ms_ : 0.0, stats);
        const float right = std::min(206.f, text_w(stats,.95f));
        text_fit(r_, W-10-right, top_h - 18, stats, right, hex(0xb7c9cd), .95f);
        float wanted = 0;
        for (const auto& m : sky_mods_) wanted += text_w(m.name)+14;
        const float ratio = std::min(1.f,(450-right)/std::max(1.f,wanted));
        const ModView* hov = nullptr;
        float hov_x = 0;
        for (const ModView& m : sky_mods_) {
            const float cw = (text_w(m.name)+14)*ratio-4;
            if (cw <= 0) continue;
            fill_rect(r_, cx, 43, cw, 16, mixc(m.colour, hex(0x122431), m.minor ? 83 : 63));
            fill_rect(r_, cx, 43, 2, 16, m.minor ? hex(0x6a8e9b) : hex(0xffce70));
            text_fit(r_, cx + 5, 47, m.name, cw-8, hex(m.minor ? 0xb7cbd4 : 0xffefda));
            if (hover(ui_ ? *ui_ : ui, cx, 43, cw, 16)) hov = &m, hov_x = cx;
            cx += cw + 4;
        }
        if (hov) {
            const TipLayer on_top(*this);
            const float tw = std::min(370.f, text_w(hov->detail)+20);
            const float tx = std::min(hov_x, W-tw-4);
            const auto lines = wrap_lines(hov->detail, tw-18);
            const float th = 12 + 17 * float(lines.size());
            fill_rect(r_,tx,66,tw,th,hex(0x0c1a25,250));
            rect(r_,tx,66,tw,th,hov->colour);
            float ty = 73;
            for (const auto& row : lines) text(r_,tx+9,ty,row,hex(0xe4eeed)), ty += 17;
        }
    }
    // [U-635] control by the face is alive: the arrows it holds, "face lost" (small, above the chat); [U-704] the way the champion goes, the
    // hands next to the face (Options can hide each); [U-705] what the voice control hears
    {
        const float fy0 = H - 330, sz = 92;
        float fx = 8;
        if (set_.face_on && set_.face_indicator) face_.draw(r_, fx, fy0, sz, now_s), fx += sz + 6;
        if (set_.face_on && set_.hands_on && set_.hands_indicator && face_.hands_running()) face_.draw_hands(r_, fx, fy0, 86, sz, now_s), fx += 2 * 86 + 12;
        if (set_.voice_keys_on) {
            const int said = voice_keys_.said;
            voice_keys_.draw(r_, fx, fy0, 184, now_s, said >= 0 ? tr(do_name(set_.voice_keys_do[std::size_t(said)])) : std::string());
            fx += 190;
        }
        if (set_.face_on && set_.face_indicator) {
            if (const std::string hint = face_.hint(now_s); !hint.empty()) text(r_, fx, fy0 + 30, hint, {255, 230, 120});
            else if (!face_.problem().empty() && !face_.running()) text(r_, fx, fy0 + 30, tr(face_.problem()), {255, 170, 130});
        }
    }
    // kill feed under it
    const SDL_FRect altar_ribbon = altar_ribbon_bounds(net);
    const float altar_feed_end = altar_feed_bottom(net);
    const float feed_end = altar_feed_end > 0 ? altar_feed_end : std::min(236.f, H - 112);
    float fy = 72;
    for (auto itf = net.feed.rbegin(); itf != net.feed.rend() && fy < feed_end; ++itf, fy += 17) {
        const std::string& ftext = tr_feed(itf->text);
        const bool beside_ribbon = altar_ribbon.w > 0 && (fy - 3 < altar_ribbon.y + altar_ribbon.h || now_s - announce_t_ <= 2.6);
        const float feed_w = beside_ribbon ? W - altar_ribbon.x - altar_ribbon.w - 24 : W - 56;
        const auto line = fit_text(ftext, std::min(feed_w, 505.f));
        const float tw = text_w(line);
        fill_rect(r_, W-tw-20, fy-3, tw+14, 16, hex(0x081821, 206));
        text(r_, W-tw-13, fy, line, hex(0xffeed6));
    }
    // Chat stays legible on snow and light stone. Don't repeat the system
    // channel as a second sender name for server announcements.
    const float room = std::min(W-250, 504.f);
    float cy = H - 244;
    if (set_.show_chat)
        for (std::size_t i = net.chat.size() > 8 ? net.chat.size()-8 : 0; i < net.chat.size(); ++i) {
            const ChatLine& c = net.chat[i];
            if (set_.muted_text(c.from) || (now_s-c.born > 20 && !chat_open_)) continue;
            const Rgba col = c.channel == net::Chat::Team ? hex(0x9bdcff) : c.channel == net::Chat::All ? hex(0xffffff)
                           : c.channel == net::Chat::Whisper ? hex(0xefafff) : c.channel == net::Chat::System ? hex(0xffda8b) : hex(0xc3ffda);
            const bool sys = c.channel == net::Chat::System, echo = c.channel == net::Chat::Whisper && c.from.starts_with("to ");
            const auto prefix = sys && (c.from.empty() || c.from == "server") ? std::string{} :
                                std::format("[{}] {}: ",tr(net::chat_name(c.channel)),sys || echo ? tr_server(c.from) : c.from);
            const auto line = fit_text(prefix+(sys ? tr_server(c.text) : c.text),room);
            fill_rect(r_,7,cy-3,text_w(line)+16,16,hex(0x071620,197));
            text(r_,15,cy,line,col);
            cy += 16;
        }
    if (chat_open_) {
        fill_rect(r_, 7, H-270, room+16, 20, hex(0x071620,240));
        text(r_, 15, H-265, fit_text("> "+chat_text_+"_",room), hex(0xffffff));
    }

    // bottom panel: icon, stats, skills, bars, items, buttons → client/hud.cpp [U-166..U-170]
    const float py = H - 110;
    const net::NetUnit* mu = nullptr;
    for (const auto& u : cur.units)
        if (u.id == net.my_unit) mu = &u;
    if (net.spectator) show_shop_ = false, draw_watch_panel(net, now_ms, ui);  // [U-584]
    else draw_bottom_panel(net, now_s, ui);
    if (!net.spectator) {  // [U-366] my jungle buff, [U-339] the Avatar's carried water — one line over the minimap
        std::string extra;
        static const char* kBuff[] = {"", "Ember (autos burn + slow)", "Wan Shi Tong's Wisdom (regen +50 %, cooldowns -10 %)"};
        if (me.jbuff > 0 && me.jbuff < 3 && me.jbuff_ms > 0) extra += std::format("{} {}:{:02}   ", tr(kBuff[me.jbuff]), me.jbuff_ms / 60'000, me.jbuff_ms / 1000 % 60);
        if (!league_combat() && me.water_max > 0) extra += std::format("{} {}/{}", tr("water"), me.water / 100, me.water_max / 100);
        if (me.position < 5) {  // [sec-roles] [U-687] League: my position and its trial, the jungle's offerings, the support quest
            const int p = me.position;
            if (!extra.empty()) extra += "   ";
            extra += tr(lol::kPositionNames[p]);
            if (p == int(lol::Position::Jungle) && me.pet) {
                extra += " · ";
                extra += me.smite_stage >= 2 && me.pet > 0 && me.pet < 4 ? tr(lol::kPetBuffNames[me.pet]) : std::format("{} {}/35", tr("offerings"), int(me.treats));
                if (me.stored) extra += std::format(" (+{})", int(me.stored));
                if (me.pet == 3 && me.smite_stage >= 2) extra += std::format(" {} {}", tr("embers"), me.embers);
            } else if (p == int(lol::Position::Support) && (me.quest_need || me.trial_done)) {
                extra += " · ";
                extra += me.trial_done ? tr("quest done") : std::format("{} {}/{}", tr("quest gold"), me.quest_gold, me.quest_need);
                extra += std::format(" · {} {}/3", tr("Shared Bounty"), int(me.riches));
            } else if (me.trial_need > 0) {
                extra += " · ";
                extra += me.trial_done ? tr(lol::kTrials[p].name) + " — " + tr("done") : std::format("{} {}/{}", tr(lol::kTrials[p].name), me.trial / 100, me.trial_need / 100);
            }
        }
        if (!extra.empty()) {
            if (set_.minimap && map_frame_.custom()) {
                const auto mini = mini_rect();
                const float y = H < 480 ? mini.y + mini.h + 4 : mini.y - 20;
                text_fit(r_, mini.x, y, extra, mini.w, {170, 220, 255});
            } else text(r_, W - text_w(extra) - 12, H - 200 - 150 - 24, extra, {170, 220, 255});
        }
    }

    // minimap [U-99]
    if (set_.minimap) {
        const auto [mx, my, mw, mh] = mini_rect();
        const SDL_FRect md{mx, my, mw, mh};
        const SDL_FRect src{float(map_frame_.left),float(map_frame_.top),float(map_frame_.width),float(map_frame_.height)};
        // Turning cameras replace view_ with an unflipped cursor projection.
        // Use the player's chosen side for both the panel and its inverse.
        const bool flip = cam3d_.on ? classic_view_.flip : view_.flip;
        const double rot = flip ? 180.0 : 0.0;
        if (map_tex_) SDL_RenderTextureRotated(r_, map_tex_, &src, &md, rot, nullptr, SDL_FLIP_NONE);
        if (fog_tex_) SDL_RenderTextureRotated(r_, fog_tex_, &src, &md, rot, nullptr, SDL_FLIP_NONE);
        const float sc = mw / float(map_frame_.width * kCellUnits);
        auto mmx = [&](float wx) { return mx + map_frame_.projected(wx, false, flip) * sc; };
        auto mmy = [&](float wy) { return my + map_frame_.projected(wy, true, flip) * sc; };
        const SDL_Rect clip{int(mx), int(my), int(std::ceil(mw)), int(std::ceil(mh))};
        SDL_SetRenderClipRect(r_, &clip);
        // Only public capture state enters these markers. Keep champion
        // portraits above the rings even on a crowded point.
        if (map_frame_.sites) for (const auto& point : cur.points) {
            const float x = mmx(float(point.x)), y = mmy(float(point.y));
            const float radius = std::clamp(float(mode_rules()[MK::CapRadius]) * sc, 3.5f, 9.f);
            const Rgba team = point.owner < 2 ? team_colour(point.owner) : Rgba{173,193,201};
            fill_circle(r_, x, y, radius + 1.5f, {13,17,28,234}, 20);
            circle(r_, x, y, radius, team, 20);
            if (point.sealed_s) fill_rect(r_, x - 1.5f, y - 1.5f, 3, 3, team);
            if (!point.sealed_s && point.pct && point.toward < 2) {
                const float fill = 2 * radius * float(point.pct) / 100.f;
                fill_rect(r_, x-radius, y+radius+2, 2*radius, 2, {12,16,24});
                fill_rect(r_, x-radius, y+radius+2, fill, 2, team_colour(point.toward));
            }
        }
        for (const DrawUnit& du : draw_) {
            if (!du.u.alive || du.u.kind == std::uint8_t(UnitKind::Champion)) continue;
            // [U-695] the Dota-like map objects: their own colour in a ring of their team's (grey: nobody's), bigger than a minion
            if (du.u.kind == std::uint8_t(UnitKind::Minion) && du.u.name_id > 0) {
                static constexpr std::pair<std::string_view, Rgba> kObj[] = {{"eye_of_wan_shi_tong", {255, 210, 90}}, {"watchtower_camp", {235, 235, 235}},
                                                                            {"spirit_lotus_pond", {255, 150, 210}}, {"nation_banner", {255, 120, 60}}, {"shrine", {120, 230, 140}}};
                const std::string id = model_id(du.u);
                if (const auto o = std::ranges::find(kObj, std::string_view(id), &std::pair<std::string_view, Rgba>::first); o != std::end(kObj)) {
                    fill_circle(r_, mmx(du.x), mmy(du.y), 3.6f, du.u.team == 2 ? Rgba{120, 120, 120} : team_colour(du.u.team), 10);
                    fill_circle(r_, mmx(du.x), mmy(du.y), 2.3f, o->second, 10);
                    continue;
                }
            }
            const float rr = du.u.kind == std::uint8_t(UnitKind::Minion) ? 1.5f : 3.f;
            fill_circle(r_, mmx(du.x), mmy(du.y), rr, team_colour(du.u.team), 8);
        }
        if (set_.show_paths)  // [U-203]
            for (const auto& p : cur.paths)
                for (int i = 0; i + 1 < p.n; ++i)
                    line(r_, mmx(float(p.pts[i][0] * kCellUnits)), mmy(float(p.pts[i][1] * kCellUnits)), mmx(float(p.pts[i + 1][0] * kCellUnits)),
                         mmy(float(p.pts[i + 1][1] * kCellUnits)), p.unit == net.my_unit ? Rgba{255, 255, 255, 160} : Rgba{110, 220, 120, 45});  // [U-582] allies very faint
        for (const auto& g : cur.ghosts)  // [U-235] falcon report: grey border enemies, green allies
            if (g.kind == std::uint8_t(UnitKind::Champion) && g.champ >= 0) {
                draw_icon(g.champ, mmx(float(g.x)) - 7, mmy(float(g.y)) - 7, 14, true);
                rect(r_, mmx(float(g.x)) - 8, mmy(float(g.y)) - 8, 16, 16, g.team == net.my_team ? Rgba{90, 220, 110} : Rgba{150, 150, 150});
            }
        for (const DrawUnit& du : draw_) {  // [U-236] champion icons at a sensible size
            if (!du.u.alive || du.u.kind != std::uint8_t(UnitKind::Champion) || du.u.champ < 0) continue;
            const float s2 = 18;
            draw_icon(du.u.champ, mmx(du.x) - s2 / 2, mmy(du.y) - s2 / 2, s2, false);
            rect(r_, mmx(du.x) - s2 / 2 - 1, mmy(du.y) - s2 / 2 - 1, s2 + 2, s2 + 2,
                 du.u.id == net.my_unit ? Rgba{255, 230, 60} : du.u.team == net.my_team ? Rgba{90, 200, 255} : Rgba{230, 70, 60});
        }
        for (const auto& c : cur.camps) {  // [U-365][U-411] camp timers on the minimap only, and only while Tab is held
            const float cx = mmx(float(c.x * kCellUnits + 16)), cy = mmy(float(c.y * kCellUnits + 16));
            if (c.flags & net::kCampObjective) {  // [U-689] [sec-epic] an objective: its icon (the next drake's kind), its timer
                if (!show_score_) continue;  // [U-750] epic monsters on the minimap only while Tab is held
                const std::string id = Resources::slug(net::kMobNames[std::min<int>(c.name_id, int(std::size(net::kMobNames)) - 1)]);
                const float is = c.epic == 2 + int(ObjKind::Scuttler) || c.epic == 2 + int(ObjKind::Grubs) ? 11.f : 15.f;
                const bool mine_bounty = (c.flags & (net.my_team == 0 ? net::kCampBountyFire : net::kCampBountyEarth)) != 0;
                if (mine_bounty) fill_circle(r_, cx, cy, is / 2 + 3, {255, 205, 60, 230}, 16);  // [Bounty] a golden outline
                draw_obj_icon(id, cx - is / 2, cy - is / 2, is, c.respawn_s > 0);
                std::string t;
                if (c.respawn_s > 0) t = c.respawn_s >= 60 ? std::format("{}:{:02}", c.respawn_s / 60, c.respawn_s % 60) : std::format("{}", c.respawn_s);
                if (!t.empty()) {
                    fill_rect(r_, cx - text_w(t, 0.75f) / 2 - 1, cy + is / 2, text_w(t, 0.75f) + 2, 9, {0, 0, 0, 170});
                    text(r_, cx - text_w(t, 0.75f) / 2, cy + is / 2 + 1, t, (c.flags & net::kCampComing) ? Rgba{255, 240, 120} : Rgba{255, 210, 80}, 0.75f);
                }
                continue;
            }
            if (!show_score_) continue;
            if (c.respawn_s == 0) {
                if (c.epic) circle(r_, cx, cy, 5, {255, 210, 80, 230}, 12);
                continue;
            }
            circle(r_, cx, cy, c.epic ? 5.f : 3.f, {150, 150, 150, 200}, 10);
            const std::string t = c.respawn_s >= 60 ? std::format("{}:{:02}", c.respawn_s / 60, c.respawn_s % 60) : std::format("{}", c.respawn_s);
            text(r_, cx - text_w(t, 0.75f) / 2, cy + 4, t, c.epic ? Rgba{255, 210, 80} : Rgba{210, 210, 210}, 0.75f);
        }
        if (cur.objectives.on && cur.objectives.bounty[std::size_t(net.my_team) & 1]) {  // [U-689] [sec-epic] the Spoils are on: a money bag
            const std::string sp = tr("Spoils");
            fill_rect(r_, mx + mw - text_w(sp, 0.75f) - 18, my + mh - 12, text_w(sp, 0.75f) + 16, 11, {60, 40, 0, 210});
            fill_circle(r_, mx + mw - text_w(sp, 0.75f) - 12, my + mh - 6, 4, {255, 205, 60, 255}, 10);
            text(r_, mx + mw - text_w(sp, 0.75f) - 6, my + mh - 10, sp, {255, 220, 120}, 0.75f);
        }
        if (net.have_snapshot && cur.me.scan_active_ms > 0) {  // [sec-dota] [U-692] my team's Spirit Sight: red = enemy champions inside
            const Rgba c = cur.me.scan_found ? Rgba{255, 70, 60, 230} : Rgba{120, 220, 255, 200};
            circle(r_, mmx(float(cur.me.scan_x)), mmy(float(cur.me.scan_y)), float(cur.me.scan_radius) * sc, c, 24);
        }
        for (const auto& p : cur.pings)  // [U-246]
            if (cur.now_ms - p.ms < 4'500) circle(r_, mmx(float(p.x)), mmy(float(p.y)), 6 + float((cur.now_ms - p.ms) % 1'000) / 100.f, {255, 230, 90, 220}, 12);
        {  // [U-389] the camera frame stays inside the minimap (far zoom made it huge)
            if (cam3d_.on && r3d_) {  // [U-703] the turning cameras: what the 3D camera sees of the ground (the flat aiming view's box was another place)
                const float ground = r3d_->terrain().height(cam3d_.ex, cam3d_.ey), reach = 6000.f;
                std::vector<std::pair<float, float>> pts;
                const auto at = [&](float px, float py) {
                    const r3d::Ray ray = cam3_.ray(px, py);
                    float t = ray.d.y < -1e-4f ? (ground - ray.o.y) / ray.d.y : reach;
                    if (t < 0 || t > reach) t = reach;  // (above the horizon: as far as the frame reaches)
                    pts.push_back({mmx(ray.o.x + ray.d.x * t), mmy(ray.o.z + ray.d.z * t)});
                };
                constexpr int kSteps = 8;
                for (int i = 0; i < kSteps; ++i) at(view_.sw * float(i) / kSteps, 0);
                for (int i = 0; i < kSteps; ++i) at(view_.sw, view_.sh * float(i) / kSteps);
                for (int i = 0; i < kSteps; ++i) at(view_.sw * float(kSteps - i) / kSteps, view_.sh);
                for (int i = 0; i < kSteps; ++i) at(0, view_.sh * float(kSteps - i) / kSteps);
                for (std::size_t i = 0; i < pts.size(); ++i) {
                    const auto& [ax, ay] = pts[i];
                    const auto& [bx, by] = pts[(i + 1) % pts.size()];
                    line(r_, ax, ay, bx, by, {255, 255, 255, 180});
                }
            } else {
                rect(r_, std::min(mmx(view_.wx(0)), mmx(view_.wx(view_.sw))), std::min(mmy(view_.wy(0)), mmy(view_.wy(view_.sh))),
                     view_.sw / view_.zoom * sc, view_.sh / (view_.zoom * view_.gy) * sc, {255, 255, 255, 180});
            }
            SDL_SetRenderClipRect(r_, nullptr);
        }
        rect(r_, mx, my, mw, mh, {140, 140, 160});
        // [U-389] the shop window lies over the minimap on small screens: its clicks belong to the shop
        const float shop_w = std::min(W - 80, 1100.f), shop_h = ItemBrowser::match_height(H);
        const bool over_shop = show_shop_ && hover(ui, shop_x_, shop_y_ - 24, shop_w, shop_h + 24);
        if (!over_shop && hover(ui, mx, my, mw, mh)) {
            const float wx = map_frame_.world((ui.mx - mx) / sc, false, flip);
            const float wy = map_frame_.world((ui.my - my) / sc, true, flip);
            if (ui.clicked && scan_arm_) {  // [sec-dota] Spirit Sight aimed on the minimap
                net.send_cmd({.kind = CmdKind::Scan, .x = std::int32_t(wx), .y = std::int32_t(wy)});
                scan_arm_ = false, ui.clicked = false;
            }
            if (ui.clicked) {
                cam_lock_ = false;
                view_.cx = classic_view_.cx = wx;  // ([U-706] classic_view_: the camera's own place while a turning camera left an aiming view)
                view_.cy = classic_view_.cy = wy;
                cam_free_x_ = wx, cam_free_y_ = wy, cam_free_set_ = true;  // [U-677] the turning camera goes there too
                ui.clicked = false;
            }
            if (ui.rclicked) {
                plan_click(net, wx, wy, key_held(Action::WaypointQueue), now_s);  // ([U-333] Shift: a point of the planned way)
                ui.rclicked = false;
            }
        }
    }

    // shop [U-80][U-81][U-113][U-136][U-220][U-245]: the LoL-like browser; buy with the button under the tooltip
    if (show_shop_) {
        const float sw = std::min(W - 80, 1100.f), sh = ItemBrowser::match_height(H);
        // [U-342] a title bar: drag it to move the shop (like LoL), X closes it; the window stays on the screen
        if (shop_x_ < 0) shop_x_ = 40, shop_y_ = 80;
        shop_x_ = std::clamp(shop_x_, 0.f, std::max(0.f, W - sw)), shop_y_ = std::clamp(shop_y_, 24.f, std::max(24.f, H - sh));
        const float bar_y = shop_y_ - 24;
        fill_rect(r_, shop_x_, bar_y, sw, 24, {12, 22, 32, 249});
        rect(r_, shop_x_, bar_y, sw, 24, {59, 87, 101});
        text(r_, shop_x_ + 8, bar_y + 6, tr("Shop — drag to move"), {240, 194, 122});
        if (button(r_, ui, shop_x_ + sw - 26, bar_y + 2, 22, 20, "X")) show_shop_ = false;
        const ChampionDef* my_champ = nullptr;
        if (const SavedSetup* st = my_setup(net, set_, my_champ, &match_setup, match_setup_champ)) {  // [U-620] auto-buy belongs to the item set (setup) I use
            SavedSetup& mine = st == &match_setup ? match_setup : set_.setups[std::size_t(st - set_.setups.data())];  // ([U-636] this match's copy)
            if (button(r_, ui, shop_x_ + sw - 236, bar_y + 2, 204, 20, fit_text(std::format("{}: {}", tr("Auto-buy"), mine.auto_buy ? tr("ON") : tr("OFF")), 196), mine.auto_buy)) mine.auto_buy = !mine.auto_buy, set_.save();
        }
        if (ui.clicked && hover(ui, shop_x_, bar_y, sw - 30, 24)) shop_drag_ = true, shop_dx_ = ui.mx - shop_x_, shop_dy_ = ui.my - shop_y_, ui.clicked = false;
        if (!ui.down) shop_drag_ = false;
        if (shop_drag_) shop_x_ = ui.mx - shop_dx_, shop_y_ = ui.my - shop_dy_;
        if (hover(ui, shop_x_, bar_y, sw, 24)) mouse_on_hud_ = true;
    }
    if (show_shop_ != shop_was_open_) {  // [U-745] League: the search is empty each time the shop opens; closed, it gives the keys back
        if (show_shop_) shop_.search.clear();
        else if (ui.focus == ItemBrowser::kSearchId) ui.focus = -1;
        shop_was_open_ = show_shop_;
    }
    if (show_shop_ && chat_open_ && ui.focus == ItemBrowser::kSearchId) ui.focus = -1;  // (the chat has the keys)
    if (show_shop_) {
        const float sw = std::min(W - 80, 1100.f), sh = ItemBrowser::match_height(H);
        Bag bag{};
        for (int i = 0; i < kItemSlots; ++i) bag[std::size_t(i)] = me.items[i];
        shop_.bag = &bag;
        shop_.classic = classic_rules(net.ruleset);  // [U-416]
        shop_.features = net.features;               // [U-478]
        shop_.ruleset = net.ruleset;                 // [U-745]
        {  // [U-619] "Recommended": the build of my chosen setup if it has one, else what my champion's class buys
            const ChampionDef* champ = nullptr;
            const SavedSetup* st = my_setup(net, set_, champ, &match_setup, match_setup_champ);
            if (!shop_opened_) {  // [U-745] League: Recommended first; on All items my own class is the filter
                shop_opened_ = true, shop_.recommended_on = !std::getenv("EM_SHOP_ALL");  // (a test: EM_SHOP_ALL=1 opens on All items)
                if (champ) shop_.role = int(champ->role);
            }
            shop_.recommended.clear();
            if (st)
                for (const BuildStep& b : st->build)
                    if (shop_.available(b.item)) shop_.recommended.push_back(b.item);
            shop_.recommended_build = !shop_.recommended.empty();
            if (shop_.recommended_build) {
                shop_.recommended_why = trf("Your build: {}", st->name);
            } else if (champ) {
                shop_.recommended = recommended_items(int(champ->role), net.features, shop_.classic, net.ruleset);
                shop_.recommended_why = trf("For the class: {}", tr(role_name(champ->role)));
            }
        }
        // [U-745] the sim's own answers: where I may shop, what selling pays, the undo, my stash, charges, level, the role quest slot
        shop_.shop_at = me.shop_at, shop_.sell_gold = me.sell_gold, shop_.undo_n = me.undo_n, shop_.undo_gold = me.undo_gold;
        shop_.stash = me.stash, shop_.charges = me.item_charges, shop_.level = me.level, shop_.role_slot = me.role_slot;
        const auto owner=net.roster.find(net.my_unit);
        const int credit=owner==net.roster.end() ? 0 : inspiration::credit(owner->second.loadout.league,net.cur.now_ms);
        const int bought = shop_.draw(r_, ui, shop_x_, shop_y_, sw, sh, {}, nullptr, me.gold+credit);
        shop_.bag = nullptr;
        if (bought >= 0) net.send_cmd({.kind = shop_.buy_parts ? CmdKind::BuyParts : CmdKind::Buy, .item = std::int16_t(bought)});  // [U-745]
        if (shop_.sell_slot >= 0) net.send_cmd({.kind = CmdKind::Sell, .slot = std::uint8_t(shop_.sell_slot)});  // [U-619]
        if (shop_.undo) net.send_cmd({.kind = CmdKind::UndoShop});
        if (hover(ui, shop_x_, shop_y_, sw, sh)) mouse_on_hud_ = true;
        {   // [U-614] skill upgrades bought with the champion's own currency
            const auto it = net.roster.find(net.my_unit);
            const ChampionDef* cd = it != net.roster.end() && it->second.champ >= 0 ? &champions()[std::size_t(it->second.champ)] : nullptr;
            bool any = false;
            for (int i = 0; i < kSkillSlots; ++i) any |= skill_of(net, i) && skill_of(net, i)->upgrade_max > 0;
            if (cd && any) {
                const float uy = shop_y_ + sh + 4;
                fill_rect(r_, shop_x_, uy, sw, 30, {20, 20, 30, 230});
                const std::string cn = cd->coin_name.empty() ? tr("Coins") : std::string(cd->coin_name);
                text(r_, shop_x_ + 8, uy + 8, std::format("{}: {}", cn, me.coins), {255, 225, 120});
                float bx = shop_x_ + 180;
                for (int i = 0; i < kSkillSlots; ++i) {
                    const SkillDef* d = skill_of(net, i);
                    if (!d || d->upgrade_max == 0) continue;
                    const bool full = me.upgrades[i] >= d->upgrade_max, can = !full && me.coins >= d->upgrade_cost && me.can_shop;
                    const std::string lb = full ? trf("{} upgraded {}/{}", key_of_slot(i), me.upgrades[i], d->upgrade_max)
                                                : trf("{} upgrade {}/{} ({})", key_of_slot(i), me.upgrades[i], d->upgrade_max, d->upgrade_cost);
                    if (button(r_, ui, bx, uy + 3, 170, 24, fit_text(lb, 162), can) && can) net.send_cmd({.kind = CmdKind::UpgradeSkill, .slot = std::uint8_t(i)});
                    bx += 176;
                }
                if (hover(ui, shop_x_, uy, sw, 30)) mouse_on_hud_ = true;
            }
        }
    }
    // death / end
    if (mu && !mu->alive && net.winner < 0) {
        fill_rect(r_, 0, 0, W, H, {40, 40, 40, 90});
        const std::string rs = me.respawn_ms / 1000.0 - since > 0 ? std::format("{} {:.0f} s", tr("Respawn in"), std::max(0.0, me.respawn_ms / 1000.0 - since))
                                                                  : tr("Your companion is bringing you home");  // [U-495]
        const float respawn_y = std::max(H * 0.3f - 60, altar_ribbon.y + altar_ribbon.h + 4);
        text(r_, (W - text_w(rs, 3)) / 2, respawn_y, rs, {255, 255, 255}, 3);  // [U-430] higher
        if (net.features & kFeatBuyback) {  // [U-478] pay to come back now
            const bool ready = me.buyback_left_ms == 0 && me.gold >= me.buyback_cost;
            const std::string bl = me.buyback_left_ms > 0 ? std::format("{} {} s", tr("Buyback in"), (me.buyback_left_ms + 999) / 1000)
                                                           : std::format("{}  {} g", tr("BUYBACK"), me.buyback_cost);
            if (button(r_, ui, W / 2 - 110, H * 0.3f - 10, 220, 30, bl, false, ready)) net.send_cmd({.kind = CmdKind::Buyback});
        }
        draw_death_recap(net, now_s);  // [U-262]
    } else if (std::getenv("EM_DEATH_RECAP") && net.winner < 0) {  // [U-626] (a test: a made-up death recap while alive)
        test_recap(net);
        show_recap_ = true;
        draw_death_recap(net, now_s);
    } else {
        show_recap_ = false;
    }
    draw_mode_hud(net, ui);  // [U-695]
    if (!show_shop_ && !show_score_ && net.controllers.size() > 1 && !net.selection.empty()) {
        const auto id = net.selection.front();
        const auto it = net.roster.find(net.controllers.contains(id) ? net.controllers.at(id) : net.player_unit);
        const auto who = it == net.roster.end() ? std::string{} : it->second.name;
        const float width = std::min(W * .52f, 450.f), left = (W - width) / 2;
        const float y = H - std::min(212.f, H * .34f);
        fill_rect(r_, left, y, width, 29, {12, 24, 36, 228});
        if (button(r_, ui, left+3, y+2, 60, 25, "F1", id == net.player_unit)) net.select_units({net.player_unit});
        if (button(r_, ui, left+66, y+2, 60, 25, "F2", net.selection.size() == net.controllers.size())) net.select_all_units();
        text_fit(r_, left+135, y+9, std::format("{}  ·  {} / {}   Shift+Tab", who, net.selection.size(), net.controllers.size()), width - 140, {239, 218, 164});
        if (hover(ui, left, y, width, 29)) mouse_on_hud_ = true;
    }
    draw_announcements(net, now_s);  // [U-263]
    draw_pause(net, now_s);          // [U-722]
    if (net.winner < 0 && vote_panel(r_, ui, net, (W - std::min(W - 12, 340.f)) / 2, net.paused() ? 147.f : 76.f, std::min(W - 12, 340.f)))
        mouse_on_hud_ = true;
    if (net.winner >= 0) {
        const bool won = net.winner == net.my_team || net.spectator;  // ([U-584] watching: the winner's picture, no "defeat")
        const float width = std::min({W-44, (H-44)*16.f/9.f, 1060.f});
        const float height = width * 9.f/16.f, x = (W-width)*.5f, y = (H-height)*.5f;
        const auto accent = hex(won ? 0xf6d193 : 0xb6d5e4);
        fill_rect(r_,0,0,W,H,hex(0x05121d,200));
        fill_rect(r_,x,y,width,height,hex(0x102332));
        if (SDL_Texture* bg = res_.texture(won ? "screens/victory.png" : "screens/defeat.png")) {
            float tw=0,th=0;
            if (SDL_GetTextureSize(bg,&tw,&th) && tw>0 && th>0) {
                const float k=std::min(tw/width,th/height);
                const SDL_FRect src{(tw-width*k)*.5f,(th-height*k)*.5f,width*k,height*k};
                const SDL_FRect dst{x,y,width,height};
                SDL_RenderTexture(r_,bg,&src,&dst);
            }
        }
        const float band = std::clamp(height*.25f,80.f,127.f), at = y+height-band;
        fill_rect(r_,x,at,width,band,hex(0x081824,234));
        fill_rect(r_,x,at,width,1,with_alpha(accent,168));
        rect(r_,x,y,width,height,with_alpha(accent,205));
        rect(r_,x-5,y-5,width+10,height+10,with_alpha(accent,87));
        // ([U-695] a team after the second: "Team N")
        const int wi = team_index(Team(net.winner));
        const std::string big = net.spectator ? (wi == 0 ? tr("FIRE NATION") : wi == 1 ? tr("EARTH NATION") : trf("TEAM {}", wi + 1)) : won ? tr("VICTORY") : tr("DEFEAT");
        const std::string line = std::format("{} {}. {}", wi < 2 ? team_display_name(wi) : trf("Team {}", wi + 1), tr("wins"), tr("Esc = back to menu"));
        const float scale = band / 28.f;
        text_fit(r_,x+25,at+.2f*band,big,width-50,accent,scale);
        text_fit(r_,x+26,at+.665f*band,line,width-52,hex(0xe4eeed),std::max(1.25f,scale*.43f));
        return;
    }
    if (pending_ >= 0) {
        const SkillDef* pd = skill_of(net, pending_);
        const char* how = src_x_ >= 0                     ? "source picked - left click: where it goes  right click: cancel"
                          : pd && source_first(*pd)        ? "left click: cast (on water / a rock: pick the source first)  right click: cancel"
                          : pad_held_ >= 0                 ? "release the button: cast  LB: cancel"  // [U-771]
                          : touch_held_ >= 0               ? "lift the finger: cast  back on the button: cancel"
                                                           : "left click: cast  right click: cancel";
        text(r_, ui.mx + 14, ui.my + 14, tr(how), {255, 255, 255});  // [U-592] (these three hints were never translated)
    }
    if (champs_only()) text(r_, ui.mx + 14, ui.my + 26, tr("CHAMPIONS ONLY"), {255, 120, 120});
    draw_portraits(net, ui);
    draw_tooltip(net, ui);
    draw_loadout_side(net, ui);  // [U-586]
    if (show_shop_ || show_score_ || chat_open_ || net.spectator) attack_move_ = 0;
    if (attack_move_ && set_.attack_move_hint)
        text(r_, ui.mx + 14, ui.my + 14, tr(attack_move_ == 2 || key_held(Action::AttackMoveChampsHold) ? "attack-move CHAMPIONS ONLY: left click" : "attack-move: left click"), {255, 200, 200});
    if (last_frame_ - hint_t_ < 2.5) {
        const float hs = W < 1400 ? 1.5f : 2.f;  // [U-389] never under the minimap / chat
        const std::string hint_fit = fit_text(hint_, W - 460, hs);
        const float tw = text_w(hint_fit, hs);
        fill_rect(r_, (W - tw) / 2 - 8, py - 104, tw + 16, 24, {0, 0, 0, 190});
        text(r_, (W - tw) / 2, py - 100, hint_fit, {255, 230, 140}, hs);
    }
    // [X-25] debug: cell under the cursor
    {
        const int cx = int(view_.wx(ui.mx)) / kCellUnits, cy = int(view_.wy(ui.my)) / kCellUnits;
        if (Grid::in_bounds(cx, cy) && ((SDL_GetModState() & SDL_KMOD_ALT) != 0) && !mouse_on_hud_) {
            const Cell c = net.seen.at(cx, cy);
            text(r_, ui.mx + 14, ui.my - 14, std::format("cell {},{} surf {} elev {} wall {} tree {} bush {} raw {:08x}", cx, cy, int(c.surface()),
                                                          c.effective_elevation(), int(c.wall()), int(c.tree()), int(c.bush()), c.raw()), {255, 255, 0});
        }
    }
}

// [U-583] the scoreboard (Tab held, or the SCORE button): in every mode — playing, practice, watching, replays —
// and also with the panels switched off in the director. At the end the victory screen + post-game stats take over [U-389].
void GameView::draw_scoreboard(NetClient& net, Ui& ui) {
    static const bool score_test = std::getenv("EM_SCORE_OPEN") != nullptr;  // [cmp-lol] (a test: the Tab board stays open, as with Tab held)
    static int page = 0;
    if ((!show_score_ && !score_test) || net.winner >= 0) {
        page = 0;
        return;
    }
    const Snapshot& cur = net.cur;
    const auto& me = cur.me;
    const float sw = std::min(view_.sw - 24, 1120.f), sx = (view_.sw - sw)/2;
    const float sy = cur.objectives.on ? 168.f : std::clamp(view_.sh * .12f, 36.f, 104.f);
    const int drake_hover = cur.objectives.on ? draw_objective_bar(net, ui, sx, sy - 162, sw) : -1;
    // [U-411] epic monster timers at the top (like other MOBAs); Lion Turtle stacks per team
    std::string epics;
    for (const auto& c : cur.camps)
        if (c.epic) {
            const char* nm = net::kMobNames[std::min<int>(c.name_id, int(std::size(net::kMobNames)) - 1)];
            epics += c.respawn_s == 0 ? std::format("{}: {}    ", tr(nm), tr("up")) : std::format("{}: {}:{:02}    ", tr(nm), c.respawn_s / 60, c.respawn_s % 60);
        }
    epics += std::format("{} {} / {}", tr("Lion Turtle stacks"), me.lion_stacks[0], me.lion_stacks[1]);
    if (!cur.objectives.on) {  // ([U-689] [sec-epic] the objective bar shows them instead)
        fill_rect(r_, sx, sy - 26, sw, 22, {12, 22, 32, 238});
        text(r_, sx + 10, sy - 22, fit_text(epics, sw-20), {240, 194, 122});
    }
    // [U-585] watching / replays: under each team its average level (two decimals: 6.45 = level 6, 45 % to 7), gold and kills
    // [U-776] Share the same measured columns between the headings and their values.
    const int teams = std::clamp(cur.has_mode ? int(cur.mode.teams) : 2, 2, kMaxTeams);
    const int rows = std::max(1, int(cur.scores.size()) + (net.spectator ? teams : 0));
    const bool vision = allows(Mech::VisionScore);
    // Measure the actual translated camp timers before choosing how many
    // scoreboard rows fit. Several identical camps share one name.
    std::vector<const net::NetCamp*> big;
    for (const auto& c : cur.camps)
        if ((c.flags & net::kCampBig) && !(c.epic == 1 && !cur.objectives.on)) big.push_back(&c);
    std::ranges::stable_sort(big, {}, [](const net::NetCamp* c) { return c->name_id; });
    struct Timer { std::string name, value; float left, top; bool up; };
    std::vector<Timer> timers;
    const float start = sx+24+text_w(tr("Big monsters"));
    float tx = start, ty = 0;
    for (std::size_t i = 0; i < big.size();) {
        const auto& c = *big[i];
        std::size_t n = 1;
        while (i+n < big.size() && big[i+n]->name_id == c.name_id && big[i+n]->respawn_s == c.respawn_s) ++n;
        i += n;
        std::string name = tr(net::kMobNames[std::min<int>(c.name_id, int(std::size(net::kMobNames))-1)]);
        const auto t = c.respawn_s == 0 ? tr("up") : std::format("{}:{:02}", c.respawn_s/60, c.respawn_s%60);
        if (n > 1) name += std::format(" ×{}", n);
        const float width = text_w(name+" "+t,.9f)+18;
        if (tx+width > sx+sw-8 && tx > start) tx = start, ty += 17;
        timers.push_back({std::move(name),t,tx,ty,c.respawn_s==0});
        tx += width;
    }
    const float head = 30, foot = big.empty() ? 12 : ty + 44;
    const float available = std::max(20.f,view_.sh-sy-head-foot);
    const float step = std::clamp(std::floor(available / float(rows)), 20.f, 34.f);
    const int per = std::max(1, int(available / step)), pages = (rows + per - 1) / per;
    page = std::clamp(page, 0, pages - 1);
    const float bh = head + float(std::min(rows, per)) * step + 4;
    const float audio = std::clamp(sw * .24f, 166.f, 252.f), data = sw - audio, ax = sx + data;
    const float toggle = std::floor(audio * .235f), track = ax + toggle * 2 + 10, len = audio - 2 * toggle - 51;
    const float slot = data / (vision ? 1.f : .898f);
    const float offsets[] = {0, .267f, .34f, .49f, .565f, .65f, .65f + (vision ? .102f : 0.f), .767f + (vision ? .102f : 0.f)};
    const auto cell = [&](int column, float cy, const std::string& value, Rgba colour, float inset = 0.f) {
        const float left = sx + slot * offsets[column] + inset;
        const float end = column == 7 ? ax : sx + slot * offsets[column + 1];
        const float width = std::max(1.f, end - left - 6);
        float sc = step >= 28 ? 1.12f : 1.f;
        while (sc > .82f && text_w(value, sc) > width) sc -= .08f;
        const auto label = fit_text(value, width, sc);
        text(r_, left + (column ? (end-left-text_w(label, sc))/2 : 4), cy - 5*sc, label, colour, sc);
    };
    fill_rect(r_, sx, sy, sw, bh, {12, 22, 32, 247});
    fill_rect(r_, sx, sy, sw, head, {28, 46, 58});
    rect(r_, sx, sy, sw, bh, {59, 87, 101});
    if (hover(ui, ax, sy, audio, bh)) mouse_on_hud_ = true;
    const float title_y = sy + head / 2;
    constexpr Rgba muted{162, 185, 197}, ivory{244, 239, 222}, gold_text{240, 194, 122}, mint{101, 208, 182};
    if (pages > 1) {
        const float pg = slot * offsets[1];
        if (hover(ui, sx, sy, pg, head)) mouse_on_hud_ = true;
        if (button(r_, ui, sx + 4, sy + 4, 22, 22, "‹", false, page > 0)) --page;
        if (button(r_, ui, sx + pg - 26, sy + 4, 22, 22, "›", false, page + 1 < pages)) ++page;
        text_fit(r_, sx + 30, title_y - 5, std::format("{} / {}", page + 1, pages), pg - 60, ivory);
    } else cell(0, title_y, tr("Player"), ivory, 6);
    cell(1, title_y, tr("Lvl"), muted);
    cell(2, title_y, tr("K / D / A"), ivory);
    cell(3, title_y, tr("CS"), muted);
    cell(4, title_y, tr("items"), muted);
    if (vision) cell(5, title_y, tr("vision"), muted);
    cell(6, title_y, tr("Bounty"), gold_text);
    cell(7, title_y, tr("respawn"), muted);
    for (int i = 0; i < 3; ++i) {
        const float room = (i == 2 ? audio - toggle*2 : toggle) - 6;
        const auto label = fit_text(tr(i == 0 ? "Voice" : i == 1 ? "Chat" : "Volume"), room);
        text(r_, ax + float(i)*toggle + 3 + (room-text_w(label))/2, title_y - 5, label, muted);
    }
    const auto row_y = [&](int index) { return sy + head + float(index % per) * step; };
    int index = 0;
    for (int ti = 0; ti < teams; ++ti) {
        const int team = int(team_of_index(ti));
        int n = 0, kills = 0;
        double levels = 0;
        std::int64_t gold = 0;
        for (const auto& s : cur.scores) {
            const auto r = net.roster.find(s.id);
            if (r == net.roster.end() || r->second.team != team) continue;
            ++n, kills += s.kills, levels += double(s.level) + double(s.xp_pct) / 100.0, gold += std::max(0, s.gold);
            const int row = index++;
            if (row / per != page) continue;
            const float ry = row_y(row), cy = ry + step/2;
            const bool mine = s.id == net.my_unit;
            fill_rect(r_, sx+1, ry, sw-2, step-1, mine ? Rgba{33, 65, 66} : (row & 1) ? Rgba{21, 36, 48, 225} : Rgba{16, 29, 41, 225});
            fill_rect(r_, sx+1, ry, 4, step-1, team_colour(team));
            const float portrait = step-4;
            if (r->second.champ >= 0 && std::size_t(r->second.champ) < champions().size())
                draw_icon(r->second.champ, sx+9, ry+2, portrait, !s.alive);
            const bool report = s.id != net.player_unit && !net.spectator && r->second.reportable;
            if (report && button(r_, ui, sx + portrait + 11, ry + 2, 23, portrait, "!")) net.report(s.id);
            if (report && hover(ui, sx + portrait + 11, ry + 2, 23, portrait)) {
                mouse_on_hud_ = true;
                text_fit(r_, sx + 8, std::max(0.f, sy - 15.f), tr("Quick report · saves this moment"), sw - 16, gold_text);
            }
            cell(0, cy, player_label(r->second.name), mine ? mint : ivory, portrait + (report ? 38 : 10));
            cell(1, cy, std::to_string(s.level), muted);
            cell(2, cy, std::format("{} / {} / {}", s.kills, s.deaths, s.assists), ivory);
            cell(3, cy, std::to_string(s.cs), ivory);
            cell(4, cy, std::to_string(std::ranges::count_if(s.items, [](int item) { return item >= 0; })), muted);
            if (vision) cell(5, cy, std::format("{:.1f}", s.vscore / 10.0), muted);
            const bool shutdown = s.bounty > 300;
            if (shutdown) fill_rect(r_, sx+slot*offsets[6], ry+2, slot*.117f, step-5, {78, 57, 34});
            std::string bounty = std::format("{} g", s.bounty);
            if (shutdown) {
                const auto full = bounty + " " + tr("SHUTDOWN");
                if (text_w(full, .8f) < slot*.117f-6) bounty = full;
                else if (hover(ui, sx+slot*offsets[6], ry, slot*.117f, step)) {
                    const TipLayer on_top(*this);
                    const float tx = sx+slot*offsets[6];
                    fill_rect(r_, tx, ry-25, text_w(full)+16, 23, {12, 22, 32, 251});
                    text(r_, tx+8, ry-19, full, gold_text);
                }
            }
            cell(6, cy, bounty, shutdown ? gold_text : s.bounty < 300 ? muted : ivory);
            if (!s.alive) cell(7, cy, std::format("{}s", s.respawn_ms / 1000), {255, 156, 142});
            if (mine) continue;
            const std::string& nm = r->second.name;
            const bool mv = set_.muted_voice(nm), mt = set_.muted_text(nm);
            const float bt = std::min(24.f, step-2);
            if (button(r_, ui, ax+2, cy-bt/2, toggle-4, bt, mv ? tr("off") : tr("on"), !mv)) {
                if (mv) std::erase(set_.voice_muted, nm);
                else set_.voice_muted.push_back(nm);
                set_.save();
            }
            if (button(r_, ui, ax+toggle+2, cy-bt/2, toggle-4, bt, mt ? tr("off") : tr("on"), !mt)) {
                if (mt) std::erase(set_.text_muted, nm);
                else set_.text_muted.push_back(nm);
                set_.save();
            }
            int g = set_.gain_of(nm);
            const int was = g;
            if (ui.down && hover(ui, track-4, cy-10, len+8, 20)) g = std::clamp(int((ui.mx-track)/len*200.f), 0, 200);
            const float played = len * float(g) / 200;
            fill_rect(r_, track, cy-2, len, 4, {59, 87, 101});
            fill_rect(r_, track, cy-2, played, 4, mv ? muted : mint);
            fill_circle(r_, track+played, cy, 4, ivory, 12);
            text_fit(r_, track+len+7, cy-5, std::format("{}%", g), 32, muted);
            if (g != was) {
                std::erase_if(set_.voice_gain, [&](const auto& kv) { return kv.first == nm; });
                if (g != 100) set_.voice_gain.push_back({nm, g});
            }
        }
        if (net.spectator && n > 0) {
            const int row = index++;
            if (row / per != page) continue;
            const std::string sum = trf("{}: average level {:.2f}   gold {}   kills {}", team_display_name(team), levels / n, gold, team < 2 ? cur.kills[team] : kills);
            fill_rect(r_, sx+1, row_y(row), sw-2, step-1, mixc(team_colour(team), {12, 22, 32}, 78));
            text_fit(r_, sx+10, row_y(row)+step/2-5, sum, sw-20, ivory);
        }
    }
    if (!timers.empty()) {
        const float top = sy + bh + 4;
        fill_rect(r_,sx,top,sw,ty+26,hex(0x0c1620,249));
        text(r_,sx+10,top+7,tr("Big monsters"),gold_text);
        for (const auto& t : timers) {
            text(r_,t.left,top+7+t.top,t.name,ivory,.9f);
            text(r_,t.left+text_w(t.name+" ",.9f),top+7+t.top,t.value,t.up ? mint : gold_text,.9f);
        }
    }
    if (drake_hover >= 0) draw_drake_tip(cur.objectives, drake_hover, ui.mx + 16, ui.my + 12);  // [U-749] (last: on top of the table)
}

// [U-201] sounds from what happened since the last frame. Positional: only what my champion can HEAR
// (the same ranges as the sound waves) is played, quieter with distance, panned left / right.
const GameView::DrawUnit* GameView::me_unit() const {
    for (const DrawUnit& d : draw_)
        if (d.u.id == me_id_) return &d;
    return nullptr;
}

// [U-727] the cursor's look: unavailable (I am dead or held: stunned, frozen, asleep …), aiming a skill, attack (attack-move, or an
// enemy / a monster under it), ally (one of my team under it), else normal; over the HUD, in the shop or a captured camera: normal
CursorLook GameView::cursor_look(const NetClient& net) const {
    if (!ui_ || mouse_on_hud_ || show_shop_ || cam_captured_ || net.my_unit == 0) return CursorLook::Normal;
    const DrawUnit* me = me_unit();
    constexpr StatusKind kHeld[] = {StatusKind::Stun, StatusKind::Airborne, StatusKind::Frozen, StatusKind::Bloodbound, StatusKind::Fear,
                                    StatusKind::Sleep, StatusKind::Charm, StatusKind::Terrify, StatusKind::Stasis};  // (StatusSet::locked)
    if (!me || !me->u.alive || std::ranges::any_of(kHeld, [&](StatusKind k) { return (net::status_mask(me->u) >> int(k)) & 1; }))
        return CursorLook::Unavailable;
    if (pending_ >= 0) return CursorLook::Aim;
    if (attack_move_) return CursorLook::Attack;
    const float wx = view_.wx(ui_->mx), wy = view_.wy(ui_->my);
    if (const DrawUnit* t = unit_at(wx, wy, true, champs_only()); t && t->u.alive && t->u.team != net.my_team) return CursorLook::Attack;
    if (const DrawUnit* t = unit_at(wx, wy, false); t && t->u.alive && t->u.team == net.my_team && t->u.id != net.my_unit) return CursorLook::Ally;
    return CursorLook::Normal;
}

// [U-510] [U-755] the letters of a champion's own cast sound for an effect, the most special first: sounds/champions/<id>/cast_<letter>.wav,
// the files the champion maker's Save writes: skills p w e r t y q f g (vslot 0 … 8); a part (10 … 13) L M N O, else the skill that sets it
// off (part_key); an evolution (14 … 25) H I J K, S T U V (the 2nd) or W X Y Z (the 3rd), else the key it evolved (q w e r)
static std::string own_sound_letters(const ChampionDef& cd, int vslot) {
    static constexpr std::string_view kSkill = "pwertyqfg", kBySlot = "pqwertyfg";  // (by vslot, by Slot)
    if (vslot >= 26 && vslot < 30) return std::string{"ABCD"[vslot - 26], "qwer"[vslot - 26]};
    if (vslot < 9) return std::string(1, kSkill[std::size_t(vslot)]);
    if (vslot >= 10 && vslot < 10 + int(cd.parts.size())) {
        std::string s(1, "LMNO"[vslot - 10]);
        if (const int key = cd.parts[std::size_t(vslot - 10)].part_key; key >= 1 && key <= int(kBySlot.size())) s += kBySlot[std::size_t(key - 1)];
        return s;
    }
    if (vslot >= 14 && vslot < 14 + 4 + int(cd.evolved_more.size())) {
        const int i = vslot - 14, more = i - 4, key = i < 4 ? i : more / 2;  // (evolved_more: key * 2 + the 2nd or 3rd)
        const char own = i < 4 ? "HIJK"[i] : (more % 2 ? "WXYZ" : "STUV")[key];
        return std::string{own, "qwer"[key]};
    }
    return {};
}

// [U-777] Only public scenery around the listener is audible. Never use
// other units to choose an ambient bed or to trigger a footfall.
void GameView::landscape_audio(NetClient& net, const DrawUnit* me, float x, float y) {
    if (!net.have_snapshot || net.paused() || net.winner >= 0) return;
    const int cx = int(x)/kCellUnits, cy = int(y)/kCellUnits;
    if (!Grid::in_bounds(cx,cy)) return;
    const auto ground = net.seen.at(cx, cy).surface();
    const auto water = [](Surface s) { return s == Surface::Water || s == Surface::DeepWater || s == Surface::Mud; };
    const auto now = net.cur.now_ms;
    if (now < last_landscape_ms_ || now-last_landscape_ms_ >= 380) {
        last_landscape_ms_ = now;
        int wet = 0;
        for (int j = cy-3; j <= cy+3; ++j)
            for (int i = cx-3; i <= cx+3; ++i)
                if (Grid::in_bounds(i,j) && water(net.seen.at(i,j).surface())) ++wet;
        const bool shore = water(ground) || wet >= (soundscape_ == "stream" ? 4 : 9);
        const bool exposed = ground == Surface::Glacier || ground == Surface::Dryland || ground == Surface::Magma;
        const char* bed = shore ? "stream" : exposed ? "highland" : map_sky(net.start_ms+now).is_day ? "leaves" : "dusk";
        if (bed != soundscape_) {
            soundscape_ = bed;
            audio_.ambience(res_.sound("ambience/" + soundscape_));
        }
    }
    const auto off_ground = (1ULL << int(StatusKind::Airborne)) | (1ULL << int(StatusKind::Flying));
    if (!me || !me->u.alive || me->u.riding || (net::status_mask(me->u) & off_ground)) {
        last_stride_ = -1;
        return;
    }
    const auto actor = u3d_.find(me->u.id);
    if (actor == u3d_.end() || !actor->second.gait.walking || !actor->second.gait.grounded) {
        last_stride_ = -1;
        return;
    }
    const int stride = actor->second.gait.step;
    const int old = std::exchange(last_stride_,stride);
    if (old < 0 || old == stride || (now >= last_step_ms_ && now-last_step_ms_ < 186)) return;
    last_step_ms_ = now;
    const bool paved = ground == Surface::StoneRoad || ground == Surface::Stone || ground == Surface::Metal || ground == Surface::Platinum;
    const char* kind = water(ground) ? "water" : ground == Surface::Glacier ? "snow" : ground == Surface::Wood ? "wood" : paved ? "stone" : "earth";
    const auto* step = res_.sound(std::format("world/step_{}_{}",kind,step_take_%3));
    audio_.play(step, SoundCat::Effects, .22f, step_take_ % 2 ? .11f : -.11f);
    step_take_ = (step_take_+1)%6;
}

void GameView::play_sounds(NetClient& net) {
    me_id_ = net.my_unit;
    const DrawUnit* me = nullptr;
    for (const DrawUnit& d : draw_)
        if (d.u.id == net.my_unit) me = &d;
    const float lx = me ? me->x : view_.cx, ly = me ? me->y : view_.cy;
    landscape_audio(net, me, lx, ly);
    auto at = [&](const std::string& name, float x, float y, float range) {
        const float dx = (x - lx) * (view_.flip ? -1.f : 1.f), dy = y - ly;
        audio_.play_at(res_.sound(name), dx, dy, range);
    };
    const bool enabled = res_.champion_audio_enabled();
    auto& cues = audio_.champion_match;
    const auto now = net.cur.now_ms;
    if (now < cues.snapshot) {
        audio_.reset_champion_audio();
        fx_seen_.clear();
        alive_seen_.clear();
    }
    const auto visible = [](const DrawUnit& d) {
        return UnitKind(d.u.kind) == UnitKind::Champion && d.u.champ >= 0 &&
               std::size_t(d.u.champ) < champions().size() && !(d.u.vis & (net::kVisShimmer | net::kVisObscured));
    };
    // NetFx identifies a champion and team, not the unit. Do not guess its
    // skin, speaker or hit attribution if two actors could own the effect.
    const auto actor = [&](int id, int team) -> const DrawUnit* {
        const DrawUnit* owner = nullptr;
        for (const auto& d : draw_) {
            if (d.u.champ != id || d.u.team != team || !visible(d)) continue;
            if (owner) return nullptr;
            owner = &d;
        }
        return owner;
    };
    const auto cue = [&](const DrawUnit* d, std::string_view event, float x, float y, bool speech = true, bool effects = true) {
        if (!enabled || !d || !visible(*d)) return Audio::Cue{};
        return audio_.champion(res_, d->u.champ, skin3d(net, d->u), event, (x-lx)*(view_.flip ? -1.f : 1.f),
                               y-ly, float(kHearLoud), speech && d == me && !net.spectator, effects);
    };
    const auto personal = [&](std::string_view event) {
        if (!enabled || !me || net.spectator) return Audio::Cue{};
        return cue(me, event, lx, ly);
    };
    const auto cast_at = [&](const DrawUnit* d, std::string_view letters, int stage, float x, float y) -> Audio::Cue {
        if (!enabled || !d || letters.empty() || std::hypot(x-lx, y-ly) > float(kHearLoud)) return {};
        auto& gate = cues.gates[(std::uint64_t(d->u.id) << 8) | std::uint8_t(letters.back())];
        if (!gate.accept(now, stage, 250)) return {true,true};  // suppress repeated FX for this release
        Audio::Cue played;
        for (char letter : letters) {
            std::string key = std::string("cast_") + letter;
            if (stage > 0 && stage <= 7) key += char('0' + stage);
            const auto part = cue(d, key, x, y, !played.voice, !played.effect);
            played.voice |= part.voice;
            played.effect |= part.effect;
            if (played.voice && played.effect) break;
        }
        return played;
    };
    // One release per swing. Indexed voice lines wait for a confirmed local hit.
    auto attack_at = [&](int champion, float x, float y, const DrawUnit* owner) {
        if (enabled && owner && std::hypot(x-lx, y-ly) <= float(kHearLoud)) {
            auto& gate = cues.gates[(std::uint64_t(owner->u.id) << 8) | 'a'];
            if (!gate.accept(now, 0, 80)) return true;  // the first pellet already took the weapon or generic release
            // Weapon release has no reliable defender ID. Defer the local
            // attack line until the server confirms the target of the hit.
            const auto mapped = cue(owner, "attack", x, y, false);
            if (mapped.effect) return true;
        }
        const auto prefix = "champions/" + Resources::champion_id(champion) + "/";
        const auto weapon = prefix + "attack";
        const bool voice = !res_.sound(weapon);
        // An indexed match reserves speech for the local confirmed hit.
        // Never replay an unindexed attack voice from an obscured actor.
        if (voice && enabled) return false;
        const auto clip = voice ? prefix + "attack_voice" : weapon;
        if (!res_.sound(clip)) return false;
        auto& next = next_attack_audio_[champion];
        if (net.cur.arrived < next) return !voice;
        if (voice) audio_.play_at(res_.sound(clip), (x-lx)*(view_.flip ? -1.f : 1.f), y-ly, float(kHearLoud), SoundCat::Champion);
        else at(clip, x, y, float(kHearLoud));
        next = net.cur.arrived + (voice ? 3.5 : .08);
        return true;
    };
    for (const auto& f : net.cur.fx) {  // a new skill = its sound by shape + element [U-259] (old: cast_<element>)
        if (fx_seen_.contains(f.id)) continue;
        fx_seen_[f.id] = true;
        const FxKind k = FxKind(f.kind);
        // A non-champion projectile may carry a default zero champion.
        if (k == FxKind::Auto && f.vslot == 9 && (set_.fx_own_pictures || enabled) && f.vchamp >= 0 &&
            std::size_t(f.vchamp) < champions().size() && attack_at(f.vchamp, float(f.x), float(f.y), enabled ? actor(f.vchamp, f.team) : nullptr)) continue;
        static constexpr const char* kShape[] = {"bolt", "wave", "burst", "field", "cone", "tornado", "lantern", "auto", "towershot",
                                                 "boulder", "heal", "steam"};
        // lightning has its own sounds (fx/<shape>_Lightning) [U-295]
        const std::string el = SubElement(f.sub) == SubElement::Lightning ? std::string("Lightning")
                                                                           : std::string(element_name(base_element(SubElement(f.sub))));
        const std::string name = std::string("fx/") + kShape[std::min<int>(f.kind, int(std::size(kShape)) - 1)] + "_" + el;
        // [U-510] a champion's own sound for this skill: sounds/champions/<id>/cast_<p|w|e|r|t|y>.wav; [U-755] a part's or an evolution's own
        // first, else its skill's (own_sound_letters)
        const Sound* own = nullptr;
        std::string own_name;
        if (k != FxKind::Auto && k != FxKind::TowerShot && (set_.fx_own_pictures || enabled) && f.vchamp >= 0 && std::size_t(f.vchamp) < champions().size()) {
            auto letters = own_sound_letters(champions()[std::size_t(f.vchamp)], f.vslot);
            // A delayed part is a separate effect. It must not repeat a parent utterance.
            if (enabled && f.vslot >= 10 && f.vslot < 14 && letters.size()>1) letters.resize(1);
            const auto* owner = enabled ? actor(f.vchamp, f.team) : nullptr;
            const auto mapped = cast_at(owner, letters, f.vstage, float(f.x), float(f.y));
            if (mapped.effect) continue;
            // Keep the generic shape sound even when a voice takes the place of
            // an older spoken recording stored under the legacy cast name.
            if (set_.fx_own_pictures && !mapped.voice && (!enabled || owner)) for (const char letter : letters) {
                own_name = "champions/" + Resources::champion_id(f.vchamp) + "/cast_" + letter;
                if ((own = res_.sound(own_name))) break;
            }
        }
        static const bool log = std::getenv("EM_SOUND_LOG") != nullptr;  // [U-755] (a test: what each new skill effect plays, on stderr)
        if (log && f.vchamp >= 0 && std::size_t(f.vchamp) < champions().size())
            std::fprintf(stderr, "EM_SOUND_LOG: fx %u of %s, skill slot %u -> %s\n", unsigned(f.id), std::string(champions()[std::size_t(f.vchamp)].name).c_str(), unsigned(f.vslot),
                         own ? own_name.c_str() : res_.sound(name) ? name.c_str() : "(the element's sound)");
        if (own) at(own_name, float(f.x), float(f.y), float(kHearLoud));
        else if (res_.sound(name)) at(name, float(f.x), float(f.y), float(kHearLoud));
        else if (k != FxKind::Steam && k != FxKind::Dropped) at(k == FxKind::TowerShot ? "mobs/turret_attack" : k == FxKind::Auto ? "auto_ranged" : "cast_" + el, float(f.x), float(f.y), float(kHearLoud));
    }
    // Buffs, dashes and direct casts may never produce a projectile. Use the
    // completion stamp once, after giving the matching staged FX first choice.
    if (enabled && cues.snapshot != now && net.have_snapshot) {
        cues.snapshot = now;
        for (const auto& d : draw_) {
            const auto& u = d.u;
            if (!visible(d) || !u.alive) continue;
            // Parts and passive triggers can coincide with a normal windup.
            // Observe each channel once. A repeated snapshot is not a new proc.
            if (!u.ward && u.team == net.my_team) {
                const auto word = u.ward_left_s;
                const auto prior = cues.extras.find(u.id);
                const std::uint16_t before = prior == cues.extras.end() ? 0 : prior->second;
                if (word != before) {
                    if (word) cues.extras[u.id] = word;
                    else cues.extras.erase(u.id);
                    for (unsigned i = 0; i < 5; ++i)
                        if (net::ExtraCues::started(before,word,i))
                            cast_at(&d, std::string_view(net::ExtraCues::keys+i,1), 0, d.x, d.y);
                }
            }
            if (u.casting || !(u.cast_stage & net::kLastAction)) continue;
            auto action = net::InstantCast::read(u);
            if (!action.slot && (u.cast_ms & net::kCastFinished)) {
                action.slot = std::uint8_t(u.cast_stage & ~net::kLastAction);
                action.age_ms = u.cast_ms & net::InstantCast::age_mask;
                action.stage = std::uint8_t((u.cast_ms >> 12) & 7);
            }
            if (!action.slot || action.slot > int(Slot::R)) continue;
            auto [it, fresh] = cues.instant.try_emplace(u.id, -1);
            const auto stamp = now - action.age_ms;
            if (stamp <= it->second) continue;
            it->second = stamp;
            if (fresh && action.age_ms > 160) continue;
            const int source = net::ExtraCues::source(u.cast_width, action.slot);
            if (source)
                cast_at(&d, own_sound_letters(champions()[std::size_t(u.champ)],source), action.stage, d.x, d.y);
            else
                cast_at(&d, std::string_view("pqwer").substr(action.slot,1), action.stage, d.x, d.y);
        }
        if (me && !net.spectator) {
            // kLastAction only carries Q–R. For local T/Y buffs without FX
            // use the transition from ready to a newly started full cooldown.
            const auto& hud = net.cur.me;
            for (int i = int(Slot::T); i <= int(Slot::Y); ++i) {
                auto& edge = cues.extra_slots[i - int(Slot::T)];
                const bool active = hud.unit == me->u.id && me->u.alive && hud.rank[i] && !hud.no_cd;
                if (edge.observe(active, hud.cd_left_ms[i], hud.cd_total_ms[i], hud.recast[i]))
                    cast_at(me, i == int(Slot::T) ? "t" : "y", 0, lx, ly);
            }
            if (cues.walk < 0 && now < 3000 && me->u.alive) personal("spawn");
            for (const auto& score : net.cur.scores) {
                if (score.id != net.my_unit) continue;
                if (cues.kills < 0) cues.announced = net.announces.size();
                if (cues.kills >= 0 && score.kills > cues.kills) cues.pending_kill = now;
                // The score and public announcement can arrive in either order.
                if (cues.pending_kill >= 0) {
                    std::string key;
                    for (std::size_t n = net.announces.size(); n > cues.announced; --n) {
                        const auto& a = net.announces[n-1];
                        if (net.cur.arrived - a.born > .6) break;
                        const auto kind = AnnounceKind(a.a.kind);
                        if (a.a.a != net.my_unit || (kind != AnnounceKind::Kill && kind != AnnounceKind::FirstBlood &&
                                                     kind != AnnounceKind::Shutdown)) continue;
                        key = kind == AnnounceKind::FirstBlood ? "first_blood" : "kill";
                        const auto victim = net.roster.find(a.a.b);
                        if (kind != AnnounceKind::FirstBlood && victim != net.roster.end() && victim->second.champ >= 0 &&
                            std::size_t(victim->second.champ) < champions().size())
                            key += "_" + Resources::champion_id(victim->second.champ);
                        break;
                    }
                    if (!key.empty() || now - cues.pending_kill >= 300) {
                        personal(key.empty() ? std::string_view("kill") : std::string_view(key));
                        cues.pending_kill = -1;
                        cues.announced = net.announces.size();
                    }
                } else if (cues.assists >= 0 && score.assists > cues.assists) personal("assist");
                cues.kills = score.kills;
                cues.assists = score.assists;
                break;
            }
            // A first meeting belongs only to a fully visible, live player,
            // never a ghost, a decoy, a spectator record or a hidden enemy.
            if (me->u.alive && visible(*me)) {
                const DrawUnit* nearest = nullptr;
                float distance = 900.f;
                for (const auto& enemy : draw_) {
                    if (!visible(enemy) || !enemy.u.alive || enemy.u.team == me->u.team ||
                        !net.roster.contains(enemy.u.id) || cues.encounters.contains(enemy.u.id)) continue;
                    const float gap = std::hypot(enemy.x-lx,enemy.y-ly);
                    if (gap < distance) nearest = &enemy, distance = gap;
                }
                if (nearest) {
                    cues.encounters.insert(nearest->u.id);
                    personal("first_encounter_" + Resources::champion_id(nearest->u.champ));
                }
            }
            const bool form = (me->u.anim_flags & 1) != 0;
            if (me->u.alive && cues.walk >= 0 && !cues.form && form) personal("transform");
            cues.form = form;
            if (me->u.alive && me->u.hp_max > 0) {
                const auto hp = 100LL * me->u.hp / me->u.hp_max;
                if (hp >= 40) cues.low = false;
                if (!cues.low && hp <= 25) {
                    if (cues.walk >= 0) personal("low_health");
                    cues.low = true;
                }
            }
            if (me->u.alive && cues.walk >= 0 && me->u.walk != cues.walk) {
                if (cues.last_step < 0 || now - cues.last_step > 350) cues.walk_start = now;
                cues.last_step = now;
                if (cues.gates[0].accept(now, 0, 9000)) {
                    personal(!cues.moved ? "first_move" : now - cues.walk_start >= 9000 ? "long_move" : "move");
                    cues.moved = true;
                }
            }
            cues.walk = me->u.walk;
        }
    }
    // [U-259] my own events: level up, buying / selling, gold, refused orders
    const auto& mine_s = net.cur.me;
    if (net.have_snapshot) {
        const DrawUnit* mine = me_unit();
        const int lvl = mine ? int(mine->u.level) : 0;
        if (snd_level_ > 0 && lvl > snd_level_ && !personal("level_up").effect) audio_.play(res_.sound("ui/level_up"), SoundCat::Ui);
        snd_level_ = lvl;
        int items = 0;
        for (int i = 0; i < kItemSlots; ++i) items += mine_s.items[i] >= 0 ? mine_s.items[i] + 1 : 0;
        if (snd_items_ >= 0 && items != snd_items_) {
            const bool bought = mine_s.gold < snd_gold_;
            if (!personal(bought ? "buy" : "sell").effect) audio_.play(res_.sound(bought ? "ui/buy" : "ui/sell"), SoundCat::Ui);
        }
        snd_items_ = items;
        snd_gold_ = mine_s.gold;
        if (net.notice_seq != snd_notice_) {
            if (snd_notice_ >= 0) audio_.play(res_.sound("ui/error"), SoundCat::Ui, 0.6f);
            snd_notice_ = net.notice_seq;
        }
        const bool recalling = mine_s.channel_left_ms > 0;
        if (recalling && !snd_recall_ &&
            !(me && !me->u.casting && me->u.cast_stage != net::kOtherChannel && personal("recall").effect))
            audio_.play(res_.sound("world/recall"), SoundCat::Effects, 0.8f);
        snd_recall_ = recalling;
        if (!snd_welcome_) {  // [U-263] the announcer greets at the start …
            snd_welcome_ = true;
            play_voice("welcome");
        }
        if (net.winner >= 0 && !snd_end_) {  // … and calls the end
            snd_end_ = true;
            const auto outcome = net.winner == net.my_team || net.spectator ? "victory" : "defeat";
            if (const auto* coda = res_.music(outcome)) audio_.play_music(coda, false);
            play_voice(outcome);
            personal(outcome);
        }
    }
    if (fx_seen_.size() > 4'000) {
        fx_seen_.clear();
        for (const auto& f : net.cur.fx) fx_seen_[f.id] = true;
    }
    // A snapshot can span many frames on a fast screen. Start its sounds once.
    if (last_contact_audio_ != net.cur.arrived) {
        last_contact_audio_ = net.cur.arrived;
        for (const LocalHit& event : net.hits) {
            if (event.born != net.cur.arrived) continue;
            const auto& hit = event.h;
            const bool boosted = set_.hit_sound && hit.is_auto && hit.src == net.my_unit && hit.amount > 0;
            std::string source;
            const DrawUnit* attacker = nullptr;
            bool mapped = false;
            if ((enabled || (set_.fx_own_pictures && hit.is_auto)) && hit.amount > 0) {
                for (const auto& d : draw_) {
                    if (d.u.id != hit.src || !visible(d)) continue;
                    attacker = &d;
                    if (!hit.is_auto) break;
                    source = "champions/" + Resources::champion_id(d.u.champ) + "/";
                    const auto& def = champions()[std::size_t(d.u.champ)];
                    // Instant attacks have no projectile to trigger their swing.
                    if (def.range != Range::Ranged || !def.auto_projectile) attack_at(d.u.champ, d.x, d.y, &d);
                    break;
                }
            }
            std::string impact = hit.is_auto ? "hit_auto" : "hit_" + std::string(element_name(base_element(SubElement(hit.sub))));
            for (const DrawUnit& d : draw_) {
                if (d.u.id == hit.dst) {
                    if (enabled && hit.amount > 0 && me == &d && d.u.alive &&
                        cues.gates[1].accept(now, 0, 900)) personal("hurt");
                    if (!source.empty()) {
                        if (enabled && attacker == me && me && me->u.alive && !net.spectator &&
                            !(d.u.vis & (net::kVisShimmer | net::kVisObscured)) && cues.gates[2].accept(now,0,180)) {
                            std::string line = "attack";
                            if (visible(d) && d.u.team != me->u.team && net.roster.contains(d.u.id))
                                line += "_" + Resources::champion_id(d.u.champ);
                            cue(me,line,lx,ly,true,false);
                        }
                        const auto kind = UnitKind(d.u.kind);
                        const auto material = kind == UnitKind::Minion && MinionType(d.u.mtype) == MinionType::Siege ? "hit_wood"
                            : kind == UnitKind::Minion && MinionType(d.u.mtype) == MinionType::Super ? "hit_metal"
                            : kind == UnitKind::Turret || kind == UnitKind::Nexus || kind == UnitKind::Inhibitor ? "hit_stone" : "hit_flesh";
                        const char* event_key = (hit.pad & kHitCrit) ? "hit_crit" : kind == UnitKind::Turret ? "hit_tower" : material;
                        mapped = cue(attacker, event_key, d.x, d.y).effect;
                        if (kind == UnitKind::Turret && res_.sound(source + "hit_tower")) impact = source + "hit_tower";
                        else if (res_.sound(source + material)) impact = source + material;
                        else if (res_.sound(source + "hit_auto")) impact = source + "hit_auto";
                    } else if (enabled && attacker && !(hit.pad & (kHitDot | kHitMix)) &&
                               !(d.u.vis & (net::kVisShimmer | net::kVisObscured))) {
                        // A consumed bolt is absent from the FX snapshot. Match the
                        // actual damage source, never the nearest unrelated circle.
                        const int key = net::hit_ability(hit.pad);
                        if (key >= int(Slot::Q) && key <= int(Slot::G)) {
                            const bool champion = UnitKind(d.u.kind) == UnitKind::Champion;
                            mapped = cue(attacker,std::string("hit_") + "pqwertyfg"[key],d.x,d.y,champion).effect;
                        }
                    }
                    if (!mapped) at(impact, d.x, d.y, float(kHearLoud));
                }
                if (!hit.is_auto || d.u.id != hit.src) continue;
                const auto kind = UnitKind(d.u.kind);
                if (kind == UnitKind::Minion || kind == UnitKind::Monster || kind == UnitKind::Boss)
                    at("mobs/" + model_id(d.u) + "_attack", d.x, d.y, float(kHearLoud) * (kind == UnitKind::Minion ? .45f : 1.f));
            }
            if (boosted && !mapped) audio_.play(res_.sound(impact), SoundCat::Effects, float(set_.hit_sound_vol)/100.f);
        }
    }
    for (const DrawUnit& d : draw_) {  // deaths
        auto [it, fresh] = alive_seen_.try_emplace(d.u.id, d.u.alive != 0);
        const bool structure = d.u.kind >= std::uint8_t(UnitKind::Turret) && d.u.kind <= std::uint8_t(UnitKind::Nexus);
        if (!fresh && it->second && !d.u.alive) {
            const bool champ = d.u.kind == std::uint8_t(UnitKind::Champion);
            // [U-541] a monster's own death; [U-709] a champion's own (sounds/champions/<id>/death.wav: the champion maker writes it)
            const std::string own = !champ ? "mobs/" + model_id(d.u) + "_death"
                                    : set_.fx_own_pictures && d.u.champ >= 0 ? "champions/" + Resources::champion_id(d.u.champ) + "/death" : std::string();
            const auto death = champ ? cue(&d,"death",d.x,d.y) : Audio::Cue{};
            if (!death.effect)
                at(!death.voice && !own.empty() && res_.sound(own) ? own : structure ? "world/structure_down" : champ ? "death_champion" : "death", d.x, d.y, structure ? 99'999.f : float(kHearLoud));
            if (!champ) {  // its own burst
                const std::uint32_t c = mob_colour(model_id(d.u));
                const Rgba col = c ? hex(c) : team_colour(d.u.team);
                burst3d(Element::None, SubElement::Physical, d.x, d.y, structure ? 220.f : d.u.kind == std::uint8_t(UnitKind::Boss) ? 180.f : 40.f, col, structure || d.u.kind == std::uint8_t(UnitKind::Boss) ? 3.f : 1.f);
            }
        }
        if (!fresh && !it->second && d.u.alive && d.u.id == net.my_unit) personal("respawn");
        it->second = d.u.alive != 0;
    }
}

}  // namespace em
