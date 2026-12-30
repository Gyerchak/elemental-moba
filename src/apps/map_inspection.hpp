#pragma once
// [U-775] The map maker's read-only scene. All inputs come from the draft. Never select a global map,
// change match rules or use the game's live renderer (the maker can run inside the client).
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "game/match/map_file.hpp"
#include "game/packs.hpp"
#include "map/places.hpp"
#include "render3d/renderer.hpp"

namespace em::makers {

class MapInspection {
public:
    static constexpr float quarter = std::numbers::pi_v<float> / 2;
    float x = 256, z = 256, yaw = -quarter, pitch = .87f, distance = 2200;
    bool scenery = true, picture = true, picture_missing = false;
    int light = 0, pending = 0;
    bool styling = false;
    r3d::Renderer::Landscape appearance{100, 100, 100, 100}, initial = appearance;
    std::string feedback;
    double confirm_until = 0;
    [[nodiscard]] std::string settings_text() const {
        std::string text;
        for (std::size_t i = 0; i < appearance.size(); ++i)
            text += std::format("{} = {}\n", r3d::Renderer::landscape_keys[i], appearance[i]);
        return text;
    }
    std::string pack;
    // The mini-map follows the editor's orientation. The renderer and the map picture use file coordinates.
    static std::pair<float, float> turn(float x, float z, int steps) {
        for (int i = 0; i < (steps + 4) % 4; ++i) {
            const float old = x;
            x = kGridSize - z, z = old;
        }
        return {x, z};
    }
    void focus(float cx, float cz) {
        x = std::clamp(cx, .5f, kGridSize - .5f);
        z = std::clamp(cz, .5f, kGridSize - .5f);
    }
    void zoom(float ticks) { distance = std::clamp(distance * std::pow(.84f, ticks), 440.f, 5100.f); }
    [[nodiscard]] static bool folder(std::string_view s) {
        return !s.empty() && s != "." && s != ".." && s.find_first_of("/\\:") == std::string_view::npos;
    }
    explicit MapInspection(const MapDoc& d) : pack(d.pack.empty() ? "map_" + map_id_of(d.name) : d.pack),
                                             picture_pct_(d.ground_picture), variants_(d.rules.variants) {
        for (int j = 0; j < kGridSize; ++j)
            for (int i = 0; i < kGridSize; ++i) grid_.at(i, j) = Cell(d.cells[index(i, j)]);
        // The same stamps as prepare_match_grid, on this copy only. Map rules supply the sizes.
        places(d.swamps, d.rules.swamps, d.rules.swamp_size, PlaceKind::Swamp);
        places(d.volcanoes, d.rules.volcanoes, d.rules.volcano_size, PlaceKind::Volcano);
        auto scale = [&](RuleKey k) {
            const auto v = d.rules.values[k];
            return float(v == kRuleUnset ? kRules[std::size_t(k)].def : v) / 10000;
        };
        trees_ = scale(RuleKey::SizeChampion);
        buildings_ = scale(RuleKey::SizeStructure);
        auto landmark = [&](CellPt p, const char* name, bool earth) {
            if (!Grid::in_bounds(p.first, p.second)) return;
            sites_.push_back({p, std::string(name) + (earth ? "_earth" : "_fire")});
        };
        for (const auto& [p, model] : d.decor) {  // [U-775] Neutral buildings share a model on both sides.
            sites_.emplace_back(p, model);
            sites_.emplace_back(mirror(p), model);
        }
        landmark(d.nexus, "nexus", false);
        landmark(d.away.core(d.nexus), "nexus", true);
        for (auto p : d.nexus_turrets) landmark(p, "turret", false);
        d.away.each_turret(d.nexus_turrets, [&](CellPt p) { landmark(p, "turret", true); });
        for (std::size_t i = 0; i < d.lane_structs.size(); ++i) {
            for (bool earth : {false, true}) {
                const auto lane = earth ? d.away.lane(d.lane_structs, i) : d.lane_structs[i];
                for (auto p : {lane.t1, lane.t2, lane.t3}) landmark(p, "turret", earth);
                landmark(lane.inhib, "inhibitor", earth);
            }
        }
    }

    [[nodiscard]] const auto& landmarks() const { return sites_; }
    void select_pack(std::string name) {
        pack = std::move(name);
        reload_ = true;  // the old scene's texture is still queued in SDL this frame
    }
    [[nodiscard]] std::string material() const {
        const auto layer = r3d::ground_layer(grid_.at(int(x), int(z)), places_[index(int(x), int(z))]);
        return layer < sources_.size() && renderer_ && renderer_->ground_mean(layer).a ? sources_[layer] : "";
    }
    [[nodiscard]] int elevation() const { return grid_.at(int(x), int(z)).elevation(); }

