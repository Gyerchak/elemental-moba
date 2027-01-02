// [U-726] The shape script of a skill effect, evaluated the same way by the sim and the client (fx_script.hpp).
#include "game/fx_script.hpp"

#include <algorithm>
#include <cmath>

namespace em {

HitPose hit_pose(std::span<const SkillDef::HitKey> keys, std::int32_t q) {
    const int n = int(keys.size());
    if (n <= 0) return {};
    int b = 0;
    while (b < n && keys[std::size_t(b)].at * 10 < q) ++b;
    const SkillDef::HitKey& k1 = keys[std::size_t(std::min(b, n - 1))];
    const SkillDef::HitKey& k0 = keys[std::size_t(std::max(b - 1, 0))];
    const std::int64_t span = std::int64_t(k1.at - k0.at) * 10;
    const std::int64_t f = span > 0 ? std::clamp<std::int64_t>(q - k0.at * 10, 0, span) * 1000 / span : 0;
    auto mix = [&](std::int64_t a, std::int64_t c) { return std::int32_t(a + (c - a) * f / 1000); };
    return {mix(k0.size, k1.size), mix(k0.len, k1.len), mix(k0.rot, k1.rot), mix(k0.fwd, k1.fwd)};
}

HitPose hit_pose(const SkillDef& d, std::int32_t q) {
    return hit_pose(std::span<const SkillDef::HitKey>(d.keys.data(), std::min<std::size_t>(d.nkeys, d.keys.size())), q);
}

std::int32_t script_q(const SkillDef& d, std::int64_t now_ms, std::int64_t born_ms, std::int64_t end_ms, std::int64_t total, std::int64_t left) {
    std::int64_t q = 0;
    if (d.key_loop_ms > 0) q = (now_ms - born_ms) % d.key_loop_ms * 1000 / d.key_loop_ms;
    else if (total > 0) q = (total - std::max<std::int64_t>(0, left)) * 1000 / total;
    else q = (now_ms - born_ms) * 1000 / std::max<std::int64_t>(1, end_ms - born_ms);
    return std::int32_t(std::clamp<std::int64_t>(q, 0, 1000));
}

Dir turned(Dir d, std::int32_t deg) {
    if (deg == 0) return d;
    const Dir t = kDirs[std::size_t((std::int64_t(deg) * 64 / 360 % 64 + 64) % 64)];
    return Dir{std::int32_t((std::int64_t(d.x) * t.x - std::int64_t(d.y) * t.y) / kOne), std::int32_t((std::int64_t(d.x) * t.y + std::int64_t(d.y) * t.x) / kOne)};
}

FxScript posed(FxScript s, const HitPose& p) {
    s.radius = std::int32_t(std::max<std::int64_t>(1, std::int64_t(s.radius) * p.size / 100));
    s.width = std::int32_t(std::int64_t(s.width) * p.size / 100);
    s.length = std::int32_t(std::int64_t(s.length) * p.len / 100);
    const Dir base = s.dir;
    s.dir = turned(base, p.rot);
    s.x += std::int32_t(std::int64_t(base.x) * p.fwd / kOne), s.y += std::int32_t(std::int64_t(base.y) * p.fwd / kOne);
    return s;
}

FxScript look_script(const FxScript& hit, const SkillDef& d, const SkillDef::Visual& look) {
    FxScript s = d.look_nkeys ? posed(hit, hit_pose(std::span<const SkillDef::HitKey>(d.look_keys.data(), std::min<std::size_t>(d.look_nkeys, d.look_keys.size())), hit.q)) : hit;
    if (const std::int32_t pct = look.size_pct; pct != 100)
        s.radius = s.radius * pct / 100, s.width = s.width * pct / 100, s.length = s.length * pct / 100, s.inner = s.inner * pct / 100;
    return s;
}

FxScript picture_script(const FxScript& look, int mode) {
    if (mode != 2) return look;
    const NamedScript& n = *named_script("appears");
    return posed(look, hit_pose(std::span<const SkillDef::HitKey>(n.keys.data(), n.n), look.life));
}

Shape script_shape(const FxScript& s, std::uint32_t tick) {
    return fx_shape(s.kind, s.x, s.y, s.radius, s.width, s.length, s.dir, s.flow, s.seed, tick, std::uint8_t(s.geo), s.inner);
}

Shape script_shape_at(const FxScript& s, double tick) {
    const std::uint32_t t0 = std::uint32_t(std::max(0.0, tick));
    const Shape a = script_shape(s, t0), b = script_shape(s, t0 + 1);
    if (a.n != b.n) return a;
    const float q = float(tick - double(t0));
    Shape out = a;
    const auto mix = [q](std::int32_t u, std::int32_t v) { return u + std::int32_t(std::lround(float(v - u) * q)); };
    for (int i = 0; i < out.n; ++i) {
        Circle& c = out.c[std::size_t(i)];
        const Circle& d = b.c[std::size_t(i)];
        c.x = mix(c.x, d.x), c.y = mix(c.y, d.y), c.r = mix(c.r, d.r);
    }
    return out;
}

Poly script_poly(const FxScript& s) {
    return geo_is_poly(s.geo) ? fx_poly(s.kind, s.x, s.y, s.radius, s.width, s.length, s.dir, s.geo, s.poly, s.npoly, s.inner) : Poly{};
}

Shape script_sweet(const FxScript& s, std::uint32_t tick) {
    if (s.sweet_pct <= 0) return {};
    const SweetZone z = sweet_zone_for(s.kind, s.geo, s.zone);
    if (z == SweetZone::Tip) return s.left <= s.total * sweet_size_for(z, s.sweet_size) / 100 ? script_shape(s, tick) : Shape{};
    return sweet_shape(s.kind, s.geo, s.zone, s.sweet_size, s.x, s.y, s.radius, s.width, s.length, s.dir, s.sweet_from);
}

bool script_sweet_at(const FxScript& s, std::int32_t ux, std::int32_t uy) {
    const SweetZone z = sweet_zone_for(s.kind, s.geo, s.zone);
    const std::int64_t sz = sweet_size_for(z, s.sweet_size);
    const std::int64_t rx = std::int64_t(ux) - s.x, ry = std::int64_t(uy) - s.y;
    const bool caster = from_caster(s.kind, s.geo);
    const std::int64_t along = (rx * s.dir.x + ry * s.dir.y) / kOne;
    // A wave hits at its leading edge. Its centre strip is measured across
    // the direction of travel, independently of first-contact distance.
    if (s.kind == FxKind::Wave && (s.geo == Geo::Auto || s.geo == Geo::Rect) && z == SweetZone::Centre)
        return std::abs(rx * s.dir.y - ry * s.dir.x) / kOne <= std::int64_t(s.width) * sz / 200;
    const std::int64_t r = s.geo == Geo::Rect ? std::abs(along) : isqrt(rx * rx + ry * ry);
    switch (z) {
        case SweetZone::Centre: return caster ? std::abs(along - s.length / 2) <= s.length * sz / 200 : r <= s.radius * sz / 100;
        case SweetZone::Edge: return caster ? along >= s.length * (100 - sz) / 100 : r >= s.radius * (100 - sz) / 100;
        case SweetZone::Tip: return s.left <= s.total * sz / 100;
        case SweetZone::Band: {  // [U-510] custom: from sweet_from %, sweet_size % wide
            const std::int64_t base = caster ? s.length : s.radius, from = base * s.sweet_from / 100, at = caster ? along : r;
            return at >= from && at <= from + base * sz / 100;
        }
        case SweetZone::Auto: break;
    }
    return false;
}

Shape script_pieces(const FxScript& s) {
    if (s.geo >= Geo::Square && !from_caster(s.kind, s.geo)) {  // one disc round the polygon (a look on it is kept on the polygon)
        std::int64_t r = std::max(8, s.radius);
        if (s.geo == Geo::Ellipse) r = std::max<std::int64_t>(r, s.width / 2);
        if (s.geo == Geo::Custom)
            for (int i = 0; s.poly && i + 1 < s.npoly; i += 2)
                r = std::max<std::int64_t>(r, std::int64_t(s.radius) * isqrt(s.poly[i] * s.poly[i] + s.poly[i + 1] * s.poly[i + 1]) / 100);
        Shape out;
        out.add({s.x, s.y, std::int32_t(r)});
        return out;
    }
    FxScript still = s;
    still.flow = Flow::Plain;
    return script_shape(still, 0);
}

const SkillDef::CastStage* cast_stage_of(const SkillDef& d, std::size_t stage) {
    return d.casts > 1 && stage < d.stages.size() && d.stages[stage].kind != SkillKind::None ? &d.stages[stage] : nullptr;
}

void stage_sized(const SkillDef& d, const SkillDef::CastStage& st, std::int64_t& range, std::int64_t& width, std::int64_t& radius) {
    if (st.range) range = st.range * range / std::max(1, d.range);
    if (st.width) width = d.width ? st.width * width / d.width : st.width;
    if (st.radius) radius = d.radius ? st.radius * radius / d.radius : st.radius;
}

CastShape cast_shape(SkillKind kind, std::int64_t range, std::int64_t width, std::int64_t radius) {
    CastShape c;
    switch (kind) {
        case SkillKind::Bolt: case SkillKind::Wave:  // a front or a ball: at least 12 round, half its width otherwise
            c.kind = kind == SkillKind::Bolt ? FxKind::Bolt : FxKind::Wave;
            c.radius = std::int32_t(std::max<std::int64_t>(12, width / 2)), c.width = std::int32_t(width);
            break;
        case SkillKind::Dash: c.kind = FxKind::Bolt, c.radius = std::int32_t(std::max<std::int64_t>(20, width / 2)); break;
        case SkillKind::Cone: c.kind = FxKind::Cone, c.radius = std::int32_t(radius), c.length = std::int32_t(range), c.width = std::int32_t(width); break;
        case SkillKind::Field: c.kind = FxKind::Field, c.radius = std::int32_t(radius); break;
        case SkillKind::Heal: c.kind = FxKind::Heal, c.radius = std::int32_t(radius); break;
        case SkillKind::Tornado: c.kind = FxKind::Tornado, c.radius = std::int32_t(radius); break;
        case SkillKind::Lantern: c.kind = FxKind::Lantern, c.radius = std::int32_t(radius); break;
        case SkillKind::Boulder: c.kind = FxKind::Boulder, c.radius = std::int32_t(width / 2); break;
        default: c.kind = FxKind::Burst, c.radius = std::int32_t(radius); break;
    }
    return c;
}

Circle script_bounds(const FxScript& s) {
    const Shape p = script_pieces(s);
    if (p.n == 0) return {s.x, s.y, s.radius};
    std::int32_t lx = p.c[0].x, hx = lx, ly = p.c[0].y, hy = ly;
    for (int i = 1; i < p.n; ++i) {
        const Circle& c = p.c[std::size_t(i)];
        lx = std::min(lx, c.x), hx = std::max(hx, c.x), ly = std::min(ly, c.y), hy = std::max(hy, c.y);
    }
    Circle b{lx + (hx - lx) / 2, ly + (hy - ly) / 2, 0};
    for (int i = 0; i < p.n; ++i) {
        const Circle& c = p.c[std::size_t(i)];
        b.r = std::max(b.r, std::int32_t(isqrt(dist2(b.x, b.y, c.x, c.y))) + c.r);
    }
    return b;
}

bool script_is_disc(const FxScript& s) {
    if (geo_is_poly(s.geo) || s.geo == Geo::Ring) return false;
    const Shape p = script_pieces(s);
    return p.n == 1 && p.c[0].x == s.x && p.c[0].y == s.y;
}

}  // namespace em
