// [U-667] The world in 3D (docs/RENDER3D.md phase D): the one 3D renderer (src/render3d) draws the ground from the map's grid (it
// follows every cell change), the fog of war and the night from the game's own vision and sky clock, and the models that stand on
// the map. The 2D code keeps drawing what it always drew, into two layers:
//   - the GROUND layer: what lies on the ground (skill shapes, rings, the aim, marks, clouds …): a picture the terrain shader lays on
//     the ground under the models (classic view: the screen's own pixels; the turning cameras: from above around where they look);
//   - the TOP layer: what stands or flies in 2D (effects in the air, bars, names, damage numbers …): a picture laid over the 3D one.
// Per frame: camera → ground layer → renderer begin → top layer (the models go to the renderer meanwhile) → the 3D picture → the
// top layer over it.
#include "game/match/pipeline.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <span>

#include "client/game_view.hpp"
#include "client/skill_media.hpp"
#include "client/unit_scale.hpp"
#include "client/skill_indicators.hpp"
#include "client/locale.hpp"
#include "core/sky_effects.hpp"
#include "core/world_clock.hpp"
#include "game/match/maps.hpp"
#include "game/mobs/objectives.hpp"
#include "game/mechanics/element_rules.hpp"
#include "game/world.hpp"
#include "map/map_noise.hpp"
#include "render3d/fx_noise.hpp"
#include "render3d/cliffs.hpp"
#include "render3d/motion_slots.hpp"
#include "render3d/lod_pose.hpp"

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

// [U-667] a model made in code (the placeholders, until models3d/ has the real one): flat faces, a colour per corner, parts that take
// the team colour (_TEAM) or glow; base at y = 0, 1 × 1 × 1 big (the instance scales it to the unit)
struct Maker {
    std::unique_ptr<r3d::ModelData> m = std::make_unique<r3d::ModelData>();
    // one triangle; `out` points out of the body there (the corners are turned so the face looks that way)
    void tri(r3d::Vec3 a, r3d::Vec3 b, r3d::Vec3 c, Rgba ca, Rgba cb, Rgba cc, float team, float glow, r3d::Vec3 out) {
        r3d::Vec3 n = r3d::cross(b - a, c - a);
        if (r3d::dot(n, n) < 1e-12f) return;
        n = r3d::normalize(n);
        if (r3d::dot(n, out) < 0) std::swap(b, c), std::swap(cb, cc), n = n * -1.f;
        const std::pair<r3d::Vec3, Rgba> corners[3] = {{a, ca}, {b, cb}, {c, cc}};
        for (const auto& [p, col] : corners) {
            r3d::Vertex v{};
            v.pos[0] = p.x, v.pos[1] = p.y, v.pos[2] = p.z;
            v.nrm[0] = std::int8_t(n.x * 127), v.nrm[1] = std::int8_t(n.y * 127), v.nrm[2] = std::int8_t(n.z * 127);
            v.col[0] = col.r, v.col[1] = col.g, v.col[2] = col.b, v.col[3] = col.a;
            v.extra[0] = std::uint8_t(team * 255), v.extra[1] = std::uint8_t(glow * 255);
            m->indices.push_back(std::uint32_t(m->vertices.size()));
            m->vertices.push_back(v);
        }
    }
    void quad(r3d::Vec3 a, r3d::Vec3 b, r3d::Vec3 c, r3d::Vec3 d, Rgba col, float team, float glow, r3d::Vec3 out) {
        tri(a, b, c, col, col, col, team, glow, out), tri(a, c, d, col, col, col, team, glow, out);
    }
    // a body turned on a lathe: the profile (radius, height) from the bottom up, `sides` faces round; the part between team_lo … team_hi
    // takes the team colour; jag > 0: each side a little wider or narrower (a rough lump)
    void lathe(std::span<const std::pair<float, float>> prof, int sides, Rgba col, float team_lo, float team_hi, float glow = 0, float jag = 0) {
        const auto r_at = [&](int i, float r) { return r * (1 + jag * (float((i * 7 + 3) % 5) / 4.f - 0.5f)); };
        for (int i = 0; i < sides; ++i) {
            const float a0 = 6.2831853f * float(i) / float(sides), a1 = 6.2831853f * float(i + 1) / float(sides), am = (a0 + a1) / 2;
            for (std::size_t k = 0; k + 1 < prof.size(); ++k) {
                const auto [r0, y0] = prof[k];
                const auto [r1, y1] = prof[k + 1];
                const auto at = [&](float a, int side, float r, float y) { return r3d::Vec3{r_at(side, r) * std::cos(a), y, r_at(side, r) * std::sin(a)}; };
                const float ym = (y0 + y1) / 2, team = ym >= team_lo && ym <= team_hi ? 1.f : 0.f;
                const r3d::Vec3 out{std::cos(am), ym > 0.5f ? 0.3f : -0.3f, std::sin(am)};
                const r3d::Vec3 p00 = at(a0, i, r0, y0), p10 = at(a1, (i + 1) % sides, r0, y0), p01 = at(a0, i, r1, y1), p11 = at(a1, (i + 1) % sides, r1, y1);
                const Rgba c0 = mixc(col, {0, 0, 0, 255}, int(18 * (1 - y0))), c1 = mixc(col, {0, 0, 0, 255}, int(18 * (1 - y1)));  // (a little darker low down)
                tri(p00, p10, p11, c0, c0, c1, team, glow, out), tri(p00, p11, p01, c0, c1, c1, team, glow, out);
            }
        }
    }
    std::unique_ptr<r3d::ModelData> done(const char* name, bool two_sided = false) {
        m->name = name;
        m->parts.push_back({0, std::uint32_t(m->indices.size()), -1, two_sided, 0.f});
        r3d::Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
        for (const r3d::Vertex& v : m->vertices)
            lo = {std::min(lo.x, v.pos[0]), std::min(lo.y, v.pos[1]), std::min(lo.z, v.pos[2])}, hi = {std::max(hi.x, v.pos[0]), std::max(hi.y, v.pos[1]), std::max(hi.z, v.pos[2])};
        m->lo = lo, m->hi = hi;
        return std::move(m);
    }
};

// [U-667] a clip of a model for an animation key (client/anim.hpp), falling back the way the sheets did: form_x → x, cast_w2 → cast_w →
// cast, attack2 / crit → attack, dash → run → walk, swim → walk, emote_x → emote, anything else (held states, recall …) → idle;
// [avl-art6] a model with its own form clips (form_idle: two looks in one body, Hei Bai's rage) falls back within the form
// (form_dash → form_run → form_walk → form_idle), never to the other look's clips
int clip_for(const r3d::ModelData& m, std::string key) {
    const bool own_form = key.starts_with("form_") && m.clip("form_idle") >= 0;
    if (own_form) key = key.substr(5);
    for (int guard = 0; guard < 8; ++guard) {
        if (const int c = m.clip(own_form ? "form_" + key : key); c >= 0) return c;
        if (key.starts_with("form_")) key = key.substr(5);
        else if (key.starts_with("cast_") && key.size() > 6 && std::isdigit(static_cast<unsigned char>(key.back()))) key.resize(6);
        else if (key.starts_with("cast_")) key = "cast";
        else if (key == "attack2" || key == "crit" || key == "attack_empowered") key = "attack";
        else if (key == "recall") key = "channel";
        else if (key == "dash") key = "run";
        else if (key == "run" || key == "swim") key = "walk";
        else if (key.starts_with("emote_")) key = "emote";
        else if (key == "idle") break;
        else key = "idle";
    }
    return own_form ? m.clip("form_idle") : m.clips.empty() ? -1 : 0;
}

// [U-667] behind the champion and in first person: how far (units) trees and the small things (long grass, shrubs) are drawn; they fade
// out over the last fifth (kFadeOut) by the see-through pattern of a unit in a bush, so nothing pops in or out
constexpr float kTreesFade = 2600, kSmallFade = 1500, kFadeOut = 1.25f;

// [U-638] the volcano model's outline (radius, height) as parts of the foot radius / the height: tools/art/world_models.py VOLCANO_PROFILE
constexpr std::array<std::array<float, 2>, 9> kVolcanoProfile{{{1.f, 0.f}, {0.93f, 0.06f}, {0.84f, 0.15f}, {0.74f, 0.28f}, {0.62f, 0.46f}, {0.53f, 0.62f},
                                                               {0.489f, 0.86f}, {0.442f, 0.97f}, {0.4252f, 1.f}}};
constexpr float kVolcanoModelR = 24.f;  // (the map size it was made for: the default volcano_size)

}  // namespace

bool GameView::world3d_ready() {
    const double now = double(SDL_GetTicks()) / 1000.0;
    if (!r3d_ && now >= r3d_retry_at_) {  // ([U-670] it could not start — no GPU memory: again every 3 s)
        r3d_retry_at_ = now + 3.0;
        auto r = std::make_unique<r3d::Renderer>();
        if (r->init(r_)) r3d_ = std::move(r);
        else SDL_Log("3D world: %s (tried again in 3 s)", SDL_GetError());
    }
    if (r3d_ && !r3d_ground_ && now >= ground_retry_at_) {  // the surfaces' textures of this match's packs ([U-670] again every 3 s until made)
        ground_retry_at_ = now + 3.0;
        // [U-698] each layer from the first pack that has it (its variant too): a pack with only some of them keeps the others
        r3d_->set_landscape(res_.file("textures/landscape.txt"));  // [U-773]
        r3d_ground_ = r3d_->set_ground([&](std::string_view layer) { return res_.file(std::format("textures/{}.png", layer)); });
        const int pic_pct = SDL_getenv("EM_MAP_PICTURE") ? std::atoi(SDL_getenv("EM_MAP_PICTURE")) : cur_map().ground_picture;  // (EM_MAP_PICTURE=<%>: a test without a map file)
        std::ifstream panel(res_.file("fx/minimap.txt"));
        map_frame_ = read_map_frame(panel, cur_map().id);
        map_art_.clear();
        if (map_frame_.paint) {
            const auto file = res_.file("textures/minimap.png");
            if (!file.empty()) {
                if (auto* chart = SDL_LoadPNG(file.c_str())) {
                    if (chart->w == kGridSize && chart->h == kGridSize && SDL_LockSurface(chart)) {
                        static_assert(sizeof(r3d::FxColor) == 4);
                        map_art_.resize(std::size_t(kGridSize) * kGridSize);
                        if (!SDL_ConvertPixels(kGridSize, kGridSize, chart->format, chart->pixels, chart->pitch,
                                               SDL_PIXELFORMAT_RGBA32, map_art_.data(), 4 * kGridSize))
                            map_art_.clear();
                        SDL_UnlockSurface(chart);
                    }
                    SDL_DestroySurface(chart);
                }
            }
        }
        r3d_->set_map_picture(pic_pct > 0 ? res_.file("textures/map_picture.png") : std::string(), pic_pct,
                              map_frame_.paint && map_art_.empty() ? &map_art_ : nullptr);
        std::ranges::fill(map_raw_, 0xffffffffu);
        initial_fog_ready_ = false;
        // [U-638] this map's swamps and volcanoes: their own ground (murky water, black rock, ash), as the 2D ground paints them
        std::vector<std::uint8_t> places(std::size_t(kGridSize) * kGridSize, 0);
        for (const PlaceKind k : {PlaceKind::Swamp, PlaceKind::Volcano})
            for (const MapPlace& mp : map_places(k)) {
                const CellPt c = mp.mirror ? mirror(mp.at) : mp.at;
                const int r = mp.radius * 3 / 2 + 2;
                for (int y = std::max(0, c.second - r); y <= std::min(kGridSize - 1, c.second + r); ++y)
                    for (int x = std::max(0, c.first - r); x <= std::min(kGridSize - 1, c.first + r); ++x)
                        if (place_at(k, x, y)) places[std::size_t(y) * kGridSize + std::size_t(x)] = k == PlaceKind::Volcano ? r3d::kPlaceVolcano : r3d::kPlaceSwamp;
            }
        r3d_->set_places(std::move(places));
        terrain_dirty_ = true;
    }
    return r3d_ != nullptr;
}

bool GameView::ground_hit(const r3d::Ray& ray, float reach, r3d::Vec3& at) const {
    const r3d::Terrain& ter = r3d_->terrain();
    const auto above = [&](float t) { const r3d::Vec3 p = ray.o + ray.d * t; return p.y - ter.height(p.x, p.z); };
    float t0 = 0, step = 16.f;
    if (cam3_.ortho && ray.d.y < -0.01f) t0 = std::max(0.f, (ray.o.y - 200.f) / -ray.d.y);  // (the classic eye is far away: start just over the hills)
    for (float t = t0; t <= t0 + reach; t += step)
        if (above(t) <= 0) {  // crossed the ground between t - step and t: halve the step a few times
            float lo = std::max(t0, t - step), hi = t;
            for (int i = 0; i < 8; ++i) (above((lo + hi) / 2) > 0 ? lo : hi) = (lo + hi) / 2;
            at = ray.o + ray.d * hi;
            return true;
        }
    return false;
}

// [U-695] Older installs can lack the wildlife set. Prefer each object's own file.
// Resolve the backup once per model, outside the per-unit draw loop.
namespace {
std::string_view look_alike(std::string_view id) {
    static constexpr std::pair<std::string_view, std::string_view> kLike[] = {
        // [U-689] epic monsters
        {"ember_drake", "companion_dragon"}, {"tide_drake", "companion_dragon"}, {"stone_drake", "companion_dragon"}, {"gale_drake", "companion_dragon"},
        {"storm_drake", "companion_dragon"}, {"mire_drake", "companion_dragon"}, {"elder_sun_dragon", "sun_dragons"}, {"great_gloom", "face_stealer"},
        {"gloom_grub", "cursed_spirit"}, {"shade_mite", "dark_spirit"}, {"spirit_herald", "knowledge_seeker"}, {"spirit_charger", "knowledge_seeker"},
        {"hungering_spirit", "swamp_monster"}, {"ravaging_spirit", "swamp_monster"}, {"thorned_spirit", "swamp_monster"}, {"river_crab", "platypus_bear"},
        {"web_mother", "dark_spirit"}, {"korg", "dark_spirit"},
        {"dune_scorpion", "sand_scorpion"},
        // Dota-like (the Face Stealer stays out of a match with the Colossus: jungle.cpp)
        {"ancient_colossus", "face_stealer"}, {"spirit_idol", "great_spirit_core"}, {"eye_of_wan_shi_tong", "knowledge_seeker"},
        {"watchtower_camp", "spirit_seal"}, {"spirit_lotus_pond", "spirit_lotus"}, {"nation_banner", "spirit_altar"},
        // Smite-like: bosses, camps, lane units, objects; the phoenix and the titan are the inhibitor and the nexus
        {"ember_sovereign", "sun_dragons"}, {"ashen_oni", "angry_beast"}, {"primal_cinder_beast", "angry_beast"}, {"magma_colossus", "swamp_monster"},
        {"awakened_colossus", "swamp_monster"}, {"ash_effigy", "training_dummy"}, {"flame_seer", "cursed_spirit"}, {"ox_spirit_king", "platypus_bear"},
        {"totem_of_the_four_winds", "spirit_seal"}, {"fire_ferret_manticore", "angry_beast"}, {"pond_satyr_spirit", "wandering_spirit"},
        {"chimera_of_three_nations", "platypus_bear"}, {"saber_moose_centaur", "angry_beast"}, {"tree_dryad", "wandering_spirit"},
        {"sand_scorpion", "spirit_wolf"}, {"void_lurker", "dark_spirit"}, {"wind_harpy", "wandering_spirit"}, {"elder_wind_harpy", "wandering_spirit"},
        {"bandit_brute", "bandit"}, {"moon_spirit_queen", "knowledge_seeker"}, {"elder_cinder", "sun_dragons"}, {"cinder_imp", "cursed_spirit"},
        {"siege_golem", "minion_siege"}, {"stone_ox", "minion_siege"}, {"rune_fire_charge", "rune_2"}, {"smite_pot", "item_pouch"}, {"smite_vase", "item_pouch"},
        {"smite_crate", "item_chest"}, {"bandit_stash", "item_chest"}, {"smite_ritual_site", "spirit_altar"}, {"smite_teleporter", "wind_gate"},
        {"smite_phoenix_fire", "inhibitor_fire"}, {"smite_phoenix_earth", "inhibitor_earth"}, {"smite_phoenix", "inhibitor_fire"},
        {"smite_titan_fire", "nexus_fire"}, {"smite_titan_earth", "nexus_earth"}, {"smite_titan", "nexus_fire"},
    };
    for (const auto& [a, b] : kLike)
        if (a == id) return b;
    return {};
}
}  // namespace

// [U-667] the packs' models3d/<id>.glb; else a champion's own model in its folder, champions/<champion>/<id>.glb (<id> = <champion>,
// <champion>_lod or <champion>__<skin>)
int GameView::model3d(const std::string& id) {
    if (const auto it = m3d_.find(id); it != m3d_.end()) return it->second;
    if (const std::string_view like = look_alike(id); !like.empty() && res_.file("models3d/" + id + ".glb").empty())  // [U-695]
        return m3d_[id] = model3d(std::string(like));
    int m = -1;
    const bool far_mesh = id.ends_with("_lod");
    const auto full = far_mesh ? id.substr(0, id.size() - 4) : id;
    const auto champ = full.substr(0, full.find("__"));
    const auto f = res_.model_file(full, far_mesh);
    if (!f.empty() && r3d_) {  // [U-669] read in the background (the placeholder, or its far model, until it is ready)
        // [U-669] GPU memory: the champions keep their pictures' full size (Low / Medium: 1024 px), everything else the far models' 1024 px
        bool hero = false;
        for (int c = 0; c < int(champions().size()) && !hero; ++c) hero = Resources::champion_id(c) == champ;
        m = r3d_->load_model_async(f, hero && set_.render_quality >= 2 ? 0 : 1024);
        if (m >= 0) m3d_id_[m] = id;
    }
    return m3d_[id] = m;
}

int GameView::nation3d(const std::string& kind, int team) {
    if (team == int(Team::FireNation) || team == int(Team::EarthNation))
        if (const int m = model3d(kind + (team == int(Team::EarthNation) ? "_earth" : "_fire")); m >= 0) return m;
    for (const std::string& id : {kind, kind + "_fire", kind + "_earth"})  // (any nation's: the team colour marks it)
        if (const int m = model3d(id); m >= 0) return m;
    return -1;
}

const GameView::Lod3D& GameView::lod3d(int model) {
    static const Lod3D kNone;
    if (const auto it = lod3d_.find(model); it != lod3d_.end()) return it->second;
    const auto id = m3d_id_.find(model);
    if (id == m3d_id_.end()) return kNone;
    // [fanmodels] a skin: ITS OWN far model (<champion>__<skin>_lod), else none (the full model far away too): the champion's far model
    // would show the other look (a fan-made default vs our "classic" skin)
    const std::string& full = id->second;
    const int lod = full.ends_with("_lod") ? -1 : model3d(full + "_lod");
    const r3d::ModelData* md = r3d_->model(model);
    const r3d::ModelData* ld = r3d_->model(lod);
    if (!md || (lod >= 0 && !ld)) return kNone;  // ([U-669] one of them still on the way: asked again next frame)
    auto [it, fresh] = lod3d_.try_emplace(model);
    if (!ld || !r3d::matching_lod(*md, *ld)) return it->second;
    for (const r3d::Clip& c : md->clips) it->second.clips.push_back(ld->clip(c.name));
    it->second.lod = lod;
    return it->second;
}

bool GameView::far3d(float px, bool was) const {
    static constexpr float kFarPx[] = {260, 170, 100, 0};  // [U-667] docs/RENDER3D.md section 9: Low … Ultra (Ultra: always the full model)
    const float at = kFarPx[std::clamp(set_.render_quality, 0, 3)];
    return px < at * (was ? 1.12f : 0.88f);
}

std::string GameView::skin3d(const NetClient& net, const net::NetUnit& u) {
    if (u.champ < 0 || std::size_t(u.champ) >= champions().size()) return {};
    const std::string& chosen = set_.prefs(champions()[std::size_t(u.champ)].name).skin;
    if (u.id == net.player_unit) return chosen;
    // [fin-ui][U-98] by group (allies / enemies / listed nicknames), per champion and per server: Settings::skin_policy
    const auto who = net.roster.find(u.id);
    const int policy = set_.skin_policy(u.team == net.my_team ? Settings::SkinWho::Ally : Settings::SkinWho::Enemy, who == net.roster.end() ? std::string_view() : std::string_view(who->second.name),
                                        champions()[std::size_t(u.champ)].name);
    if (policy == 2) return chosen;
    if (policy == 0 || who == net.roster.end() || who->second.champ != u.champ) return {};
    if (const auto token = net.skin_tokens.find(u.id); token != net.skin_tokens.end()) {
        const auto& [kit, key] = token->second;
        if (kit != net::skin_kit_name(u.champ) || !net::valid_skin_key(key)) return {};
        const auto available = res_.skins_of(u.champ);
        return std::ranges::find(available, key) != available.end() ? key : std::string{};
    }
    const auto sent = net.skins.find(u.id);
    // A GLB-only selection has no network portrait. Never match an empty
    // upload against the first local model that also lacks a splash.
    if (sent == net.skins.end() || sent->second.empty()) return {};
    auto& match = skin3d_[u.id];
    if (match.champ != u.champ || match.splash != sent->second) {
        match = {u.champ, sent->second, {}};
        for (const auto& skin : res_.skins_of(u.champ))
            if (res_.skin_upload(u.champ, skin) == match.splash) {
                if (!match.skin.empty()) {
                    match.skin.clear();  // A shared portrait cannot identify one skin.
                    break;
                }
                match.skin = skin;
            }
    }
    return match.skin;
}

