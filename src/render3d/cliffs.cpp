#include "render3d/cliffs.hpp"
#include "render3d/terrain.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace em::r3d {
namespace {
struct Edge {
    float x, z, nx, nz, base, height, shade, wear;
};
// Crossings are computed in global coordinates. Two neighbouring patches
// (even across a chunk boundary) produce bit-identical shared vertices.
Edge crossing(const Grid& g, int ax, int az, int bx, int bz, float wear) {
    if (!cliff_cell(g.at(ax, az))) {
        std::swap(ax, bx);
        std::swap(az, bz);
    }
    const int dx = bx - ax, dz = bz - az;
    const auto solid = [&](int x, int z) { return Grid::in_bounds(x, z) && cliff_cell(g.at(x, z)) ? 1.f : 0.f; };
    // Sample on both sides of the crossing. A binomial filter rounds out
    // single grid steps without rounding off a narrow passage in the sim.
    constexpr int forward[] = {1, 5, 10, 10, 5, 1}, lateral[] = {1, 4, 6, 4, 1};
    float fill = 0, slope_x = 0, slope_y = 0;
    for (int i = -2; i <= 3; ++i)
        for (int j = -2; j <= 2; ++j) {
            const float weight = float(forward[i + 2] * lateral[j + 2]) * solid(ax + dx*i - dz*j, az + dz*i + dx*j);
            fill += weight;
            slope_x += (.5f - float(i)) * weight;
            slope_y -= float(j) * weight;
        }
    const float slope = std::clamp(slope_y / std::max(32.f, slope_x), -2.f, 2.f);
    const float inv = 1.f / std::sqrt(1.f + slope * slope);
    // Narrow the smoothing at the collision boundary on detailed maps.
    const float bound = .4f - .29f * wear;
    const float inset = std::clamp((fill - 256.f) * .005f, -bound, bound);
    const float x = (.5f * float(ax + bx + 1) + inset * float(dx)) * kCellUnits;
    const float z = (.5f * float(az + bz + 1) + inset * float(dz)) * kCellUnits;
    const float low = kLevelUnits * float(g.at(bx, bz).effective_elevation());
    const float high = kLevelUnits * float(g.at(ax, az).effective_elevation());
    // Weathering is evaluated from the crossing, never from a chunk-local
    // random seed. Adjacent faces consequently meet at the same cap height.
    const float rib = .55f * std::sin(x*.018f + z*.009f) + .45f * std::cos(z*.026f - x*.011f);
    const float rise = 62.f + 7.f * std::sin(x * .013f + z * .007f) + 4.f * std::cos(z * .034f - x * .014f)
                      + wear*(14.f + rib * 16.f);
    return {x, z, (float(dx) - slope * float(dz)) * inv, (float(dz) + slope * float(dx)) * inv,
            std::min(low, high) - 7.f, std::max(low, high) + rise, .93f + .07f * std::cos(x * .029f + z * .021f), wear*(.5f+.5f*rib)};
}

// Project a continuous battered face, shadow course and bevel onto the contour.
// The foot meets the collision edge. The cap recedes into the high ground.
struct Course { float inset, fraction; int rgb; };
constexpr Course courses[] = {
    {-3, 0, 0x22212e}, {-2, .37f, 0x444152}, {3, .71f, 0x585366},
    {4, .75f, 0x332e42}, {1, .80f, 0x655766}, {5, .96f, 0x887377},
    {9, 1, 0xab9081}, {22, .97f, 0x63586b}, {28, .85f, 0x40394c}, {32, .20f, 0x282534}
};
void section(ModelData& dst, const Edge& a, const Edge& b) {
    const auto start = std::uint32_t(dst.vertices.size());
    const auto point = [](const Edge& e, Course c) {
        // Preserve the very foot of the wall. Only high faces recess.
        const float setback = c.inset + e.wear * c.fraction * c.fraction * 7.f;
        return Vec3{e.x - e.nx * setback, std::lerp(e.base, e.height, c.fraction), e.z - e.nz * setback};
    };
    for (std::size_t i = 0; i < std::size(courses); ++i) {
        for (const Edge& e : {a, b}) {
            const auto c = courses[i];
            const Vec3 p = point(e, c);
            const auto d = point(e, courses[std::min(i + 1, std::size(courses) - 1)]) - point(e, courses[i ? i - 1 : i]);
            const auto n = normalize(Vec3{e.nx * d.y, -d.x * e.nx - d.z * e.nz, e.nz * d.y});
            Vertex v{};
            v.pos[0] = p.x, v.pos[1] = p.y, v.pos[2] = p.z;
            v.nrm[0] = std::int8_t(n.x * 127), v.nrm[1] = std::int8_t(n.y * 127), v.nrm[2] = std::int8_t(n.z * 127);
            constexpr float patina[] = {.52f, .83f, .91f};
            for (int j = 0; j < 3; ++j) {
                const float pigment = float(c.rgb >> (16 - 8 * j) & 255) * e.shade;
                v.col[j] = std::uint8_t(std::lerp(pigment, pigment * patina[j], e.wear * c.fraction));
            }
            v.col[3] = 255;
            dst.vertices.push_back(v);
            dst.lo = {std::min(dst.lo.x, p.x), std::min(dst.lo.y, p.y), std::min(dst.lo.z, p.z)};
            dst.hi = {std::max(dst.hi.x, p.x), std::max(dst.hi.y, p.y), std::max(dst.hi.z, p.z)};
        }
        if (i) {
            const auto j = start + std::uint32_t((i - 1) * 2);
            dst.indices.insert(dst.indices.end(), {j, j + 1, j + 2, j + 2, j + 1, j + 3});
        }
    }
}
}  // namespace

std::unique_ptr<ModelData> cliff_mesh(const Grid& g, int chunk, float wear) {
    wear = std::clamp(wear, 0.f, 1.f);
    const int x0 = chunk % kChunks * kChunkCells, z0 = chunk / kChunks * kChunkCells;
    std::unique_ptr<ModelData> out;
    for (int z = z0; z < std::min(kGridSize - 1, z0 + kChunkCells); ++z)
        for (int x = x0; x < std::min(kGridSize - 1, x0 + kChunkCells); ++x) {
            const int xx[] = {x, x + 1, x + 1, x}, zz[] = {z, z, z + 1, z + 1};
            const bool inside[] = {cliff_cell(g.at(x, z)), cliff_cell(g.at(x + 1, z)), cliff_cell(g.at(x + 1, z + 1)), cliff_cell(g.at(x, z + 1))};
            if (inside[0] == inside[1] && inside[1] == inside[2] && inside[2] == inside[3]) continue;
            if (!out) {
                out = std::make_unique<ModelData>();
                out->name = "terrain_cliff";
                out->lo = {1e9f, 1e9f, 1e9f};
                out->hi = {-1e9f, -1e9f, -1e9f};
            }
            const auto edge = [&](int a, int b) { return crossing(g, xx[a], zz[a], xx[b], zz[b], wear); };
            // Walk each solid run around the four corners. A checkerboard
            // produces two separate segments instead of an intersecting bow.
            for (int i = 0; i < 4; ++i) {
                const int prev = (i + 3) & 3;
                if (!inside[i] || inside[prev]) continue;
                int last = i;
                while (inside[(last + 1) & 3]) last = (last + 1) & 3;
                section(*out, edge(i, prev), edge(last, (last + 1) & 3));
            }
        }
    if (out) out->parts.push_back({0, std::uint32_t(out->indices.size()), -1, true});
    return out;
}
}  // namespace em::r3d
