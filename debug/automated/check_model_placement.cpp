// Standalone CPU checks. Build from the project root using
// c++ -std=c++23 -Isrc debug/automated/check_model_placement.cpp src/render3d/{camera,terrain,math3d}.cpp -o build/check_model_placement
#include <cmath>
#include <cstdio>
#include "render3d/camera.hpp"
#include "render3d/sample_order.hpp"
#include <limits>
#include "render3d/terrain.hpp"
#ifndef EM_CHECK_GEOMETRY_ONLY
#include "apps/model_preview.hpp"
#include "render3d/lod_pose.hpp"
#include "client/unit_scale.hpp"
#endif

namespace {
using namespace em;
using namespace em::r3d;
int failures = 0;
void check(bool condition, const char* message) {
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "%s\n", message);
    }
}
constexpr bool close_to(float x, float y) { return x >= y - .001f && x <= y + .001f; }

void picking() {
    const Vec3 a{}, b{0, 5, 0};
    const Ray vertical{{0, 10, 0}, {0, -1, 0}};
    check(close_to(ray_capsule(vertical, a, b, 1), 4), "overhead view must enter through head");
    check(close_to(ray_capsule(vertical, b, a, 1), 4), "reversed endpoints change selection");
    check(close_to(ray_capsule(vertical, a, a, 1), 9), "short body must use sphere entry");
    check(close_to(ray_capsule({{0, 2, 0}, {0, 1, 0}}, a, b, 1), 0), "camera inside body");
    check(ray_capsule({{2, 10, 0}, {0, -1, 0}}, a, b, 1) < 0, "parallel miss");
    check(ray_capsule({{0, 10, 0}, {0, 1, 0}}, a, b, 1) < 0, "body behind camera");
    check(close_to(ray_capsule({{1, 2, 8000}, {0, 0, -1}}, a, b, 1), 8000), "orthographic tangent");
    check(ray_capsule({{1.01f, 2, 8000}, {0, 0, -1}}, a, b, 1) < 0, "orthographic near miss");
    const Ray angled{{0, 12, 4}, {0, -.8f, -.6f}};
    check(ray_capsule(angled, a, b, 1.1f) > 0, "angled head cap hit");
    const Ray side{{0, 2, 10}, {0, 0, -1}};
    const float narrow = ray_capsule(side, a, b, 1);
    const Vec3 shift{0, 0, -1};
    const float wide = ray_capsule(side, a + shift, b + shift, 3);
    check(close_to(narrow, 9) && close_to(wide, 8) && wide < narrow, "front surface wins over closer axis");
}

void terrain() {
    Grid grid;
    grid.at(11, 11).set_elevation(4);
    Terrain ground;
    ground.build(grid);
    std::vector<TerrainVertex> vertices;
    ground.chunk_vertices(0, vertices);
    constexpr int stride = kChunkCells + 1, corner = stride * 10 + 10;
    const auto y = [&](int offset) { return vertices[corner + offset].pos[1]; };
    // GPU triangles (a,c,b) and (b,c,d). Only d is elevated. Bilinear
    // interpolation would give 1.5, 6, 13.5 instead of 0, 0, 12.
    check(y(0) == 0 && y(1) == 0 && y(stride) == 0 && y(stride + 1) == 24, "terrain fixture corners");
    const auto height = [&](float u, float v) { return ground.height((10 + u) * kCellUnits, (10 + v) * kCellUnits); };
    check(height(.25f,.25f) == 0, "first triangle lifted by opposite corner");
    check(height(.5f,.5f) == 0, "b-c seam height");
    check(height(.75f,.75f) == 12, "second triangle does not follow rendered slope");
    check(height(1,1) == 24 && height(0,0) == 0, "grid corners");
    grid.at(11,11).set_elevation(0);
    grid.at(9,9).set_elevation(4);
    ground.update(grid);
    check(height(.25f,.25f) == 12 && height(.75f,.75f) == 0, "changed terrain opposite slope");
}

#ifndef EM_CHECK_GEOMETRY_ONLY
static_assert([] {
    net::NetUnit u{};
    u.model_pct = 200;
    u.alive = 1;
    const float extent = 1.477f;
    const auto width = [&] { return visible_size(u) * minion_fit(108, extent) * kUnitsPerMetre * extent; };
    if (!close_to(width(),108)) return false;
    u.status = 1u << int(StatusKind::Polymorph);
    if (!close_to(width(),64.8f)) return false;
    u.alive = 0;
    if (!close_to(width(),64.8f)) return false;
    u.status = 1u << int(StatusKind::Hex);
    u.model_pct = 250;
    return close_to(width(),81) && minion_fit(0,1)==1 && minion_fit(80,0)==1 &&
           minion_fit(108,.001f)==2 && minion_fit(1,100)==.5f;
}());