int GameView::placeholder3d(Ph p) {
    int& id = ph3d_[std::size_t(p)];
    if (id >= 0 || !r3d_) return id;
    Maker mk;
    const Rgba light{235, 230, 220, 255};
    switch (p) {
        case Ph::Body: {  // a figure: body, a belt in the team colour, the head, a nose that shows where it looks (+z)
            static constexpr std::pair<float, float> kProf[] = {{0, 0},       {0.3f, 0},     {0.34f, 0.2f},  {0.4f, 0.46f}, {0.46f, 0.62f}, {0.3f, 0.7f},
                                                                {0.13f, 0.73f}, {0.2f, 0.77f}, {0.22f, 0.88f}, {0.16f, 0.97f}, {0, 1}};
            mk.lathe(kProf, 12, light, 0.3f, 0.55f);
            const float x = 0.05f, y0 = 0.82f, y1 = 0.88f, z0 = 0.18f, z1 = 0.36f;
            const Rgba nose{250, 245, 235, 255};
            mk.quad({-x, y1, z0}, {x, y1, z0}, {x, y1, z1}, {-x, y1, z1}, nose, 0, 0, {0, 1, 0});
            mk.quad({-x, y0, z1}, {x, y0, z1}, {x, y1, z1}, {-x, y1, z1}, nose, 0, 0, {0, 0, 1});
            mk.quad({x, y0, z0}, {x, y0, z1}, {x, y1, z1}, {x, y1, z0}, nose, 0, 0, {1, 0, 0});
            mk.quad({-x, y0, z0}, {-x, y0, z1}, {-x, y1, z1}, {-x, y1, z0}, nose, 0, 0, {-1, 0, 0});
            id = r3d_->add_model(mk.done("placeholder_body"));
            break;
        }
        case Ph::Tower: {  // a building: a stone tower, its crown in the team colour
            static constexpr std::pair<float, float> kProf[] = {{0, 0}, {0.5f, 0}, {0.5f, 0.08f}, {0.38f, 0.12f}, {0.32f, 0.78f}, {0.42f, 0.8f}, {0.42f, 0.88f}, {0.3f, 0.9f}, {0, 1}};
            mk.lathe(kProf, 8, {176, 170, 160, 255}, 0.78f, 0.92f);
            id = r3d_->add_model(mk.done("placeholder_tower"));
            break;
        }
        case Ph::Crystal: {  // a nexus: a crystal on a plinth, glowing in the team colour
            static constexpr std::pair<float, float> kProf[] = {{0, 0}, {0.5f, 0}, {0.5f, 0.12f}, {0.3f, 0.2f}, {0.42f, 0.55f}, {0, 1}};
            mk.lathe(kProf, 6, {150, 152, 165, 255}, 0.2f, 1.f, 0.12f);
            id = r3d_->add_model(mk.done("placeholder_crystal"));
            break;
        }
        case Ph::Box: {  // a block (walls raised by skills, an inhibitor): white, the instance tints it
            const r3d::Vec3 c[8] = {{-0.5f, 0, -0.5f}, {0.5f, 0, -0.5f}, {0.5f, 0, 0.5f}, {-0.5f, 0, 0.5f}, {-0.5f, 1, -0.5f}, {0.5f, 1, -0.5f}, {0.5f, 1, 0.5f}, {-0.5f, 1, 0.5f}};
            const Rgba w{255, 255, 255, 255};
            mk.quad(c[4], c[5], c[6], c[7], w, 0, 0, {0, 1, 0}), mk.quad(c[0], c[1], c[2], c[3], w, 0, 0, {0, -1, 0});
            mk.quad(c[0], c[1], c[5], c[4], mixc(w, {0, 0, 0, 255}, 12), 0, 0, {0, 0, -1}), mk.quad(c[3], c[2], c[6], c[7], mixc(w, {0, 0, 0, 255}, 12), 0, 0, {0, 0, 1});
            mk.quad(c[0], c[3], c[7], c[4], mixc(w, {0, 0, 0, 255}, 12), 0, 0, {-1, 0, 0}), mk.quad(c[1], c[2], c[6], c[5], mixc(w, {0, 0, 0, 255}, 12), 0, 0, {1, 0, 0});
            id = r3d_->add_model(mk.done("placeholder_box"));
            break;
        }
        case Ph::Lump: {  // an iceberg (or a rock): a rough lump
            static constexpr std::pair<float, float> kProf[] = {{0, 0}, {0.5f, 0.05f}, {0.47f, 0.45f}, {0.3f, 0.8f}, {0.1f, 1}, {0, 1}};
            mk.lathe(kProf, 7, {218, 238, 250, 255}, 2, 2, 0, 0.35f);
            id = r3d_->add_model(mk.done("placeholder_lump"));
            break;
        }
        case Ph::Grass: {  // a bush cell's long grass: blades leaning out of a clump, dark at the foot, light at the tip
            for (int i = 0; i < 14; ++i) {
                const float a = float(i) * 2.39996f, r = 0.12f + 0.3f * float((i * 5) % 7) / 6.f, h = 0.6f + 0.4f * float((i * 3) % 5) / 4.f;
                const r3d::Vec3 base{std::cos(a) * r, 0, std::sin(a) * r}, side{-std::sin(a) * 0.05f, 0, std::cos(a) * 0.05f};
                const r3d::Vec3 tip = base + r3d::Vec3{std::cos(a) * 0.18f, h, std::sin(a) * 0.18f};
                mk.tri(base - side, base + side, tip, {96, 120, 40, 255}, {96, 120, 40, 255}, {214, 220, 120, 255}, 0, 0, {std::cos(a), 0, std::sin(a)});
            }
            id = r3d_->add_model(mk.done("placeholder_grass", true));
            break;
        }
        case Ph::Count: break;
    }
    return id;
}

// [U-556][U-667] a place in the world on the screen, `h` units over the flat ground: the ground layer's own view, the turning cameras' (the
// cues over the units, a pickup's icon), else the classic view's
GameView::WorldPt GameView::world_pt(float x, float y, float h) const {
    if (cam3d_.on && !ground_pass_) return cam3d_.project(x, y, h);
    return {view_.sx(x), view_.sy_h(y, h), view_.zoom, view_.gy, true};
}

// [U-503][U-667] bending particles of the game itself (dust when a unit is thrown up and lands, ice under a surfer, a death, a
// transformation): the 3D effects' particles, only with the Options' particles on
void GameView::burst3d(Element el, SubElement sub, float x, float y, float r, Rgba c, float power) {
    if (r3d_ && !set_.dev_mode && dir_.particles && set_.fx_particles > 0) r3d_->effects().burst(el, sub, {x, r3d_->terrain().height(x, y), y}, r, {c.r, c.g, c.b, c.a}, power);
}
void GameView::trail3d(Element el, SubElement sub, float x, float y, float r, Rgba c, float boost) {
    if (r3d_ && !set_.dev_mode && dir_.particles && set_.fx_particles > 0) r3d_->effects().trail(el, sub, {x, r3d_->terrain().height(x, y), y}, r, {c.r, c.g, c.b, c.a}, boost);
}

// fx/style.txt can also describe how the pack paints its objectives and units.
bool GameView::drawn_fx() {
    const std::string key = res_.pack();
    if (key != fx_style_pack_) {
        fx_style_pack_ = key;
        fx_style_drawn_ = true;
        minion_scale_ = {};
        fx_surfaces_ = ground_altars_ = anchored_nest_ = painted_minions_ = false;
        if (const std::string path = res_.file("fx/style.txt"); !path.empty()) {
            std::ifstream in(path);
            std::string w;
            while (in >> w) {
                if (w.starts_with('#')) {
                    std::getline(in, w);
                    continue;
                }
                if (w == "ground_altars") ground_altars_ = true;
                else if (w == "anchored_nest") anchored_nest_ = true;
                else if (w == "painted_minions") painted_minions_ = true;
                else if (minion_scale_.read(w, in)) continue;
                else if (w == "soft" || w == "drawn" || w == "animated") {
                    fx_style_drawn_ = w != "soft";
                    fx_surfaces_ = w == "animated";
                }
            }
        }
    }
    return set_.fx_style == 1 || (set_.fx_style != 2 && fx_style_drawn_);
}

// [U-565] the comet: it comes for three minutes before it lands (29:00), burns over the world while its power lasts, then fades
// (comet_q_: 0 none … 1 its power is on; the sky of the turning cameras and effects3d draw it); returns how strongly it shows
float GameView::comet_update(std::int64_t real_ms) {
    constexpr std::int64_t kApproach = 3 * 60'000, kFade = 60'000;
    comet_q_ = 0;
    if (!sky_enabled() || !(cur_rules().sky_events & kSkyComet)) return 0;  // [U-578] this map has no comet
    const std::int64_t land = WorldClock::kCometMs, gone = WorldClock::kCometMs + kCometBuffMs;
    if (real_ms < land - kApproach || real_ms > gone + kFade) return 0;
    const float q = real_ms < land ? 0.25f + 0.75f * float(real_ms - (land - kApproach)) / float(kApproach)
                                   : real_ms < gone ? 1.f : 1.f - float(real_ms - gone) / float(kFade);
    comet_q_ = real_ms < land ? std::min(q, 0.99f) : q;  // [U-558] 1 = its power is on (the flames burn bigger), < 1 = only the red wash
    return q;
}

// [U-558] while the comet is near, everything is washed red: one rect over the screen after the world, before the panels
// ([avl-b4] [U-719] E9 own_comet: my own comet, % of its strength: only my screen)
void GameView::draw_comet_tint(std::uint8_t own_comet) {
    if (!sky_enabled()) return;
    const float q = std::max(comet_q_, own_comet > 0 ? 0.5f + 0.5f * float(own_comet) / 100.f : 0.f);
    if (q > 0) fill_rect(r_, 0, 0, float(view_.sw), float(view_.sh), hex(0x6C1901, std::uint8_t(25.5f * q)));
}

