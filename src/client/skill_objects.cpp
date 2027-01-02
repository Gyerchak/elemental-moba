#include "net/innate_markers.hpp"
// [U-614] The looks of the coreA mechanics (movement / terrain / objects): what the player sees of them on the map.
#include <algorithm>
#include <cmath>

#include "client/game_view.hpp"
#include "game/sweet_region.hpp"

namespace em {

namespace {
constexpr const SkillDef* key_skill(const ChampionDef& cd, Slot slot) {
    switch (slot) {
        case Slot::P: return &cd.p;
        case Slot::Q: return &cd.q_own;
        case Slot::W: return &cd.w;
        case Slot::E: return &cd.e;
        case Slot::R: return &cd.r;
        case Slot::T: return &cd.t;
        case Slot::Y: return &cd.y;
        case Slot::F: return &cd.f_own;
        case Slot::G: return &cd.g_own;
        default: return nullptr;
    }
}

constexpr SkillDef::Visual picture_look(const SkillDef& d, const SkillDef* fallback, std::size_t stage) {
    const auto look = stage_look(d, stage);
    if (!look.sheet.empty() || !fallback) return look;
    return look_over(look, stage_look(*fallback, stage), kLookSheet | kLookFrames | kLookFps | kLookMode);
}

static_assert([] {
    SkillDef child{}, parent{};
    child.vis.colour = 0xff794a;
    parent.vis.sheet = "parent.png";
    parent.vis.frames = 8;
    parent.vis.fps = 18;
    parent.vis.mode = 1;
    const auto inherited = picture_look(child, &parent, 0);
    child.vis.sheet = "part.png";
    const auto explicit_picture = picture_look(child, &parent, 0);
    return inherited.sheet == "parent.png" && inherited.frames == 8 && inherited.fps == 18 &&
           inherited.mode == 1 && inherited.colour == child.vis.colour && explicit_picture.sheet == "part.png";
}());
} // namespace

using namespace gfx;

// the skill an effect belongs to (only champions' own skills: the effect carries its champion and slot), else nullptr
const SkillDef* GameView::fx_def(const net::NetFx& f) const {
    if (f.vchamp < 0 || std::size_t(f.vchamp) >= champions().size()) return nullptr;
    const ChampionDef& cd = champions()[std::size_t(f.vchamp)];
    if (f.vslot >= 10 && f.vslot < 10 + cd.parts.size()) return &cd.parts[f.vslot - 10u];  // [U-734] a skill's part
    if (f.vslot >= 14 && f.vslot < 18) return &cd.evolved[f.vslot - 14u];                  // [U-734] an evolution
    if (f.vslot >= 18 && f.vslot < 18 + cd.evolved_more.size()) return &cd.evolved_more[f.vslot - 18u];
    if (f.vslot >= 26 && f.vslot < 26 + cd.form.size()) return &cd.form[f.vslot - 26u];
    if (f.vslot > 8) return nullptr;  // ([U-684] vslot 9 = an autoattack)
    const SkillDef* const list[] = {&cd.p, &cd.w, &cd.e, &cd.r, &cd.t, &cd.y, &cd.q_own, &cd.f_own, &cd.g_own};
    return list[std::min<int>(f.vslot, 8)];
}

SkillDef::Visual GameView::effect_picture_look(const net::NetFx& f) const {
    const SkillDef* d = set_.fx_own_pictures ? fx_def(f) : nullptr;
    if (!d) return {};
    const auto& cd = champions()[std::size_t(f.vchamp)];
    const auto stage = f.vstage ? f.vstage - 1u : d->stage_vis.size();
    if (f.vslot >= 10 && f.vslot < 10 + cd.parts.size() && d->part_key)
        return picture_look(*d, key_skill(cd, Slot(d->part_key - 1)), stage);
    if (f.vslot >= 26 && f.vslot < 26 + cd.form.size())
        return picture_look(*d, key_skill(cd, Slot(int(Slot::Q) + f.vslot - 26)), stage);
    if (f.vslot >= 14 && f.vslot < 26) {
        const auto key = f.vslot < 18 ? f.vslot - 14u : (f.vslot - 18u) / 2u;
        const auto* base = key_skill(cd, Slot(int(Slot::Q) + key));
        if (f.vslot < 18) return picture_look(*d, base, stage);
        auto look = stage_look(*d, stage);
        if (look.sheet.empty() && (f.vslot - 18u) % 2u)
            look = picture_look(*d, &cd.evolved_more[(f.vslot - 18u) - 1u], stage);
        if (look.sheet.empty()) look = picture_look(*d, &cd.evolved[key], stage);
        return look.sheet.empty() ? picture_look(*d, base, stage) : look;
    }
    return stage_look(*d, stage);
}

std::string GameView::skill_picture(int champion, std::string_view sheet) const {
    if (sheet.empty()) return {};
    // the champion's own folder first (champions/<id>/skills/: a champion pack brings its pictures along), then the pack's skills/
    const std::string own = "champions/" + Resources::champion_id(champion) + "/skills/" + std::string(sheet);
    return res_.file(own).empty() ? "skills/" + std::string(sheet) : own;
}

// [U-639] the skill a unit is casting now (a champion's own slots; its second form's Q … R while transformed)
const SkillDef* GameView::cast_skill(const net::NetUnit& u) const {
    if (!u.casting || u.champ < 0 || std::size_t(u.champ) >= champions().size()) return nullptr;
    const ChampionDef& cd = champions()[std::size_t(u.champ)];
    const int slot = u.casting - 1;
    if ((u.anim_flags & 1) && slot >= int(Slot::Q) && slot <= int(Slot::R) && cd.form[std::size_t(slot - int(Slot::Q))].kind != SkillKind::None)
        return &cd.form[std::size_t(slot - int(Slot::Q))];
    const auto* skill = key_skill(cd, Slot(slot));
    return skill && skill->kind != SkillKind::None ? skill : nullptr;
}

// [U-639] a skill's wind-up: a cone / line swing that starts at the caster shows where it will land while it is cast (the caster faces
// its aim): the exact edge, the sweet spot and its own picture, brighter as the hit comes (League's Darkin Blade: dodge the edge;
// [U-667] effects3d draws them)
void GameView::windups(NetClient& net, double now_s, const std::function<void(const Windup&)>& out) {
    for (const DrawUnit& du : draw_) {
        const net::NetUnit& u = du.u;
        if (!u.alive || !u.casting || (u.vis & (net::kVisShimmer | net::kVisObscured))) continue;
        const SkillDef* d = cast_skill(u);
        // The local loadout knows which evolution or borrowed skill is active.
        // Enemy casts expose only the visible kit and its current form.
        if (d && u.id == net.my_unit && u.casting <= kSkillSlots)
            if (const auto* active = skill_of(net, u.casting - 1); active && active->kind != SkillKind::None) d = active;
        if (!d || u.cast_ms < 150 || targeted_flip(*d)) continue;  // [U-726] its real cast time (the server's: stats, items, ranks)
        // Secondary weapons do not fire the ordinary Q projectile.
        if (u.casting == 1 + std::uint8_t(Slot::Q) && net::weapon_cast(u.pad_model) > 0) continue;
        const std::size_t stage = u.cast_stage & ~net::kCastMulti;  // [U-763] (the flag: a skill with more casts)
        const SkillDef::CastStage* st = cast_stage_of(*d, stage);
        const SkillKind kind = st ? st->kind : d->kind;
        const Geo geo = st && st->geo != Geo::Auto ? st->geo : d->geo;
        const bool point_blast = kind == SkillKind::Burst && geo == Geo::Circle && !d->trap_ms && u.cast_radius > 0;
        // Only show the initial travelling footprint. Walls, interception,
        // homing and steering can all change the path after release.
        const bool launch = kind == SkillKind::Bolt || kind == SkillKind::Wave;
        if (kind != SkillKind::Cone && !point_blast && !launch) continue;
        if (launch && (d->targeted || (d->ball & 2) || source_first(*d) || !d->turns_caster ||
                       (!u.fx && !u.fy))) continue;
        const auto am = anim_mem_.find(u.id);
        const double pose_now = u.kind == std::uint8_t(UnitKind::Champion) ? motion_clock_.now : now_s;
        const float q = am == anim_mem_.end() ? 0.f : std::clamp(float((pose_now - am->second.motion.cast_from) * 1000.0 / u.cast_ms), 0.f, 1.f);
        const float fl = std::max(1.f, std::hypot(float(u.fx), float(u.fy)));
        // [U-726] the cone it becomes: its script from the size the server will give it (rank, items, aspects, stats, its cast, empowered)
        FxScript sc;
        const CastShape cs = cast_shape(kind, u.cast_range, u.cast_width, u.cast_radius);
        sc.kind = cs.kind;
        sc.geo = geo, sc.x = std::int32_t(du.x), sc.y = std::int32_t(du.y);
        sc.dir = snap_dir(Dir{std::int32_t(float(u.fx) / fl * float(kOne)), std::int32_t(float(u.fy) / fl * float(kOne))}, d->base_dirs);
        sc.flow = flow_of(d->sub);
        sc.length = cs.length, sc.width = cs.width, sc.radius = cs.radius, sc.inner = st && st->inner >= 0 ? st->inner : d->inner;
        if (launch && geo != Geo::Auto) sc.length = u.cast_range;
        if (point_blast) {
            sc.x += std::int32_t(std::int64_t(sc.dir.x) * u.cast_range / kOne);
            sc.y += std::int32_t(std::int64_t(sc.dir.y) * u.cast_range / kOne);
            sc.length = sc.width = 0;
        }
        sc.sweet_pct = st && st->sweet_pct >= 0 ? st->sweet_pct : d->sweet_pct, sc.zone = st && st->sweet_zone != SweetZone::Auto ? st->sweet_zone : d->sweet_zone;
        sc.sweet_size = st && st->sweet_size > 0 ? st->sweet_size : d->sweet_size, sc.sweet_from = d->sweet_from;
        if (d->cc_sweet_only && !sc.sweet_pct) sc.sweet_pct = 1;
        sc.poly = d->poly.data(), sc.npoly = d->npoly;
        if (d->nkeys) sc = posed(sc, hit_pose(*d, 0));
        // Keep the form and stage from the cast itself. A synthesized effect slot
        // would send a transformed cast through the base skill's lookup.
        const auto& cd = champions()[std::size_t(u.champ)];
        const auto look = picture_look(*d, key_skill(cd, Slot(u.casting - 1)), stage);
        Windup w{
            .s = script_shape_at(sc, tick_f_),
            .col = look.colour ? hex(look.colour) : u.team == net.my_team ? Rgba{120, 190, 255, 255} : Rgba{255, 90, 70, 255},
            .q = q,
            .picture = set_.fx_own_pictures ? skill_picture(u.champ, look.sheet) : std::string{},
            .dx = float(sc.dir.x), .dy = float(sc.dir.y), .frames = std::max<int>(1, look.frames),
            .poly = script_poly(sc), .caster = &u,
        };
        if (uses_sweet_polygon(sc)) w.sweet_poly = script_sweet_poly(sc);
        else w.sweet = script_sweet(sc, 0);
        out(w);
    }
}

void GameView::draw_skill_objects(NetClient& net, double now_s) {
    const DrawUnit* me = me_unit();
    // ---- the walked path: my own positions, kept here (the server keeps its own); shown when one of my skills uses it
    if (me && me->u.alive) {
        if (walked_.empty() || now_s - walked_.back().t >= 0.1) walked_.push_back({now_s, me->x, me->y});
        while (!walked_.empty() && now_s - walked_.front().t > 10.5) walked_.erase(walked_.begin());
    } else {
        walked_.clear();
    }
    for (const net::NetFx& f : fx_draw_) {
        const SkillDef* d = fx_def(f);
        const float x = float(f.x), y = float(f.y), rad = float(f.radius);
        if (d && d->no_dash && FxKind(f.kind) == FxKind::Field) {  // a no-dash area: a ring of crossed-out arrows on its edge
            const Rgba c{255, 200, 120, 200};
            ground_ring(r_, view_, x, y, rad, c, 64);
            const int n = std::clamp(int(rad / 45), 6, 24);
            for (int i = 0; i < n; ++i) {
                const float a = float(i) * 6.2831853f / float(n) + float(now_s * 0.3), ca = std::cos(a), sa = std::sin(a);
                const float px = x + ca * (rad - 16), py = y + sa * (rad - 16), k = 9;
                line(r_, view_.sx(px - k), view_.sy(py - k), view_.sx(px + k), view_.sy(py + k), c);
                line(r_, view_.sx(px - k), view_.sy(py + k), view_.sx(px + k), view_.sy(py - k), c);
            }
        }
        // ([U-667] barriers, things in the air and their landing rings: effects3d's)
    }
    for (int slot = 0; slot < kSkillSlots && me; ++slot) {
        const SkillDef* d = skill_of(net, slot);
        if (!d || !d->path_use || d->path_ms <= 0 || walked_.size() < 2) continue;
        const double from = now_s - d->path_ms / 1000.0;
        const Rgba c = hex(element_colour(base_element(d->sub)), 110);
        if (d->path_use == 1) {  // the way a wall would rise: a dotted line
            for (std::size_t i = 1; i < walked_.size(); ++i)
                if (walked_[i - 1].t >= from && i % 2 == 0)
                    line(r_, view_.sx(walked_[i - 1].x), view_.sy(walked_[i - 1].y), view_.sx(walked_[i].x), view_.sy(walked_[i].y), c);
        } else {  // where going back takes me: a faint ring at the oldest point
            const auto it = std::ranges::find_if(walked_, [&](const WalkedPt& p) { return p.t >= from; });
            if (it != walked_.end()) {
                ground_ring(r_, view_, it->x, it->y, 34, c, 24);
                ground_fill(r_, view_, it->x, it->y, 14, with_alpha(c, 60), 12);
            }
        }
    }
}

// [U-614][U-667] a held thing spins over the hand (the 3D effects': two crossing blades, a star turning); eruption rocks, falling things
// and controlled balls are effects3d's
void GameView::draw_skill_objects_over(double now_s) {
    r3d::Effects& fx = r3d_->effects();
    for (const DrawUnit& du : draw_)
        if (const auto it = u3d_.find(du.u.id); du.u.alive && (du.u.anim_flags & 32) && it != u3d_.end() && it->second.drawn == frame3d_) {
            const r3d::Vec3 at = it->second.top + r3d::Vec3{0, 30, 0};
            fx.group(at);
            fx.sprite({.at = at, .size = 16, .col = {230, 230, 240, 255}, .col2 = {60, 60, 70, 255}, .shape = r3d::FxShape::Star, .rot = float(now_s * 16.0), .param = 4});
        }
}

}  // namespace em