void motion() {
    ModelData detail, far;
    detail.clips.resize(2);
    far.clips.resize(2);
    detail.clips[0].prop_joint = 3;
    detail.clips[0].hide_at = .25f;
    detail.clips[0].return_at = .75f;
    constexpr int indices[] = {1, 0};
    AnimState pose;
    pose.clip = 0;
    check(!remap_lod_pose(detail, far, indices, pose, 0) && pose.clip == 0, "missing far release window");
    pose.clip = 1;
    pose.from = 0;
    pose.fade = .1f;
    check(!remap_lod_pose(detail, far, indices, pose, .05) && pose.clip == 1 && pose.from == 0,
          "incompatible fade source");
    check(remap_lod_pose(detail, far, indices, pose, .11) && pose.clip == 0 && pose.from == -1,
          "LOD should resume after the fade");
    far.clips[1] = detail.clips[0];
    check(remap_lod_pose(detail, far, indices, pose, .3) && pose.clip == 1, "matching prop window");
}

void maker() {
    ModelData detail, far;
    detail.lo = {-.25f, 0, -.25f};
    detail.hi = {.25f, 1.9f, .25f};
    detail.rig_fit = {1.5f,.4f,1.3f,1.2f};
    detail.floor_offset = -.125f;
    far.lo = {-1, 0, -.5f};
    far.hi = {.5f, 2.2f, .5f};
    far.floor_offset = .5f;
    const auto both = model_preview(detail, &far, 700, 125, 300);
    const auto one = model_preview(detail, nullptr, 700, 125, 300);
    // 107 * 125 / 100 = 133, then 133 * 300 / 100 = 399, not 401.
    check(close_to(both.units_per_m, 3.99f * 1.5f * kUnitsPerMetre), "maker rounding differs from match");
    check(both.units_per_m == one.units_per_m && both.ground == one.ground &&
          close_to(both.ground, -.125f * both.units_per_m), "far model overrides scale or floor");
    check(close_to(both.center_y, (.5f * 2.2f - .125f) * both.units_per_m), "maker preview vertical center");
    check(both.height >= 2.2f * both.units_per_m && both.diameter >= 2 * both.units_per_m,
          "maker fit excludes far vertices");
    check(close_to(model_preview(detail, nullptr, -5000, 20, 20).units_per_m, .1f * 1.5f * kUnitsPerMetre),
          "maker lower bound");
}
#endif
}  // namespace

int main() {
    Channel keys;
    keys.times = {0, 1, 0, 2};
    keys.values = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    check(order_samples(keys, 3) && keys.times == std::vector<float>{0, 1, 2} &&
          keys.values == std::vector<float>{7, 8, 9, 4, 5, 6, 10, 11, 12}, "sort whole keys, last sample wins ties");
    const auto* original = keys.values.data();
    check(order_samples(keys, 3) && keys.values.data() == original, "preserve sorted stream");
    keys.values[4] = std::numeric_limits<float>::quiet_NaN();
    check(!order_samples(keys, 3), "omit invalid transforms");
    Channel rotation;
    rotation.times = {1, 1};
    rotation.values = {0, 0, 0, 1, 0, 1, 0, 0};
    check(order_samples(rotation, 4) && rotation.times.size() == 1 && rotation.values == std::vector<float>{0, 1, 0, 0},
          "duplicate quaternion timestamps");
    Vertex vertex{};
    vertex.joints[3] = 293;
    check(vertex.joints[3] == 293, "joint above 255");
    picking();
    terrain();
#ifndef EM_CHECK_GEOMETRY_ONLY
    MinionScale fit;
    std::istringstream config("68 60 108 108\n71.412 71 123 164 # ok\n96.007 78 125 169\n3 4 5\n9 8 7 6 5\n");
    check(fit.read("minion_footprints", config) && fit.read("minion_heights_fire", config) &&
          fit.read("minion_heights_earth", config), "minion dimensions");
    fit.read("minion_heights_fire", config);
    fit.read("minion_heights_earth", config);
    check(close_to(fit.scale(int(Team::FireNation), 0, 1, 1.3f) * 1.3f * 2 * kUnitsPerMetre, 71.412f) &&
          close_to(fit.scale(int(Team::EarthNation), 0, 1, 1.3f) * 1.3f * 2 * kUnitsPerMetre, 96.007f),
          "distinct heights, ignore incomplete and overlong rows");
    check(close_to(fit.scale(int(Team::Neutral), 0, 1, 1) * 2 * kUnitsPerMetre, 68.f) &&
          fit.scale(int(Team::EarthNation), 4, 1, 1) == 1.f, "ordinary footprint and unknown roles");
    motion();
    maker();
#endif
    return failures ? 1 : 0;
}