    SDL_Texture* render(SDL_Renderer* r, float w, float h, double now) {
        if (reload_) {
            renderer_.reset();
            models_.clear();
            reload_ = false;
        }
        if (!renderer_) {
            renderer_ = std::make_unique<r3d::Renderer>();
            if (!renderer_->init(r)) return nullptr;
            renderer_->set_landscape(file("textures/landscape", ".txt"));
            appearance = initial = renderer_->landscape_values();
            confirm_until = 0;
            feedback.clear();
            sources_.clear();
            if (!renderer_->set_ground([&](std::string_view layer) {
                std::string path = file("textures/" + std::string(layer), ".png");
                sources_.push_back(path);
                return path;
            })) return nullptr;
            renderer_->set_places(places_);
            renderer_->set_terrain(grid_);
            picture_set_ = !picture;
        }
        if (picture_set_ != picture) {
            picture_set_ = picture;
            const int pct = picture ? picture_pct_ : 0;
            const std::string path = pct > 0 ? file("textures/map_picture", ".png") : "";
            picture_missing = !renderer_->set_map_picture(path, pct) || (pct > 0 && path.empty());
        }
        renderer_->set_landscape_values(appearance);
        pending = renderer_->pump(3);
        r3d::CamInput camera;
        camera.focus = {x * kCellUnits, renderer_->terrain().height(x * kCellUnits, z * kCellUnits), z * kCellUnits};
        camera.zoom = 1500.f / distance;
        camera.yaw = yaw, camera.turn_pitch = pitch;
        const float k = std::min({1.f, 1920.f / w, 1080.f / h});
        const auto cam = r3d::make_camera(r3d::CamMode::Turning, camera, std::max(1.f, std::round(w * k)), std::max(1.f, std::round(h * k)));
        const SkyState sky = WorldClock::at_ms(light == 0 ? 90000 : light == 1 ? 117500 : 30000);
        // The renderer can drop multisampling after an allocation failure. Give the
        // smaller targets one try before the editor returns to the 2D canvas.
        for (int attempt = 0; attempt < 2; ++attempt) {
            const int samples = renderer_->samples();
            renderer_->begin(cam, r3d::sky_light(sky), now);
            if (scenery) objects();
            if (SDL_Texture* image = renderer_->end(); image && renderer_->stats().chunks > 0) return image;
            if (renderer_->samples() >= samples) break;
        }
        return nullptr;
    }

private:
    Grid grid_;
    static constexpr std::size_t index(int x, int z) { return std::size_t(z) * kGridSize + x; }
    std::vector<std::uint8_t> places_ = std::vector<std::uint8_t>(kGridSize * kGridSize);
    int picture_pct_;
    bool picture_set_ = false, reload_ = false;
    float trees_, buildings_;
    std::vector<std::pair<std::string, std::string>> variants_;
    std::vector<std::pair<CellPt, std::string>> sites_;
    std::vector<std::string> sources_;
    std::map<std::string, int, std::less<>> models_;
    std::unique_ptr<r3d::Renderer> renderer_;

    void places(const std::vector<CellPt>& sites, int count, int radius, PlaceKind kind) {
        for (auto at : sites) {
            if (count-- <= 0) break;
            if (!Grid::in_bounds(at.first, at.second)) continue;
            for (bool mir : {false, true}) {
                MapPlace p{at, radius, mir, kind};
                stamp_place(grid_, p);
                const auto [cx, cz] = mir ? mirror(at) : at;
                const int r = radius + 3;
                for (int j = std::max(cz - r, 0); j <= std::min(cz + r, kGridSize - 1); ++j)
                    for (int i = std::max(cx - r, 0); i <= std::min(cx + r, kGridSize - 1); ++i)
                        if (place_depth(p, i, j) < 1) places_[index(i, j)] = kind == PlaceKind::Swamp ? r3d::kPlaceSwamp : r3d::kPlaceVolcano;
            }
        }
    }

