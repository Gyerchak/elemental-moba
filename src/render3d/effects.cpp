// [U-667] See effects.hpp. The primitives (billboards, strips, beams, effect meshes, decals, particles), their order, and the GPU side
// of the effects: pipelines, uploads, the draws inside the opaque pass and in the blended pass.
#include "render3d/effects.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

#include "core/grid.hpp"
#include "core/hitbox.hpp"  // [U-726] (a look kept on its hitbox)
#include "render3d/renderer.hpp"
#include "render3d/shaders/shaders_spv.hpp"
#if __has_include("render3d/shaders/shaders_msl.hpp")  // [U-667] made by the macOS CI (docs/RENDER3D.md "Shaders")
#include "render3d/shaders/shaders_msl.hpp"
#define EM_R3D_MSL 1
#endif

namespace em::r3d {

namespace {
constexpr float kTau = 6.2831853f;
std::uint8_t u8(float v) { return std::uint8_t(std::clamp(v, 0.f, 255.f)); }
void put_col(std::uint8_t* d, FxColor c) { d[0] = c.r, d[1] = c.g, d[2] = c.b, d[3] = c.a; }
void put4(float* d, float a, float b, float c, float e) { d[0] = a, d[1] = b, d[2] = c, d[3] = e; }
void put_colf(float* d, FxColor c) { put4(d, float(c.r) / 255.f, float(c.g) / 255.f, float(c.b) / 255.f, float(c.a) / 255.f); }
}  // namespace

FxColor fx_mix(FxColor a, FxColor b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    return {u8(float(a.r) + (float(b.r) - float(a.r)) * t), u8(float(a.g) + (float(b.g) - float(a.g)) * t), u8(float(a.b) + (float(b.b) - float(a.b)) * t),
            u8(float(a.a) + (float(b.a) - float(a.a)) * t)};
}
FxColor fx_fade(FxColor c, float k) { return {c.r, c.g, c.b, u8(float(c.a) * k)}; }

FxSprite fx_flame(Vec3 c, Vec3 tip, float rw, FxColor col, FxBlend blend) {
    const Vec3 d = tip - c;
    const float l = std::max(length(d), 0.01f);
    const Vec3 u = d * (1.f / l);
    FxSprite s;
    s.at = (c - u * rw + tip) * 0.5f, s.size = rw, s.axis = u * ((l + rw) * 0.5f), s.col = col, s.shape = FxShape::Flame, s.blend = blend;
    return s;
}

// ---------------------------------------------------------------- decals (from the game's shapes: effects_looks.cpp)
FxDecal fx_ring_decal(float x, float z, float r, float hole) {
    FxDecal d;
    d.shape = FxDecalShape::Ring, d.x = x, d.z = z, d.n = 1, d.pts[0] = {0, 0, r, hole};
    return d;
}
FxDecal fx_disc_decal(float x, float z, float r) {
    FxDecal d;
    d.shape = FxDecalShape::Circles, d.x = x, d.z = z, d.n = 1, d.pts[0] = {0, 0, r, 0};
    return d;
}

// ---------------------------------------------------------------- U-632: the hand a projectile leaves
FxHandBone find_hand(const ModelData& m, std::string_view arm) {
    FxHandBone h;
    for (std::size_t j = 0; j < m.joints.size(); ++j)
        if (m.joints[j].name == arm) h.joint = int(j);
    if (h.joint < 0 && (arm == "armR" || arm == "armL")) {
        // Some rigs have a dedicated hand pivot. Its vertices can include
        // a sword or a prop, so use the animated pivot itself.
        const bool right = arm == "armR";
        for (const auto name : {right ? "R_Hand" : "L_Hand", right ? "RightHand" : "LeftHand",
                                right ? "Hand_R" : "Hand_L", right ? "hand_r" : "hand_l"}) {
            for (std::size_t j = 0; j < m.joints.size(); ++j) {
                if (m.joints[j].name != name) continue;
                h.joint = int(j);
                h.bind_point = transform_point(inverse(m.joints[j].inverse_bind), {});
                return h;
            }
        }
    }
    if (h.joint < 0) return h;
    const Mat4 bind = inverse(m.joints[std::size_t(h.joint)].inverse_bind);
    const Vec3 at = transform_point(bind, {});
    float best = -1;
    for (const Vertex& v : m.vertices)  // the arm's farthest point from its joint: the fist
        for (int k = 0; k < 4; ++k)
            if (v.joints[k] == h.joint && v.weights[k] >= 128)
                if (const float d = length(Vec3{v.pos[0], v.pos[1], v.pos[2]} - at); d > best) best = d, h.bind_point = {v.pos[0], v.pos[1], v.pos[2]};
    if (best < 0) h.bind_point = at;
    return h;
}
Vec3 hand_point(const FxHandBone& h, std::span<const JointRows> joints, const Mat4& world) {
    if (h.joint < 0 || std::size_t(h.joint) >= joints.size()) return transform_point(world, {});
    const JointRows& r = joints[std::size_t(h.joint)];
    const Vec3 p = h.bind_point;
    const Vec3 posed{r.r[0][0] * p.x + r.r[0][1] * p.y + r.r[0][2] * p.z + r.r[0][3], r.r[1][0] * p.x + r.r[1][1] * p.y + r.r[1][2] * p.z + r.r[1][3],
                     r.r[2][0] * p.x + r.r[2][1] * p.y + r.r[2][2] * p.z + r.r[2][3]};
    return transform_point(world, posed);
}

// ---------------------------------------------------------------- the frame
void Effects::set_quality(int q) { quality_ = std::clamp(q, 0, 3); }

void Effects::begin(const Camera& cam, double now, const Terrain* ground) {
    cam_ = cam, ground_ = ground;
    dt_ = float(std::clamp(now - last_, 0.0, 0.1));
    last_ = now_ = now;
    t_ = float(std::fmod(now, 10'000.0));
    sprites_.clear(), verts_.clear(), idx_.clear(), solid_v_.clear(), solid_i_.clear(), decals_.clear(), decal_pics_.clear(), decal_blend_.clear();
    items_.clear(), groups_.clear(), labels_.clear(), label_at_.clear();
    stats_ = {};
    boxes_.clear();
}

float Effects::ground(float x, float z) const { return ground_ ? ground_->height(x, z) : 0.f; }

Vec3 Effects::to_eye(Vec3 p) const {
    if (cam_.ortho) return Vec3{cam_.view.m[2], cam_.view.m[6], cam_.view.m[10]};  // (the view's +z: towards the eye)
    return normalize(cam_.eye - p);
}

void Effects::group(Vec3 anchor) {
    const Vec3 fwd{-cam_.view.m[2], -cam_.view.m[6], -cam_.view.m[10]};
    groups_.push_back({dot(anchor - cam_.eye, fwd), std::uint32_t(items_.size()), 0});
}

void Effects::push_item(bool geom, FxBlend b, int picture, std::uint32_t first, std::uint32_t count) {
    if (groups_.empty()) group({});
    Group& g = groups_.back();
    if (g.count > 0) {
        Item& last = items_.back();
        if (last.geom == geom && last.blend == b && last.picture == picture && last.first + last.count == first) {
            last.count += count;
            return;
        }
    }
    items_.push_back({geom, b, picture, first, count});
    ++g.count;
}

// ---------------------------------------------------------------- billboards
void Effects::set_units(std::span<const FxUnit> units) {
    boxes_.clear();
    const Vec3 fwd{-cam_.view.m[2], -cam_.view.m[6], -cam_.view.m[10]}, right{cam_.view.m[0], cam_.view.m[4], cam_.view.m[8]};
    for (const FxUnit& u : units) {
        float fx = 0, fy = 0, tx = 0, ty = 0, rx = 0, ry = 0;
        if (!cam_.to_screen(u.foot, fx, fy) || !cam_.to_screen(u.top, tx, ty) || !cam_.to_screen(u.foot + right * u.radius, rx, ry)) continue;
        const float w = std::max(6.f, std::abs(rx - fx));
        const float x0 = fx - w, x1 = fx + w, y0 = std::min(fy, ty) - w * 0.3f, y1 = std::max(fy, ty) + w * 0.3f;
        boxes_.push_back({(x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (x1 - x0) * 0.5f, (y1 - y0) * 0.5f,
                          dot((u.foot + u.top) * 0.5f - cam_.eye, fwd)});
    }
}

float Effects::cover(Vec3 p) const {
    if (boxes_.empty()) return 1.f;
    float sx = 0, sy = 0;
    if (!cam_.to_screen(p, sx, sy)) return 1.f;
    const Vec3 fwd{-cam_.view.m[2], -cam_.view.m[6], -cam_.view.m[10]};
    const float depth = dot(p - cam_.eye, fwd);
    float k = 1.f;
    for (const UnitBox& b : boxes_) {
        if (depth > b.depth) continue;  // (behind the body: the depth test already hides it)
        // [U-778] Outside 1.15 half extents the fade is exactly zero.
        // Leave a margin for rounding and skip both divisions in open space.
        const float dx = std::abs(sx - b.cx), dy = std::abs(sy - b.cy);
        if (dx > b.hx * 1.16f || dy > b.hy * 1.16f) continue;
        const float nd = std::max(dx / b.hx, dy / b.hy);
        const float e = std::clamp((1.15f - nd) / 0.45f, 0.f, 1.f);  // soft at the edge
        k = std::min(k, 1.f - 0.65f * e * e * (3 - 2 * e));  // [final-look] (was 0.55: down to 35 %)
    }
    return k;
}

FxColor Effects::tinted(FxColor c) const {  // [U-720]
    if (!tint_.on) return c;
    const float r = float(c.r), g = float(c.g), b = float(c.b);
    const float y = 0.299f * r + 0.587f * g + 0.114f * b, i = 0.596f * r - 0.274f * g - 0.322f * b, q = 0.211f * r - 0.523f * g + 0.312f * b;
    if (tint_.grey) {  // a grey tone: its own luminance in the accent's colour, 38 % of the way
        const FxColor a = tint_.accent;
        const float ay = std::max(1.f, 0.299f * float(a.r) + 0.587f * float(a.g) + 0.114f * float(a.b)), k = std::clamp(y / ay, 0.15f, 1.8f);
        return {u8(r + (float(a.r) * k - r) * 0.38f), u8(g + (float(a.g) * k - g) * 0.38f), u8(b + (float(a.b) * k - b) * 0.38f), c.a};
    }
    if (std::hypot(i, q) < 22.f) return c;  // (white, grey, ink: stay)
    const float i2 = i * tint_.cs - q * tint_.sn, q2 = i * tint_.sn + q * tint_.cs;
    return {u8(y + 0.956f * i2 + 0.621f * q2), u8(y - 0.272f * i2 - 0.647f * q2), u8(y - 1.106f * i2 + 1.703f * q2), c.a};
}

void Effects::sprite(const FxSprite& sp) {
    if (!particles_ && (sp.shape == FxShape::Spark || sp.shape == FxShape::Fleck || sp.shape == FxShape::Puff)) return;
    if (surfaces_ && (sp.shape == FxShape::Glow || sp.shape == FxShape::Star || sp.shape == FxShape::Flame)) return;
    material_sprite(sp);
}

void Effects::material_sprite(const FxSprite& sp) {
    if (clip_pieces_) {  // [U-726] (a look laid over a shape that is no disc)
        const Circle at{std::int32_t(sp.at.x), std::int32_t(sp.at.z), clip_margin_};
        if (clip_poly_ && clip_poly_->n ? !contains(*clip_poly_, at.x, at.y) && !touches(*clip_poly_, at) : !touches(*clip_pieces_, at)) return;
    }
    FxSprite s = sp;
    s.col = tinted(s.col), s.col2 = tinted(s.col2);  // [U-720]
    if (fading_) {  // [U-682]
        const float k = cover(s.at);
        s.col.a = std::uint8_t(float(s.col.a) * k), s.col2.a = std::uint8_t(float(s.col2.a) * k);
    }
    GpuSprite g{};
    put4(g.pos, s.at.x, s.at.y, s.at.z, s.size);
    put4(g.axis, s.axis.x, s.axis.y, s.axis.z, s.rot);
    put_col(g.col, s.col), put_col(g.col2, s.col2);
    g.info[0] = std::uint8_t(s.shape), g.info[1] = u8(s.soft / 4.f), g.info[2] = s.param, g.info[3] = std::uint8_t((s.flat ? 1 : 0) | (s.blend == FxBlend::Add ? 2 : 0));  // ([U-760])
    put4(g.extra, s.aspect, 0, 0, 0);
    sprites_.push_back(g);
    push_item(false, s.blend, -1, std::uint32_t(sprites_.size() - 1), 1);
}

// ---------------------------------------------------------------- strips: ribbons, trails, beams, bands
void Effects::material(const FxLayers& layers, const FxDecal& footprint, Vec3 origin, float dx, float dz,
                       float size, float age, bool looping, bool vertical, float opacity, float flight_radius) {
    if (age < 0 || !std::isfinite(age) || layers[0].picture < 0) return;
    float len = std::hypot(dx, dz);
    if (len < .001f) dx = 0, dz = 1;
    else dx /= len, dz /= len;
    for (const auto& layer : layers) {
        if (layer.picture < 0 || (!looping && age >= layer.duration)) continue;
        const float q = std::clamp(age / layer.duration, 0.f, 1.f);
        const float fade = looping ? 1.f : std::min(1.f, (1.f - q)*4.f);
        const bool star=layer.motion==LayerMotion::Star;
        const bool bullet=layer.motion==LayerMotion::Bullet;
        const bool blast=layer.motion==LayerMotion::Blast;
        const float flash=blast ? std::clamp(1.38f-3.4f*age,.09f,1.f) : 1.f;
        const FxColor color = fx_fade(layer.tint,fade*opacity*flash);
        const int frame = looping ? int(std::fmod(age * layer.fps, float(layer.frames))) :
                                    std::min(layer.frames - 1, int(age * layer.fps));
        const bool circuit = layer.motion == LayerMotion::Circuit;
        const bool ring = circuit || layer.motion == LayerMotion::Mist || layer.motion == LayerMotion::Pulse;
        if (layer.motion == LayerMotion::Arcs) {
            // The narrow ribbon is a horizontal flipbook. Each ray uses one
            // complete cell and runs outwards from the charged body.
            const auto first = std::uint32_t(idx_.size());
            for (int i=0; i<5; ++i) {
                const float a = i*kTau/5.f + .18f*std::sin(age*12.f+i);
                const Vec3 out{std::cos(a),0,std::sin(a)}, across{-out.z,0,out.x};
                const auto base = std::uint32_t(verts_.size());
                for (int j=0; j<4; ++j) {
                    const float t = float(j/2);
                    const Vec3 at = origin + out*(size*(.14f + t*(.48f+q*.34f))) +
                                    across*(size*.18f*(j%2 ? 1.f : -1.f)) +
                                    Vec3{0,(1.f-t)*94.f+9.f,0};
                    GpuVertex v{};
                    v.pos[0]=at.x; v.pos[1]=at.y; v.pos[2]=at.z;
                    v.uv[0] = (float((frame+i)%layer.frames)+t*.9999f)/float(layer.frames);
                    v.uv[1] = float(j%2);
                    v.info[0] = std::uint8_t(FxPattern::Picture);
                    v.info[3] = 1;
                    put_col(v.col,color);
                    verts_.push_back(v);
                }
                for (const int j : {0,1,2,2,1,3}) idx_.push_back(base+j);
            }
            push_item(true,layer.blend,layer.picture,first,std::uint32_t(idx_.size())-first);
            continue;
        }
        if (circuit) {
            const float beat = .5f + .5f*std::cos(age*15.708f);
            auto rim = fx_ring_decal(origin.x,origin.z,size,size*.989f);
            rim.fill = fx_fade(color,.26f + .3f*beat);
            rim.blend = FxBlend::Add;
            decal(rim);
            // Branches hold for a few frames, then jump to a new contact
            // around the live field. Keep the centre clear between pulses.
            const float step = std::floor(age*14.f);
            for (int j=0; j<3; ++j) {
                const float t = std::fmod(age*2.35f+.33333f*j,1.f);
                if (t > .54f) continue;
                const float a = j*kTau/3.f + std::floor(age*2.35f+.33333f*j)*2.39996f;
                const float x=std::cos(a), z=std::sin(a);
                const float strength = std::sin(t*5.81776f);
                std::array<Vec3,15> path{};
                for (int i=0; i<15; ++i) {
                    const float u = float(i)/14.f;
                    const float ripple = std::sin(3.14159f*u);
                    const float sideways = size*.103f*ripple*std::sin(step*3.1f+i*8.46f+j*13.f);
                    const float r = 28.f + (size*.94f-28.f)*u + 12.f*ripple*std::sin(i*4.37f+step*1.68f);
                    path[i]={origin.x+x*r-z*sideways, origin.y+8.f+79.f*(1.f-u)*(1.f-u)+
                             16.f*ripple*(1.f+std::sin(step*11.f+i*24.63f)), origin.z+z*r+x*sideways};
                }
                const auto white = fx_mix(color,{255,246,255,255},.76f);
                bolt_line(path,1.66f,fx_fade(color,.37f*strength),fx_fade(color,.77f*strength),
                          fx_fade(white,strength),true);
                const Vec3 fork = path[11] + Vec3{z*size*.14f,13.f,-x*size*.14f};
                const std::array<Vec3,4> branch{{path[7],path[8]+Vec3{z*21.f,9.f,-x*21.f},fork,
                                                fork+Vec3{39.f*x,-18.f,39.f*z}}};
                bolt_line(branch,.95f,fx_fade(color,.21f*strength),fx_fade(color,.54f*strength),
                          fx_fade(white,.65f*strength),true);
                material_sprite({.at=path.back(),.size=20.f,.col=fx_fade(color,strength),.shape=FxShape::Glow,.blend=FxBlend::Add});
            }
        }
        if (layer.motion == LayerMotion::Pulse) {
            for (int i=0; i<18; ++i) {
                const float a = i*2.39996f;
                const float t = std::min(1.f,q*(1.f+float(i%5)*.11f));
                const float r = size*(.27f + .71f*t);
                const auto p = origin + Vec3{r*std::cos(a), 10.f + (43.f + 8.f*(i%4))*std::sin(t*3.14159f), r*std::sin(a)};
                material_sprite({.at=p,.size=11.f*(1.f-t)+4.f,.col=fx_fade(color,1.f-t),.shape=FxShape::Glow,.blend=FxBlend::Add});
            }
        }
        // Texture-only flight art belongs at the height of the projectile.
        // Ground phases keep their actual disc, polygon or wave projection.
        const bool billboard = flight_radius > 0 && layer.mesh.empty() && layer.motion == LayerMotion::Fixed;
        if (layer.mesh.empty() && !billboard) {
            FxDecal d = footprint;
            if (layers[0].motion == LayerMotion::Blast && !blast)
                d = fx_disc_decal(origin.x,origin.z,size*1.08f);
            if (!d.n) continue;
            if (!looping && layer.motion == LayerMotion::Surge)
                d = fx_disc_decal(origin.x, origin.z, size*(.58f + 1.04f*q));
            if (!looping && layer.motion == LayerMotion::Strike)
                d = fx_disc_decal(origin.x, origin.z, size*(.7f + .3f*q));
            // In a portrait telegraph the end of the cast lies at the bottom of the texture.
            fx_fit_picture(d, layer.picture, vertical ? dz : dx, vertical ? -dx : dz, frame, layer.frames);
            d.fill = color;
            d.blend = layer.blend;
            decal(d);
            continue;
        }
        static constexpr FxMeshPoint quad[] = {
            {-1,1,0,0,0}, {-1,-1,0,0,1}, {1,1,0,1,0},
            {1,1,0,1,0}, {-1,-1,0,0,1}, {1,-1,0,1,1}
        };
        auto mesh = layer.mesh;
        if (billboard) mesh = quad;
        std::span<const FxMeshPoint> next_pose;
        float blend = 0;
        if (layer.motion == LayerMotion::Poses && layer.poses.size() > 1) {
            // The interval is one whole clip. Keep the final pose when the
            // projectile slightly outlasts it, including at a low tick rate.
            const float cursor = q * float(layer.poses.size() - 1);
            const auto idx = std::min(std::size_t(cursor), layer.poses.size() - 2);
            if (layer.poses[idx].size() == mesh.size() && layer.poses[idx+1].size() == mesh.size()) {
                mesh = layer.poses[idx];
                next_pose = layer.poses[idx+1];
                blend = cursor - float(idx);
            }
        }
        if (verts_.size() + mesh.size() > 262144) continue;
        const bool spin = layer.motion == LayerMotion::Spin;
        const float phase = layer.motion == LayerMotion::Mist ? -age*.72f : age*1.16f;
        const Vec3 direction = ring ? Vec3{std::cos(phase),0,std::sin(phase)} : Vec3{dx,0,dz};
        Vec3 up{0,1,0}, side{-direction.z,0,direction.x}, centre=origin;
        if (billboard) {
            const Vec3 eye = to_eye(centre);
            const Vec3 across = cross(direction, eye);
            side = length(across) > .001f ? normalize(across) : Vec3{cam_.view.m[0], cam_.view.m[4], cam_.view.m[8]};
            up = cross(eye, side);
        }
        const float span = billboard ? flight_radius : blast ? size*std::clamp(.24f+age*7.6f,.24f,1.f) :
                           star ? size : bullet ? std::clamp(size,54.f,110.f) :
                           spin ? std::clamp(size*.88f, 53.f, 91.f) :
                           layer.motion == LayerMotion::Pulse ? size*(.32f + .72f*(1.f-(1.f-q)*(1.f-q))) : size;
        if (ring) centre.y += layer.motion == LayerMotion::Mist ? 13.f : 7.f;
        if (blast) centre.y += 8.f;
        if (star) {
            // Keep the native depth of the emitter. Face its star toward the
            // viewer even when the shot is travelling across the screen.
            const Vec3 eye=to_eye(centre);
            const Vec3 across=cross(Vec3{0,1,0},eye);
            if (length(across)>.001f) {
                side=normalize(across);
                up=normalize(cross(eye,side));
            }
            centre.y += 18.f;
            if (&layer==&layers.front()) {
                std::array<FxPoint,5> trail{};
                for (int j=0;j<5;++j) {
                    const float t=j*.25f;
                    trail[j]={centre-direction*(t*span*2.35f),span*(.29f-.26f*t),fx_fade(color,.55f*(1.f-t))};
                }
                ribbon(trail,FxBlend::Add,FxPattern::Glow);
            }
        }
        if (spin) {
            // Keep the tumbling blade broadside to the view, including on
            // diagonal throws. The missile centre follows the server path.
            centre.y += span*.64f;
            const Vec3 across = cross(direction, to_eye(centre));
            if (length(across) > .001f) {
                up = normalize(across);
                side = cross(direction, up);
            }
            std::array<FxPoint,5> trail{};
            for(int j=0;j<5;++j){
                const float t=float(j)*.25f;
                trail[j]={centre-direction*(t*span*2.7f),span*(.145f-.12f*t),
                          {178,202,214,std::uint8_t((1.f-t)*169.f)}};
            }
            ribbon(trail,FxBlend::Add,FxPattern::Streaks);
        }
        const float angle = spin ? -age*19.f : 0.f;
        const float cs = std::cos(angle), sn = std::sin(angle);
        const auto first = std::uint32_t(idx_.size());
        for (std::size_t j=0; j<mesh.size(); ++j) {
            auto p = mesh[j];
            if (!next_pose.empty())
                for (int axis=0; axis<3; ++axis) p[axis] = std::lerp(p[axis],next_pose[j][axis],blend);
            GpuVertex v{};
            const Vec3 forward = star ? to_eye(centre) : direction;
            const Vec3 at = centre + (side*p[0] + up*(cs*p[1]-sn*p[2]) - forward*(sn*p[1]+cs*p[2]))*span;
            v.pos[0] = at.x;
            v.pos[1] = at.y;
            v.pos[2] = at.z;
            v.uv[0] = (float(frame) + std::clamp(p[3], 0.f, .99999f)) / float(layer.frames);
            v.uv[1] = p[4];
            v.info[0] = std::uint8_t(FxPattern::Picture);
            v.info[3] = std::uint8_t(layer.blend == FxBlend::Add);
            put_col(v.col, color);
            idx_.push_back(std::uint32_t(verts_.size()));
            verts_.push_back(v);
        }
        push_item(true, layer.blend, layer.picture, first, std::uint32_t(idx_.size()) - first);
    }
}

void Effects::strip(std::span<const FxPoint> pts, std::span<const Vec3> sides, FxBlend blend, FxPattern pat, float shift, float u0, float soft, int picture) {
    const auto n = std::uint32_t(pts.size());
    if (n < 2) return;
    const auto base = std::uint32_t(verts_.size()), first = std::uint32_t(idx_.size());
    float u = u0, total = 0;
    for (std::uint32_t i = 1; i < n; ++i) total += length(pts[i].p - pts[i - 1].p);
    const std::uint8_t info[4] = {std::uint8_t(pat), u8(soft / 4.f), 0, std::uint8_t(blend == FxBlend::Add ? 1 : 0)};
    for (std::uint32_t i = 0; i < n; ++i) {
        if (i) u += length(pts[i].p - pts[i - 1].p);
        const Vec3 s = sides[i] * pts[i].half_w, c = pts[i].p + s * shift;
        for (int k = 0; k < 2; ++k) {
            GpuVertex v{};
            const Vec3 p = k ? c - s : c + s;
            v.pos[0] = p.x, v.pos[1] = p.y, v.pos[2] = p.z;
            if (pat == FxPattern::Picture) v.uv[0] = (total > 0 ? (u - u0) / total : 0) + u0, v.uv[1] = k ? 1.f : 0.f;  // (u0: how far it has scrolled, pictures)
            else v.uv[0] = u, v.uv[1] = k ? -1.f : 1.f;
            FxColor pc = tinted(pts[i].col);  // [U-720]
            if (fading_) pc.a = std::uint8_t(float(pc.a) * cover(pts[i].p));  // [U-682]
            put_col(v.col, pc);
            std::memcpy(v.info, info, 4);
            verts_.push_back(v);
        }
        if (i + 1 < n) {
            const std::uint32_t a = base + 2 * i;
            idx_.insert(idx_.end(), {a, a + 1, a + 2, a + 1, a + 3, a + 2});
        }
    }
    push_item(true, blend, picture, first, std::uint32_t(idx_.size()) - first);
}

void Effects::ribbon(std::span<const FxPoint> pts, FxBlend blend, FxPattern pat, float shift, float u0, float soft, int picture) {
    std::array<Vec3, 128> sides{};
    const std::size_t n = std::min<std::size_t>(pts.size(), sides.size());
    for (std::size_t i = 0; i < n; ++i) {  // each point's own across-direction: the mean of its segments, turned to the eye
        const Vec3 tg = pts[std::min(n - 1, i + 1)].p - pts[i ? i - 1 : 0].p;
        Vec3 s = cross(tg, to_eye(pts[i].p));
        sides[i] = length(s) > 1e-5f ? normalize(s) : Vec3{cam_.view.m[0], cam_.view.m[4], cam_.view.m[8]};
    }
    strip(pts.first(n), std::span<const Vec3>(sides.data(), n), blend, pat, shift, u0, soft, picture);
}

void Effects::band(std::span<const FxPoint> pts, Vec3 side, FxBlend blend, FxPattern pat, float soft) {
    std::array<Vec3, 128> sides{};
    const std::size_t n = std::min<std::size_t>(pts.size(), sides.size());
    std::fill_n(sides.begin(), n, normalize(side));
    strip(pts.first(n), std::span<const Vec3>(sides.data(), n), blend, pat, 0, 0, soft, -1);
}

void Effects::bolt_line(std::span<const Vec3> pts, float width, FxColor outer, FxColor inner, FxColor core, bool glow) {
    std::array<FxPoint, 64> p{};
    const std::size_t n = std::min<std::size_t>(pts.size(), p.size());
    const auto layer = [&](float w, FxColor c, FxBlend b, FxPattern pat) {
        for (std::size_t i = 0; i < n; ++i) p[i] = {pts[i], w, c};
        ribbon(std::span<const FxPoint>(p.data(), n), b, pat);
    };
    if (glow) {  // the soft look: wide soft glows of light, a white core
        layer(width * 4.f, outer, FxBlend::Add, FxPattern::Glow);
        layer(width * 1.8f, inner, FxBlend::Add, FxPattern::Glow);
    } else {  // the drawn look: flat bands of the same hue, darkest outside (no ink line)
        layer(width * 2.6f, outer, FxBlend::Alpha, FxPattern::Flat);
        layer(width * 1.7f, inner, FxBlend::Alpha, FxPattern::Flat);
    }
    layer(width * 0.75f, core, FxBlend::Alpha, FxPattern::Flat);
}

// ---------------------------------------------------------------- effect meshes
void Effects::tri(std::vector<GpuVertex>& vb, std::vector<std::uint32_t>& ib, Vec3 a, Vec3 b, Vec3 c, FxColor col, FxPattern pat, float ink_px, bool quad_uv,
                  std::array<float, 6> uv) {
    const Vec3 n = normalize(cross(b - a, c - a));
    const auto base = std::uint32_t(vb.size());
    if (!quad_uv) uv = {1, 0, 0, 1, 0, 0};  // (barycentric: ink on every edge)
    const Vec3 p[3] = {a, b, c};
    for (int k = 0; k < 3; ++k) {
        GpuVertex v{};
        v.pos[0] = p[k].x, v.pos[1] = p[k].y, v.pos[2] = p[k].z;
        v.uv[0] = uv[std::size_t(2 * k)], v.uv[1] = uv[std::size_t(2 * k + 1)];
        put_col(v.col, tinted(col));  // [U-720]
        v.nrm[0] = std::int8_t(n.x * 127), v.nrm[1] = std::int8_t(n.y * 127), v.nrm[2] = std::int8_t(n.z * 127);
        v.info[0] = std::uint8_t(pat), v.info[2] = u8(ink_px);
        vb.push_back(v);
    }
    ib.insert(ib.end(), {base, base + 1, base + 2});
}

void Effects::quad(bool solid, Vec3 a, Vec3 b, Vec3 c, Vec3 d, FxColor col, FxPattern pat, float ink_px) {
    auto& vb = solid ? solid_v_ : verts_;
    auto& ib = solid ? solid_i_ : idx_;
    const auto first = std::uint32_t(ib.size());
    tri(vb, ib, a, b, c, col, pat, ink_px, true, {0, 0, 1, 0, 1, 1});
    tri(vb, ib, a, c, d, col, pat, ink_px, true, {0, 0, 1, 1, 0, 1});
    if (!solid) push_item(true, FxBlend::Alpha, -1, first, 6);
}

void Effects::rock(Vec3 base, float h, float w, Vec3 lean, float top, FxColor lit, FxColor mid, FxColor dark, int mark, float ink_px, float yaw) {
    if (h < 1) return;
    if (fading_) h *= 0.55f + 0.45f * (cover(base) - 0.45f) / 0.55f;  // [U-682] in front of a body: lower
    constexpr int kSides = 5;
    std::array<Vec3, kSides> lo{}, hi{};
    for (int i = 0; i < kSides; ++i) {  // an irregular five-sided prism, narrower at the top, leaning out
        const float a = yaw + float(i) / kSides * kTau + (i % 2 ? 0.25f : -0.1f), k = i % 2 ? 0.82f : 1.f;
        const Vec3 o{std::cos(a) * w * k, 0, std::sin(a) * w * k};
        lo[std::size_t(i)] = base + o - Vec3{0, 3, 0};
        hi[std::size_t(i)] = base + o * top + lean + Vec3{0, h, 0};
    }
    const FxPattern pat = ink_px > 0 ? FxPattern::Cel : FxPattern::Smooth;
    for (int i = 0; i < kSides; ++i) {
        const int j = (i + 1) % kSides;
        const Vec3 a = lo[std::size_t(i)], b = lo[std::size_t(j)], c = hi[std::size_t(j)], d = hi[std::size_t(i)];
        if (mark == 2) {  // a black stripe across the metal faces, 40 … 55 % up
            const Vec3 a1 = lerp(a, d, 0.40f), b1 = lerp(b, c, 0.40f), a2 = lerp(a, d, 0.55f), b2 = lerp(b, c, 0.55f);
            quad(true, a, b, b1, a1, mid, pat, ink_px), quad(true, a1, b1, b2, a2, fx_hex(0x2A2D33), pat, 0), quad(true, a2, b2, c, d, mid, pat, ink_px);
        } else {
            quad(true, a, b, c, d, i % 2 ? mid : fx_mix(mid, dark, 0.35f), pat, ink_px);
        }
    }
    const Vec3 tc = (hi[0] + hi[1] + hi[2] + hi[3] + hi[4]) * 0.2f + Vec3{0, h * 0.04f, 0};
    for (int i = 0; i < kSides; ++i)  // the lit top: a low cap; ink only round its outside
        tri(solid_v_, solid_i_, tc, hi[std::size_t((i + 1) % kSides)], hi[std::size_t(i)], lit, pat, ink_px, true, {0.5f, 0.5f, 0, 0.5f, 0, 0.5f});
    if (mark == 1) {  // a glowing lava crack up the face turned to the eye
        int best = 0;
        float bd = -2;
        for (int i = 0; i < kSides; ++i) {
            const Vec3 m = (lo[std::size_t(i)] + lo[std::size_t((i + 1) % kSides)]) * 0.5f - base;
            if (const float d = dot(normalize(Vec3{m.x, 0, m.z}), to_eye(base)); d > bd) bd = d, best = i;
        }
        const Vec3 a = lo[std::size_t(best)], b = lo[std::size_t((best + 1) % kSides)], c = hi[std::size_t((best + 1) % kSides)], d = hi[std::size_t(best)];
        const Vec3 out = normalize(cross(b - a, d - a)) * -1.5f;
        const Vec3 p0 = lerp(a, b, 0.3f) + out, p2 = lerp(d, c, 0.55f) + out, p1 = lerp(lerp(a, d, 0.5f), lerp(b, c, 0.5f), 0.6f) + out;
        const FxPoint glow[3] = {{p0, 2.4f, fx_hex(0xF34909)}, {p1, 2.4f, fx_hex(0xF34909)}, {p2, 2.4f, fx_hex(0xF34909)}};
        const FxPoint hot[3] = {{p0, 1.f, fx_hex(0xF1F763)}, {p1, 1.f, fx_hex(0xF1F763)}, {p2, 1.f, fx_hex(0xF1F763)}};
        ribbon(glow, FxBlend::Alpha), ribbon(hot, FxBlend::Add);
    }
}

void Effects::spike(Vec3 base, Vec3 tip, float w, FxColor lit, FxColor dark, float ink_px, bool solid) {
    // a tall thin four-sided spike: a lit and a dark side (the drawn look's two faces, by the light)
    if (fading_) tip = base + (tip - base) * (0.55f + 0.45f * (cover(base) - 0.45f) / 0.55f);  // [U-682]
    auto& vb = solid ? solid_v_ : verts_;
    auto& ib = solid ? solid_i_ : idx_;
    const auto first = std::uint32_t(ib.size());
    const Vec3 c[4] = {base + Vec3{w, -2, 0}, base + Vec3{0, -2, w}, base + Vec3{-w, -2, 0}, base + Vec3{0, -2, -w}};
    for (int i = 0; i < 4; ++i) tri(vb, ib, c[i], tip, c[(i + 1) % 4], i < 2 ? lit : dark, FxPattern::CelTri, ink_px, false);
    if (!solid) push_item(true, FxBlend::Alpha, -1, first, std::uint32_t(ib.size()) - first);
}

void Effects::shard(Vec3 c, Vec3 dir, float len, float wide, FxColor lit, FxColor dark, float ink_px, bool solid, FxPattern pat) {
    // [final-look] a long six-sided crystal: a pointed tip, a short stretch of straight sides, a shorter tail; every face has its own normal, so the
    // cel light shades it like a real solid from any camera (it was a flat four-sided diamond from above)
    auto& vb = solid ? solid_v_ : verts_;
    auto& ib = solid ? solid_i_ : idx_;
    const auto first = std::uint32_t(ib.size());
    const Vec3 d = normalize(dir);
    Vec3 s = cross(d, Vec3{0, 1, 0});
    s = length(s) > 1e-4f ? normalize(s) : Vec3{1, 0, 0};
    const Vec3 u = cross(s, d);
    const Vec3 tip = c + d * (len * 0.54f), tail = c - d * (len * 0.46f);
    constexpr int kN = 6;
    Vec3 fore[kN], aft[kN];
    for (int i = 0; i < kN; ++i) {
        const float a = float(i) * (6.2831853f / float(kN)) + 0.26f, rs = std::cos(a) * wide, ru = std::sin(a) * wide * 0.72f;  // (a little flat: broader than tall)
        fore[i] = c + d * (len * 0.2f) + s * rs + u * ru;
        aft[i] = c - d * (len * 0.14f) + s * (rs * 0.92f) + u * (ru * 0.92f);
    }
    for (int i = 0; i < kN; ++i) {
        const int j = (i + 1) % kN;
        const FxColor col = i < kN / 2 ? lit : fx_mix(lit, dark, 0.7f);  // (the upper faces bright, the lower ones dark; the cel light adds the rest)
        tri(vb, ib, tip, fore[j], fore[i], col, pat, ink_px, false);
        tri(vb, ib, fore[i], fore[j], aft[j], col, pat, ink_px, false), tri(vb, ib, fore[i], aft[j], aft[i], col, pat, ink_px, false);
        tri(vb, ib, tail, aft[i], aft[j], fx_mix(col, dark, 0.3f), pat, ink_px, false);
    }
    if (!solid) push_item(true, FxBlend::Alpha, -1, first, std::uint32_t(ib.size()) - first);
}

void Effects::boulder(Vec3 c, float r, float spin, std::uint32_t seed, FxColor col, float ink_px) {
    // a lumpy rock: an icosahedron with every corner pushed in or out a little, turning as it rolls
    static constexpr float kP = 1.618034f;
    static const Vec3 kV[12] = {{-1, kP, 0}, {1, kP, 0}, {-1, -kP, 0}, {1, -kP, 0}, {0, -1, kP}, {0, 1, kP}, {0, -1, -kP}, {0, 1, -kP}, {kP, 0, -1}, {kP, 0, 1}, {-kP, 0, -1}, {-kP, 0, 1}};
    static constexpr int kF[20][3] = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
                                      {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
    const Quat q = axis_angle({0.3f, 0.2f, 1}, spin);
    const Mat4 m = trs(c, q, {1, 1, 1});
    std::array<Vec3, 12> v{};
    for (int i = 0; i < 12; ++i) {
        const std::uint32_t h = seed * 2654435761u ^ std::uint32_t(i) * 2246822519u;
        const float k = r * (0.8f + 0.3f * float(h % 1000) / 1000.f) / 1.902f;
        v[std::size_t(i)] = transform_point(m, kV[i] * k);
    }
    for (const auto& f : kF) tri(solid_v_, solid_i_, v[std::size_t(f[0])], v[std::size_t(f[1])], v[std::size_t(f[2])], col, FxPattern::CelTri, ink_px, false);
}

void Effects::dome(Vec3 c, float r, FxColor col, float rim) {
    // a see-through ball (a shield, an orb): 12 × 8 faces, smooth light and a bright rim
    constexpr int kA = 12, kB = 8;
    const auto first = std::uint32_t(idx_.size()), base = std::uint32_t(verts_.size());
    for (int j = 0; j <= kB; ++j)
        for (int i = 0; i <= kA; ++i) {
            const float a = float(i) / kA * kTau, b = float(j) / kB * 3.14159265f;
            const Vec3 n{std::sin(b) * std::cos(a), std::cos(b), std::sin(b) * std::sin(a)};
            GpuVertex v{};
            const Vec3 p = c + n * r;
            v.pos[0] = p.x, v.pos[1] = p.y, v.pos[2] = p.z;
            put_col(v.col, col);
            v.nrm[0] = std::int8_t(n.x * 127), v.nrm[1] = std::int8_t(n.y * 127), v.nrm[2] = std::int8_t(n.z * 127);
            v.info[0] = std::uint8_t(FxPattern::Smooth), v.info[2] = u8(rim), v.info[1] = 2;
            verts_.push_back(v);
        }
    for (int j = 0; j < kB; ++j)
        for (int i = 0; i < kA; ++i) {
            const std::uint32_t a = base + std::uint32_t(j * (kA + 1) + i), b = a + 1, cc = a + kA + 1, d = cc + 1;
            idx_.insert(idx_.end(), {a, cc, b, b, cc, d});
        }
    push_item(true, FxBlend::Alpha, -1, first, std::uint32_t(idx_.size()) - first);
}

// ---------------------------------------------------------------- decals, labels, pictures
void Effects::decal(const FxDecal& d) {
    if (d.n <= 0 && d.shape != FxDecalShape::Box) return;
    if (clip_swap_ && clip_poly_ && d.shape == FxDecalShape::Circles) {  // [U-720] a look laid on a polygon: its ground decals are the polygon itself
        FxDecal p = fx_decal(*clip_poly_);
        p.look = d.look, p.blend = d.blend, p.fill = d.fill, p.edge = d.edge, p.edge_px = d.edge_px, p.age = d.age, p.seed = d.seed, p.q = d.q;
        return decal(p);
    }
    if (disc_cap_ > 0 && d.shape == FxDecalShape::Circles) {  // [U-720] a ring / pool / glow laid wider than the hitbox: no wider than it
        FxDecal c = d;
        for (int i = 0; i < c.n; ++i) c.pts[std::size_t(i)][2] = std::min(c.pts[std::size_t(i)][2], disc_cap_);
        const float cap = std::exchange(disc_cap_, 0.f);
        decal(c);
        disc_cap_ = cap;
        return;
    }
    GpuDecal g{};
    float lx = 1e30f, hx = -1e30f, lz = 1e30f, hz = -1e30f;
    const auto grow = [&](float x, float z, float r) { lx = std::min(lx, x - r), hx = std::max(hx, x + r), lz = std::min(lz, z - r), hz = std::max(hz, z + r); };
    switch (d.shape) {
        case FxDecalShape::Circles:
            for (int i = 0; i < d.n; ++i) grow(d.pts[std::size_t(i)][0], d.pts[std::size_t(i)][1], d.pts[std::size_t(i)][2]);
            break;
        case FxDecalShape::Polygon:
            for (int i = 0; i < d.n; ++i) grow(d.pts[std::size_t(i / 2)][std::size_t(i % 2 * 2)], d.pts[std::size_t(i / 2)][std::size_t(i % 2 * 2 + 1)], 0);
            break;
        case FxDecalShape::Ring: grow(d.pts[0][0], d.pts[0][1], d.pts[0][2]); break;
        case FxDecalShape::Box: grow(0, 0, std::max(d.pts[0][0], d.pts[0][1])); break;
    }
    const float m = 6;  // (room for the edge line)
    const float cx = d.x + (lx + hx) / 2, cz = d.z + (lz + hz) / 2, hx2 = (hx - lx) / 2 + m, hz2 = (hz - lz) / 2 + m;
    // the ground's height range under it (samples about every three cells), with room for a slope between the samples
    float ylo = 1e30f, yhi = -1e30f;
    const int steps = std::clamp(int(std::max(hx2, hz2) / 96.f), 1, 6);
    for (int j = 0; j <= steps; ++j)
        for (int i = 0; i <= steps; ++i) {
            const float y = ground(cx - hx2 + 2 * hx2 * float(i) / float(steps), cz - hz2 + 2 * hz2 * float(j) / float(steps));
            ylo = std::min(ylo, y), yhi = std::max(yhi, y);
        }
    put4(g.box, cx, cz, hx2, hz2);
    put4(g.span, ylo - 40, yhi + 40, float(int(d.shape)), float(d.n));
    put_colf(g.fill, d.picture >= 0 ? d.fill : tinted(d.fill)), put_colf(g.edge, d.picture >= 0 ? d.edge : tinted(d.edge));  // [U-720]
    put4(g.p, float(int(d.look)), d.edge_px, d.age, d.seed);
    put4(g.q, d.q[0], d.q[1], d.q[2], d.q[3]);
    put4(g.pad, d.blend == FxBlend::Add ? 1.f : 0.f, 0, 0, 0);  // [U-760] (fx_out)
    // the shape's numbers from the box's middle
    const float ox = d.x - cx, oz = d.z - cz;
    put4(g.r, d.pic_half_len, d.pic_half_wide, d.pic_off + ox * d.q[0] + oz * d.q[1], d.pic_side_off - ox * d.q[1] + oz * d.q[0]);
    for (std::size_t i = 0; i < 12; ++i) {
        const auto& p = d.pts[i];
        if (d.shape == FxDecalShape::Polygon) put4(g.pts[i], p[0] + ox, p[1] + oz, p[2] + ox, p[3] + oz);
        else put4(g.pts[i], p[0] + ox, p[1] + oz, p[2], p[3]);
    }
    decals_.push_back(g);
    decal_pics_.push_back(d.picture);
    decal_blend_.push_back(d.blend);
}

void Effects::label(Vec3 at, std::string text, FxColor col, float alpha, float scale) {
    labels_.push_back({0, 0, std::move(text), col, alpha, scale});
    label_at_.push_back(at);
}

int Effects::picture(SDL_GPUTexture* t) {
    if (!t) return -1;
    pics_.push_back(t);
    return int(pics_.size()) - 1;
}

// ---------------------------------------------------------------- particles (as the old 2D look's: [U-503] embers, droplets, dust, wisps, sparks)
void Effects::spawn(Element el, SubElement sub, Vec3 at, float spread, float power, FxColor col) {
    if (!particles_) return;
    static constexpr std::size_t kCap[4] = {300, 1200, 3000, 7000};
    if (parts_.size() >= kCap[std::size_t(quality_)]) return;
    const auto rnd = [&] {
        rng_ = rng_ * 1664525u + 1013904223u;
        return float((rng_ >> 8) & 0xFFFFF) / float(0xFFFFF);
    };
    const float a = rnd() * kTau, d = spread * std::sqrt(rnd()), ang = rnd() * kTau, sp = (0.3f + rnd()) * power;
    Particle q{};
    q.p = {at.x + std::cos(a) * d, at.y, at.z + std::sin(a) * d};
    q.v = {std::cos(ang) * sp, 0, std::sin(ang) * sp};
    q.c = col, q.shape = FxShape::Glow;
    const FxColor white{255, 255, 255, 255};
    if (sub == SubElement::Lightning) {  // sparks: fast, short, white-hot
        q.p.y += 20 + rnd() * 40, q.v = q.v * 5, q.v.y = (rnd() - 0.3f) * 240, q.max = 0.18f + rnd() * 0.22f, q.size = 3 + rnd() * 3, q.gravity = 300, q.add = true;
        q.c = fx_mix(col, white, 0.6f), q.shape = FxShape::Spark;
    } else if (sub == SubElement::Ice) {  // ice crystals: glitter, fall
        q.p.y += 25 + rnd() * 50, q.v.y = 40 + rnd() * 70, q.max = 0.5f + rnd() * 0.5f, q.size = 2 + rnd() * 2, q.gravity = 260, q.add = true;
        q.c = fx_fade(fx_mix(col, white, 0.5f), 0.7f), q.shape = FxShape::Fleck;
    } else if (sub == SubElement::Steam) {  // steam: big soft puffs
        q.p.y += 10 + rnd() * 30, q.v.y = 30 + rnd() * 35, q.max = 0.8f + rnd() * 0.8f, q.size = 10 + rnd() * 12, q.grow = 18, q.c = fx_fade(col, 90.f / 255.f);
    } else if (sub == SubElement::Wood) {  // [U-709] leaves: thrown up a little, they turn and float down
        q.p.y += 10 + rnd() * 30, q.v.y = 50 + rnd() * 60, q.max = 0.8f + rnd() * 0.6f, q.size = 3 + rnd() * 3, q.gravity = 120;
        q.c = fx_mix(col, fx_hex(0x9AD45A), rnd() * 0.6f), q.shape = FxShape::Fleck;
    } else if (el == Element::Fire) {  // embers: rise, glow, shrink
        q.p.y += 8 + rnd() * 30, q.v.y = 60 + rnd() * 110, q.max = 0.45f + rnd() * 0.7f, q.size = 4 + rnd() * 5, q.grow = -4, q.add = true;
        q.c = fx_mix(col, fx_hex(0xFFD25A), rnd() * 0.7f);
    } else if (el == Element::Water) {  // droplets: thrown up, fall back
        q.p.y += 8 + rnd() * 25, q.v.y = 70 + rnd() * 110, q.max = 0.45f + rnd() * 0.4f, q.size = 3 + rnd() * 3, q.gravity = 420;
        q.c = fx_fade(fx_mix(col, fx_hex(0xE6F5FF), 0.35f), 220.f / 255.f), q.shape = FxShape::Disc;
    } else if (el == Element::Earth) {  // dust + small stones
        const bool stone = rnd() < 0.35f;
        q.p.y += 4 + rnd() * 12, q.v.y = stone ? 90 + rnd() * 110 : 12 + rnd() * 25, q.max = stone ? 0.5f + rnd() * 0.3f : 0.7f + rnd() * 0.7f;
        q.size = stone ? 3 + rnd() * 3 : 10 + rnd() * 10, q.grow = stone ? 0 : 14, q.gravity = stone ? 480 : 0;
        q.c = stone ? fx_mix(col, fx_hex(0x3C3228), 0.5f) : fx_fade(fx_mix(col, fx_hex(0x968264), 0.6f), 95.f / 255.f);
        q.shape = stone ? FxShape::Fleck : FxShape::Glow;
    } else if (el == Element::Air) {  // wisps: drift, pale
        q.p.y += 10 + rnd() * 45, q.v = q.v * 1.8f, q.v.y = 10 + rnd() * 20, q.max = 0.5f + rnd() * 0.6f, q.size = 6 + rnd() * 8, q.grow = 8, q.add = true;
        q.c = fx_fade(fx_mix(col, white, 0.7f), 110.f / 255.f);
    } else {  // physical: sparks
        q.p.y += 25 + rnd() * 30, q.v = q.v * 2, q.v.y = 40 + rnd() * 80, q.max = 0.25f + rnd() * 0.3f, q.size = 3 + rnd() * 3, q.gravity = 380, q.add = true;
        q.shape = FxShape::Spark;
    }
    q.life = q.max;
    parts_.push_back(q);
}

void Effects::burst(Element el, SubElement sub, Vec3 at, float spread, FxColor col, float power) {
    if (!particles_) return;
    static constexpr int kN[4] = {6, 14, 24, 36};
    const int n = int(float(kN[quality_]) * std::clamp(spread / 50.f, 0.5f, 3.f) * power);
    for (int i = 0; i < n; ++i) spawn(el, sub, at, spread, 90.f * power, col);
}

void Effects::trail(Element el, SubElement sub, Vec3 at, float radius, FxColor col, float boost) {
    if (!particles_) return;
    static constexpr float kRate[4] = {5, 12, 26, 44};  // a second, for a skill the size of a bolt; big areas give more ([U-557] few: no glitter)
    float want = kRate[quality_] * dt_ * boost * std::clamp(radius / 40.f, 0.6f, 5.f);
    const auto r = [&] {
        rng_ = rng_ * 1664525u + 1013904223u;
        return float((rng_ >> 8) & 0xFFFFF) / float(0xFFFFF);
    };
    while (want >= 1 || (want > 0 && r() < want)) spawn(el, sub, at, radius, 40.f, col), want -= 1;
}

void Effects::step_particles() {
    for (Particle& q : parts_) {
        q.life -= dt_;
        q.v.y -= q.gravity * dt_;
        q.p = q.p + q.v * dt_;
        q.size = std::max(0.5f, q.size + q.grow * dt_);
        const float g = ground(q.p.x, q.p.z);
        if (q.p.y < g) q.p.y = g, q.v = q.v * 0.3f, q.v.y = 0;
    }
    std::erase_if(parts_, [](const Particle& q) { return q.life <= 0; });
    stats_.particles = int(parts_.size());
}

// ---------------------------------------------------------------- the GPU side
namespace {
struct ShaderDef {
    const std::uint32_t* spv;
    std::size_t bytes;
    const char* msl;
    SDL_GPUShaderStage stage;
    Uint32 samplers, storage, uniforms;
};
#ifdef EM_R3D_MSL
#define EM_SH(name, stage, smp, sto, ubo) {shaders::k_##name, sizeof(shaders::k_##name), shaders::k_##name##_msl, stage, smp, sto, ubo}
#else
#define EM_SH(name, stage, smp, sto, ubo) {shaders::k_##name, sizeof(shaders::k_##name), nullptr, stage, smp, sto, ubo}
#endif
constexpr auto kV = SDL_GPU_SHADERSTAGE_VERTEX;
constexpr auto kF = SDL_GPU_SHADERSTAGE_FRAGMENT;
const ShaderDef kFxShaders[7] = {EM_SH(fx_sprite_vert, kV, 0, 0, 1), EM_SH(fx_sprite_frag, kF, 2, 0, 1), EM_SH(fx_geom_vert, kV, 0, 0, 1),
                                 EM_SH(fx_geom_frag, kF, 3, 0, 1),   EM_SH(fx_solid_frag, kF, 2, 0, 1),  EM_SH(fx_decal_vert, kV, 0, 1, 2),
                                 EM_SH(fx_decal_frag, kF, 3, 1, 1)};
#undef EM_SH
enum Kind : int { kSprite, kGeom, kSolid, kDecal };
}  // namespace

bool Effects::init(SDL_GPUDevice* dev, SDL_GPUTextureFormat color) {
    const SDL_GPUShaderFormat fmts = SDL_GetGPUShaderFormats(dev);
    const bool spirv = fmts & SDL_GPU_SHADERFORMAT_SPIRV;
    for (int i = 0; i < 7; ++i) {
        const ShaderDef& d = kFxShaders[i];
        SDL_GPUShaderCreateInfo info{};
        if (spirv) {
            info.code = reinterpret_cast<const Uint8*>(d.spv), info.code_size = d.bytes, info.format = SDL_GPU_SHADERFORMAT_SPIRV, info.entrypoint = "main";
        } else if (d.msl) {
            info.code = reinterpret_cast<const Uint8*>(d.msl), info.code_size = std::strlen(d.msl), info.format = SDL_GPU_SHADERFORMAT_MSL, info.entrypoint = "main0";
        } else {
            return false;
        }
        info.stage = d.stage, info.num_samplers = d.samplers, info.num_storage_buffers = d.storage, info.num_uniform_buffers = d.uniforms;
        sh_[i] = SDL_CreateGPUShader(dev, &info);
        if (!sh_[i]) return false;
    }
    dev_ = dev, color_ = color;
    return true;
}

void Effects::release() {
    if (!dev_) return;
    for (auto& [k, p] : pipes_)
        if (p) SDL_ReleaseGPUGraphicsPipeline(dev_, p);
    for (SDL_GPUShader* s : sh_)
        if (s) SDL_ReleaseGPUShader(dev_, s);
    for (SDL_GPUBuffer* b : {sprite_buf_, vert_buf_, idx_buf_, solid_vb_, solid_ib_, decal_buf_})
        if (b) SDL_ReleaseGPUBuffer(dev_, b);
    if (tb_) SDL_ReleaseGPUTransferBuffer(dev_, tb_);
    for (SDL_GPUTexture* t : pics_) SDL_ReleaseGPUTexture(dev_, t);
    pipes_.clear(), pics_.clear(), dev_ = nullptr;
}

SDL_GPUGraphicsPipeline* Effects::pipeline(int kind, FxBlend b, int samples) {
    const int key = kind | int(b) << 4 | samples << 8;
    if (auto it = pipes_.find(key); it != pipes_.end() && (it->second || now_ < pipe_retry_[key])) return it->second;  // ([U-670] a failed one: again after 1 s)
    SDL_GPUGraphicsPipelineCreateInfo pi{};
    SDL_GPUVertexBufferDescription buf{};
    SDL_GPUVertexAttribute at[6]{};
    Uint32 nat = 0;
    const auto attr = [&](Uint32 loc, SDL_GPUVertexElementFormat f, Uint32 off) { at[nat++] = {loc, 0, f, off}; };
    if (kind == kSprite) {
        pi.vertex_shader = sh_[0], pi.fragment_shader = sh_[1];
        buf = {0, sizeof(GpuSprite), SDL_GPU_VERTEXINPUTRATE_INSTANCE, 0};
        attr(0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(GpuSprite, pos)), attr(1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(GpuSprite, axis));
        attr(2, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(GpuSprite, col)), attr(3, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(GpuSprite, col2));
        attr(4, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4, offsetof(GpuSprite, info)), attr(5, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(GpuSprite, extra));
    } else if (kind == kGeom || kind == kSolid) {
        pi.vertex_shader = sh_[2], pi.fragment_shader = sh_[kind == kGeom ? 3 : 4];
        buf = {0, sizeof(GpuVertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        attr(0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(GpuVertex, pos)), attr(1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(GpuVertex, uv));
        attr(2, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(GpuVertex, col)), attr(3, SDL_GPU_VERTEXELEMENTFORMAT_BYTE4_NORM, offsetof(GpuVertex, nrm));
        attr(4, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4, offsetof(GpuVertex, info));
    } else {
        pi.vertex_shader = sh_[5], pi.fragment_shader = sh_[6];
    }
    pi.vertex_input_state.vertex_buffer_descriptions = &buf;
    pi.vertex_input_state.num_vertex_buffers = kind == kDecal ? 0 : 1;
    pi.vertex_input_state.vertex_attributes = at;
    pi.vertex_input_state.num_vertex_attributes = nat;
    pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pi.rasterizer_state.cull_mode = kind == kDecal ? SDL_GPU_CULLMODE_FRONT : SDL_GPU_CULLMODE_NONE;  // (a decal box: its back faces)
    pi.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pi.rasterizer_state.enable_depth_clip = kind != kDecal;
    pi.multisample_state.sample_count = SDL_GPUSampleCount(std::countr_zero(unsigned(samples)));
    pi.depth_stencil_state.enable_depth_test = kind != kDecal;
    pi.depth_stencil_state.enable_depth_write = kind == kSolid;
    pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;  // reversed depth
    SDL_GPUColorTargetDescription ct[2]{};
    ct[0].format = color_;
    if (kind != kSolid) {
        SDL_GPUColorTargetBlendState& bs = ct[0].blend_state;
        bs.enable_blend = true;
        // [U-760] the effects give colour × alpha (premultiplied; fx_out in fx.glsl): a see-through one lies over the picture as before; a
        // glowing one (FxBlend::Add) gives a smaller alpha, so its light is added and a little of the picture under it taken away: the sum
        // stays under white over bright ground
        bs.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        bs.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        bs.color_blend_op = bs.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        bs.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO, bs.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;  // (the picture stays opaque)
    }
    ct[1].format = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;  // (the opaque pass's second target: its depth values)
    pi.target_info.color_target_descriptions = ct;
    pi.target_info.num_color_targets = kind == kSolid ? 2 : 1;
    pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    pi.target_info.has_depth_stencil_target = true;
    SDL_GPUGraphicsPipeline* gp = gpu::pipeline(dev_, pi);
    if (!gp) pipe_retry_[key] = now_ + 1.0;
    pipes_[key] = gp;
    return gp;
}

void Effects::prepare(const Light& light) {
    end_tracks();
    // the marks of skills that ended fade out on the ground
    std::erase_if(marks_, [&](const Mark& m) { return now_ - m.t0 > m.dur; });
    for (const Mark& m : marks_) {
        const float q = float((now_ - m.t0) / m.dur);
        FxDecal d = m.d;
        if (m.flash) {  // an impact flash: the shape brightening out
            d.fill = fx_fade(fx_mix(m.col, {255, 255, 255, 255}, 0.35f), (1 - q) * 110.f / 255.f);
            d.edge = fx_fade(fx_mix(m.col, {255, 255, 255, 255}, 0.45f), (1 - q) * 230.f / 255.f), d.edge_px = 2;
        } else if (d.look == FxDecalLook::Frost) {  // a frost mark: pale, white cracks
            d.fill = fx_fade(fx_hex(0xC4E8FB), (1 - q) * 140.f / 255.f), d.edge = {};
        } else {  // a mark: darker (a scorch: broken by soot), fading
            d.fill = fx_fade(fx_mix(m.col, {0, 0, 0, 255}, d.look == FxDecalLook::Scorch ? 0.8f : 0.55f), (1 - q) * (d.look == FxDecalLook::Scorch ? 200.f : 120.f) / 255.f), d.edge = {};
        }
        decal(d);
    }
    // particles: each one sorted alone; the glowing ones drawn last, together (light adds up in any order)
    step_particles();
    // [U-778] Preserve both input orders without allocating a temporary
    // pointer array for the additive particles.
    bool additive = false;
    for (const Particle& q : parts_) {
        if (q.add) {
            additive = true;
            continue;
        }
        group(q.p);
        FxSprite s;
        s.at = q.p, s.size = q.size, s.col = fx_fade(q.c, std::min(1.f, q.life / q.max * 1.5f)), s.shape = q.shape, s.soft = 8;
        sprite(s);
    }
    if (additive) {
        groups_.push_back({-1e30f, std::uint32_t(items_.size()), 0});
        for (const Particle& q : parts_) {
            if (!q.add) continue;
            FxSprite s;
            s.at = q.p, s.size = q.size, s.col = fx_fade(q.c, std::min(1.f, q.life / q.max * 1.5f)), s.shape = q.shape, s.blend = FxBlend::Add, s.soft = 6;
            if (q.shape == FxShape::Spark) s.axis = normalize(q.v) * (q.size * 2.5f), s.size = q.size * 0.6f;
            sprite(s);
        }
    }
    // Far first. Equal-depth groups retain insertion order, without the
    // scratch allocation of stable_sort.
    auto& order = group_order_;
    order.resize(groups_.size());
    for (std::uint32_t i = 0; i < order.size(); ++i) order[i] = i;
    std::ranges::sort(order, [&](std::uint32_t a, std::uint32_t b) {
        return groups_[a].dist == groups_[b].dist ? a < b : groups_[a].dist > groups_[b].dist;
    });
    sorted_sprites_.clear(), sorted_idx_.clear(), runs_.clear();
    for (const std::uint32_t gi : order) {
        const Group& g = groups_[gi];
        for (std::uint32_t k = 0; k < g.count; ++k) {
            const Item& it = items_[g.first + k];
            const auto at = std::uint32_t(it.geom ? sorted_idx_.size() : sorted_sprites_.size());
            if (it.geom) sorted_idx_.insert(sorted_idx_.end(), idx_.begin() + it.first, idx_.begin() + it.first + it.count);
            else sorted_sprites_.insert(sorted_sprites_.end(), sprites_.begin() + it.first, sprites_.begin() + it.first + it.count);
            if (!runs_.empty()) {
                Run& r = runs_.back();
                if (r.geom == it.geom && r.blend == it.blend && r.picture == it.picture && r.first + r.count == at) {
                    r.count += it.count;
                    continue;
                }
            }
            runs_.push_back({it.geom, it.blend, it.picture, at, it.count});
        }
    }
    // decals: one draw per run of the same blend and picture
    decal_first_.clear();
    for (std::uint32_t i = 0; i < decals_.size(); ++i)
        if (i == 0 || decal_pics_[i] != decal_pics_[i - 1] || decal_blend_[i] != decal_blend_[i - 1]) decal_first_.push_back(i);
    // the labels' places on the screen
    labels_out_.clear();
    for (std::size_t i = 0; i < labels_.size(); ++i) {
        FxLabel l = labels_[i];
        if (cam_.to_screen(label_at_[i], l.x, l.y)) labels_out_.push_back(std::move(l));
    }
    // the frame's numbers (fx.glsl FxFrame)
    float* u = frame_u_;
    std::memcpy(u, cam_.view_proj.m, 64), std::memcpy(u + 16, cam_.inv_view_proj.m, 64);
    const Mat4& v = cam_.view;
    put4(u + 32, v.m[0], v.m[4], v.m[8], t_);
    put4(u + 36, v.m[1], v.m[5], v.m[9], quality_ >= 1 ? 1.f : 0.f);
    put4(u + 40, -v.m[2], -v.m[6], -v.m[10], cam_.ortho ? 1.f : 0.f);
    put4(u + 44, cam_.eye.x, cam_.eye.y, cam_.eye.z, 0);
    put4(u + 48, cam_.proj.m[10], cam_.proj.m[11], cam_.proj.m[14], cam_.proj.m[15]);
    put4(u + 52, cam_.w, cam_.h, 1.f / std::max(cam_.w, 1.f), 1.f / std::max(cam_.h, 1.f));
    put4(u + 56, 1.f / float(kMapUnits), 0, 0, 0);
    const Vec3 sd = normalize(light.sun_dir);
    put4(u + 60, sd.x, sd.y, sd.z, light.sun_up);
    put4(u + 64, light.sun_col.x, light.sun_col.y, light.sun_col.z, 0);
    put4(u + 68, light.sky_col.x, light.sky_col.y, light.sky_col.z, 0);
    // everything into one transfer buffer
    bytes_ = {std::uint32_t(sorted_sprites_.size() * sizeof(GpuSprite)), std::uint32_t(verts_.size() * sizeof(GpuVertex)), std::uint32_t(sorted_idx_.size() * 4),
              std::uint32_t(solid_v_.size() * sizeof(GpuVertex)),    std::uint32_t(solid_i_.size() * 4),                 std::uint32_t(decals_.size() * sizeof(GpuDecal))};
    std::uint32_t total = 0;
    for (const std::uint32_t b : bytes_) total += b;
    stats_.groups = int(groups_.size()), stats_.sprites = int(sorted_sprites_.size()), stats_.vertices = int(verts_.size()), stats_.solid_vertices = int(solid_v_.size());
    stats_.decals = int(decals_.size());
    if (!dev_ || total == 0) return;
    if (total > tb_cap_ || !tb_) {
        if (tb_) SDL_ReleaseGPUTransferBuffer(dev_, tb_);
        tb_cap_ = std::max(total, tb_cap_ * 2);
        const SDL_GPUTransferBufferCreateInfo tbi{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, tb_cap_, 0};
        if (!(tb_ = gpu::transfer(dev_, tbi))) tb_cap_ = 0;  // [U-670] (no effects this frame; made again next frame)
    }
    auto* dst = static_cast<std::uint8_t*>(gpu::map(dev_, tb_, true));
    if (!dst) return void(bytes_ = {});
    const void* src[6] = {sorted_sprites_.data(), verts_.data(), sorted_idx_.data(), solid_v_.data(), solid_i_.data(), decals_.data()};
    std::uint32_t at = 0;
    for (std::size_t i = 0; i < 6; ++i)
        if (bytes_[i]) std::memcpy(dst + at, src[i], bytes_[i]), at += bytes_[i];
    SDL_UnmapGPUTransferBuffer(dev_, tb_);
    SDL_GPUBuffer** bufs[6] = {&sprite_buf_, &vert_buf_, &idx_buf_, &solid_vb_, &solid_ib_, &decal_buf_};
    static constexpr SDL_GPUBufferUsageFlags kUse[6] = {SDL_GPU_BUFFERUSAGE_VERTEX, SDL_GPU_BUFFERUSAGE_VERTEX, SDL_GPU_BUFFERUSAGE_INDEX,
                                                        SDL_GPU_BUFFERUSAGE_VERTEX, SDL_GPU_BUFFERUSAGE_INDEX,
                                                        SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ};
    for (std::size_t i = 0; i < 6; ++i)
        if (bytes_[i] > caps_[i] || !*bufs[i]) {
            if (*bufs[i]) SDL_ReleaseGPUBuffer(dev_, *bufs[i]);
            caps_[i] = std::max({bytes_[i], caps_[i] * 2, 4096u});
            const SDL_GPUBufferCreateInfo bi{kUse[i], caps_[i], 0};
            if (!(*bufs[i] = gpu::buffer(dev_, bi))) caps_[i] = 0;
        }
    for (std::size_t i = 0; i < 6; ++i)
        if (bytes_[i] && !*bufs[i]) return void(bytes_ = {});  // [U-670] one could not be made: no effects this frame
}

void Effects::upload(SDL_GPUCopyPass* cp) {
    SDL_GPUBuffer* bufs[6] = {sprite_buf_, vert_buf_, idx_buf_, solid_vb_, solid_ib_, decal_buf_};
    std::uint32_t at = 0;
    for (std::size_t i = 0; i < 6; ++i) {
        if (bytes_[i] && bufs[i]) {
            const SDL_GPUTransferBufferLocation src{tb_, at};
            const SDL_GPUBufferRegion reg{bufs[i], 0, bytes_[i]};
            SDL_UploadToGPUBuffer(cp, &src, &reg, true);
        }
        at += bytes_[i];
    }
}

void Effects::draw_solid(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* rp, const Targets& t) {
    if (solid_i_.empty() || !bytes_[4]) return;
    SDL_GPUGraphicsPipeline* p = pipeline(kSolid, FxBlend::Alpha, t.samples);
    if (!p) return;
    SDL_BindGPUGraphicsPipeline(rp, p);
    SDL_PushGPUVertexUniformData(cmd, 0, frame_u_, sizeof(frame_u_));
    SDL_PushGPUFragmentUniformData(cmd, 0, frame_u_, sizeof(frame_u_));
    const SDL_GPUBufferBinding vb{solid_vb_, 0}, ib{solid_ib_, 0};
    SDL_BindGPUVertexBuffers(rp, 0, &vb, 1);
    SDL_BindGPUIndexBuffer(rp, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    const SDL_GPUTextureSamplerBinding tsb[2] = {{t.light, t.clamp}, {t.white, t.clamp}};
    SDL_BindGPUFragmentSamplers(rp, 0, tsb, 2);
    SDL_DrawGPUIndexedPrimitives(rp, std::uint32_t(solid_i_.size()), 1, 0, 0, 0);
    ++stats_.draws;
}

void Effects::draw_blended(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* rp, const Targets& t) {
    SDL_PushGPUVertexUniformData(cmd, 0, frame_u_, sizeof(frame_u_));
    SDL_PushGPUFragmentUniformData(cmd, 0, frame_u_, sizeof(frame_u_));
    const auto pic = [&](int id) { return id >= 0 && std::size_t(id) < pics_.size() ? pics_[std::size_t(id)] : t.white; };
    // the ground decals, in the order given (fills under their edges)
    if (bytes_[5] && decal_buf_) {
        SDL_BindGPUVertexStorageBuffers(rp, 0, &decal_buf_, 1);
        SDL_BindGPUFragmentStorageBuffers(rp, 0, &decal_buf_, 1);
        for (std::size_t k = 0; k < decal_first_.size(); ++k) {
            const std::uint32_t first = decal_first_[k], end = k + 1 < decal_first_.size() ? decal_first_[k + 1] : std::uint32_t(decals_.size());
            SDL_GPUGraphicsPipeline* p = pipeline(kDecal, decal_blend_[first], t.samples);
            if (!p) continue;
            SDL_BindGPUGraphicsPipeline(rp, p);
            const std::uint32_t fu[4] = {first, 0, 0, 0};
            SDL_PushGPUVertexUniformData(cmd, 1, fu, sizeof(fu));
            const SDL_GPUTextureSamplerBinding tsb[3] = {{t.depth, t.nearest}, {t.light, t.clamp}, {pic(decal_pics_[first]), t.clamp}};
            SDL_BindGPUFragmentSamplers(rp, 0, tsb, 3);
            SDL_DrawGPUPrimitives(rp, 36, end - first, 0, 0);
            ++stats_.draws;
        }
    }
    // the effects, far first
    for (const Run& r : runs_) {
        if (r.geom ? !bytes_[1] || !bytes_[2] : !bytes_[0]) continue;  // ([U-670] its buffers could not be made this frame)
        SDL_GPUGraphicsPipeline* p = pipeline(r.geom ? kGeom : kSprite, r.blend, t.samples);
        if (!p) continue;
        SDL_BindGPUGraphicsPipeline(rp, p);
        if (r.geom) {
            const SDL_GPUBufferBinding vb{vert_buf_, 0}, ib{idx_buf_, 0};
            SDL_BindGPUVertexBuffers(rp, 0, &vb, 1);
            SDL_BindGPUIndexBuffer(rp, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            const SDL_GPUTextureSamplerBinding tsb[3] = {{t.depth, t.nearest}, {t.light, t.clamp}, {pic(r.picture), t.clamp}};
            SDL_BindGPUFragmentSamplers(rp, 0, tsb, 3);
            SDL_DrawGPUIndexedPrimitives(rp, r.count, 1, r.first, 0, 0);
        } else {
            const SDL_GPUBufferBinding vb{sprite_buf_, r.first * std::uint32_t(sizeof(GpuSprite))};
            SDL_BindGPUVertexBuffers(rp, 0, &vb, 1);
            const SDL_GPUTextureSamplerBinding tsb[2] = {{t.depth, t.nearest}, {t.light, t.clamp}};
            SDL_BindGPUFragmentSamplers(rp, 0, tsb, 2);
            SDL_DrawGPUPrimitives(rp, 6, r.count, 0, 0);
        }
        ++stats_.draws;
    }
}

}  // namespace em::r3d