// [U-638][U-663][U-667] a volcano: its mountain is a model (tools/art/world_models.py volcano: the basalt cone with its furrows, the jagged
// rim, the crater's lava lake), sized by the map's volcano size and turned along its first stream; over it, as the 3D effects, what is
// light and not a body: the lava streams glowing down it where the map's streams run (crust, lava, the hot middle, flickering), their
// warm light, the crater's glow, the smoke rising and drifting with the wind, lit orange from below
void GameView::draw_volcano(const MapPlace& p, Rgba light) {
    const float now = float(SDL_GetTicks() % 3'600'000) / 1000.f;
    const CellPt c = p.mirror ? mirror(p.at) : p.at;
    const float cx = float(c.first * kCellUnits + kCellUnits / 2), cy = float(c.second * kCellUnits + kCellUnits / 2);
    const float R = float(p.radius * kCellUnits), rb = float(kMountainDepth) * R * 1.05f, rc = rb * kVolcanoProfile.back()[0], H = rb * 1.15f;
    const float turn = float(lava_stream_angle(p, 0));
    stand3d(model3d("volcano"), Ph::Lump, {18, 10, 18}, cx, cy, 0, std::cos(turn), std::sin(turn), float(p.radius) / kVolcanoModelR, light);
    const auto surface_h = [&](float r) {  // the model's height at a distance from the middle
        const float q = r / rb;
        for (std::size_t i = 1; i < kVolcanoProfile.size(); ++i)
            if (q >= kVolcanoProfile[i][0]) {
                const auto &a = kVolcanoProfile[i - 1], &b = kVolcanoProfile[i];
                return H * (b[1] + (a[1] - b[1]) * (q - b[0]) / std::max(1e-3f, a[0] - b[0]));
            }
        return H;
    };
    r3d::Effects& fx = r3d_->effects();
    const float base = r3d_->terrain().height(cx, cy);
    const std::uint32_t seed = std::uint32_t(c.first * 977 + c.second);
    for (int k = 0; k < kLavaStreams; ++k) {
        constexpr int kSeg = 14;
        const float th0 = float(lava_stream_angle(p, k));
        std::array<r3d::FxPoint, kSeg + 1> crust{}, lava{}, hot{};
        for (int s = 0; s <= kSeg; ++s) {  // from just under the rim down to the foot, meandering like the map's stream
            const float r = rc * 1.03f + (rb * 0.99f - rc * 1.03f) * float(s) / kSeg, th = th0 + std::sin(r / kCellUnits * 0.35f + float(k)) * 0.12f;
            const r3d::Vec3 at{cx + std::cos(th) * r, base + surface_h(r) + 6, cy + std::sin(th) * r};
            const float w = 7.f + 11.f * float(s) / kSeg, g = 0.75f + 0.25f * std::sin(now * 2.2f + float(k) * 1.7f + float(s) * 0.9f);
            crust[std::size_t(s)] = {at, w * 1.9f, {70, 18, 8, 170}};
            lava[std::size_t(s)] = {at, w, {std::uint8_t(235 * g), std::uint8_t(92 * g), std::uint8_t(22 * g), 240}};
            hot[std::size_t(s)] = {at, w * 0.35f, {255, std::uint8_t(205 * g), std::uint8_t(110 * g), 230}};
        }
        fx.group(crust[kSeg / 2].p);
        fx.ribbon(crust, r3d::FxBlend::Alpha);
        fx.ribbon(lava, r3d::FxBlend::Alpha);
        fx.ribbon(hot, r3d::FxBlend::Add);
        for (int s = 2; s <= kSeg; s += 4) fx.sprite({.at = lava[std::size_t(s)].p, .size = 40, .col = {255, 110, 40, 60}, .blend = r3d::FxBlend::Add});  // its warm light
    }
    const float pulse = 0.5f + 0.5f * std::sin(now * 1.7f);  // the crater's glow over the lake
    const r3d::Vec3 crater{cx, base + H * 0.95f, cy};
    fx.group(crater);
    fx.sprite({.at = crater, .size = rc * 2.2f, .col = {255, 120, 40, std::uint8_t(80 + 50 * pulse)}, .blend = r3d::FxBlend::Add, .aspect = 0.7f});
    for (int j = 0; j < 9; ++j) {  // smoke: grey puffs rising from the crater and drifting with the wind, lit orange from below
        const float q = std::fmod(now * 0.07f + float(j) / 9.f + rnd01(seed, std::uint32_t(200 + j)) * 0.05f, 1.f);
        const r3d::Vec3 at{cx + q * 260.f + (rnd01(seed, std::uint32_t(220 + j)) - 0.5f) * 60.f, base + H + 30.f + q * 720.f, cy - q * 70.f};
        const float a = std::min(1.f, q * 8.f) * (1.f - q);
        const int warm = int((1 - q) * 35);
        fx.group(at);
        fx.sprite({.at = at, .size = 80.f + q * 220.f, .col = {std::uint8_t(128 + (200 - 128) * warm / 100), std::uint8_t(122 + (100 - 122) * warm / 100),
                                                         std::uint8_t(118 + (50 - 118) * warm / 100), std::uint8_t(235 * a)}});
    }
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
    if (cam3d_.on) mode = cam_mode() == 1 ? r3d::CamMode::Turning : cam_mode() == 2 ? r3d::CamMode::Behind : r3d::CamMode::FirstPerson;  // ([U-706] or the director's)
    else ci = {}, ci.focus = {view_.cx, 0, view_.cy}, ci.zoom = view_.zoom, ci.flip = view_.flip, ci.tilt = std::asin(std::clamp(view_.gy, 0.05f, 1.f));
    cam3_ = r3d::make_camera(mode, ci, W, H);
    // ---- the turning cameras: what the player aims at (the cross in the middle, or the cursor) on the ground
    const bool cross = cam3d_.on && set_.camera_mode >= 2 && dir_.cam < 0;  // ([U-706] the director's cameras: the cursor)
    float ax = cross ? W / 2 : ui.mx, ay = cross ? H / 2 : ui.my;
    if (cross && set_.aim_eyes(set_.camera_mode) && face_.ok()) ax += face_.gaze_x * W / 2 * 0.8f, ay += face_.gaze_y * H / 2 * 0.8f;  // [U-555]
    ++frame3d_, pick_sx_ = ax, pick_sy_ = ay;
    if (cam3d_.on) {  // [U-667] D6: on the real ground (hills too); nothing within reach: the point as far as it reaches
        const r3d::Ray ray = cam3_.ray(ax, ay);
        r3d::Vec3 g = ray.o + ray.d * 3600.f;
        (void)ground_hit(ray, 3600.f, g);
        aim_x_ = std::clamp(g.x, 0.f, float(kMapUnits)), aim_y_ = std::clamp(g.z, 0.f, float(kMapUnits));
    }
    // ---- 1. the ground layer: the usual 2D drawing of what lies on the ground (ground_pass_), then the aim's shapes (draw_indicator)
    float su, sv, ou, ov;  // where it lies: uv = (x * su + ou, y * sv + ov)
    if (!cam3d_.on) {  // the screen's own pixels: the classic view maps the ground onto the screen
        layer_target(layer_rt_, layer_w_, layer_h_, int(W), int(H));
        const float s = view_.flip ? -1.f : 1.f;
        su = s * view_.zoom / W, sv = s * view_.zoom * view_.gy / H, ou = 0.5f - su * view_.cx, ov = 0.5f - sv * view_.cy;
    } else {  // from above, around where the camera looks (like the turning cameras' ground picture)
        constexpr int kRt = 2048;
        const float span = (cam_mode() == 1 ? 5200.f : 3600.f) * std::clamp(cam_in_.dist_k, 1.f, 2.5f);  // ([U-706] a farther camera sees more ground)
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
    r3d_->set_scene_shadows(set_.fx_shadows);
    if (r3d_quality_ != set_.render_quality) r3d_quality_ = set_.render_quality, r3d_->set_quality(set_.render_quality);
    const bool terrain_dirty3d = terrain_dirty_;
    if (terrain_dirty_) terrain_dirty_ = false, r3d_->set_terrain(net.seen);
    if (!dir_.fog) {  // [U-549] the director's fog switch
        if (light_sent_.second != -3) r3d_->set_light_map({}), light_sent_ = {-1, -3};
    } else if (const std::pair<double, int> at{fog_fade_from_, fog_fade_t_}; at != light_sent_) {
        // [U-778] A new map or a switch back from the director's clear
        // lighting needs the complete image. Subsequent fades have a delta.
        if (fog_shown_px_.size() != fog_px_.size()) r3d_->set_light_map(fog_px_);
        else if (light_sent_.second < 0) r3d_->set_light_map(fog_shown_px_);
        else r3d_->update_light_map(fog_shown_px_, fog_changed_);
        light_sent_ = at;
    }
    r3d_->set_ground_overlay(layer_rt_, su, sv, ou, ov);
    r3d::Camera rc = cam3_;
    rc.w = std::max(1.f, std::round(W * rs)), rc.h = std::max(1.f, std::round(H * rs_y));
    std::int64_t sky_ms = net.start_ms + net.cur.now_ms;
    if (const char* t = SDL_getenv("EM_SKY_MS")) sky_ms = std::atoll(t);  // (a test: the sky of that moment of a match: the stars, the moon, the comet …)
    const SkyState sky = map_sky(sky_ms);
    comet_update(sky.real_ms);  // [U-565] (in the sky of the turning cameras; the classic view: effects3d)
    r3d::Light light = scene_light(sky);
    light.comet = cam3_.ortho ? 0.f : comet_q_;
    // [U-777] A director can bypass post-processing. The stage and map maker have no bloom pass.
    light.bloom = screen && dir_.post && post_.ready() && !set_.dev_mode && set_.fx_bloom;
    web_caster_ = nest_boss_ = -1;
    CellPt pit{-1, -1};
    if (anchored_nest_)
        for (const auto& slot : cur_map().objective_slots)
            if (slot.slot == ObjSlot::VilemawPit) pit = slot.cell;
    for (const auto& camp : net.cur.camps) {
        if (camp.epic != 2 + int(ObjKind::Vilemaw)) continue;
        if (anchored_nest_) {
            pit = {camp.x, camp.y};
            nest_boss_ = camp.name_id;
        }
        if (camp.form && camp.extra_s && !camp.respawn_s) {
            web_caster_ = camp.name_id;
            web_phase_ = float(camp.form - 1) / 254.f;
        }
    }
    r3d_->effects().set_animation_style(indicators::animated_surface(set_.fx_style, fx_surfaces_), dir_.particles && set_.fx_particles > 0 && !set_.dev_mode);
    r3d_->begin(rc, light, now_s);
    r3d_->set_models_hidden(set_.dev_mode);  // [U-685] the developer view draws no models: the hitboxes on the ground layer are all of it
    // ---- 3. the models (statics3d, unit3d) and, on the top layer, the 2D cues over them: status signs, bars, names, damage numbers
    layer_target(top_rt_, top_w_, top_h_, int(W), int(H));
    hands3d_.clear();
    if (terrain_dirty3d || cells3d_trees_ != set_.tree_models) cells3d_update(net);  // [U-667] D3
    statics3d(net, now_s);
    // The ledge belongs to the terrain even before the monster spawns or
    // while it is out of sight. Its model origin is the centre of the pit.
    if (Grid::in_bounds(pit.first, pit.second)) {
        const int nest = model3d("web_nest");
        if (nest >= 0 && r3d_->model(nest))
            stand3d(nest, Ph::Lump, {}, (float(pit.first) + .5f) * kCellUnits, (float(pit.second) + .5f) * kCellUnits,
                    0, 0, 1, 100.f / kUnitsPerMetre);
    }
    draw_units(net, now_s);
    view_ = keep;
    draw_corpses(now_s);  // [U-713]
    draw_veiled(net, now_s);  // [sec-vision] [U-688] shimmers and silhouettes
    view_ = keep;
    if (!set_.dev_mode) draw_skill_objects_over(now_s);  // [U-614] held things
    if (dir_.effects) draw_hits(net, now_s);  // (the numbers; the hits themselves: effects3d)
    view_ = keep;
    if (!cam3d_.on) draw_world_over(net, now_s);  // (the turning cameras: on the ground layer)
    for (const auto& cl : net.cur.clouds)  // [U-350][U-663] someone coming through a portal: its beam stands
        if (cl.kind == 6 && !set_.dev_mode) {
            const std::uint8_t a = std::uint8_t(60 + 90 * (0.5f + 0.5f * float(std::sin(tick_f_ * 0.06))));
            light_column(float(cl.x), float(cl.y), 22, {200, 230, 255, a}, {235, 245, 255, a});
        }
    draw_comet_tint(net.cur.me.own_comet);  // [U-558] the red wash stays 2D
    draw_wheels();
    view_ = keep;
    effects3d(net, now_s);  // [U-667] phase C: the skills' effects in 3D
    // ---- 4. the 3D picture, then the top layer over it
    SDL_Texture* pic = r3d_->end();
    if (static const bool check = SDL_getenv("EM_PICK_CHECK") != nullptr; check && frame3d_ % 240 == 0) {  // (a test: each unit's drawn middle, clicked)
        int n = 0, self = 0, front = 0, missed = 0;
        const float keep_x = pick_sx_, keep_y = pick_sy_;
        for (const DrawUnit& d : draw_)
            if (const auto it = u3d_.find(d.u.id); d.u.alive && it != u3d_.end() && it->second.drawn == frame3d_) {
                float sx = 0, sy = 0;
                if (!cam3_.to_screen((it->second.foot + it->second.top) * 0.5f, sx, sy) || sx < 0 || sy < 0 || sx > W || sy > H) continue;
                pick_sx_ = sx, pick_sy_ = sy, ++n;
                const DrawUnit* got = unit_at(d.x, d.y, false);
                (got == &d ? self : got ? front : missed) += 1;
            }
        pick_sx_ = keep_x, pick_sy_ = keep_y;
        SDL_Log("pick check (camera %d): %d units on the screen, %d picked themselves, %d a unit in front of them, %d missed", int(mode), n, self, front, missed);
    }
    SDL_SetRenderTarget(r_, screen);
    const SDL_FRect full{0, 0, W, H};
    if (pic) SDL_RenderTexture(r_, pic, nullptr, &full);
    if (top_rt_) SDL_RenderTexture(r_, top_rt_, nullptr, &full);
    draw_popups(W, H, rs, rs_y);  // [U-640][U-723] the words of skills that met, of group bending
    // ---- 5. the turning cameras: the cross, and a flat view for everything after this (the panels; the orders go to what I aim at)
    if (cam3d_.on) {
        if (cross) {
            const Rgba wc = smite_cross_hot(net) ? Rgba{255, 90, 80, 235} : Rgba{255, 255, 255, 220};  // ([U-690] red: the aim assist has a target)
            fill_rect(r_, ax - 12, ay - 1, 8, 2, wc), fill_rect(r_, ax + 4, ay - 1, 8, 2, wc), fill_rect(r_, ax - 1, ay - 12, 2, 8, wc), fill_rect(r_, ax - 1, ay + 4, 2, 8, wc);
        }
        view_.flip = false, view_.gy = 1, view_.hz = 0, view_.zoom = 0.85f;
        view_.cx = aim_x_ - (ui.mx - view_.sw / 2) / view_.zoom, view_.cy = aim_y_ - (ui.my - view_.sh / 2) / view_.zoom;
    }
}


// [U-640][U-723] every word the skills put over the world goes out here, in one look (mix_tag) and one placement: the labels of skills
// that met (mix_shown_: Mud, Steam, Lava, Firestorm, group bending, the clashes …) and the effects' own (a fed zone's x2, where the
// effects placed them). Off the fight: up and to the side of the spot (the skills' about 1.25 champion heights over the effect's edge),
// on the side with fewer units, clear of every unit's body and bar on the screen and of each other (a second one beside the first),
// inside the screen; a faint thin line leads to the spot. Options: none at all when the group-bending labels are off.
void GameView::draw_popups(float W, float H, float rs, float rs_y) {
    if (set_.mix_labels == 0) return;
    struct Pop { std::string text; std::uint32_t col; float sx, sy, rise, alpha, scale; };
    std::vector<Pop> pops;
    for (const MixShown& m : mix_shown_) {
        float sx = 0, sy = 0, ux = 0, uy = 0;
        if (cam3_.to_screen(m.spot, sx, sy) && cam3_.to_screen(m.spot + r3d::Vec3{0, 140.f + 1.25f * 75.f + 12.f * std::min(m.t, 1.f), 0}, ux, uy))
            pops.push_back({m.text, m.col, sx, sy, std::max(20.f, sy - uy), m.alpha, m.scale});
    }
    int fed = 0;  // (two at most of these too)
    for (const r3d::FxLabel& l : r3d_->effects().screen_labels())
        if (fed++ < 2) pops.push_back({l.text, std::uint32_t(l.col.r) << 16 | std::uint32_t(l.col.g) << 8 | l.col.b, l.x / rs, l.y / rs_y, 50.f, l.alpha, set_.mix_labels == 1 ? 1.f : 1.1f});
    std::vector<SDL_FRect> taken;  // the units' boxes with their bars over them, then the words placed
    for (const auto& [id, b] : pic_box_)
        if (b.w > 0) taken.push_back({b.x - 4, b.y - 34, b.w + 8, b.h + 38});
    const std::size_t units = taken.size();
    const auto hits = [&](const SDL_FRect& r, std::size_t from) {
        for (std::size_t i = from; i < taken.size(); ++i)
            if (r.x < taken[i].x + taken[i].w && taken[i].x < r.x + r.w && r.y < taken[i].y + taken[i].h && taken[i].y < r.y + r.h) return true;
        return false;
    };
    for (const Pop& p : pops) {
        const float lw = text_w(p.text, p.scale) + 12 * p.scale, lh = 16 * p.scale + 4, uy = p.sy - p.rise;
        int left = 0, right = 0;  // the units near the spot on each side
        for (std::size_t i = 0; i < units; ++i) {
            const float cx = taken[i].x + taken[i].w / 2;
            if (std::abs(cx - p.sx) < lw * 2 + p.rise && taken[i].y < p.sy + 20 && taken[i].y + taken[i].h > uy - lh * 3) ++(cx < p.sx ? left : right);
        }
        const float side = right <= left ? 1.f : -1.f;
        SDL_FRect r{p.sx + side * (p.rise * 0.5f + 10) - (side < 0 ? lw : 0), uy - lh, lw, lh};
        for (int k = 0; k < 12 && hits(r, 0); ++k) {
            if (k == 0 && hits(r, units)) {  // another word is there: beside it
                const SDL_FRect& o = taken.back();
                r.x = side > 0 ? o.x + o.w + 8 : o.x - lw - 8, r.y = o.y;
                continue;
            }
            r.y -= lh * 0.75f;  // over the units' bars
        }
        r.x = std::clamp(r.x, 4.f, W - lw - 4), r.y = std::clamp(r.y, 44.f, H - lh - 150);
        taken.push_back(r);
        line(r_, side > 0 ? r.x : r.x + r.w, r.y + r.h, p.sx, p.sy - 6, {235, 235, 245, std::uint8_t(55 * p.alpha)});  // the leader line to the spot
        mix_tag(r.x + r.w / 2, r.y + 2, p.text, hex(p.col), p.scale, std::uint8_t(225 * std::clamp(p.alpha, 0.f, 1.f)));
    }
}

// [U-667] D2: a unit as its 3D model. What it plays comes from what it does (anim_key: idle, walk on its real steps, an attack whose strike
// lands on the hit — the next swing winds up ahead of it at the unit's own rhythm —, a cast stage, death, dash, a ride, an emote; frozen /
// stasis = the pose held), sampled at render time with a cross-fade only when the clip changes. It faces where it looks (turned smoothly);
// its size follows the size rules (model_pct); the team colour goes to the parts the model marks. A unit without a .glb stands as a
// placeholder figure that bobs, leans into its swings and falls when it dies.
SDL_FRect GameView::unit3d(const DrawUnit& du, const AnimKey& k, AnimMem& am, float lift, float tilt, Rgba tint, bool mounted, float size,
                           float fall, const std::string& skin, double now_s) {
    const net::NetUnit& u = du.u;
    const UnitKind kind = UnitKind(u.kind);
    const bool building = kind == UnitKind::Turret || kind == UnitKind::Inhibitor || kind == UnitKind::Nexus;
    const bool form = (u.anim_flags & 1) != 0;
    const bool anchored = kind == UnitKind::Boss && u.name_id == nest_boss_;
    if (anchored) size = 184.f / kUnitsPerMetre;
    // [avl-b6] [U-719] a spirit champion (ChampionDef spirit_return) is never shown killed: no death pose, it sinks away fading into a
    // glow of water (anim_key keeps it idle)
    const bool spirit_home = !u.alive && kind == UnitKind::Champion && u.champ >= 0 && u.champ < int(champions().size()) &&
                             champions()[std::size_t(u.champ)].spirit_return;
    const double pose_now = kind == UnitKind::Champion ? motion_clock_.now : now_s;
    const float home = spirit_home ? std::clamp(float(pose_now - am.died) / 1.6f, 0.f, 1.f) : 0.f;
    // ---- the model: its own ([U-614] a second form: the champion it looks like; its skin: <champion>__<skin>; [U-541] a building, a minion:
    // its nation's), else a placeholder
    int model = -1;
    std::string id = model_id(u);
    Unit3D& s = u3d_[u.id];
    if (kind == UnitKind::Champion) {
        if (!s.windows_loaded || s.window_champ != u.champ) {
            s.windows_loaded = true;
            s.window_champ = u.champ;
            s.powered = s.circuit = s.strike = s.flight = s.volley = {};
            s.thrown_joint.clear();
            s.last_event = -1;
            const auto file = res_.file("skillfx/" + id + ".states");
            if (!file.empty()) {
                std::ifstream in(file);
                char letter; int ms; std::string type;
                for (int i=0;i<12 && (in>>letter>>ms>>type);++i) {
                    const auto key = std::string_view("pqwer").find(letter);
                    if (key==std::string_view::npos || !key || ms<50 || ms>60000) continue;
                    auto* w = type=="active" ? &s.powered : type=="circuit" ? &s.circuit : type=="strike" ? &s.strike : type=="volley" ? &s.volley : nullptr;
                    if (type.starts_with("throw.") && type.size() > 6 && type.size() < 60) {
                        s.thrown_joint = type.substr(6);
                        w = &s.flight;
                    }
                    if (w) *w = {-100, ms*.001, int(key)};
                }
            }
        }
        auto trigger = net::InstantCast::read(u);
        // A windup ends with a release marker. It starts the effect without
        // restarting the windup or detaching the prop on a cancelled cast.
        if (!u.casting && (u.cast_ms & net::kCastFinished) && (u.cast_stage & net::kLastAction)) {
            const int slot = u.cast_stage & ~net::kLastAction;
            if (slot >= int(Slot::Q) && slot <= int(Slot::R))
                trigger = {std::uint8_t(slot), 0, int(u.cast_ms & net::InstantCast::age_mask)};
        }
        const auto ms = motion_clock_.snapshot_ms - trigger.age_ms;
        if(!u.alive || s.last_event > motion_clock_.snapshot_ms) {
            s.powered.from = s.circuit.from = s.strike.from = s.flight.from = s.volley.from = -100;
            s.last_event = motion_clock_.snapshot_ms;
        } else if (trigger.slot && ms > s.last_event) {
            s.last_event=ms;
            for (auto* w : {&s.powered, &s.circuit, &s.strike, &s.flight, &s.volley})
                if (w->slot==trigger.slot) {
                    if (w == &s.circuit && u.champ >= 0 && std::size_t(u.champ)<champions().size()) {
                        const auto& champ = champions()[std::size_t(u.champ)];
                        const SkillDef* keys[] = {&champ.p,&champ.q_own,&champ.w,&champ.e,&champ.r};
                        if (keys[trigger.slot]->recovery_field) w->duration = keys[trigger.slot]->dur_ms*.001;
                    }
                    w->from = ms*.001;
                }
        }
        if (s.strike.live(pose_now) && pose_now-s.strike.from>.15 && !(u.anim_flags & 8))
            s.strike.from=-100;
    }
    if (form && u.champ >= 0 && u.champ < int(champions().size()) && !champions()[std::size_t(u.champ)].form_look.empty()) {
        for (std::size_t c = 0; c < champions().size(); ++c)
            if (champions()[c].name == champions()[std::size_t(u.champ)].form_look) id = Resources::champion_id(int(c));
    } else if (!skin.empty() && model3d(id + "__" + skin) >= 0) {
        id += "__" + skin;
    }
    if ((kind == UnitKind::Monster || kind == UnitKind::Boss) && u.team == int(Team::Neutral))
        model = model3d("neutral/" + id);
    if (model < 0) model = building || kind == UnitKind::Minion ? nation3d(id, u.team) : model3d(id);
    // A transformed rig can have a different skeleton. Only a sibling
    // for the selected edition and skin may replace the loaded body.
    if (form && kind == UnitKind::Champion && u.champ >= 0 && std::size_t(u.champ) < champions().size() &&
        champions()[std::size_t(u.champ)].form_look.empty()) {
        const int alternate = model3d("forms/" + id);
        if (alternate >= 0 && r3d_->model(alternate)) model = alternate;
    }
    bool powered_model = false;
    if (kind==UnitKind::Champion && s.powered.live(pose_now)) {
        const int active=model3d("active/"+id);
        if (active >= 0 && r3d_->model(active)) model=active, powered_model=true;
    }
    if (u.pad_model == std::uint16_t(net::InnateMarker::Spirit)) {
        if (model < 0) model = model3d("wandering_spirit");
        tint = mulc(tint, {130,211,255,210});
    }
    if (u.pad_model == std::uint16_t(net::InnateMarker::Guard)) tint = mulc(tint, {255,203,125,255});
    if (spirit_unit(u)) tint = mulc(tint, spirit_tint(u.team));  // [U-710] (watching: its team's colour)
    if (u.anim_flags & 128) tint = mulc(tint, {150, 205, 255, 135});  // [avl-b2] [U-719] E1 a projected spirit: see-through, pale blue
    if (model < 0 && kind == UnitKind::Champion && u.champ >= 0 && u.champ < int(champions().size()))  // [U-707] an own champion without a model of
        if (const std::string_view b = champions()[std::size_t(u.champ)].based_on; !b.empty())          // its own: its base's (as the maker shows it)
            for (std::size_t c = 0; c < champions().size() && model < 0; ++c)
                if (champions()[c].name == b) model = model3d(Resources::champion_id(int(c)));
    if (model >= 0 && !r3d_->model(model))  // [U-669] still on the way: its far model meanwhile, if that is here
        if (const auto mid = m3d_id_.find(model); mid != m3d_id_.end())
            if (const int lod = model3d(mid->second + "_lod"); r3d_->model(lod)) model = lod;
    const r3d::ModelData* md = model >= 0 ? r3d_->model(model) : nullptr;
    // Take the fit from the selected detailed rig once, before distance-driven
    // gait and any LOD swap. The network size and the collision body stay intact.
    const r3d::RigFit fit = md && kind == UnitKind::Champion ? md->rig_fit : r3d::RigFit{};
    size *= fit.scale;
    if (md && kind == UnitKind::Minion && !u.name_id && id.starts_with("minion_"))
        size *= minion_scale_.scale(u.team, u.mtype, std::max(md->hi.x - md->lo.x, md->hi.z - md->lo.z), md->hi.y - md->lo.y);
    if (s.mdl != model) {
        // Clip indices are local to the skeleton, including a skin or late LOD swap.
        s.st = {};
        s.gait = {};
        s.attacking = false;
        s.idle_cycle = 0;
        s.exit = {};
    }
    s.mdl = model;
    const float dt = float(std::clamp(frame_ms_ / 1000.0, 0.0, 0.1));
    // ---- the way it faces: smoothly to where it looks (snapshots turn it in steps); a building as the classic view shows it (3/4)
    const float move_x = du.x - s.gait.x, move_z = du.y - s.gait.z;
    const float travel = s.gait.sample(du.x, du.y, frame3d_, dt);
    const bool stepping = k.walking && !mounted;
    const bool was_stepping = s.gait.walking;
    if (!stepping) s.gait.walking = s.gait.grounded = false;
    const float want = anchored ? 0.f : building ? r3d::yaw_to(building_turn(), building_turn()) :
                       stepping && travel >= .25f ? r3d::yaw_to(move_x, move_z) :
                       (u.fx || u.fy) ? r3d::yaw_to(float(u.fx), float(u.fy)) : s.yaw;
    if (!s.turned || building || anchored) s.yaw = want, s.turned = true;
    else s.yaw += std::remainder(want - s.yaw, 6.2831853f) * (1 - std::exp(-dt / 0.06f));
    const bool attacking = !mounted && am.attack.active() && (k.name.ends_with("attack") || k.name.ends_with("attack2") ||
                            k.name.ends_with("attack_empowered") || k.name.ends_with("crit"));
    bool left_hand = false;
    double at = pose_now;  // the moment the pose is sampled
    float lean = 0, bob = 0;  // (placeholders: their whole body leans / bobs instead)
    if (md && md->skinned()) {
        // ---- what plays: the key's clip; a swing / a cast / death from when it began; walking on the real steps; frozen: held
        const auto& motion = am.motion;
        const bool own_form = form && md->clip("form_idle") >= 0;
        const auto exact = [&](const std::string& action) {
            if (form) {
                const int c = md->clip("form_" + action);
                if (own_form || c >= 0) return c;
            }
            return md->clip(action);
        };
        const bool held = k.name.ends_with("frozen") || k.name.ends_with("bloodbent") ||
                          (k.name.ends_with("stunned") && exact("stunned") < 0);
        if (held) {
            if (s.frozen < 0) s.frozen = pose_now;
            at = s.frozen;
        } else {
            s.frozen = -1;
            std::string key = mounted ? "ride" : k.name;
            const int duel = kind == UnitKind::Champion && u.champ >= 0 && std::size_t(u.champ) < champions().size() ?
                             champions()[std::size_t(u.champ)].p.duelist_era : 0;
            const char dash = key.ends_with("dash") && !u.attack_span ? net::motion_skill(u) : 0;
            const bool duel_dash = duel && dash == (duel < 813 ? 'q' : 'e');
            if (duel_dash) key = std::string(form ? "form_" : "") + (duel < 813 ? "cast_q" : "cast_e");
            const int last = !u.casting && (u.cast_stage & net::kLastAction) ? u.cast_stage & ~net::kLastAction : -1;
            const char skill = last >= int(Slot::Q) && last <= int(Slot::R) ? "qwer"[last - int(Slot::Q)] : 0;
            if (dash && !duel_dash && exact(std::string("dash_") + dash) >= 0)
                key = std::string(form ? "form_dash_" : "dash_") + dash;
            const bool follow = s.attacking && am.attack.released && s.drawn + 1 == frame3d_ && s.swing == motion.swings;
            if (attacking && ((u.anim_flags & 8) || follow)) {
                std::string empowered = "attack_empowered";
                if (motion.empowered_by && exact(empowered + "_" + motion.empowered_by) >= 0)
                    empowered += std::string("_") + motion.empowered_by;
                // The empowerment flag is consumed on contact. Continue the
                // strike only if its own windup selected this take.
                const int special = exact(empowered);
                if (special >= 0 && ((u.anim_flags & 8) || special == s.st.clip)) key = md->clips[std::size_t(special)].name;
            }
            if (md->stance_clips && skill && (attacking || stepping || key.ends_with("idle"))) {
                std::string prefix = form ? "form_stance_" : "stance_";
                prefix += skill;
                prefix += '_';
                std::string next = prefix + (attacking ? (key.ends_with("attack2") ? "attack2" : "attack") : stepping ? "walk" : "idle");
                if (attacking) {
                    const auto special = prefix + "attack_empowered";
                    const int boosted = md->clip(special);
                    if (boosted >= 0 && ((u.anim_flags & 8) || key.ends_with("attack_empowered") ||
                        (follow && s.st.clip == boosted))) next = special;
                }
                if (md->clip(next) >= 0) key = std::move(next);
            }
            const auto running = running_action(u.casting ? 0 : u.cast_ms, u.anim_flags & 4,
                                                (net::status_mask(u) >> int(StatusKind::Slow)) & 1);
            // Stance users keep their gait unless a dedicated Homeguard take is present.
            if (stepping && running != "run" && (!md->stance_clips || running == "run_homeguard")) {
                if (const int take = exact(std::string(running)); take >= 0) key = md->clips[std::size_t(take)].name;
                else if (!md->stance_clips && running != "run_slow") key = form ? "form_run" : "run";
            }
            if (form && !own_form && key.starts_with("form_") && md->clip(key) < 0) key.erase(0, 5);
            if (s.circuit.live(pose_now) && !form && !mounted && !stepping && key == "idle" &&
                md->clip("spell2idle") >= 0) key = "spell2idle";
            const bool salvo=s.volley.live(pose_now) && u.alive && !u.casting && !mounted && u.cc_kind==255;
            if (salvo) {
                const auto action=std::string("cast_")+"pqwer"[s.volley.slot];
                if (exact(action)>=0) key=action;
            }
            int clip = clip_for(*md, key);
            const auto select_variant = [&](const std::string& family, unsigned number) {
                if (const int chosen = r3d::motion_variant(*md, family, number); chosen >= 0) clip = chosen;
            };
            const std::string base = key.starts_with("form_") ? key.substr(5) : key;
            if (base == "attack" || base == "attack2") {
                // Preserve the wire arm for traditional two-take rigs.
                const std::string family = key.starts_with("form_") ? "form_attack" : "attack";
                if (md->clip(family + "3") >= 0 && motion.swings) select_variant(family, motion.swings - 1);
            } else if (base == "crit" && motion.criticals) select_variant(key, motion.criticals - 1);
            else if (base == "death" && motion.deaths) select_variant(key, motion.deaths - 1);
            int instant = -1;
            float instant_length = 0;
            const bool bound_dash = dash && base.starts_with("dash_");
            const bool used_dash = k.name.ends_with("dash") && (bound_dash || duel_dash || !dash || dash != skill);
            const bool keep_motion = skill && (md->keep_motion & (1u << last));
            if (s.exit.allow_instant(motion.last_instant, used_dash) && !keep_motion && !motion.instant_key.empty() &&
                motion.frame == frame3d_ && u.alive && !mounted && !u.casting &&
                (k.walking || k.name.ends_with("idle") || base == "dash")) {
                // The completion snapshot already shows the destination of a toggle.
                // A shared rig can bind the source form's cast independently.
                const auto cue = net::InstantCast::read(u);
                bool prior_form = false;
                if (cue.slot && u.champ >= 0 && std::size_t(u.champ) < champions().size() && md->clip("form_idle") < 0) {
                    const auto& kit = champions()[std::size_t(u.champ)];
                    const auto& other = kit.form[cue.slot - std::size_t(Slot::Q)];
                    const SkillDef* basic[] = {&kit.q_own,&kit.w,&kit.e,&kit.r};
                    const auto& initial = *basic[cue.slot - std::size_t(Slot::Q)];
                    prior_form = initial.kind == SkillKind::Transform && other.kind == SkillKind::Transform &&
                                 initial.dur_ms == 0 && other.dur_ms == 0;
                }
                auto instant_clip = [&](const std::string& action) {
                    if (!prior_form) return exact(action);
                    if (!form) {
                        const int transformed = md->clip("form_" + action);
                        if (transformed >= 0) return transformed;
                    }
                    return md->clip(action);
                };
                instant = instant_clip(motion.instant_key);
                if (instant < 0 && motion.instant_key.size() > 6) instant = instant_clip(motion.instant_key.substr(0, 6));
                if (instant >= 0) {
                    instant_length = md->clips[std::size_t(instant)].duration;
                    if (pose_now - motion.instant_from >= std::min(instant_length, stepping ? .45f : 1.25f)) {
                        instant = -1;
                        am.motion.instant_key.clear();
                    }
                }
            }
            // Keep the distance phase running underneath a moving entrance
            // or recovery. Waits, idle exits and hovering retain authored timing.
            double gait_time = 0;
            if (stepping && clip >= 0 && instant < 0) {
                const auto& gait_clip = md->clips[std::size_t(clip)];
                auto [it, fresh] = stride3d_.try_emplace({model, clip}, 0.f);
                if (fresh) it->second = gait_clip.travel_m >= 0 ? gait_clip.travel_m : r3d::clip_stride(*md, clip);
                gait_time = s.gait.advance(travel, it->second, kUnitsPerMetre * size, gait_clip.duration, dt);
            }
            if (kind == UnitKind::Champion) {
                std::string action;
                if (u.alive && !mounted && motion.frame == frame3d_ && !motion.channel && u.cc_kind == 255) {
                    if (instant >= 0) action = motion.instant_key;
                    else if (bound_dash) action = std::string("cast_") + dash;
                    else if (u.casting && base.starts_with("cast_")) action = base;
                    else if (attacking && am.attack.released && clip >= 0) {
                        // Remember the rendered strike, including the selected
                        // variant, only after the server reported contact.
                        std::string_view strike = md->clips[std::size_t(clip)].name;
                        if (strike.starts_with("form_")) strike.remove_prefix(5);
                        if (strike == "attack") action = "attack1";
                        else if (strike.starts_with("attack") && strike.size() == 7) action = strike;
                    } else if (stepping) action = running;
                    else if (k.name.ends_with("idle")) action = "idle";
                }
                s.exit.change(action, form, frame3d_, pose_now, motion.completed, exact, instant >= 0 || bound_dash);
                if (s.exit.clip >= 0) {
                    const auto duration = md->clips[std::size_t(s.exit.clip)].duration;
                    const float limit = stepping && clip >= 0 ?
                        r3d::Gait::transition_limit(duration, md->clips[std::size_t(clip)].duration, s.gait.grounded) : duration;
                    if (duration > 2.5f || pose_now - s.exit.from >= limit) s.exit.clip = -1;
                }
            }
            if (base != "idle" || instant >= 0 || s.exit.clip >= 0) s.idle_cycle = 0;
            double start = -1;
            bool timed_step = false;
            float speed = k.name.ends_with("dash") ? 1.6f : 1.f;
            bool loop = true;
            float fade = .15f;
            if (u.alive && kind == UnitKind::Boss && u.name_id == web_caster_ && md->clip("cast") >= 0) {
                clip = md->clip("cast");
                start = pose_now - double(md->clips[std::size_t(clip)].duration * .8f * web_phase_);
                loop = false;
                fade = .065f;
            } else if (salvo && base.starts_with("cast_")) {
                start=s.volley.from;
                speed=1.f;
                loop=true;
                fade=.065f;
            } else if (instant >= 0) {
                am.motion.transition.clear();  // Do not resume a displaced intro when the cast ends.
                clip = instant;
                start = motion.instant_from;
                speed = std::max(1.f, instant_length / 1.25f);
                loop = false;
                fade = .045f;
                s.gait.walking = s.gait.grounded = false;
            } else if (s.exit.clip >= 0) {
                clip = s.exit.clip;
                start = s.exit.from;
                fade = .05f;
                loop = false;
                s.gait.walking = s.gait.grounded = false;
            } else if (u.alive && k.name.ends_with("idle") && !mounted) {
                // A short recovery starts only at the actual end of an active
                // state. Never queue a skipped recovery behind another action.
                const auto finish = [&](Unit3D::VisualWindow& w, const char* take) {
                    const double end = w.from + w.duration;
                    if (!w.slot || w.from < 0 || pose_now < end) return;
                    if (pose_now-end > .10) return;
                    const int outro = md->clip(take);
                    if (outro < 0) return;
                    s.exit.clip = outro;
                    s.exit.from = end;
                };
                finish(s.circuit, "spell2activateidle");
                finish(s.powered, "spell4_out_idle");
                int transition = s.exit.clip;
                if (transition < 0 && !motion.transition.empty() && motion.frame == frame3d_)
                    transition = motion.transition.starts_with("form_") ? md->clip(motion.transition) : exact(motion.transition);
                const double transition_from = s.exit.clip >= 0 ? s.exit.from : motion.transition_from;
                if (transition >= 0 && pose_now - transition_from < md->clips[std::size_t(transition)].duration) {
                    clip = transition;
                    start = transition_from;
                    loop = false;
                    fade = .065f;
                } else if (base == "idle" && clip >= 0 && md->clip(key + "2") >= 0) {
                    select_variant(key, s.idle_cycle);
                    const float length = md->clips[std::size_t(clip)].duration;
                    if (s.st.clip == clip && pose_now - s.st.start >= std::max(.05f, length))
                        select_variant(key, ++s.idle_cycle);
                }
            } else if (attacking && clip >= 0) {
                const auto& action = md->clips[std::size_t(clip)];
                left_hand = action.name.ends_with("attack2");
                const float duration = action.duration;
                speed = duration * am.attack.rate;
                const float phase = r3d::attack_sample(am.attack.phase, kStrikeAt, action.hide_at, duration,
                                                       u.attack_span && !am.attack.released);
                start = pose_now - double(phase / am.attack.rate);
                loop = false;
                // Even a very short windup must finish blending before the strike.
                fade = std::clamp((kStrikeAt - am.attack.phase) / am.attack.rate, 0.f, .085f);
            } else if (!u.alive && !spirit_home) start = am.died, loop = false, speed = am.death_speed;  // ([U-713] a minion's death quick, an epic monster's slow)
            else if (base == "recall" || base == "channel" || r3d::emote_slot(base)) {
                const bool emote = r3d::emote_slot(base);
                start = emote ? motion.emote_from : motion.channel_from;
                if (emote && u.emote < motion.gestures.size() && motion.gestures[u.emote])
                    select_variant(key, motion.gestures[u.emote] - 1);
                int intro = exact(base + "_start");
                if (const int cycle = base == "recall" ? exact("recall_loop") : -1; cycle >= 0) {
                    if (intro < 0) intro = exact("recall");
                    clip = cycle;
                }
                if (intro >= 0) {
                    const float length = md->clips[std::size_t(intro)].duration;
                    // Leave room for the loop on short channels and three-second gestures.
                    const float duration = emote || base == "channel" ? std::min(length, 1.f) : length;
                    if (pose_now - start < duration && duration > 0) {
                        speed = length / duration;
                        clip = intro;
                        loop = false;
                        fade = .055f;
                    } else {
                        start += duration;
                        if (base == "channel" && s.st.clip == intro) fade = md->channel_blend;
                    }
                }
            } else if (u.casting && base.starts_with("cast_")) {
                start = motion.cast_from, loop = false;
                int intro = exact(base+"_start");
                if (intro<0 && base.size()>6) intro=exact(base.substr(0,6)+"_start");
                if (intro>=0) clip=intro;
                if (u.cast_ms && clip >= 0) {
                    const auto& windup = md->clips[std::size_t(clip)];
                    const float release = windup.windup_to>0 ? windup.windup_to :
                                          windup.prop_joint>=0 ? windup.hide_at : windup.duration;
                    speed = std::max(.001f,release-windup.windup_from) * 1000.f / float(u.cast_ms);
                    start -= windup.windup_from/speed;
                    fade = std::min(.09f, .0002f * float(u.cast_ms));
                }
            } else if (duel_dash && clip >= 0) {
                const int ms = duel < 813 ? champions()[std::size_t(u.champ)].q_own.leap_ms : 220;
                speed = md->clips[std::size_t(clip)].duration * 1000.f / float(std::max(100, ms));
                loop = false;
                fade = .05f;
            }
            else if (stepping && clip >= 0) {
                start = pose_now - gait_time;
                timed_step = true;
                fade = was_stepping ? .13f : .07f;
            }
            if (was_stepping && !stepping && loop) fade = .095f;
            if (s.attacking && !attacking) fade = .07f;
            if (clip != s.st.clip) {
                s.st.play(clip, pose_now, loop, speed, fade);
                if (was_stepping && !stepping) s.st.from_loop = false;
            }
            else s.st.speed = speed, s.st.loop = loop;
            if (timed_step || attacking || start >= 0 || (kind == UnitKind::Boss && u.name_id == web_caster_)) s.st.start = start;
            if (attacking && am.attack.phase >= kStrikeAt) s.st.from = -1;
            s.attacking = attacking;
            s.swing = motion.swings;
        }
    } else if (!building) {  // ---- a placeholder: the whole body moves
        if (!u.alive && !spirit_home) lean = -1.45f * std::clamp(float(pose_now - am.died) * am.death_speed / 0.6f, 0.f, 1.f);
        else if (attacking) {
            const float t = am.attack.phase;
            const float reach = t < kStrikeAt ? t / kStrikeAt : (1 - t) / (1 - kStrikeAt);
            lean = .3f * reach * reach * (3 - 2 * reach);
        } else if (u.casting) lean = -0.12f;
        else if (k.walking) bob = std::abs(std::sin(float(u.walk % 1024) * (6.2831853f / 1024.f))) * 0.04f;
    }
    // [U-765] the hit feel of my autoattacks (Options): the target leans back this far, this long
    if (const double ft = now_s - feel_hit_; set_.hit_lean && u.id == feel_target_ && u.alive && !building && ft >= 0 && ft < set_.hit_lean_ms / 1000.0)
        lean -= float(set_.hit_lean_deg) * 3.14159f / 180.f * float(1 - ft * 1000.0 / set_.hit_lean_ms);
    if (const double ht = now_s - am.hit; u.alive && ht >= 0 && !building && ht < 0.15) lean -= 0.1f * float(1 - ht / 0.15);  // [U-633] a hit throws it back a little
    // [U-736] a building under fire only sways: a quarter of the throw, slower (0.4 s) and smooth, so many hits in a row do not make it shake
    else if (u.alive && building && ht >= 0 && ht < 0.4) lean -= 0.025f * std::sin(3.14159f * float(ht / 0.4));
    // ---- the place: on the ground (the terrain's height), lifted (thrown up, riding), half in the water while swimming
    const float height = unit_height(u) * size;
    const float k_m = kUnitsPerMetre * size;  // model metres → units
    const float tall = fit.active() ? std::max(.1f, fit.top + md->floor_offset) * k_m :
                       md ? (md->hi.y - md->lo.y) * k_m : height;
    r3d::Vec3 foot{du.x, r3d_->terrain().height(du.x, du.y) + lift + bob * tall, du.y};
    const float rig_offset = md ? md->floor_offset * k_m : 0.f;
    if (k.name.ends_with("swim")) foot.y -= tall * 0.45f;
    if (building && fall > 0) foot.y -= tall * 1.05f * fall * fall * (3 - 2 * fall);  // a destroyed building sinks out of sight ([U-310] its rubble stays, below)
    if (home > 0) {  // [avl-b6] [U-719] a spirit sinks away, fading, into a glow of water rings
        foot.y -= tall * 1.05f * home * home * (3 - 2 * home);
        tint.a = std::uint8_t(float(tint.a) * (1 - home));
        r3d::Effects& fx = r3d_->effects();
        const float gy = r3d_->terrain().height(du.x, du.y), fade = 1 - home;
        fx.group({du.x, gy, du.y});
        fx.sprite({.at = {du.x, gy + 4, du.y}, .size = tall * (0.35f + 0.5f * home), .col = {150, 215, 255, std::uint8_t(170 * fade)}, .shape = r3d::FxShape::Ring, .blend = r3d::FxBlend::Add, .param = 200, .flat = true});
        fx.sprite({.at = {du.x, gy + tall * 0.3f * home, du.y}, .size = tall * 0.45f, .col = {120, 190, 255, std::uint8_t(140 * fade)}, .shape = r3d::FxShape::Glow, .blend = r3d::FxBlend::Add});
    }
    // Use the same dimensions for the selection capsule and HUD as for
    // placement. A simplified mesh can omit silhouette vertices at distance.
    const auto* body_model = md;
    // ---- small on the screen: its far model (the same skeleton, the clips by name); the pose sampled now
    if (md && md->skinned()) {
        r3d::AnimState st = s.st;
        // [U-765] hit-stop (Options): my champion and the target of my autoattack hold the pose of the hit a moment
        if (set_.hit_stop && (u.id == me_id_ || u.id == feel_target_) && now_s >= feel_hit_ && now_s - feel_hit_ < set_.hit_stop_ms / 1000.0) at = pose_now - (now_s - feel_hit_);
        if (const Lod3D& l = lod3d(model); l.lod >= 0) {
            float fx = 0, fy = 0, tx = 0, ty = 0;
            s.far = cam3_.to_screen(foot, fx, fy) && cam3_.to_screen(foot + r3d::Vec3{0, tall, 0}, tx, ty) && far3d(std::abs(fy - ty), s.far);
            if (s.far) {
                const auto* reduced = r3d_->model(l.lod);
                if (reduced && r3d::remap_lod_pose(*md, *reduced, l.clips, st, at))
                    model = l.lod, md = reduced;
            }
        }
        rows3d_.resize(md->joints.size());
        r3d::PoseLayer layer;
        if (stepping && !form && s.circuit.live(at) && st.clip >= 0) {
            // Moving channel tracks are local deltas. Keep the legs and root
            // on the distance-driven gait, including during the first step.
            const auto& base_clip = md->clips[std::size_t(st.clip)];
            if (base_clip.name == "walk" || base_clip.name.starts_with("run")) {
                layer.additive = md->clip("spell2run");
                if (layer.additive >= 0) {
                    const auto& overlay = md->clips[std::size_t(layer.additive)];
                    const double elapsed = at - s.circuit.from;
                    layer.time = r3d::clip_time(overlay, s.circuit.from, at, 1.f, true);
                    layer.weight = float(std::min({1., elapsed * 8., (s.circuit.duration - elapsed) * 8.}));
                }
            }
        }
        if (s.flight.live(at) && !attacking && !s.thrown_joint.empty()) {
            const auto joint = s.thrown_joint + (powered_model ? "_Ult" : "");
            const auto it = std::ranges::find(md->joints, joint, &r3d::Joint::name);
            if (it != md->joints.end()) layer.detached = int(it - md->joints.begin());
        }
        r3d::evaluate(*md, st, at, rows3d_, layer);
    }
    r3d::Quat q = r3d::axis_angle({0, 1, 0}, s.yaw);
    if (lean != 0 && !anchored) q = r3d::mul(q, r3d::axis_angle({1, 0, 0}, lean));
    if (tilt != 0) q = r3d::mul(q, r3d::axis_angle({0, 0, 1}, tilt * 3.14159f / 180.f));  // [U-508] the tumble of a unit thrown up
    if (building && fall > 0) q = r3d::mul(q, r3d::axis_angle({0, 0, 1}, 0.12f * fall));
    const float reach = float(body_reach(body_by_index(u.body), u.size_pct));
    r3d::Instance in;
    Rgba tc = team_colour(u.team);
    in.team[0] = tc.r, in.team[1] = tc.g, in.team[2] = tc.b, in.team[3] = u.team < 2 ? 255 : 0;
    if (md) {
        in.world = r3d::trs(foot + r3d::Vec3{0, rig_offset, 0}, q, {k_m, k_m, k_m});
    } else {  // the placeholder: as wide as the hitbox, as tall as the unit; a champion in its own colour
        const Ph ph = kind == UnitKind::Turret ? Ph::Tower : building ? Ph::Crystal : Ph::Body;
        model = placeholder3d(ph);
        const float wide = building ? std::max(reach, 12.f) * 1.6f : std::clamp(2 * reach, height * 0.35f, height * 0.55f);  // (a figure, not its hitbox)
        in.world = r3d::trs(foot, q, {wide, height, wide});
        if (kind == UnitKind::Champion && u.champ >= 0 && u.alive) tint = mulc(tint, mixc({255, 255, 255, 255}, hex(champions()[std::size_t(u.champ)].colour), 70));
    }
    in.tint = {float(tint.r) / 255.f, float(tint.g) / 255.f, float(tint.b) / 255.f, float(tint.a) / 255.f};
    in.form = form;
    if (md && md->skinned()) {
        r3d_->draw_skinned(model, in, rows3d_);
        if (s.circuit.live(at)) {
            // Accessory-only geometry shares the pose, including when moving
            // during a cast. Check joint order before sharing bone matrices.
            const int item = model3d((powered_model ? "charged/active/" : "charged/") + id);
            if (const auto* extra = r3d_->model(item); extra &&
                std::ranges::equal(md->joints, extra->joints, [](const auto& a, const auto& b) {
                    return a.name == b.name && a.parent == b.parent;
                })) r3d_->draw_skinned(item, in, rows3d_);
        }
    } else r3d_->draw(model, in);
    // [U-310] a destroyed structure leaves its rubble (<kind>_rubble_<nation>, else structure_rubble): it rises out of the ground as the
    // building sinks and stays
    if (building && fall > 0.55f) {
        int rm = nation3d(id + "_rubble", u.team);
        if (rm < 0) rm = model3d("structure_rubble");
        if (const r3d::ModelData* rd = r3d_->model(rm)) {
            const float e = std::clamp((fall - 0.55f) / 0.45f, 0.f, 1.f);
            r3d::Instance ri = in;
            ri.world = r3d::trs({du.x, r3d_->terrain().height(du.x, du.y) - rd->hi.y * k_m * (1 - e * e * (3 - 2 * e)), du.y}, r3d::axis_angle({0, 1, 0}, s.yaw), {k_m, k_m, k_m});
            ri.tint = {1.9f, 1.8f, 1.75f, 1.f};  // [final-look] the burnt stone was almost black: lifted so it reads by day and at night
            r3d_->draw(rm, ri);
            if (e >= 1.f) {  // [final-look] dull embers glowing in the heap, a thin smoke over it
                r3d::Effects& fx = r3d_->effects();
                const float gy = r3d_->terrain().height(du.x, du.y), q = float(std::fmod(now_s, 1000.0));
                fx.group({du.x, gy, du.y});
                for (int k = 0; k < 5; ++k) {
                    const float a = float(k) * 1.2566f + float(u.id % 7);
                    const float fl = 0.6f + 0.4f * std::sin(q * (3.f + float(k)) + float(k));
                    const r3d::Vec3 at{du.x + std::cos(a) * k_m * 0.9f, gy + k_m * 0.55f, du.y + std::sin(a) * k_m * 0.9f};
                    fx.sprite({.at = at, .size = k_m * 0.9f, .col = {255, 110, 30, std::uint8_t(120 * fl)}, .shape = r3d::FxShape::Glow, .blend = r3d::FxBlend::Add});
                    fx.sprite({.at = at, .size = k_m * 0.18f, .col = {255, 200, 90, std::uint8_t(230 * fl)}, .shape = r3d::FxShape::Disc, .blend = r3d::FxBlend::Add});
                }
            }
        }
    }
    // ---- [U-632] its hand (where its attacks and skills leave: the 3D effects take the real fist of a moving model), and its box on the
    // screen: from the feet to the top of the head
    if (u.alive && kind == UnitKind::Champion && !(u.vis & (net::kVisShimmer | net::kVisObscured))) {  // (a model without its fist: in front of the chest)
        r3d::Vec3 hand = foot + r3d::Vec3{std::sin(s.yaw) * tall * 0.2f, tall * 0.6f, std::cos(s.yaw) * tall * 0.2f};
        if (md && md->skinned()) {
            auto [hb, fresh] = hand_bone_.try_emplace(model);
            if (fresh) {
                hb->second = {r3d::find_hand(*md, "armR"), r3d::find_hand(*md, "armL")};
                if (powered_model) {
                    const auto right = r3d::find_hand(*md, "R_Ult_Hand");
                    const auto left = r3d::find_hand(*md, "L_Ult_Hand");
                    if (right.joint >= 0) hb->second[0] = right;
                    if (left.joint >= 0) hb->second[1] = left;
                }
            }
            const auto& bone = hb->second[left_hand && hb->second[1].joint >= 0 ? 1 : 0];
            if (bone.joint >= 0) hand = r3d::hand_point(bone, rows3d_, in.world);
        }
        s.hand = hand;
        hands3d_.push_back({hand, u.team, u.champ});  // [U-684] (whose: its own autoattack leaves this one)
    }
    r3d::Vec3 top = r3d::transform_point(in.world, {0, fit.active() ? fit.top : body_model ? body_model->hi.y : 1.f, 0});
    if (md && md->skinned()) {  // the real head: the "head" joint as posed now, and the rest body's top above it
        for (std::size_t j = 0; j < md->joints.size(); ++j)
            if (md->joints[j].name == "head" || (fit.active() && fit.head_y > 0 &&
                (md->joints[j].name == "Head" || md->joints[j].name == "HEAD"))) {
                const r3d::Mat4 bind = r3d::inverse(md->joints[j].inverse_bind);
                const r3d::Vec3 rest{bind.at(0, 3), bind.at(1, 3), bind.at(2, 3)};
                const r3d::JointRows& rw = rows3d_[j];
                const r3d::Vec3 posed{rw.r[0][0] * rest.x + rw.r[0][1] * rest.y + rw.r[0][2] * rest.z + rw.r[0][3],
                                      rw.r[1][0] * rest.x + rw.r[1][1] * rest.y + rw.r[1][2] * rest.z + rw.r[1][3],
                                      rw.r[2][0] * rest.x + rw.r[2][1] * rest.y + rw.r[2][2] * rest.z + rw.r[2][3]};
                const float above = fit.active() ? fit.top - fit.head_y : body_model->hi.y - rest.y;
                if (!fit.active() || fit.head_y > 0) top = r3d::transform_point(in.world, posed + r3d::Vec3{0, above, 0});
                break;
            }
    }
    const float extent = fit.active() ? fit.radius * k_m :
                         body_model ? std::max(body_model->hi.x - body_model->lo.x, body_model->hi.z - body_model->lo.z) * 0.5f * k_m : 0.f;
    s.radius = 0.75f * std::max(reach, md ? extent : 12.f);  // [U-627] its body for picking
    s.foot = foot + r3d::Vec3{0, s.radius, 0}, s.top = top - r3d::Vec3{0, s.radius * 0.5f, 0}, s.drawn = frame3d_;
    if (s.top.y < s.foot.y) s.top = s.foot;
    float tx = 0, ty = 0, fx = 0, fy = 0, rx = 0, ry = 0;
    const r3d::Vec3 right{cam3_.view.m[0], cam3_.view.m[4], cam3_.view.m[8]};
    const float half = std::max(reach, extent);
    if (!cam3_.to_screen(top, tx, ty) || !cam3_.to_screen(foot, fx, fy) || !cam3_.to_screen(foot + right * half, rx, ry)) return {};
    const float w = std::abs(rx - fx);
    return {std::min(tx, fx) - w, std::min(ty, fy), std::abs(tx - fx) + 2 * w, std::abs(fy - ty)};
}

void GameView::unit_ground3d(NetClient& net) {
    const std::uint8_t ha = std::uint8_t(std::clamp(set_.hitbox_opacity, 0, 100) * 255 / 100);
    for (const DrawUnit& du : draw_) {
        const net::NetUnit& u = du.u;
        if (!dir_.shows(UnitKind(u.kind)) || camera_hides(net, du)) continue;
        const bool building = u.kind >= std::uint8_t(UnitKind::Turret) && u.kind <= std::uint8_t(UnitKind::Nexus);
        if (set_.fx_shadows && !building && u.alive) {  // [U-501] a soft shadow grounds the model
            const float sr = float(body_reach(body_by_index(u.body), u.size_pct)) * 1.7f;
            soft_disc(r_, view_.sx(du.x), view_.sy(du.y), view_.rx(sr), view_.ry(sr), {0, 0, 0, 110});
        }
        if (spirit_unit(u)) continue;  // [U-710] a fountain spirit has no hitbox
        const Shape body = place_body(body_by_index(u.body), std::int32_t(du.x), std::int32_t(du.y), {u.fx, u.fy}, u.walk, u.size_pct);
        // [U-761] both boxes as shadows: the hitbox 30 % lighter than it was, the collision box (what blocks) twice as dark as that — its
        // own layer over the hitbox's: a / (1 − a) more, so the two together are 2 a
        const auto both = [&](Rgba col, int a_hit) {
            fill_shape(r_, view_, body, with_alpha(col, std::uint8_t(a_hit)));
            if (u.move_pct == 0) return;
            const Shape coll = place_body(body_by_index(u.move_body), std::int32_t(du.x), std::int32_t(du.y), {u.fx, u.fy}, u.walk, u.move_pct);
            fill_shape(r_, view_, coll, with_alpha(col, std::uint8_t(std::min(255, a_hit * 255 / std::max(1, 255 - a_hit)))));
        };
        if (set_.dev_mode) {  // [U-685] the developer view: the plain hitbox in the team's colour with a white edge (no model is drawn)
            if (!u.alive) continue;
            both(team_colour(u.team), 105);
            outline_shape(r_, view_, body, {255, 255, 255, 230}, 1.5f);
        } else if (ha > 0) {
            both({110, 110, 110, 255}, ha * 7 / 10);  // [U-176]
        }
    }
}

// [U-685] the developer view's cells that block: trees, rocks, walls (flat squares in the ground layer, as the grid has them)
void GameView::dev_cells(NetClient& net) {
    const float hx = view_.sw / (2.f * view_.zoom) + 2.f * kCellUnits, hy = view_.sh / (2.f * view_.zoom * std::max(0.05f, view_.gy)) + 2.f * kCellUnits;
    const int x0 = std::max(0, int((view_.cx - hx) / kCellUnits)), x1 = std::min(kGridSize - 1, int((view_.cx + hx) / kCellUnits));
    const int y0 = std::max(0, int((view_.cy - hy) / kCellUnits)), y1 = std::min(kGridSize - 1, int((view_.cy + hy) / kCellUnits));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const Cell c = net.seen.at(x, y);
            Rgba col{};
            if (c.tree_stands()) col = c.tree() == Tree::Alive ? Rgba{40, 130, 60, 190} : Rgba{90, 60, 40, 190};  // ([fin-world] [U-679] a leafless trunk: brown)
            else if (c.wall() == Wall::Ice) col = {170, 225, 255, 200};
            else if (c.wall() == Wall::Metal) col = {150, 160, 175, 210};
            else if (c.wall() != Wall::None) col = {160, 120, 80, 210};
            else if (c.walk() == Walk::Blocked) col = {120, 120, 120, 200};
            else continue;
            const float ax = view_.sx(float(x * kCellUnits)), ay = view_.sy(float(y * kCellUnits)), bx = view_.sx(float((x + 1) * kCellUnits)), by = view_.sy(float((y + 1) * kCellUnits));
            fill_rect(r_, std::min(ax, bx), std::min(ay, by), std::abs(bx - ax), std::abs(by - ay), col);
        }
    for (int i = 0; i < shop_count(); ++i) {  // [fin-world] [U-678] the shops are solid: their hitboxes
        const auto [sx, sy] = shop_at(i);
        const Shape body = shop_body(std::int32_t(sx), std::int32_t(sy), i >= 2);
        fill_shape(r_, view_, body, {200, 170, 80, 150});
        outline_shape(r_, view_, body, {255, 255, 255, 230}, 1.5f);
    }
}