    // Only the chosen pack and default. Resolve draft variants without consulting cur_map() or its cache.
    std::string file(const std::string& id, const char* ext) const {
        auto find = [&](const std::string& stem) {
            for (const std::string& dir : {pack, std::string("default")}) {
                if (!folder(dir)) continue;
                auto path = std::filesystem::path("resourcepacks") / dir / (stem + ext);
                std::error_code ec;
                if (std::filesystem::is_regular_file(path, ec)) return path.generic_string();
            }
            return std::string{};
        };
        for (const auto& key : {id, id.substr(id.rfind('/') + 1)}) {
            for (const auto& [name, order] : variants_) {
                if (name != key) continue;
                for (const auto& v : split_pack_list(order))
                    if (folder(v))
                        if (auto path = find(v == "base" ? id : id + "_" + v); !path.empty()) return path;
                return find(id);
            }
        }
        return find(id);
    }
    int model(std::string_view name) {
        if (auto it = models_.find(name); it != models_.end()) return it->second;
        const int id = renderer_->load_model_async(file("models3d/" + std::string(name), ".glb"), 1024);
        if (id >= 0) ++pending;
        models_.emplace(name, id);
        return id;
    }
    void put(int id, int i, int j, float yaw, float size, bool block = false) {
        const auto* md = renderer_->model(id);
        if (!md || md->skinned()) return;
        const float wx = (i + .5f) * kCellUnits, wz = (j + .5f) * kCellUnits;
        const auto span = md->hi - md->lo;
        const r3d::Vec3 scale = block ? r3d::Vec3{kCellUnits / std::max(span.x, .01f), size / std::max(span.y, .01f), kCellUnits / std::max(span.z, .01f)}
                                      : r3d::Vec3{size, size, size};
        r3d::Instance in;
        in.world = r3d::trs({wx, renderer_->terrain().height(wx, wz), wz}, r3d::axis_angle({0, 1, 0}, yaw), scale);
        renderer_->draw(id, in);
    }
    // A representative local sample. Visit cells from the centre out, so even a solid forest is bounded.
    void objects() {
        for (const auto& [p, name] : sites_)
            if (std::abs(p.first - x) <= 150 && std::abs(p.second - z) <= 150)
                put(model(name), p.first, p.second, quarter * .5f, kUnitsPerMetre * buildings_);
        constexpr const char* tree[] = {"tree", "tree_1", "tree_2"};
        const int radius = std::clamp(int(distance / kCellUnits), 28, 94);
        int budget = 1800;
        auto cell = [&](int i, int j) {
            if (!Grid::in_bounds(i, j) || budget <= 0) return;
            const Cell c = grid_.at(i, j);
            if (c.tree() == Tree::None && c.wall() == Wall::None && c.bush() != Bush::Alive) return;
            const auto h = unsigned(i) * 73'856'093u ^ unsigned(j) * 19'349'663u;
            const float angle = float(h % 360) * quarter / 90;
            if (c.tree() == Tree::Alive && (i * 7 + j * 13) % 3 == 0) {
                const float k = .5f + ((i * 31 + j * 17) % 5) * .04f;
                put(model(tree[h / 5 % 3]), i, j, angle, k * trees_ * kUnitsPerMetre);
            } else if (c.tree() == Tree::Burned) put(model("tree_burned"), i, j, angle, .6f * trees_ * kUnitsPerMetre);
            else if (c.bush() == Bush::Alive) put(model("bush"), i, j, angle, trees_ * kUnitsPerMetre);
            else if (c.wall() == Wall::Ice && c.surface() == Surface::Glacier && c.walk() == Walk::Blocked)
                put(model("iceberg_0"), i, j, angle, (90 + h % 60) * (1 + trees_) * .5f);
            else if (c.wall() == Wall::Stone && c.surface() == Surface::Stone && c.walk() == Walk::Blocked && c.elevation() >= 1)
                put(model("rock_0"), i, j, angle, (46 + h % 30) * (1 + trees_) * .5f);
            else if (c.wall() != Wall::None) {
                const bool ice = c.wall() == Wall::Ice, metal = c.wall() == Wall::Metal;
                put(model(ice ? "wall_ice" : metal ? "wall_metal" : "wall_stone"), i, j, 0, (ice ? 50 : metal ? 70 : 60) * trees_, true);
            } else return;
            --budget;
        };
        cell(int(x), int(z));
        for (int r = 1; r <= radius && budget > 0; ++r)
            for (int i = -r; i < r; ++i) {
                cell(int(x) + i, int(z) - r);
                cell(int(x) - i, int(z) + r);
                cell(int(x) - r, int(z) - i);
                cell(int(x) + r, int(z) + i);
            }
    }
};

}  // namespace em::makers
