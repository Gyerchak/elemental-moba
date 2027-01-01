#pragma once
// [U-772] Surface detail prepared once on the model loader thread. No second atlas or extra draw calls.
#include <array>
#include <cstring>

#include "render3d/model.hpp"

namespace em::r3d::detail {

inline Vec3 position(const Vertex& v) { return {v.pos[0], v.pos[1], v.pos[2]}; }
inline Vec3 normal(const Vertex& v) { return {v.nrm[0] / 127.f, v.nrm[1] / 127.f, v.nrm[2] / 127.f}; }

// Local occlusion in bind space. Mark samples of the surface in a small grid, then check the hemisphere
// above each vertex. Keep the range short: a moving limb shouldn't carry a shadow of the rest of the body.
inline void occlusion(ModelData& m, float size) {
    constexpr int side = 64;
    std::vector<std::uint8_t> grid(side * side * side);
    const auto cell = [](Vec3 p) { return int(p.x) + side * (int(p.y) + side * int(p.z)); };
    const auto point = [&](const Vertex& v) { return (position(v) - m.lo) * (54.f / size) + Vec3{5, 5, 5}; };
    for (const Vertex& v : m.vertices) grid[cell(point(v))] = 1;
    for (std::size_t i = 0; i < m.indices.size(); i += 3) {
        const Vec3 a = point(m.vertices[m.indices[i]]), b = point(m.vertices[m.indices[i + 1]]), c = point(m.vertices[m.indices[i + 2]]);
        grid[cell((a + b + c) * (1.f / 3))] = 1;
    }
    struct Ray { Vec3 dir; int step; };
    static constexpr auto rays = [] {
        std::array<Ray, 26> out{};
        int i = 0;
        for (int z = -1; z <= 1; ++z)
            for (int y = -1; y <= 1; ++y)
                for (int x = -1; x <= 1; ++x) {
                    const Vec3 d{float(x), float(y), float(z)};
                    if (dot(d, d) == 0) continue;
                    out[i++] = {d * (dot(d, d) == 3 ? 0.57735f : dot(d, d) == 2 ? 0.707107f : 1.f), x + side * (y + side * z)};
                }
        return out;
    }();
    for (Vertex& v : m.vertices) {
        const Vec3 n = normal(v);
        const int start = cell(point(v) + n * 0.78f);  // bias off the surface, even at grazing angles
        float shadow = 0;
        for (const auto& [d, step] : rays) {
            const float cosine = dot(n, d);
            if (cosine > 0) shadow += cosine * (grid[start + step] ? 1.f : grid[start + step * 2] ? .8f : grid[start + step * 3] ? .5f : 0.f);
        }
        v.extra[2] = std::uint8_t(std::min(255.f, 42.f * shadow));
    }
}

// Split only shared, smoothly shaded edges that would bend visibly. Both triangles take the same new vertex;
// a boundary, a split normal, a UV cut or a change of joint weights leaves that edge untouched.
inline void curves(ModelData& m, float size) {
    auto& vs = m.vertices;
    auto& ix = m.indices;
    struct Edge { std::uint32_t a, b, slot; float rise; };
    std::vector<Edge> edges;
    const auto next = [](std::uint32_t i) { return i % 3 == 2 ? i - 2 : i + 1; };
    const float tolerance = size * (ix.size() < 24000 ? .00045f : .0008f);
    for (std::uint32_t i = 0; i < ix.size(); ++i) {
        const auto [a, b] = std::minmax(ix[i], ix[next(i)]);
        const Vertex& v = vs[a];
        const Vertex& w = vs[b];
        if (std::memcmp(v.weights, w.weights, sizeof(v.weights)) || std::memcmp(v.joints, w.joints, sizeof(v.joints))) continue;
        const Vec3 n = normal(v), t = normal(w), d = position(w) - position(v);
        // Midpoint of a cubic with the endpoint tangents in the two tangent planes.
        const float rise = dot(d, t - n) * .125f;
        if (std::abs(rise) < tolerance || dot(n, t) < .4f || dot(n, d) * dot(t, d) >= 0) continue;
        // The chord must belong to a front-facing, well-shaped triangle on BOTH sides.
        // On very narrow triangles the bend could invert one of the new faces.
        const Vec3 leg = position(vs[ix[next(next(i))]]) - position(v);
        const Vec3 face = cross(d, leg) * (a == ix[i] ? 1.f : -1.f);
        if (dot(face, n + t) <= length(face) || length(face) < 4 * length(d) * std::abs(rise)) continue;
        edges.push_back({a, b, i, rise});
    }
    if (edges.empty()) return;
    std::sort(edges.begin(), edges.end(), [](const Edge& l, const Edge& r) { return l.a == r.a ? l.b < r.b : l.a < r.a; });
    std::vector<std::uint32_t> mid(ix.size());
    const std::size_t original = vs.size();
    vs.reserve(original + std::min<std::size_t>(edges.size() / 2, 1800));
    for (std::size_t i = 0; i < edges.size() && vs.size() < original + 1800;) {
        const auto [a, b, slot, rise] = edges[i];
        const auto start = i++;
        while (i < edges.size() && edges[i].a == a && edges[i].b == b) ++i;
        if (i - start != 2 || ix[slot] == ix[edges[start + 1].slot]) continue;
        const Vertex& v = vs[a];
        const Vertex& w = vs[b];
        const Vec3 n = normalize(normal(v) + normal(w));
        const Vec3 p = (position(v) + position(w)) * .5f + n * std::clamp(rise, -size * .002f, size * .002f);
        Vertex h = v;
        h.pos[0] = std::clamp(p.x, m.lo.x, m.hi.x);
        h.pos[1] = std::clamp(p.y, m.lo.y, m.hi.y);
        h.pos[2] = std::clamp(p.z, m.lo.z, m.hi.z);
        h.nrm[0] = std::int8_t(n.x * 127), h.nrm[1] = std::int8_t(n.y * 127), h.nrm[2] = std::int8_t(n.z * 127);
        for (int k = 0; k < 2; ++k) h.uv[k] = (v.uv[k] + w.uv[k]) * .5f;
        for (int k = 0; k < 4; ++k) {
            h.col[k] = std::uint8_t((v.col[k] + w.col[k]) / 2);
            h.extra[k] = std::uint8_t((v.extra[k] + w.extra[k]) / 2);
        }
        mid[slot] = mid[edges[start + 1].slot] = std::uint32_t(vs.size());
        vs.push_back(h);
    }
    if (vs.size() == original) return;
    std::vector<std::uint32_t> out;
    out.reserve(ix.size() + (vs.size() - original) * 6);
    for (Part& part : m.parts) {
        const auto first = std::uint32_t(out.size());
        for (auto i = part.first; i < part.first + part.count; i += 3) {
            auto a = i;
            // Rotate the triangle so splits start at edge AB and run consecutively.
            for (int k = 0; k < 3 && !(mid[a] && !mid[next(next(a))]); ++k) a = next(a);
            const auto b = next(a), c = next(b);
            if (!mid[a]) out.insert(out.end(), {ix[a], ix[b], ix[c]});
            else if (!mid[b]) out.insert(out.end(), {ix[a], mid[a], ix[c], mid[a], ix[b], ix[c]});
            else if (!mid[c]) out.insert(out.end(), {mid[a], ix[b], mid[b], ix[a], mid[a], mid[b], ix[a], mid[b], ix[c]});
            else out.insert(out.end(), {ix[a], mid[a], mid[c], mid[a], ix[b], mid[b], mid[c], mid[b], ix[c], mid[a], mid[b], mid[c]});
        }
        part.first = first, part.count = std::uint32_t(out.size()) - first;
    }
    ix.swap(out);
}

inline void finish_surface(ModelData& m, bool refine) {
    if (!m.skinned() || m.vertices.size() > 40000 || m.indices.size() > 90000) return;
    for (const auto& p : m.parts)
        if (p.count % 3 || p.alpha_cut > 0) return;
    const Vec3 span = m.hi - m.lo;
    const float size = std::max({span.x, span.y, span.z});
    if (!(size > 1e-5f && size < 1e5f)) return;
    for (const Vertex& v : m.vertices)
        for (float x : v.pos)
            if (!std::isfinite(x)) return;
    occlusion(m, size);
    if (refine && !m.name.ends_with("_lod.glb")) curves(m, size);
}

}  // namespace em::r3d::detail