// [U-667] D3: one model standing on the map (a building, a shop, the portal, a rune, a courier, a companion …), given to the renderer
SDL_FRect GameView::stand3d(int model, Ph ph, r3d::Vec3 ph_m, float x, float y, float lift, float fx, float fy, float k, Rgba tint, std::string_view anim,
                            double t) {
    const r3d::ModelData* md = model >= 0 ? r3d_->model(model) : nullptr;
    if (!md) model = placeholder3d(ph);
    if (model < 0) return {};
    const float km = kUnitsPerMetre * k;
    const r3d::Vec3 foot{x, r3d_->terrain().height(x, y) + lift, y};
    if (fx == 0 && fy == 0) fx = cam3_.eye.x - x, fy = cam3_.eye.z - y;  // (towards the camera)
    r3d::Instance in;
    in.world = md ? r3d::place(foot, r3d::yaw_to(fx, fy), km) : r3d::trs(foot, r3d::axis_angle({0, 1, 0}, r3d::yaw_to(fx, fy)), ph_m * km);
    in.tint = {float(tint.r) / 255.f, float(tint.g) / 255.f, float(tint.b) / 255.f, float(tint.a) / 255.f};
    if (md && !cam3_.ortho && cam3_.eye.y < foot.y + (md->hi.y - md->lo.y) * km) {  // [U-663][U-667] the eye inside a still model (first person in a shop): it fades away
        const float reach = std::max(md->hi.x - md->lo.x, md->hi.z - md->lo.z) * 0.5f * km, d = std::hypot(x - cam3_.eye.x, y - cam3_.eye.z);
        in.tint.w *= std::clamp((d - reach * 0.8f) / (reach * 0.4f), 0.f, 1.f);
        if (in.tint.w <= 0) return {};
    }
    if (md && md->skinned()) {  // a moving model: its animation looping on the clock (no state: idle / walk switch at once); small: its far model
        const r3d::ModelData* dm = md;
        int dmodel = model;
        float fx0 = 0, fy0 = 0, tx = 0, ty = 0;
        if (const Lod3D& l = lod3d(model); l.lod >= 0 && cam3_.to_screen(foot, fx0, fy0) && cam3_.to_screen(foot + r3d::Vec3{0, (md->hi.y - md->lo.y) * km, 0}, tx, ty) &&
                                           far3d(std::abs(fy0 - ty), false))
            dmodel = l.lod, dm = r3d_->model(l.lod);
        r3d::AnimState st;
        st.play(clip_for(*dm, std::string(anim.empty() ? "idle" : anim)), 0.0);
        rows3d_.resize(dm->joints.size());
        r3d::evaluate(*dm, st, t, rows3d_);
        r3d_->draw_skinned(dmodel, in, rows3d_);
    } else {
        r3d_->draw(model, in);
    }
    // its box on the screen (clicks on a shop, names over it)
    const r3d::Vec3 lo = md ? md->lo : r3d::Vec3{-0.5f, 0, -0.5f}, hi = md ? md->hi : r3d::Vec3{0.5f, 1, 0.5f};
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int c = 0; c < 8; ++c) {
        float sx = 0, sy = 0;
        if (!cam3_.to_screen(r3d::transform_point(in.world, {c & 1 ? hi.x : lo.x, c & 2 ? hi.y : lo.y, c & 4 ? hi.z : lo.z}), sx, sy)) return {};
        x0 = std::min(x0, sx), y0 = std::min(y0, sy), x1 = std::max(x1, sx), y1 = std::max(y1, sy);
    }
    return {x0, y0, x1 - x0, y1 - y0};
}

// [U-611][U-637] a map rock or iceberg: its hash, half width and height (world units) from its cell. [U-649] taller next to the bigger
// champions (half their growth: a rock as tall as them became a stake), and wider, so the lumps of a ridge still merge into one stone wall
GameView::RockSize GameView::rock_size(int x, int y, bool berg) {
    const std::uint32_t h = std::uint32_t(x) * 73'856'093u ^ std::uint32_t(y) * 19'349'663u;
    const float k = (1 + terrain_scale()) / 2, wide = 1 + (k - 1) * 0.4f;
    return berg ? RockSize{h, (24 + float(h / 7 % 8)) * wide, (90 + float(h % 60)) * k} : RockSize{h, (23 + float(h / 7 % 7)) * wide, (46 + float(h % 30)) * k};
}

// [U-776] Three crowns per full 3×3 patch, one in each row and column.
// Change the diagonal and its offset from patch to patch. An isolated tree
// still gets its own model, including one painted by hand in the map maker.
static bool canopy_at(const Grid& grid, int x, int y) {
    const auto patch = mapnoise::hash(x / 3, y / 3, 776);
    if ((unsigned(x) + unsigned(y) * (1 + (patch & 1u)) + (patch >> 1) % 3) % 3 == 0) return true;
    for (int j = y - 1; j <= y + 1; ++j)
        for (int i = x - 1; i <= x + 1; ++i)
            if ((i != x || j != y) && Grid::in_bounds(i, j) && grid.at(i, j).tree_stands()) return false;
    return true;
}

// [U-667] D3: what stands on one cell (the same order of checks as the old 2D rows): a swamp's gnarled tree (once per
// 2 × 2), a tree on every 3rd tree cell, long grass on a bush cell, a natural rock, an iceberg; a cell walled by a skill: in `walls`
void GameView::cell3d(NetClient& net, int x, int y, std::vector<Static3D>& out, std::vector<std::pair<int, int>>& walls) {
    const Cell c = net.seen.at(x, y);
    const bool trees = set_.tree_models;
    const auto put = [&](int model, Ph ph, float wx, float wy, float yaw, r3d::Vec3 scale, Rgba tint, float fade = 0, bool outcrop = false) {
        if (model < 0) model = placeholder3d(ph);
        if (model < 0) return;
        Static3D st{model, {}, fade};
        const auto& terrain = r3d_->terrain();
        float base = terrain.height(wx, wy);
        if (outcrop) {
            // [U-776] Seat the base against the low side of a slope. Rock
            // and iceberg meshes are one metre tall, so their tops stay put.
            float low = base;
            for (float dx : {-0.5f, 0.5f})
                for (float dz : {-0.5f, 0.5f})
                    low = std::min(low, terrain.height(wx + kCellUnits * dx, wy + kCellUnits * dz));
            const float sink = std::min(base - low, scale.y * 0.2f);
            scale.y += sink;
            base -= sink;
        }
        st.in.world = r3d::trs({wx, base, wy}, r3d::axis_angle({0, 1, 0}, yaw), scale);
        st.in.tint = {float(tint.r) / 255.f, float(tint.g) / 255.f, float(tint.b) / 255.f, float(tint.a) / 255.f};
        out.push_back(st);
    };
    const float wx = float(x * kCellUnits + 16), wy = float(y * kCellUnits + 16), tk = terrain_scale();
    const auto [tx, ty] = cell_turn(x, y);
    const float turn = r3d::yaw_to(tx, ty);
    if (trees && c.tree() == Tree::Alive && !c.tree_bare() && place_at(PlaceKind::Swamp, x, y)) {  // [U-638] over its 2 × 2 cells
        if (!swamp_tree_at(net, x, y)) return;
        const std::uint32_t h = std::uint32_t(x) * 2'654'435'761u ^ std::uint32_t(y) * 40'503u;
        const float k = (1.25f + 0.25f * float(h >> 8 & 0xFF) / 255.f) * kUnitsPerMetre;
        put(model3d(std::format("swamp_tree_{}", h % 3)), Ph::Lump, float(x * kCellUnits + kCellUnits), float(y * kCellUnits + kCellUnits), turn, {k, k, k}, {255, 255, 255, 255},
            kTreesFade);
    } else if (const bool young = c.tree() == Tree::Destroyed && c.tree_bare(), whole = c.tree() == Tree::Alive && !c.tree_bare();
               trees && ((c.tree() != Tree::None && c.tree() != Tree::Destroyed && (!whole || canopy_at(net.seen, x, y))) || young)) {
        // a tree on every 3rd tree cell: [U-667] one of the three kinds (round crown, slender, pine) by the cell; its size and shade per
        // cell. [U-679] its stage: whole, leafless (<kind>_bare: burning — flames, effects3d — or its fire put out), burnt down (<kind>_burned:
        // a charred stump, walked through). [U-741] a tree cell that is not whole shows its own stage (each such cell stops or lets through
        // on its own: 2 in 3 of them burnt unseen); [U-741] young (regrowing): its whole kind, small
        const float k = (0.5f + float((x * 31 + y * 17) % 5) * 0.04f) * tk * kUnitsPerMetre * (young ? 0.45f : 1.f);
        const auto h = mapnoise::hash(x, y, 44);
        static constexpr const char* kTrees[] = {"tree", "tree_1", "tree_2"};
        const std::string kind = kTrees[h / 5 % 3];
        int m = model3d(kind + (whole || young ? "" : c.tree_stands() ? "_bare" : "_burned"));
        if (m < 0) m = model3d(c.tree() == Tree::Burned ? "tree_burned" : kind);  // (a pack without them)
        const std::size_t was = out.size();
        // Vary the spread and colour without moving the trunk or changing its height.
        const float spread = whole ? k * (0.87f + 0.21f * float(h >> 24) / 255.f) : k;
        const Rgba leaves = mixc({255, 255, 255, 255}, {192, 230, 195, 255}, int((h >> 8) % 46));
        put(m >= 0 ? m : model3d("tree"), Ph::Lump, wx, wy, turn, {spread, k, spread}, leaves, kTreesFade);
        if (out.size() > was) out.back().fire = c.tree_burning();
    } else if (trees && c.tree() == Tree::Alive && !c.tree_bare() && (std::uint32_t(x) * 2'246'822'519u ^ std::uint32_t(y) * 3'266'489'917u) % 5 == 0) {
        // [U-667] the undergrowth: a leafy shrub on one in five of the other tree cells
        const std::uint32_t h = std::uint32_t(x) * 2'654'435'761u ^ std::uint32_t(y) * 40'503u;
        const float k = (0.75f + 0.08f * float(h >> 4 & 3)) * tk * kUnitsPerMetre;
        put(model3d(std::format("shrub_{}", h % 3)), Ph::Grass, wx, wy, turn, {k, k, k}, mixc({255, 255, 255, 255}, {200, 230, 190, 255}, (x * 7 + y * 3) % 40), kSmallFade);
    } else if (trees && c.bush() == Bush::Alive) {  // [U-634][U-643] long grass over the cell ([U-638] in a swamp: reeds, taller, darker)
        const bool reed = place_at(PlaceKind::Swamp, x, y) != nullptr;
        const float gk = tk * 1.15f, h = (reed ? 68.f : 50.f) * gk, w = 60.f * (1 + 0.1f * float((x + y) % 3));
        const int bush = model3d("bush");
        put(bush, Ph::Grass, wx, wy, turn, bush >= 0 ? r3d::Vec3{kUnitsPerMetre * tk, kUnitsPerMetre * tk, kUnitsPerMetre * tk} : r3d::Vec3{w, h, w},
            reed ? Rgba{170, 175, 140, 255} : Rgba{255, 255, 255, 255}, kSmallFade);
    } else if (r3d::cliff_cell(c)) {
        return;  // the joined cliff mesh follows these cells
    } else if (c.wall() == Wall::Ice && c.walk() == Walk::Blocked && c.surface() == Surface::Glacier) {  // [U-611] an iceberg
        const RockSize r = rock_size(x, y, true);
        const int m = model3d(std::format("iceberg_{}", r.hash % 3));
        put(m, Ph::Lump, wx, wy, turn, m >= 0 ? r3d::Vec3{r.height, r.height, r.height} : r3d::Vec3{r.radius * 2.6f, r.height, r.radius * 2.6f}, {255, 255, 255, 255}, 0, true);
    } else if (c.wall() == Wall::Stone || c.wall() == Wall::Ice || c.wall() == Wall::Metal) {
        walls.push_back({x, y});
    }
}

// Optional pack scenery on solid cliffs. The map alone defines collision
// and sight. Load local model IDs, never paths supplied by the map.
void GameView::load_landmarks() {
    landmarks_.clear();
    const auto path = res_.file("fx/landmarks.txt");
    if (path.empty()) return;
    std::ifstream file(path);
    std::string line, map, model;
    for (int n = 0; n < 512 && std::getline(file, line); ++n) {
        if (line.empty() || line[0] == '#' || line.size() > 192) continue;
        std::istringstream row(line);
        int x, y, angle, scale;
        if (!(row >> map >> x >> y >> model >> angle >> scale) || map != cur_map().id || !Grid::in_bounds(x, y) ||
            scale < 1 || scale > 300 || angle < -360 || angle > 360 || model.size() > 64 ||
            model.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) continue;
        if (int id = model3d(model); id >= 0)
            landmarks_.push_back({x, y, id, float(angle) * (3.14159265f / 180.f), float(scale)});
    }
}

void GameView::cells3d_chunk(NetClient& net, int chunk) {
    constexpr int n = r3d::kChunks, cells = r3d::kChunkCells;
    auto& objects = cells3d_[std::size_t(chunk)];
    auto& walls = walls3d_[std::size_t(chunk)];
    r3d_->update_cliff(chunk, net.seen);
    objects.clear();
    walls.clear();
    const int left = (chunk % n) * cells, top = (chunk / n) * cells;
    for (int y = top; y < top + cells; ++y)
        for (int x = left; x < left + cells; ++x)
            cell3d(net, x, y, objects, walls);
    for (const auto& p : landmarks_) {
        if (p.x / cells + n * (p.y / cells) != chunk || !r3d::cliff_cell(net.seen.at(p.x, p.y))) continue;
        const float x = (float(p.x) + .5f) * kCellUnits, y = (float(p.y) + .5f) * kCellUnits;
        Static3D st{p.model, {}, kTreesFade};
        st.in.world = r3d::place({x, r3d_->terrain().height(x, y), y}, p.yaw, p.scale);
        objects.push_back(st);
    }
}

bool GameView::preload_scenery(NetClient& net) {
    constexpr int count = r3d::kChunks * r3d::kChunks;
    if (cells3d_.empty()) load_landmarks();
    if (scenery_next_ == 0 || cells3d_trees_ != set_.tree_models) {
        cells3d_.resize(count);
        walls3d_.resize(count);
        cells3d_trees_ = set_.tree_models;
        scenery_next_ = 0;
    }
    const auto start = SDL_GetTicksNS();
    while (scenery_next_ < count) {
        cells3d_chunk(net, scenery_next_++);
        if (SDL_GetTicksNS() - start >= 2'000'000) return false;
    }
    return true;
}

void GameView::cells3d_update(NetClient& net) {
    constexpr int count = r3d::kChunks * r3d::kChunks;
    if (cells3d_.empty()) load_landmarks();
    const bool all = cells3d_.size() != count || cells3d_trees_ != set_.tree_models;
    cells3d_.resize(count);
    walls3d_.resize(count);
    cells3d_trees_ = set_.tree_models;
    // Terrain::update also includes neighbours across chunk corners.
    const auto& dirty = r3d_->terrain().scenery_changed;
    for (int ch = 0; ch < count; ++ch)
        if (all || dirty[std::size_t(ch)]) cells3d_chunk(net, ch);
}

// [U-667] D3: everything that stands on the map besides the units: the cells' trees, grass, rocks, icebergs (cached), the walls raised by
// skills (blocks: one per cell, a turned one per segment; darker as they break), the map's buildings, volcanoes, portals, the shops, things
// on the ground, couriers, companions, falcons (their 2D parts — names, glows, icons — go to the top layer)
void GameView::statics3d(NetClient& net, double now_s) {
    const bool near_only = cam3d_.on && cam_mode() >= 2;  // [U-667] (kTreesFade)
    // [fin-world] [U-683] the far models (<id>_lod) of a chunk's trees: when even the biggest tree at the chunk's nearest point to the eye
    // is small on the screen (far3d: the units' rule, by quality; Ultra never). One test per chunk: the classic camera sees all alike
    const float tall = 6.5f * 0.66f * terrain_scale() * kUnitsPerMetre;
    for (std::size_t ci = 0; ci < cells3d_.size(); ++ci) {
        r3d_->draw_cliff(int(ci));
        const float half = float(r3d::kChunkCells * kCellUnits) / 2;
        const float cx = float(int(ci) % r3d::kChunks) * 2 * half + half, cz = float(int(ci) / r3d::kChunks) * 2 * half + half;
        const bool chunk_far = near_only && std::hypot(cx - cam3_.eye.x, cz - cam3_.eye.z) - half * 1.42f > kTreesFade * kFadeOut;
        bool lod = false;
        if (!cells3d_[ci].empty() && set_.render_quality < 3) {
            const float nx = std::clamp(cam3_.eye.x, cx - half, cx + half), nz = std::clamp(cam3_.eye.z, cz - half, cz + half);
            const r3d::Vec3 foot{nx, r3d_->terrain().height(nx, nz), nz};
            float fx = 0, fy = 0, tx = 0, ty = 0;
            lod = cam3_.to_screen(foot, fx, fy) && cam3_.to_screen(foot + r3d::Vec3{0, tall, 0}, tx, ty) && far3d(std::hypot(fx - tx, fy - ty), false);
        }
        for (const Static3D& st : cells3d_[ci]) {
            int m = st.model;
            if (lod)
                if (const Lod3D& l = lod3d(m); l.lod >= 0) m = l.lod;
            if (!near_only || st.fade <= 0) {
                r3d_->draw(m, st.in);
                continue;
            }
            if (chunk_far) continue;
            const float d = std::hypot(st.in.world.at(0, 3) - cam3_.eye.x, st.in.world.at(2, 3) - cam3_.eye.z);
            const float a = std::clamp((st.fade * kFadeOut - d) / (st.fade * (kFadeOut - 1)), 0.f, 1.f);
            if (a >= 1) {
                r3d_->draw(m, st.in);
            } else if (a > 0) {
                r3d::Instance in = st.in;
                in.tint.w *= a;
                r3d_->draw(m, in);
            }
        }
    }
    // [U-667] a wall raised by a skill: its kind's block (wall_stone / wall_ice / wall_metal: one cell each) along its length and across
    // its thickness, as high as its look; darker as it breaks
    const auto block = [&](Wall w, float x, float y, float yaw, float len, float thick, const WallLook& look, int pct, bool drawn = false) {
        const std::string kind = w == Wall::Ice ? "wall_ice" : w == Wall::Metal ? "wall_metal" : "wall_stone";
        int m = drawn ? model3d(kind + "_drawn") : -1;
        const bool full = m >= 0 && r3d_->model(m);
        if (!full) m = model3d(kind);
        const r3d::ModelData* md = r3d_->model(m);
        if (!md) m = placeholder3d(Ph::Box);
        const Rgba c = mixc(md ? Rgba{255, 255, 255, 255} : look.side, {0, 0, 0, 255}, (100 - std::clamp(pct, 0, 100)) * 2 / 5);
        const int n = full ? 1 : std::max(1, int(std::lround(len / kCellUnits)));
        const int across = full ? 1 : std::max(1, int(std::lround(thick / kCellUnits)));
        const r3d::Vec3 size = md ? md->hi - md->lo : r3d::Vec3{1, 1, 1};
        const r3d::Vec3 scale{len / float(n) / std::max(0.01f, size.x), look.h / std::max(0.01f, size.y), thick / float(across) / std::max(0.01f, size.z)};
        const float cs = std::cos(yaw), sn = std::sin(yaw);  // (local +x → (cs, -sn) on the ground, +z → (sn, cs))
        r3d::Instance in;
        in.tint = {float(c.r) / 255.f, float(c.g) / 255.f, float(c.b) / 255.f, md ? 1.f : float(look.side.a) / 255.f};
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < across; ++j) {
                const float a = (float(i) + 0.5f) * len / float(n) - len / 2, b = (float(j) + 0.5f) * thick / float(across) - thick / 2;
                const float px = x + a * cs + b * sn, py = y - a * sn + b * cs;
                in.world = r3d::trs({px, r3d_->terrain().height(px, py), py}, r3d::axis_angle({0, 1, 0}, yaw), scale);
                r3d_->draw(m, in);
            }
    };
    for (const auto& ch : walls3d_)
        for (const auto& [x, y] : ch)
            if (!seg_cells_.contains(std::uint32_t(y) * kGridSize + std::uint32_t(x))) {  // (a segment's cells: its own pieces)
                const auto it = wall_pct_.find(std::uint32_t(y) * kGridSize + std::uint32_t(x));
                const Wall w = net.seen.at(x, y).wall();
                block(w, float(x * kCellUnits + 16), float(y * kCellUnits + 16), 0, 32, 32, wall_look(w, 0, false), it != wall_pct_.end() ? it->second : 100);
            }
    for (const net::NetWallSeg& sg : net.cur.segs)  // [U-443] along its line: local +x → (dx, dy)
        block(Wall(sg.kind), float(sg.x), float(sg.y), std::atan2(-float(sg.dy), float(sg.dx)), float(sg.len), float(sg.thick), wall_look(Wall(sg.kind), sg.level, true), sg.pct, sg.pad == 1);
    for (const auto& [at, model] : cur_map().decor)  // [U-350] the map's buildings
        for (const CellPt pt : {at, mirror(at)}) draw_building(std::string(model), int(Team::Neutral), float(pt.first * kCellUnits + 16), float(pt.second * kCellUnits + 16), 1);
    for (const MapPlace& p : map_places(PlaceKind::Volcano)) draw_volcano(p);  // [U-638]
    if (cur_map().portal.first >= 0)
        for (int i = 0; i < 2; ++i) draw_portal(i);  // [U-350][U-663]
    shop_box_.clear();
    for (int i = 0; i < shop_count(); ++i) draw_shop(i);  // [U-617][U-657]
    for (std::size_t i = 0; i < net.cur.pickups.size(); ++i) draw_pickup(net, i, now_s, {255, 255, 255, 255});  // [U-657]
    for (std::size_t i = 0; i < comp_draw_.size(); ++i) {
        const auto& c = comp_draw_[i];
        if (c.kind != net::kSkillCompanion) {
            draw_companion(i, now_s, {255, 255, 255, 255});
            continue;
        }
        const auto caster = std::ranges::find_if(draw_, [&](const auto& unit) {
            return unit.u.id == (c.owner & ~net::kCompanionSource);
        });
        if (caster == draw_.end() || !caster->u.alive || caster->u.champ < 0 ||
            std::size_t(caster->u.champ) >= champions().size() ||
            caster->u.vis & (net::kVisShimmer | net::kVisObscured)) continue;
        const auto& u = caster->u;
        const std::string base = "companions/" + Resources::champion_id(u.champ);
        const auto skin = skin3d(net, u);
        int model = skin.empty() ? -1 : model3d(base+"__"+skin);
        if (model < 0 || !r3d_->model(model)) model = model3d(base);
        if (model < 0 || !r3d_->model(model)) continue;
        const auto sm = companion_smooth_.find(c.owner);
        const auto [x,y] = sm == companion_smooth_.end() ? std::pair{float(c.x),float(c.y)} : sm->second;
        stand3d(model, Ph::Body, {1,1,1}, x, y, 65, float(u.fx), float(u.fy), 1,
                {255,255,255,255}, c.pad[0] ? "attack" : "idle", motion_clock_.now);
    }
    for (const auto& f : net.cur.falcons) {  // [U-235] my team's falcons, flying
        const SDL_FRect b = stand3d(model3d("falcon"), Ph::Crystal, {1.4f, 0.3f, 0.9f}, float(f.x), float(f.y), 160, 1, 0, 1.5f, {255, 255, 255, 255}, "walk", now_s);  // (no facing on the wire)
        if (b.w > 0) text(r_, b.x + b.w / 2 - text_w(tr("falcon")) / 2, b.y - 14, tr("falcon"), {240, 230, 200});
    }
    sleeping_spirits3d(net, now_s);  // [U-710]
}

// [U-647][U-667] D7: the champion on the stage as its real 3D model: lit, animated (idle; `anim` — cast / attack — once from anim_at), seen
// from the front a little from above, px_per_m pixels per metre (never wider than max_w), its feet on (x, feet_y); shade dims it (the
// allies behind). The picture comes from a renderer of its own (no sky, a clear background) and is laid on the screen like a picture.
// [U-669] champion select's renderer (made the first time; [U-670] again every 3 s while it cannot start), its models made a slice a frame;
// a champion's stage model (its skin's, else its own) asked to be read in the background: its id (-1: none; not ready yet: model() null)
bool GameView::lobby3d_ready(double now_s) {
    const double now_t = double(SDL_GetTicks()) / 1000.0;
    if (!lobby3d_ && now_t >= lobby3d_retry_at_) {
        lobby3d_retry_at_ = now_t + 3.0;
        auto r = std::make_unique<r3d::Renderer>();
        if (r->init(r_, true)) r->set_quality(3), lobby3d_ = std::move(r);  // (the best look: MSAA 8×)
    }
    if (lobby3d_ && lobby_pumped_ != now_s) lobby_pumped_ = now_s, (void)lobby3d_->pump(4.0);
    return lobby3d_ != nullptr;
}

int GameView::lobby_load3d(int champ, const std::string& skin) {
    const auto roster = champions();
    if (champ < 0 || std::size_t(champ) >= roster.size()) return -1;
    const auto load = [&](const std::string& id) {
        // [U-776] The lobby may send its pack list after the first selection.
        // Never cache a miss, or reuse a previous pack's model with the same id.
        auto file = res_.model_file(id);
        if (file.empty()) return -1;
        auto [it, fresh] = lobby_m3d_.try_emplace(std::move(file), -1);
        if (fresh) it->second = lobby3d_->load_model_async(it->first);
        return it->second;
    };
    const std::string base = Resources::champion_id(champ);
    const int own = skin.empty() ? -1 : load(base + "__" + skin);
    int plain = load(base);
    // [U-775] As in the match, a new copy uses its base model until it has one of its own.
    if (plain < 0 && !roster[std::size_t(champ)].based_on.empty()) {
        const auto it = std::ranges::find(roster, roster[std::size_t(champ)].based_on, &ChampionDef::name);
        if (it != roster.end()) {
            const auto parent = Resources::champion_id(int(it - roster.begin()));
            plain = load(parent);
        }
    }
    return own >= 0 && (lobby3d_->model(own) || !lobby3d_->model(plain)) ? own : plain;
}

void GameView::preload_lobby_model(int champ, const std::string& skin, double now_s) {
    if (champ >= 0 && lobby3d_ready(now_s)) (void)lobby_load3d(champ, skin);
}

const std::vector<std::string>& GameView::lobby_takes(int champ, const std::string& skin) {
    static const std::vector<std::string> empty;
    if (!lobby3d_) return empty;
    const auto* model = lobby3d_->model(lobby_load3d(champ, skin));
    return model ? lobby_takes_.names(*model) : empty;
}

SDL_FRect GameView::lobby_model3d(int champ, const std::string& skin, float x, float feet_y, float px_per_m, float max_w, double now_s, std::uint8_t shade,
                                  std::string_view anim, double anim_at, float turn, float tilt) {
    if (!lobby3d_ready(now_s)) return {};
    const int model = lobby_load3d(champ, skin);
    // A stage position is reused across champions, editions and skins. A clip
    // number is local to its mesh, so never sample the previous model's state.
    const std::pair place{std::lround(x),std::lround(feet_y)};
    auto& last = lobby_last3d_.try_emplace(place,-1).first->second;
    if (last != model) {
        lobby_anim_.erase(place);
        last = model;
    }
    const r3d::ModelData* md = lobby3d_->model(model);
    if (!md) return {};
    // Frame the projected bounds. A long tail pointing away from the viewer
    // should contribute to the depth of the shot, not dictate its width.
    auto lo = md->lo, hi = md->hi;
    // A take can leave the bind box (for example a flying transformation).
    // Frame the entire take once, without chasing individual animation keys.
    if (anim.starts_with('@')) {
        if (const int take = md->clip(anim.substr(1)); take >= 0) {
            const auto& clip = md->clips[std::size_t(take)];
            if (clip.preview_hi.y > clip.preview_lo.y) lo = clip.preview_lo, hi = clip.preview_hi;
        }
    }
    const auto span = hi - lo;
    const auto mid = (hi + lo) * .5f;
    const float ct = std::cos(turn), sturn = std::sin(turn);
    const float wide = std::max(.3f, span.x * std::abs(ct) + span.z * std::abs(sturn));
    const float depth = span.x * std::abs(sturn) + span.z * std::abs(ct);
    const float tall = std::max(.3f, span.y * std::cos(tilt) + depth * std::sin(tilt));
    const float ppm = std::min(px_per_m * 1.84f / tall, max_w / (wide * 1.14f));
    const float pw = std::min(max_w, std::max(wide * 1.52f, tall * .99f) * ppm), ph = tall * 1.28f * ppm;
    r3d::CamInput ci;
    ci.focus = r3d::Vec3{mid.x * ct + mid.z * sturn, mid.y, mid.z * ct - mid.x * sturn} * kUnitsPerMetre;
    ci.zoom = ppm / kUnitsPerMetre;
    ci.tilt = tilt;
    const r3d::Camera cam = r3d::make_camera(r3d::CamMode::Classic, ci, std::max(1.f, std::round(pw)), std::max(1.f, std::round(ph)));
    r3d::AnimState& st = lobby_anim_[place];
    const int once = anim.empty() ? -1 : md->clip(anim);
    if (once >= 0 && now_s - anim_at < double(md->clips[std::size_t(once)].duration)) {
        st.play(once, now_s, false);
        st.start = anim_at;
    } else {
        st.play(clip_for(*md, "idle"), now_s);
    }
    r3d::Instance in;
    in.world = r3d::place({0, 0, 0}, turn, kUnitsPerMetre);  // ([U-743] turned)
    in.tint = {float(shade) / 255.f, float(shade) / 255.f, float(shade) / 255.f, 1};
    SkyState noon{};
    noon.second_of_day = 12 * 3600, noon.moon_light_pct = 50;
    lobby3d_->begin(cam, r3d::sky_light(noon), now_s);
    if (md->skinned()) {
        rows3d_.resize(md->joints.size());
        // '@' requests a looping stage preview. Normal cast and lock-in cues still play once.
        if (!anim.starts_with('@') || !lobby_takes_.evaluate(*md, anim.substr(1), now_s - anim_at, rows3d_))
            r3d::evaluate(*md, st, now_s, rows3d_);
        in.form = anim.starts_with("@form_") || (st.clip >= 0 && md->clips[std::size_t(st.clip)].name.starts_with("form_"));
        lobby3d_->draw_skinned(model, in, rows3d_);
    } else {
        lobby3d_->draw(model, in);
    }
    SDL_Texture* pic = lobby3d_->end();
    if (!pic) return {};
    SDL_SetTextureBlendMode(pic, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    // Project the feet near the middle of the footprint, not its far corner.
    const float ground = feet_y - (tall - .68f * depth * std::sin(tilt)) * ppm * .5f;
    const SDL_FRect dst{std::round(x - cam.w * .5f), std::round(ground - cam.h * .5f), cam.w, cam.h};
    SDL_RenderTexture(r_, pic, nullptr, &dst);
    return {x - wide * .5f * ppm, feet_y - tall * ppm, wide * ppm, tall * ppm};
}

// [U-396] Skills that make no effect of their own, only change the body, get their look here (skill_audit: the kinds without an Effect):
// WaterSpout (WaterRide: a column of water with rings and spray), Haste / Flight / AvatarState (wind streaks, whirling cloud under the
// feet), a root (vines round the feet), Blink (a flash where it left and where it landed: a jump of the body in one frame).
void GameView::skill_cues3d(Unit3D& b, const net::NetUnit& u, const DrawUnit& du, double now_s, std::int64_t sim_ms) {
    r3d::Effects& fx = r3d_->effects();
    using r3d::FxColor, r3d::FxBlend, r3d::Vec3;
    const auto has = [&](StatusKind k) { return (net::status_mask(u) >> int(k)) & 1; };
    const float ground = r3d_->terrain().height(du.x, du.y), tall = std::max(1.f, b.top.y - b.foot.y + b.radius), r = std::max(b.radius, 14.f);
    const float fxd = float(u.fx) / kOne, fyd = float(u.fy) / kOne;  // where it looks
    // A replay seek, late snapshot or fast-forward can move an entire wave
    // in one frame. Only infer a blink during uninterrupted champion motion.
    const bool continuous = b.last_seen + 1 == frame3d_ && b.last_sim_ms >= 0 && sim_ms >= b.last_sim_ms &&
                            sim_ms - b.last_sim_ms <= 125 && frame_ms_ <= 125;
    if (!continuous) b.blink_at = -10;
    const bool blink = continuous && u.kind == std::uint8_t(UnitKind::Champion) && !has(StatusKind::Airborne) &&
                       now_s - b.blink_at > .2 && std::hypot(du.x - b.last_x, du.y - b.last_z) > 280.f;
    b.last_sim_ms = sim_ms;
    if (blink) {
        b.blink_at = now_s, b.blink_x = b.last_x, b.blink_z = b.last_z;
        b.arrival_x = du.x, b.arrival_z = du.y;
    }
    if (const float q = float((now_s - b.blink_at) / .32); q >= 0 && q < 1) {
        const float fade = (1 - q) * (1 - q);
        for (const auto [x, z] : {std::pair{b.blink_x, b.blink_z}, std::pair{b.arrival_x, b.arrival_z}}) {
            const float gy = r3d_->terrain().height(x, z);
            const Vec3 at{x, gy + tall * 0.5f, z};
            fx.group(at);
            const r3d::FxPoint beam[] = {{{x, gy, z}, r * (0.9f - 0.5f * q), {150, 205, 255, std::uint8_t(230 * fade)}}, {{x, gy + tall * 0.7f, z}, r * (0.7f - 0.45f * q), {235, 248, 255, std::uint8_t(250 * fade)}},
                                         {{x, gy + tall * 1.5f, z}, r * 0.1f, {235, 248, 255, 0}}};
            fx.ribbon(beam, FxBlend::Add, r3d::FxPattern::Glow);
            fx.sprite({.at = at, .size = tall * (.55f + .35f * q), .col = {147, 195, 234, std::uint8_t(110 * fade)}, .shape = r3d::FxShape::Glow, .blend = FxBlend::Add});
            fx.sprite({.at = {x, gy + 4, z}, .size = r * (1.2f + 2.6f * q), .col = {220, 240, 255, std::uint8_t(255 * fade)}, .shape = r3d::FxShape::Ring, .blend = FxBlend::Add, .param = 170, .flat = true});
            fx.sprite({.at = at, .size = tall * (0.5f - 0.25f * q), .col = {255, 255, 255, std::uint8_t(255 * fade)}, .shape = r3d::FxShape::Star, .blend = FxBlend::Add, .rot = q * 3.f, .param = 4});
            if (blink && set_.fx_particles > 0) fx.burst(Element::Air, SubElement::Air, at, r, {176, 213, 245, 196}, .55f);
        }
    }
    b.last_x = du.x, b.last_z = du.y, b.last_seen = frame3d_;
    if (has(StatusKind::WaterRide)) {  // a column of water carries the rider: a see-through cylinder with streaks running round it, spray at its foot
        const float top = std::max(ground + std::max(40.f, tall * 0.4f), b.foot.y - b.radius);  // (a rider is lifted: the column reaches up to its feet, at least knee high)
        fx.group({du.x, ground, du.y});
        for (const auto [rr, col] : {std::pair{r * 0.95f + 4.f, FxColor{60, 140, 235, 110}}, std::pair{r * 0.95f + 7.f, FxColor{190, 230, 255, 120}}}) {
            std::vector<r3d::FxPoint> loop;
            for (int i = 0; i <= 24; ++i) {
                const float a = float(i) / 24.f * 6.2832f;
                loop.push_back({{du.x + std::cos(a) * rr, (ground + top) * 0.5f, du.y + std::sin(a) * rr}, (top - ground) * 0.5f, col});
            }
            fx.band(loop, {0, 1, 0}, FxBlend::Alpha, r3d::FxPattern::Streaks);
        }
        for (int k = 0; k < 3; ++k) {  // rings rising up the column
            const float f = float(std::fmod(now_s * 1.2 + k * 0.33, 1.0));
            fx.sprite({.at = {du.x, ground + (top - ground) * f, du.y}, .size = (r + 8.f) * (1.1f - 0.3f * f), .col = {190, 230, 255, std::uint8_t(90 * (1 - f))}, .shape = r3d::FxShape::Ring,
                       .blend = FxBlend::Add, .param = 215, .flat = true});
        }
        for (int k = 0; k < 6; ++k) {  // spray at its foot
            const float f = float(std::fmod(now_s * 1.1 + k * 0.17, 1.0)), a = float(k) * 1.047f + float(now_s);
            fx.sprite({.at = {du.x + std::cos(a) * (r + 14.f * f), ground + 14.f * std::sin(f * 3.14f), du.y + std::sin(a) * (r + 14.f * f)}, .size = 4.f * (1 - f) + 1.f,
                       .col = {230, 245, 255, std::uint8_t(220 * (1 - f))}, .shape = r3d::FxShape::Disc, .blend = FxBlend::Add});
        }
    }
    if (has(StatusKind::Haste) && (fxd != 0 || fyd != 0)) {  // wind streaks trailing behind the body
        const float l = std::max(1e-3f, std::hypot(fxd, fyd)), bx = -fxd / l, bz = -fyd / l;
        fx.group(b.foot);
        for (int k = 0; k < 3; ++k) {
            const float h = tall * (0.25f + 0.22f * float(k)), sw = float(k - 1) * r * 0.7f;
            const Vec3 head = b.foot - Vec3{0, b.radius, 0} + Vec3{-bz * sw, h, bx * sw};
            const r3d::FxPoint pts[] = {{head, 5.f, {235, 245, 255, 230}}, {head + Vec3{bx, 0, bz} * (40.f + 10.f * float(k)), 3.5f, {235, 245, 255, 130}}, {head + Vec3{bx, 0, bz} * (90.f + 16.f * float(k)), 1.f, {235, 245, 255, 0}}};
            fx.ribbon(pts, FxBlend::Add, r3d::FxPattern::Glow);
        }
    }
    if (has(StatusKind::Flying)) {  // whirling cloud under the feet (flight, the Avatar State)
        fx.group(b.foot);
        for (int k = 0; k < 5; ++k) {
            const float a = float(now_s) * 2.2f + float(k) * 1.2566f, rr = r * (0.9f + 0.25f * std::sin(a * 1.7f));
            fx.sprite({.at = {du.x + std::cos(a) * rr, b.foot.y - b.radius + 6.f, du.y + std::sin(a) * rr}, .size = r * 0.55f, .col = {235, 242, 250, 150}, .col2 = {160, 175, 195, 120},
                       .shape = r3d::FxShape::Puff, .param = 1});
        }
    }
    if (u.anim_flags & 128) {  // [avl-b2] [U-719] E1 a projected spirit: a soft blue-white glow round it, motes drifting up (no outline)
        fx.group(b.foot);
        fx.sprite({.at = {du.x, ground + tall * 0.5f, du.y}, .size = r + tall * 0.5f, .col = {170, 215, 255, 70}, .shape = r3d::FxShape::Glow, .blend = FxBlend::Add});
        for (int k = 0; k < 4; ++k) {
            const float f = float(std::fmod(now_s * 0.6 + k * 0.25, 1.0)), a = float(k) * 1.5708f + float(now_s) * 0.8f;
            fx.sprite({.at = {du.x + std::cos(a) * r * 0.8f, ground + tall * (0.2f + 0.9f * f), du.y + std::sin(a) * r * 0.8f}, .size = 6.f * (1 - f) + 2.f,
                       .col = {225, 240, 255, std::uint8_t(200 * (1 - f))}, .shape = r3d::FxShape::Glow, .blend = FxBlend::Add});
        }
    }
    if (u.anim_flags & 64) {  // [U-396] a magic stance: a violet ring turning at the feet, sparks rising round the body
        fx.group(b.foot);
        fx.sprite({.at = {du.x, ground + 3.f, du.y}, .size = r * 1.7f, .col = {170, 100, 255, 110}, .shape = r3d::FxShape::Ring, .blend = FxBlend::Add, .rot = float(now_s), .param = 215, .flat = true});
        for (int k = 0; k < 5; ++k) {
            const float f = float(std::fmod(now_s * 0.9 + k * 0.2, 1.0)), a = float(k) * 1.2566f + float(now_s) * 1.5f;
            fx.sprite({.at = {du.x + std::cos(a) * r * 1.1f, ground + tall * f, du.y + std::sin(a) * r * 1.1f}, .size = 7.f * (1 - f) + 2.f, .col = {215, 170, 255, std::uint8_t(230 * (1 - f))},
                       .shape = r3d::FxShape::Star, .blend = FxBlend::Add});
        }
    }
    // [final-look] the five roots of bending, each its own look at the feet: [Root] curved spikes, [PlantRoot] vines winding up the legs with
    // leaves, [IceRoot] frozen crystals and frost, [EarthRoot] stone cuffs, [MetalRoot] two steel shackles with bolts
    using r3d::fx_hex;
    const auto ring_at = [&](float rr, float h, float a0, int n, auto&& make) {  // a closed loop round the feet
        std::vector<r3d::FxPoint> pts;
        for (int i = 0; i <= n; ++i) {
            const float a = a0 + float(i) / float(n) * 6.2832f;
            pts.push_back(make(Vec3{du.x + std::cos(a) * rr, ground + h, du.y + std::sin(a) * rr}, i));
        }
        return pts;
    };
    if (has(StatusKind::Root)) {
        fx.group({du.x, ground, du.y});
        for (int k = 0; k < 6; ++k) {
            const float a = float(k) * 1.047f + 0.3f, ex = std::cos(a), ez = std::sin(a);
            fx.spike({du.x + ex * (r + 8.f), ground, du.y + ez * (r + 8.f)}, {du.x + ex * (r * 0.55f), ground + 40.f + 8.f * float(k % 2), du.y + ez * (r * 0.55f)}, 9.f, {150, 215, 80, 255}, {70, 130, 40, 255}, 1.f, false);
        }
    }
    if (has(StatusKind::PlantRoot)) {  // four vines wind up the legs, each ends in a few leaves
        fx.group({du.x, ground, du.y});
        for (int v = 0; v < 5; ++v) {
            std::array<r3d::FxPoint, 9> pts;
            const float a0 = float(v) * 1.2566f + 0.5f, top = tall * (0.38f + 0.07f * float(v % 2));
            for (int i = 0; i < 9; ++i) {
                const float q = float(i) / 8.f, a = a0 + q * 4.2f, rr = r * (0.55f - 0.2f * q) + 3.f;
                pts[std::size_t(i)] = {{du.x + std::cos(a) * rr, ground + 3.f + top * q, du.y + std::sin(a) * rr}, 5.f - 2.5f * q, i % 2 ? r3d::FxColor{70, 150, 45, 255} : r3d::FxColor{45, 115, 35, 255}};
                if (i >= 2 && i % 3 == 2)
                    fx.sprite({.at = pts[std::size_t(i)].p, .size = 6.f, .col = {110, 190, 70, 255}, .col2 = {40, 100, 35, 220}, .shape = r3d::FxShape::Puff, .param = 1});
            }
            fx.ribbon(pts, FxBlend::Alpha, r3d::FxPattern::Flat);
        }
    }
    if (has(StatusKind::IceRoot)) {  // crystals through the ground round the feet, frost spreading on it
        fx.group({du.x, ground, du.y});
        r3d::FxDecal d = r3d::fx_disc_decal(du.x, du.y, r * 1.9f);
        d.look = r3d::FxDecalLook::Frost, d.fill = {200, 235, 255, 60}, d.seed = float(u.id % 997);
        fx.decal(d);
        for (int k = 0; k < 7; ++k) {
            const float a = float(k) * 0.8976f + 0.2f, ex = std::cos(a), ez = std::sin(a), h = (22.f + 9.f * float(k % 3)) * std::max(1.f, tall / 90.f);
            fx.shard({du.x + ex * (r * 0.55f + 4.f), ground + h * 0.4f, du.y + ez * (r * 0.55f + 4.f)}, r3d::normalize(Vec3{-ex * 0.35f, 1.f, -ez * 0.35f}), h * 1.5f, 6.5f, fx_hex(0xdaf2ff, 190), fx_hex(0x8cc4f2, 190), 0.f, false);
        }
    }
    if (has(StatusKind::EarthRoot)) {  // stone cuffs: rough rock prisms close round the ankles
        fx.group({du.x, ground, du.y});
        for (int k = 0; k < 6; ++k) {
            const float a = float(k) * 1.047f + 0.4f, ex = std::cos(a), ez = std::sin(a), h = (20.f + 8.f * float((k * 5) % 3)) * std::max(1.f, tall / 90.f);
            fx.rock({du.x + ex * (r * 0.5f + 4.f), ground, du.y + ez * (r * 0.5f + 4.f)}, h, 17.f, {-ex * h * 0.1f, 0, -ez * h * 0.1f}, 0.75f, fx_hex(0xb09a78), fx_hex(0x8b7355), fx_hex(0x5a4630), 0, 1.f, a);
        }
    }
    if (has(StatusKind::MetalRoot)) {  // two steel shackles round the legs (a standing band each), studs at their joints
        fx.group({du.x, ground, du.y});
        for (const auto [h, hw] : {std::pair{8.f, 5.f}, std::pair{26.f, 4.f}}) {
            const auto dark = ring_at(r * 0.42f + 3.f, h, 0.f, 20, [&](Vec3 p, int) { return r3d::FxPoint{p, hw, {95, 102, 116, 255}}; });
            fx.band(dark, {0, 1, 0}, FxBlend::Alpha, r3d::FxPattern::Flat);
            const auto shine = ring_at(r * 0.42f + 3.5f, h + hw * 0.45f, 0.f, 20, [&](Vec3 p, int i) { return r3d::FxPoint{p, hw * 0.28f, i % 5 < 2 ? r3d::FxColor{225, 232, 245, 255} : r3d::FxColor{160, 168, 185, 255}}; });
            fx.band(shine, {0, 1, 0}, FxBlend::Alpha, r3d::FxPattern::Flat);
            for (int k = 0; k < 3; ++k) {
                const float a = float(k) * 2.094f + h;
                fx.sprite({.at = {du.x + std::cos(a) * (r * 0.42f + 5.f), ground + h, du.y + std::sin(a) * (r * 0.42f + 5.f)}, .size = 3.2f, .col = {235, 240, 250, 255}, .shape = r3d::FxShape::Disc});
            }
        }
    }
    // [final-look] cold: Cooling = a low cold mist and a few snow flecks, Freezing = frost crystals growing up the legs and frost on the ground,
    // frostbite = icy bits shaken off the body with a pale blue pulse, frozen solid = an ice prison (see-through crystals all round the body)
    const bool cooling = has(StatusKind::Cooling), freezing = has(StatusKind::Freezing), bite = has(StatusKind::FreezingDamage), frozen = has(StatusKind::Frozen), statue = has(StatusKind::Stasis);  // (a statue: the same crystals, golden)
    if (cooling || freezing || bite || frozen || statue) {
        fx.group({du.x, ground, du.y});
        const FxColor mist{205, 235, 255, 95}, shade{130, 175, 225, 70};
        if (cooling || freezing || frozen || statue) {
            r3d::FxDecal d = r3d::fx_disc_decal(du.x, du.y, r * (frozen || statue ? 2.1f : freezing ? 1.8f : 1.4f));
            d.look = r3d::FxDecalLook::Frost, d.fill = statue ? r3d::FxColor{255, 225, 140, 60} : r3d::FxColor{210, 240, 255, std::uint8_t(frozen ? 70 : freezing ? 55 : 35)}, d.seed = float(u.id % 997);
            fx.decal(d);
            for (int k = 0; k < (statue ? 0 : 5); ++k) {  // a cold mist rolling low round the feet
                const float f = float(std::fmod(now_s * 0.35 + k * 0.2, 1.0)), a = float(k) * 1.2566f + float(now_s) * 0.5f;
                fx.sprite({.at = {du.x + std::cos(a) * r * 0.9f, ground + 6.f + tall * 0.25f * f, du.y + std::sin(a) * r * 0.9f}, .size = r * (0.55f + 0.35f * f), .col = fx_fade(mist, 1 - f),
                           .col2 = fx_fade(shade, 1 - f), .shape = r3d::FxShape::Puff, .soft = 12.f, .param = 1});
            }
            for (int k = 0; k < (statue ? 0 : 6); ++k) {  // snow flecks drifting down
                const float f = float(std::fmod(now_s * 0.55 + k * 0.17, 1.0)), a = float(k) * 1.047f + float(k * k);
                fx.sprite({.at = {du.x + std::cos(a) * r * 1.1f, ground + tall * (1.f - f), du.y + std::sin(a) * r * 1.1f}, .size = 2.2f, .col = {240, 250, 255, std::uint8_t(220 * std::min(1.f, 3 * (1 - f)))},
                           .shape = r3d::FxShape::Disc, .blend = FxBlend::Add});
            }
        }
        if (freezing) {  // ice crystals climb the legs
            for (int k = 0; k < 6; ++k) {
                const float a = float(k) * 1.047f + 0.9f, ex = std::cos(a), ez = std::sin(a), h = tall * (0.16f + 0.07f * float(k % 3));
                fx.shard({du.x + ex * (r * 0.95f), ground + h * 0.5f, du.y + ez * (r * 0.95f)}, r3d::normalize(Vec3{ex * 0.5f, 1.f, ez * 0.5f}), h * 1.5f, 4.5f, fx_hex(0xd8f2ff, 170), fx_hex(0x78b8f0, 170), 0.f, false);
            }
        }
        if (bite) {  // frostbite: ice crystals stuck out of the body, a pale blue pulse on it, cold flecks falling off it
            for (int k = 0; k < 4; ++k) {
                const float a = float(k) * 1.5708f + 0.7f, ex = std::cos(a), ez = std::sin(a);
                fx.shard({du.x + ex * r * 0.55f, ground + tall * (0.3f + 0.17f * float(k)), du.y + ez * r * 0.55f}, r3d::normalize(Vec3{ex, 0.5f, ez}), tall * 0.3f, 5.f, fx_hex(0xe8f7ff, 215), fx_hex(0x8cc4f2, 215), 0.f, false);
            }
            const float pulse = 0.5f + 0.5f * std::sin(float(now_s) * 5.f);
            fx.sprite({.at = (b.foot + b.top) * 0.5f, .size = tall * 0.75f, .col = {150, 205, 255, std::uint8_t(50 + 50 * pulse)}, .shape = r3d::FxShape::Glow, .blend = FxBlend::Add});
            for (int k = 0; k < 5; ++k) {
                const float f = float(std::fmod(now_s * 1.1 + k * 0.2, 1.0)), a = float(k) * 1.2566f;
                fx.sprite({.at = {du.x + std::cos(a) * r * 0.7f, b.foot.y + tall * 0.8f * (1 - f * f), du.y + std::sin(a) * r * 0.7f}, .size = 3.f * (1 - 0.4f * f) + 1.f,
                           .col = {190, 232, 255, std::uint8_t(240 * (1 - f))}, .shape = r3d::FxShape::Star, .blend = FxBlend::Add, .rot = a + float(now_s) * 3.f, .param = 4});
            }
        }
        if (frozen || statue) {  // the ice prison: tall see-through crystals all round the body, glints on them
            for (int k = 0; k < 6; ++k) {
                const float a = float(k) * 1.047f + 0.3f, ex = std::cos(a), ez = std::sin(a);
                fx.shard({du.x + ex * r * 0.62f, ground + tall * 0.47f, du.y + ez * r * 0.62f}, r3d::normalize(Vec3{ex * 0.22f, 1.f, ez * 0.22f}), tall * (0.9f + 0.12f * float(k % 2)), r * 0.36f,
                         statue ? fx_hex(0xffe9a0, 120) : fx_hex(0xe4f6ff, 120), statue ? fx_hex(0xd9a21e, 120) : fx_hex(0x9ccaf5, 120), 0.f, false);
            }
            for (int k = 0; k < 3; ++k) {
                const float f = float(std::fmod(now_s * 0.8 + k * 0.33, 1.0));
                fx.sprite({.at = {du.x + std::cos(float(k) * 2.4f) * r * 0.6f, ground + tall * (0.2f + 0.7f * f), du.y + std::sin(float(k) * 2.4f) * r * 0.6f}, .size = 7.f * (1 - f) + 2.f,
                           .col = {255, 255, 255, std::uint8_t(230 * (1 - f))}, .shape = r3d::FxShape::Star, .blend = FxBlend::Add, .rot = f * 2.f, .param = 4});
            }
        }
    }
}

// [U-667] phase C in the game: what the 2D looks drew for the skills, as 3D geometry of the renderer's effects pass (docs/RENDER3D.md
// section 7): every effect the server sent at the size its look is drawn (U-538) with the Options' look, its own picture (U-639) and a
// custom polygon; the swings being cast; marked ground, storms, hits on the units' bodies, tethers and grapples, shields, the comet,
// the labels of skills that met. Projectiles leave the champions' hands (unit3d gathered them).
void GameView::effects3d(NetClient& net, double now_s) {
    r3d::Effects& fx = r3d_->effects();
    fx.set_hands(hands3d_);
    mix_shown_.clear();  // [U-723] (made again below)
    const auto col3 = [](Rgba c) { return r3d::FxColor{c.r, c.g, c.b, c.a}; };
    const auto at_h = [&](float x, float y, float h) { return r3d::Vec3{x, r3d_->terrain().height(x, y) + h, y}; };
    const auto picture = [&](const std::string& file) {  // [U-639] an own picture, given to the effects once
        auto [it, fresh] = fx_pics3d_.try_emplace(file, -1);
        if (fresh)
            if (SDL_Surface* sf = SDL_LoadPNG(res_.file(file).c_str())) it->second = r3d_->fx_picture(sf), SDL_DestroySurface(sf);
        return it->second;
    };
    for (const net::NetFx& f : fx_draw_)  // [U-562] a natural strike: its thunder, once
        if (FxKind(f.kind) == FxKind::Burst && f.armed && Team(f.team) == Team::Neutral && SubElement(f.sub) == SubElement::Lightning && !thunder_heard_[f.id]) {
            if (thunder_heard_.size() > 500) thunder_heard_.clear();
            thunder_heard_[f.id] = true;
            audio_.play(res_.sound("hit_Lightning"), SoundCat::Effects, 1.f);
        }
    if (auto_shot_n_ > 0 && auto_frame_ < 0)  // [final-look] EM_SHOT_ON_AUTO: the n-th autoattack projectile of my champion (a log line: how far its attack clip had come)
        if (const auto me = net.roster.find(net.my_unit); me != net.roster.end())
            for (const net::NetFx& f : fx_draw_)
                if (FxKind(f.kind) == FxKind::Auto && f.vchamp == me->second.champ && f.vslot == 9 && f.team == net.my_team && auto_ids_.insert(f.id).second && ++auto_seen_ == auto_shot_n_) {
                    auto_frame_ = 0;
                    if (const auto ub = u3d_.find(net.my_unit); ub != u3d_.end() && ub->second.st.clip >= 0)
                        if (const r3d::ModelData* md = r3d_->model(ub->second.mdl))
                            std::fprintf(stderr, "EM_SHOT_ON_AUTO: projectile %u at t=%.3f, my attack clip at %.1f %% (strike = 42 %%)\n", f.id, now_s,
                                         100.0 * (motion_clock_.now - ub->second.st.start) * double(ub->second.st.speed) / double(std::max(0.01f, md->clips[std::size_t(ub->second.st.clip)].duration)));
                    break;
                }
    if (dir_.effects) {
        r3d::FxView v;
        v.level = set_.fx_skills, v.drawn = drawn_fx(), v.dev = set_.dev_mode, v.hitbox_line = set_.show_hitboxes_real, v.glow = set_.fx_glow;
        v.particles = dir_.particles && set_.fx_particles > 0 && !set_.dev_mode, v.comet = comet_q_;  // [U-685] (the developer view: only the hitboxes)
        v.tick = tick_f_;  // [U-726] the shapes wobble on the server's clock
        if (set_.dev_mode) v.glow = false;
        std::vector<r3d::FxUnit> bodies;  // [U-682] the skills' effects fade over these
        for (const DrawUnit& du : draw_)
            if (const auto it = u3d_.find(du.u.id); du.u.alive && it != u3d_.end() && it->second.drawn == frame3d_) bodies.push_back({it->second.foot, it->second.top, it->second.radius});
        fx.set_units(bodies);
        // The snapshot includes a team and kit for each projectile. A skin
        // belongs only to a unique, already visible caster of that kit.
        static thread_local SkillMedia library;
        library.select(fx_style_pack_);
        const bool pack_art = !v.dev && v.level > 0 && set_.fx_own_pictures &&
                              indicators::animated_surface(set_.fx_style,fx_surfaces_);
        const auto visible_caster = [](const net::NetUnit& u) {
            return u.champ >= 0 && std::size_t(u.champ)<champions().size() &&
                   u.kind == std::uint8_t(UnitKind::Champion) && !(u.vis & (net::kVisShimmer|net::kVisObscured));
        };
        auto media = [&](int champ, const net::NetUnit* owner, char slot, int stage, std::string_view phase) {
            if (!pack_art || !slot || champ<0 || std::size_t(champ)>=champions().size()) return r3d::FxLayers{};
            return library.get(res_,champ,owner ? skin3d(net,*owner) : std::string{},slot,stage,phase,picture);
        };
        auto source = [&](const net::NetFx& f) {
            const net::NetUnit* match=nullptr;
            for (const auto& du:draw_) {
                const auto& u=du.u;
                if(u.champ!=f.vchamp || u.team!=f.team || !visible_caster(u))continue;
                if(match)return static_cast<const net::NetUnit*>(nullptr);
                match=&u;
            }
            return match;
        };
        auto effect_key = [&](const net::NetFx& f) -> char {
            if(f.vslot<10)return "pwertyqfga"[f.vslot];
            if(f.vslot>=10 && f.vslot<14) {
                if (const auto* def=fx_def(f);def && def->part_key>=1 && def->part_key<=5)
                    return "pqwer"[def->part_key-1];
            }
            if(f.vslot>=14 && f.vslot<18)return "qwer"[f.vslot-14];
            if(f.vslot>=18 && f.vslot<26)return "qwer"[(f.vslot-18)/2];
            return 0; // Alternate forms keep their own authored effects.
        };
        if (!set_.dev_mode && mode_on(MB::Capture)) {
            const auto& rules = mode_rules();
            const bool altar = std::ranges::any_of(rules.objects, [](const ModeObject& o) { return o.kind == ModeObjKind::Altar; });
            // The optional open rim is authored at unit capture radius. The
            // server and the ground indicator still own the playable boundary.
            const float radius = float(rules[MK::CapRadius]);
            const int rim = ground_altars_ && altar && radius > 0 && !net.cur.points.empty() ? model3d("capture_rim") : -1;
            for (const auto& p : net.cur.points) {
                if (!altar) break;
                if (rim >= 0 && r3d_->model(rim)) {
                    r3d::Instance rail;
                    rail.world = r3d::trs(at_h(float(p.x), float(p.y), 0.f), {}, {radius, radius, radius});
                    if (p.owner < 2) {
                        const auto tc = team_colour(p.owner);
                        rail.team[0] = tc.r, rail.team[1] = tc.g, rail.team[2] = tc.b, rail.team[3] = 255;
                    }
                    r3d_->draw(rim, rail);
                }
                auto d = r3d::fx_disc_decal(float(p.x), float(p.y), radius);
                d.look = r3d::FxDecalLook::Altar;
                d.fill = p.owner < 2 ? col3(team_colour(p.owner)) : r3d::fx_hex(0x82c2bc);
                d.edge = p.toward < 2 ? col3(team_colour(p.toward)) : r3d::fx_hex(0xdac28e);
                const int lock = p.owner < 2 ? rules[MK::CapSealMs] : rules[MK::CapUnlockMs];
                d.q = {float(p.pct) * .01f, float(p.sealed_s) * 1000.f / float(std::max(1, lock)), float(p.owner < 2), 0};
                fx.decal(d);
            }
        }
        if (!set_.dev_mode && web_caster_ >= 0) {
            for (const auto& c : net.cur.camps) {
                if (c.name_id != web_caster_ || !c.form || !c.extra_s || c.respawn_s) continue;
                const auto visible = std::ranges::find_if(draw_, [&](const DrawUnit& du) {
                    return du.u.kind == std::uint8_t(UnitKind::Boss) && du.u.alive && du.u.name_id == web_caster_;
                });
                if (visible == draw_.end()) continue;
                auto d = r3d::fx_disc_decal(visible->x, visible->y, float(c.extra_s));
                d.look = r3d::FxDecalLook::Web;
                d.q[0] = web_phase_;
                d.fill = r3d::fx_hex(0x91cfbc);
                d.edge = r3d::fx_hex(0xfaa262, 214);
                d.edge_px = 2.f;
                fx.decal(d);
            }
        }
        // Spells without a world effect (a stance or self-buff)
        // can still play their assigned surface for the actual cast.
        if (indicators::animated_surface(set_.fx_style, fx_surfaces_) && set_.fx_own_pictures && !set_.dev_mode)
            for (const auto& du : draw_) {
                const auto& unit = du.u;
                if (!unit.alive || (unit.vis & (net::kVisShimmer | net::kVisObscured)) ||
                    unit.kind != std::uint8_t(UnitKind::Champion) || unit.champ < 0 ||
                    std::size_t(unit.champ) >= champions().size()) continue;
                const auto it = u3d_.find(unit.id);
                if (it == u3d_.end() || it->second.drawn != frame3d_) continue;
                auto& pose = it->second;
                if (unit.id==net.my_unit && pose.volley.live(motion_clock_.now) &&
                    motion_clock_.now-pose.volley.from>.12 && !net.cur.me.recast_left_ms[pose.volley.slot])
                    pose.volley.from=-100;
                if (pack_art && pose.circuit.slot && pose.circuit.from >= 0) {
                    // The owner gets the exact window. A second press closes
                    // the visible field early without replaying the windup.
                    if (unit.id == net.my_unit && pose.circuit.live(motion_clock_.now) &&
                        motion_clock_.now - pose.circuit.from > .45 &&
                        net.cur.me.recast_total_ms[pose.circuit.slot] == 0 &&
                        net.cur.me.recast_left_ms[pose.circuit.slot] == 0) {
                        const auto& champ = champions()[std::size_t(unit.champ)];
                        const SkillDef* skills[] = {&champ.p,&champ.q_own,&champ.w,&champ.e,&champ.r};
                        if (skills[pose.circuit.slot]->recovery_field)
                            pose.circuit.duration = motion_clock_.now - pose.circuit.from;
                    }
                    const double elapsed = motion_clock_.now - pose.circuit.from;
                    const float after = float(elapsed - pose.circuit.duration);
                    if (after >= 0 && after < .65f) {
                        const int key = pose.circuit.slot;
                        const auto layers = media(unit.champ,&unit,"pqwer"[key],0,"release");
                        const auto& cd = champions()[std::size_t(unit.champ)];
                        const SkillDef* skills[] = {&cd.p,&cd.q_own,&cd.w,&cd.e,&cd.r};
                        const float r = std::clamp(float(skills[key]->radius),32.f,900.f);
                        const auto centre = at_h(du.x,du.y,6);
                        fx.group(centre);
                        fx.material(layers, r3d::fx_disc_decal(du.x,du.y,r), centre, 0,1,r,after,false);
                    }
                }
                if (pack_art && (pose.powered.live(motion_clock_.now) || pose.strike.live(motion_clock_.now))) {
                    const auto model_time=motion_clock_.now;
                    if (pose.powered.live(model_time)) {
                        const float elapsed=float(model_time-pose.powered.from);
                        const float intensity=std::min({1.f, elapsed*3.f, float(pose.powered.duration-elapsed)*2.f});
                        const float rad=std::clamp(pose.radius*1.1f,38.f,95.f);
                        const auto base=at_h(du.x,du.y,6);
                        fx.group(base);
                        for (int i=0;i<7;++i) {
                            const float phase=std::fmod(elapsed*1.25f+float(i)/7.f,1.f);
                            const float a=i*2.39996f+elapsed*.88f;
                            const float r=rad*(.74f+.22f*phase);
                            const r3d::Vec3 p{base.x+std::cos(a)*r,base.y+phase*rad*2.25f,base.z+std::sin(a)*r};
                            const auto alpha=std::uint8_t(154.f*std::sin(phase*3.14159f)*intensity);
                            fx.material_sprite({.at=p,.size=rad*(.14f+phase*.11f),.col={111,247,153,alpha},
                                       .shape=r3d::FxShape::Glow,.blend=r3d::FxBlend::Add});
                        }
                        auto halo=r3d::fx_ring_decal(du.x,du.y,rad*1.15f,rad*1.05f);
                        halo.fill={97,223,131,std::uint8_t((57.f+18.f*std::sin(elapsed*5.f))*intensity)};
                        halo.blend=r3d::FxBlend::Add;
                        fx.decal(halo);
                    }
                    if (pose.strike.live(model_time)) {
                        const float elapsed=float(model_time-pose.strike.from);
                        fx.group(pose.hand);
                        fx.material_sprite({.at=pose.hand,.size=49.f+6.f*std::cos(elapsed*11.f),.col={255,119,63,187},
                                   .shape=r3d::FxShape::Glow,.blend=r3d::FxBlend::Add});
                        for (int i=0;i<3;++i) {
                            const float phase=std::fmod(elapsed*2.1f+i*.33333f,1.f);
                            const float angle=elapsed*9.f+i*2.0944f;
                            auto p=pose.hand+r3d::Vec3{std::cos(angle)*19.f,phase*26.f,std::sin(angle)*19.f};
                            fx.material_sprite({.at=p,.size=5.f,.col={255,192,103,std::uint8_t((1.f-phase)*225.f)},
                                       .shape=r3d::FxShape::Glow,.blend=r3d::FxBlend::Add});
                        }
                    }
                }
                auto& cue = pose.surface;
                cue.observe(unit, net.cur.now_ms, motion_clock_.now);
                if (!cue.slot) continue;
                const auto& kit = champions()[std::size_t(unit.champ)];
                const SkillDef* skills[] = {&kit.p, &kit.q_own, &kit.w, &kit.e, &kit.r, &kit.t, &kit.y, &kit.f_own, &kit.g_own};
                const auto slot = std::size_t(cue.slot - 1);
                if (slot >= std::size(skills)) continue;
                const SkillDef* resolved = skills[slot];
                auto look = stage_look(*resolved, cue.stage);
                if (cue.form && slot >= std::size_t(Slot::Q) && slot <= std::size_t(Slot::R)) {
                    const auto& other = kit.form[slot - std::size_t(Slot::Q)];
                    if (other.kind != SkillKind::None) {
                        resolved = &other;
                        auto alt = stage_look(other, cue.stage);
                        if (!alt.sheet.empty()) look = alt;
                    }
                }
                const auto* part = cast_stage_of(*resolved, cue.stage);
                if (pack_art && slot<5 && !cue.form && motion_clock_.now>=cue.start && motion_clock_.now-cue.start<3.) {
                    const auto layers=media(unit.champ,&unit,"pqwer"[slot],int(cue.stage)+1,"cast");
                    if (layers[0].picture>=0) {
                        auto at=pose.foot;
                        const float radius=std::clamp(pose.radius*1.65f,64.f,145.f);
                        fx.group(at);
                        fx.material(layers,r3d::fx_disc_decal(at.x,at.z,radius),at,float(unit.fx),float(unit.fy),
                                    radius,float(motion_clock_.now-cue.start),false);
                        if (!indicators::world_picture(part ? part->kind : resolved->kind)) continue;
                    }
                }
                if (indicators::world_picture(part ? part->kind : resolved->kind)) continue;
                const int frame = cue.frame(motion_clock_.now, look.fps, look.frames);
                if (look.sheet.empty() || frame < 0) continue;
                const int id = picture(skill_picture(unit.champ,look.sheet));
                if (id < 0) continue;
                auto d = r3d::fx_disc_decal(du.x, du.y, std::clamp(pose.radius * 1.65f, 64.f, 145.f));
                const float len = std::max(1.f, std::hypot(float(unit.fx), float(unit.fy)));
                r3d::fx_fit_picture(d, id, float(unit.fx) / len, float(unit.fy) / len, frame, look.frames);
                d.fill = r3d::fx_hex(0xffffff, std::uint8_t(155 * (1.f - float(frame) / float(look.frames))));
                fx.decal(d);
            }
        for (const net::NetFx& real : fx_draw_) {
            // A landing dash becomes an actual Burst on arrival. The moving
            // champion communicates the approach. There is no path hitbox.
            if (FxKind(real.kind) == FxKind::Bolt &&
                indicators::landing_travel(fx_def(real), FxKind(real.kind), real.vstage)) continue;
            const net::NetFxPoly* poly = nullptr;
            if (Geo(real.geo) == Geo::Custom)
                for (const net::NetFxPoly& fp : net.cur.fx_polys)
                    if (fp.id == real.id) poly = &fp;
            const net::NetFx f = look_script_of(real, poly);
            r3d::FxOwn own;
            if (FxKind(f.kind) == FxKind::Auto && f.vchamp >= 0 && f.vslot == 9 && std::size_t(f.vchamp) < champions().size())  // [U-684]
                own.auto_look = std::uint8_t(auto_look_of(champions()[std::size_t(f.vchamp)]));
            const auto look = effect_picture_look(f);
            if (pack_art && f.vchamp>=0) {
                const auto kind=FxKind(f.kind);
                const bool preview=!f.armed && (kind==FxKind::Burst || kind==FxKind::Field);
                const char key = effect_key(f);
                // The blade simulation emits short trail samples as visual
                // bursts. Its larger concealment field keeps its own area art.
                const bool blade = !preview && kind == FxKind::Burst && key == 'q' &&
                    (real.radius == 70 || real.radius == 113) && std::size_t(f.vchamp) < champions().size() &&
                    champions()[std::size_t(f.vchamp)].p.terrain_blade;
                const auto* owner = source(f);
                if (blade) {
                    own.layers = media(f.vchamp,owner,key,f.vstage,"fly");
                    for (auto& layer : own.layers) layer.motion = r3d::LayerMotion::BladeTrail;
                    // Draw one leading edge for a contiguous stroke. Each sample
                    // remains available for the explicit hitbox view.
                    if (!v.hitbox_line && own.layers[0].picture >= 0 && (real.dx || real.dy)) {
                        const float norm = std::hypot(float(real.dx),float(real.dy));
                        const float ux = real.dx/norm, uz = real.dy/norm;
                        float length = 0;
                        bool ahead = false;
                        for (const auto& tap : fx_draw_) {
                            if (tap.id == real.id || tap.kind != real.kind || tap.team != real.team || tap.vchamp != real.vchamp ||
                                tap.vslot != real.vslot || tap.radius != real.radius || tap.dx != real.dx || tap.dy != real.dy) continue;
                            const float x = float(real.x) - tap.x, z = float(real.y) - tap.y;
                            const float along = x*ux + z*uz;
                            if (std::abs(x*uz-z*ux)>2.f || std::abs(along)>865.f) continue;
                            if (along < -1.f) { ahead = true; break; }
                            length = std::max(length,along);
                        }
                        if (ahead) continue;
                        const float rad = float(real.radius);
                        auto edge = at_h(real.x, real.y, 47.f);
                        fx.group(edge);
                        auto colour = own.layers[0].tint;
                        std::array<r3d::FxPoint,6> tail{};
                        for (int j=0; j<6; ++j) {
                            const float q = .2f*j;
                            const float dist = (length + rad*.32f)*q;
                            tail[j] = {at_h(real.x-ux*dist,real.y-uz*dist,47.f),
                                       rad*(.54f-.41f*q),r3d::fx_fade(colour,.78f*(1.f-q))};
                        }
                        fx.ribbon(tail,r3d::FxBlend::Add,r3d::FxPattern::Glow);
                    }
                }
                if (!blade || own.layers[0].picture < 0) {
                    const auto* d = fx_def(f);
                    const auto phase = preview ? "wind" : d && d->recall_marks && f.vstage == 2 ? "return" :
                                       d && d->mark_arm_ms && kind == FxKind::Burst ? "mark" :
                                       d && d->shield_pass && kind == FxKind::Wave ? "shield" :
                                       net::fx_flies(kind) ? "fly" : "area";
                    own.layers = media(f.vchamp,owner,key,f.vstage,phase);
                    if (d && d->wave_wall_ms && kind == FxKind::Wave)
                        own.formation = media(f.vchamp,owner,key,f.vstage,"formation");
                }
            }
            if (own.layers[0].picture>=0 && FxKind(f.kind)==FxKind::Bolt)
                if (const auto* d=fx_def(f); d && (d->lob_speed || d->lob_ms))
                    for (auto& layer:own.layers) layer.motion=r3d::LayerMotion::Lob;
            if (own.layers[0].picture<0 && !look.sheet.empty())
                own = {picture(skill_picture(f.vchamp, look.sheet)), std::max<int>(1, look.frames), std::max<int>(1, look.fps), look.mode};
            fx.add(f, v, own, poly, &real);
        }
        if (!set_.dev_mode) {  // [U-685] (the developer view shows no windups, hits, cues, tethers or labels)
        windups(net, now_s, [&](const Windup& w) {  // [U-639] swings being cast: where they will land
            int old_picture=-1;
            bool painted=false;
            if (pack_art && w.caster && visible_caster(*w.caster) && w.caster->casting>=1 &&
                w.caster->casting<=5 && !(w.caster->anim_flags&1)) {
                const auto& unit=*w.caster;
                const auto layers=media(unit.champ,&unit,"pqwer"[unit.casting-1],int(unit.cast_stage&~net::kCastMulti)+1,"wind");
                if(layers[0].picture>=0){
                    const auto region=w.poly.n ? r3d::fx_decal(w.poly) : r3d::fx_decal(w.s);
                    const auto at=at_h(region.x,region.z,4);
                    fx.group(at);
                    fx.material(layers,region,at,w.dx,w.dy,std::max(32.f,float(unit.cast_radius)),
                                w.q*unit.cast_ms*.001f,true,true,.55f+.4f*w.q);
                    painted=true;
                }
            }
            if(!painted&&!w.picture.empty())old_picture=picture(w.picture);
            fx.windup(w.s, w.sweet.empty() ? nullptr : &w.sweet, col3(w.col), w.q, old_picture,
                      w.dx, w.dy, w.frames, w.poly.n ? &w.poly : nullptr, w.sweet_poly.n ? &w.sweet_poly : nullptr);
        });
        // Keep the burst in world space at contact. Following the moving head
        // for its whole lifetime glued bright flecks to the victim's skin.
        std::erase_if(auto_impacts_, [&](const auto& entry) { return now_s - entry.second.born > .36; });
        for (const LocalHit& lh : net.hits)  // [U-633] a unit is hit: a burst on its body at the hit height
            if (const auto it = u3d_.find(lh.h.dst); lh.h.amount > 0 && it != u3d_.end() && it->second.drawn == frame3d_) {
                const Rgba c = lh.h.pad & 2 ? Rgba{255, 190, 120, 255} : hex(element_colour(base_element(SubElement(lh.h.sub))));
                const Unit3D& b = it->second;
                const std::uint32_t seed = lh.h.dst * 2654435761u + std::uint32_t(lh.born * 1000);
                if (pack_art && now_s-lh.born < .36) {
                    const auto attacker=std::ranges::find_if(draw_,[&](const DrawUnit& du){return du.u.id==lh.h.src && visible_caster(du.u);});
                    const int ability=net::hit_ability(lh.h.pad);
                    const char slot=lh.h.is_auto ? 'a' : ability>=1 && ability<=4 ? "pqwer"[ability] : 0;
                    if (slot && attacker!=draw_.end() && !(attacker->u.anim_flags&1)) {
                        if (!lh.h.is_auto && ability>=1 && ability<=4 && std::size_t(attacker->u.champ)<champions().size()) {
                            const auto& cd=champions()[std::size_t(attacker->u.champ)];
                            const SkillDef* spells[]={&cd.p,&cd.q_own,&cd.w,&cd.e,&cd.r};
                            const auto& active=*spells[ability];
                            if (active.recall_marks && lh.stage == 2 && it->second.marker_id == lh.h.src &&
                                it->second.marked_slot == slot && lh.h.ms*.001 >= it->second.marked_from) {
                                it->second.marked_by = -1;
                                it->second.marked_from = lh.h.ms*.001;
                            } else if ((active.mark_haste || (active.mark && active.follow_hit.active()) ||
                                        (active.recall_marks && lh.stage != 2)) && active.mark_ms && lh.h.ms*.001>it->second.marked_from) {
                                auto& target=it->second;
                                target.marked_by=attacker->u.champ;
                                target.marker_id=attacker->u.id;
                                target.marked_from=lh.h.ms*.001;
                                target.marked_until=target.marked_from+active.mark_ms*.001;
                                target.marked_slot=slot;
                                target.damage_mark=active.mark && active.follow_hit.active();
                                target.marked_stage=target.damage_mark ? lh.stage : 0;
                            }
                        }
                        const auto layers=media(attacker->u.champ,&attacker->u,slot,lh.stage,"hit");
                        if (layers[0].picture>=0){
                            const float age=float(now_s-lh.born),radius=std::clamp(b.radius*1.65f,43.f,130.f);
                            const auto at=at_h(b.foot.x,b.foot.z,28);
                            fx.group(at);
                            fx.material(layers,r3d::fx_disc_decal(at.x,at.z,radius),at,at.x-attacker->x,at.z-attacker->y,
                                        radius,age,false,false,std::clamp(1.f-age/.36f,0.f,1.f));
                        }
                    }
                }
                if (lh.h.is_auto) {
                    const auto key = std::tuple{lh.h.src, lh.h.dst, lh.h.ms};
                    if (now_s - lh.born > .36 || auto_impacts_.contains(key)) continue;
                    const auto sd = std::find_if(draw_.begin(), draw_.end(), [&](const DrawUnit& d) { return d.u.id == lh.h.src; });
                    const ChampionDef* cd = sd != draw_.end() && !(sd->u.vis & (net::kVisShimmer | net::kVisObscured)) && sd->u.kind == std::uint8_t(UnitKind::Champion) && sd->u.champ >= 0 && std::size_t(sd->u.champ) < champions().size() ? &champions()[std::size_t(sd->u.champ)] : nullptr;
                    const auto from = u3d_.find(lh.h.src);
                    const bool seen = from != u3d_.end() && from->second.drawn == frame3d_ &&
                                      sd != draw_.end() && !(sd->u.vis & (net::kVisShimmer | net::kVisObscured));
                    r3d::Vec3 dir = seen ? b.foot - from->second.foot : r3d::Vec3{0, 0, 1};
                    dir.y = 0;
                    dir = std::hypot(dir.x, dir.z) > 1e-3f ? r3d::normalize(dir) : r3d::Vec3{0, 0, 1};
                    const auto look = cd ? auto_look_of(*cd) : auto_look_for(SubElement(lh.h.sub), true);
                    auto_impacts_.emplace(key, AutoImpact{lh.born, (b.foot + b.top) * .5f, dir, b.radius * .9f,
                                                          std::uint8_t(look), cd && cd->range != Range::Ranged});
                } else {
                    fx.hit((b.foot + b.top) * .5f, b.radius * 1.3f, col3(c), float(now_s - lh.born), seed);
                }
            }
        if (pack_art) for (const auto& unit : draw_) {
            auto pos=u3d_.find(unit.u.id);
            if (pos==u3d_.end()) continue;
            auto& target=pos->second;
            if (target.marked_by<0) continue;
            if (!unit.u.alive || motion_clock_.now>=target.marked_until || motion_clock_.now<target.marked_from ||
                (target.damage_mark && !((net::status_mask(unit.u) >> int(StatusKind::Mark)) & 1))) {
                target.marked_by=-1;
                continue;
            }
            if (target.drawn!=frame3d_ || (unit.u.vis & (net::kVisShimmer|net::kVisObscured))) continue;
            const auto caster=std::ranges::find_if(draw_,[&](const DrawUnit& du){return du.u.id==target.marker_id && visible_caster(du.u);});
            const auto layers=media(target.marked_by,caster==draw_.end()?nullptr:&caster->u,target.marked_slot,target.marked_stage,"mark");
            const auto at=target.foot;
            const auto radius=std::clamp(target.radius*1.13f,28.f,105.f);
            fx.group(at);
            fx.material(layers,r3d::fx_disc_decal(at.x,at.z,radius),at,1,0,radius,float(motion_clock_.now-target.marked_from),true);
        }
        for (const auto& [key, burst] : auto_impacts_) {
            const auto [src, dst, ms] = key;
            const auto seed = dst * 2654435761u + src * 2246822519u + std::uint32_t(ms);
            fx.auto_impact(burst.look, burst.at, burst.dir, burst.size, burst.melee, float(now_s - burst.born), seed);
        }
        fountain_fx3d(net, now_s);  // [U-710] the fountain spirits' auras and strikes, the sections' fountains
        for (const DrawUnit& du : draw_) {
            const auto it = u3d_.find(du.u.id);
            if (!du.u.alive || it == u3d_.end() || it->second.drawn != frame3d_) continue;
            Unit3D& b = it->second;
            const std::uint64_t st = net::status_mask(du.u);
            skill_cues3d(b, du.u, du, now_s, net.cur.now_ms);
            if ((st >> int(StatusKind::Shield)) & 1)  // a unit's shield
                fx.shield((b.foot + b.top) * 0.5f, std::max(b.radius * 1.5f, (b.top.y - b.foot.y) * 0.75f), r3d::fx_hex(0xc8e6ff));
            if ((st >> int(StatusKind::Bleed)) & 1) {  // [fin-bending] [U-614] drops of blood falling from the body, [final-look] bigger, with splashes where they land and a dark red sheen
                const float h = b.top.y - b.foot.y, gy = r3d_->terrain().height(b.foot.x, b.foot.z);
                fx.group(b.foot);
                for (int k = 0; k < 5; ++k) {
                    const float ph = float(std::fmod(now_s * 1.1 + k * 0.2, 1.0)), a = float(k) * 2.1f + float(k / 3), ex = std::cos(a) * b.radius * 0.55f, ez = std::sin(a) * b.radius * 0.55f;
                    const float y = b.foot.y + h * 0.7f * (1 - ph * ph) - h * 0.2f * ph;
                    const r3d::Vec3 at{b.foot.x + ex, std::max(gy + 2.f, y), b.foot.z + ez};
                    fx.sprite(r3d::fx_flame(at, at + r3d::Vec3{0, 9, 0}, 5.f, {175, 10, 22, 250}, r3d::FxBlend::Alpha));
                    if (ph > 0.85f) {  // it lands: a flat red splash that spreads
                        const float q = (ph - 0.85f) / 0.15f;
                        fx.sprite({.at = {at.x, gy + 1.5f, at.z}, .size = 4.f + 6.f * q, .col = {140, 8, 18, std::uint8_t(210 * (1 - q))}, .shape = r3d::FxShape::Disc, .flat = true});
                    }
                }
                fx.sprite({.at = (b.foot + b.top) * 0.5f, .size = h * 0.6f, .col = {170, 10, 25, std::uint8_t(26 + 18 * std::sin(float(now_s) * 6.f))}, .shape = r3d::FxShape::Glow});
            }
            if ((st >> int(StatusKind::Burn)) & 1) {  // [U-260] flames on a burning unit, rising from its feet up its body
                fx.group(b.foot);
                for (int k = 0; k < 7; ++k) {
                    const float ph = float(std::fmod(now_s * 1.6 + k * 0.143, 1.0)), a = float(k) * 2.4f;
                    const r3d::Vec3 at = b.foot + r3d::Vec3{std::cos(a) * b.radius * 0.6f, (b.top.y - b.foot.y) * 1.1f * ph, std::sin(a) * b.radius * 0.6f};
                    fx.sprite(r3d::fx_flame(at, at + r3d::Vec3{0, 14 * (1 - ph) + 4, 0}, (6 - 4 * ph) + 1, {255, std::uint8_t(200 - 150 * ph), 40, std::uint8_t(230 * (1 - ph))},
                                            r3d::FxBlend::Add));
                }
            }
        }
        // [fin-world] [U-679] a burning tree (leafless, still standing): flames up its trunk and branches, a glow round it (in view only)
        // [U-741] and its light on the ground, smoke rising over it
        for (const auto& chunk : cells3d_)
            for (const Static3D& st : chunk) {
                if (!st.fire) continue;
                const r3d::Vec3 foot{st.in.world.at(0, 3), st.in.world.at(1, 3), st.in.world.at(2, 3)};
                const float k = st.in.world.at(1, 1), h = 4.f * k;  // (the leafless trees stand about 4 m)
                float sx = 0, sy = 0;
                if (!cam3_.to_screen(foot + r3d::Vec3{0, h / 2, 0}, sx, sy) || sx < -200 || sy < -200 || sx > float(cam3_.w) + 200 || sy > float(cam3_.h) + 200) continue;
                const float seed = std::fmod(foot.x * 0.013f + foot.z * 0.007f, 1.f);
                fx.group(foot);
                fx.sprite({.at = foot + r3d::Vec3{0, h * 0.45f, 0}, .size = h * 0.55f, .col = {255, 130, 40, 60}, .shape = r3d::FxShape::Glow, .blend = r3d::FxBlend::Add});
                fx.sprite({.at = foot + r3d::Vec3{0, 1.5f, 0}, .size = h * 0.8f, .col = {255, 120, 30, 70}, .shape = r3d::FxShape::Glow, .blend = r3d::FxBlend::Add, .flat = true});
                for (int i = 0; i < 2; ++i) {  // [U-741] smoke: thin grey puffs rising from the crown and drifting off (a forest's smoke adds up:
                                               // thick ones stacked over the flames hid them)
                    const float ph = float(std::fmod(now_s * 0.35 + i / 2.0 + seed, 1.0)), drift = k * 1.6f * ph, a = seed * 6.2832f;
                    fx.sprite({.at = foot + r3d::Vec3{std::cos(a) * drift, h * (0.9f + 1.4f * ph), std::sin(a) * drift}, .size = k * (0.5f + 1.1f * ph),
                               .col = {112, 106, 100, std::uint8_t(80 * (1 - ph) * std::min(1.f, ph * 5))}, .shape = r3d::FxShape::Puff});
                }
                for (int i = 0; i < 6; ++i) {  // (a forest burns together: the flames of many trees add up, so each one is modest)
                    const float ph = float(std::fmod(now_s * 1.1 + i * 0.167 + seed, 1.0)), a = float(i) * 2.4f + seed * 6.f;
                    const float up = h * (0.1f + 0.85f * float(i % 3) / 2.f) * (0.6f + 0.4f * ph), out = k * (0.25f + 0.5f * float(i % 3) / 2.f);
                    const r3d::Vec3 at = foot + r3d::Vec3{std::cos(a) * out, up, std::sin(a) * out};
                    fx.sprite(r3d::fx_flame(at, at + r3d::Vec3{0, k * (0.7f * (1 - ph) + 0.25f), 0}, k * (0.2f - 0.13f * ph) + 1,
                                            {255, std::uint8_t(190 - 130 * ph), 40, std::uint8_t(150 * (1 - ph))}, r3d::FxBlend::Add));
                }
            }
        // [U-741] a tree catching fire (an Embers cloud on its cell): a warm glow, small flames and embers in its crown, the first smoke
        for (const net::NetCloud& c : net.cur.clouds) {
            if (c.kind != std::uint8_t(CloudKind::Embers)) continue;
            const int cx = c.x / kCellUnits, cy = c.y / kCellUnits;
            const float k = (0.5f + float((cx * 31 + cy * 17) % 5) * 0.04f) * terrain_scale() * kUnitsPerMetre;  // (the tree's size: cell3d)
            const r3d::Vec3 foot{float(c.x), r3d_->terrain().height(float(c.x), float(c.y)), float(c.y)}, crown = foot + r3d::Vec3{0, 3.4f * k, 0};
            float sx = 0, sy = 0;
            if (!cam3_.to_screen(crown, sx, sy) || sx < -200 || sy < -200 || sx > float(cam3_.w) + 200 || sy > float(cam3_.h) + 200) continue;
            const float seed = std::fmod(foot.x * 0.013f + foot.z * 0.007f, 1.f);
            fx.group(foot);
            fx.sprite({.at = crown, .size = k * 1.8f, .col = {255, 110, 30, 70}, .shape = r3d::FxShape::Glow, .blend = r3d::FxBlend::Add});
            for (int i = 0; i < 4; ++i) {  // small flames licking the leaves
                const float ph = float(std::fmod(now_s * 1.4 + i * 0.25 + seed, 1.0)), a = float(i) * 1.57f + seed * 6.f;
                const r3d::Vec3 at = crown + r3d::Vec3{std::cos(a) * k * 0.7f, -k * 0.6f + k * 0.5f * ph, std::sin(a) * k * 0.7f};
                fx.sprite(r3d::fx_flame(at, at + r3d::Vec3{0, k * (0.5f * (1 - ph) + 0.2f), 0}, k * (0.14f - 0.08f * ph) + 1,
                                        {255, std::uint8_t(170 - 110 * ph), 30, std::uint8_t(190 * (1 - ph))}, r3d::FxBlend::Add));
            }
            for (int i = 0; i < 6; ++i) {  // embers rising out of the crown
                const float ph = float(std::fmod(now_s * 0.8 + i / 6.0 + seed, 1.0)), a = float(i) * 2.4f + seed * 6.f;
                fx.sprite({.at = crown + r3d::Vec3{std::cos(a) * k * (0.5f + 0.4f * ph), k * 1.6f * ph, std::sin(a) * k * (0.5f + 0.4f * ph)}, .size = 2.5f,
                           .col = {255, std::uint8_t(200 - 120 * ph), 60, std::uint8_t(255 * (1 - ph))}, .shape = r3d::FxShape::Spark, .blend = r3d::FxBlend::Add});
            }
            {  // the first, pale smoke, drifting off
                const float ph = float(std::fmod(now_s * 0.5 + seed, 1.0)), drift = k * 1.2f * ph, a = seed * 6.2832f;
                fx.sprite({.at = crown + r3d::Vec3{std::cos(a) * drift, k * (0.8f + 1.4f * ph), std::sin(a) * drift}, .size = k * (0.5f + 0.8f * ph),
                           .col = {150, 146, 140, std::uint8_t(70 * (1 - ph) * std::min(1.f, ph * 5))}, .shape = r3d::FxShape::Puff});
            }
        }
        for (const net::NetTether& t : net.cur.tethers) {  // [U-456][U-524] tethers (chain links) and grapples (a line of water, ice, a cable)
            const SubElement gs = SubElement(t.sub);
            const Rgba c = t.radius != 0 ? (t.team == net.my_team ? Rgba{120, 190, 255, 255} : Rgba{255, 90, 70, 255})
                         : gs == SubElement::Ice ? Rgba{190, 240, 255, 255} : gs == SubElement::Metal ? Rgba{180, 186, 200, 255} : hex(element_colour(base_element(gs)));
            fx.chain(at_h(float(t.sx), float(t.sy), 40), at_h(float(t.dx), float(t.dy), t.radius != 0 ? 40.f : 30.f), col3(c), t.radius != 0);
        }
        if (set_.mix_labels > 0) {  // [U-640] skills that met: their label rises over the spot. [U-723] Small and short (Options: the whole
                                    // line, only its name, none), the same words nearby merged (×n), two at most; placed off the fight (draw_popups)
            struct Shown { std::string text; std::uint32_t col; float x, y; double born; int n; };
            std::vector<Shown> shown;
            const bool small = set_.mix_labels == 1;
            const double life = small ? 1.0 : 1.4;
            for (const LocalMix& lm : net.mixes) {
                std::string label;
                std::uint32_t c = 0;
                if (now_s - lm.born > life || !mix_label(lm.m, label, c)) continue;
                if (small) label = label.substr(0, label.find(" — "));
                const auto same = std::ranges::find_if(shown, [&](const Shown& o) {
                    return o.text == label && std::abs(o.x - float(lm.m.x)) < 500 && std::abs(o.y - float(lm.m.y)) < 500;
                });
                if (same != shown.end()) ++same->n, same->born = std::max(same->born, lm.born);
                else shown.push_back({label, c, float(lm.m.x), float(lm.m.y), lm.born, 1});
            }
            std::ranges::sort(shown, [](const Shown& a, const Shown& b) { return a.born > b.born; });
            if (shown.size() > 2) shown.resize(2);
            for (const Shown& l : shown) {
                const float t = float(now_s - l.born), a = std::clamp(float(life - t) / 0.35f, 0.f, 1.f);
                mix_shown_.push_back({l.n > 1 ? std::format("{} ×{}", l.text, l.n) : l.text, l.col, at_h(l.x, l.y, 30), a, small ? 1.f : 1.1f, t});
            }
        }
        }
    }
    if (set_.dev_mode) return;  // [U-685] no marked ground, wall dust, storms or comet in the developer view
    if (dir_.clouds)
        for (const net::NetCloud& c : net.cur.clouds)  // [U-603] marked ground
            if (c.kind == std::uint8_t(CloudKind::Marked))
                fx.marked(float(c.x), float(c.y), float(c.radius), SubElement(std::min<int>(c.pad & 0x7f, int(SubElement::Physical))), (c.pad & 0x80) != 0);
    if (SDL_getenv("EM_FX_SHOWCASE"))  // (the showcase: marked ground of four elements below the sheet)
        for (int a = 0; a < 4; ++a)
            fx.marked(view_.cx + (float(a) - 1.5f) * 320, view_.cy - 500, 110, a == 0 ? SubElement::Earth : a == 1 ? SubElement::Water : a == 2 ? SubElement::Fire : SubElement::Air);
    draw_wall_damage(net);  // [U-288][U-341] walls breaking
    if (const MapDef& m = cur_map(); !m.storms.empty())  // [U-562] the stormy places: a dark shadow and slanting rain
        for (std::size_t i = 0; i < m.storms.size() * 2; ++i) {
            const CellPt c = i % 2 == 0 ? m.storms[i / 2] : mirror(m.storms[i / 2]);
            fx.storm(float(c.first * kCellUnits + kCellUnits / 2), float(c.second * kCellUnits + kCellUnits / 2), float(m.storm_radius * kCellUnits));
        }
    if (comet_q_ > 0 && cam3_.ortho) fx.comet(comet_q_);  // [U-565] (the turning cameras: in the sky, sky.frag)
}

}  // namespace em
