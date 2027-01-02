#pragma once
// [U-667] Phase C of the one 3D renderer (docs/RENDER3D.md section 7): skill effects as real 3D geometry in the renderer's own pass.
//   - solid effect meshes (rocks, ice spikes and shards, boulders) are drawn WITH the opaque world (they hide and are hidden, cel faces
//     with an ink edge), so the soft particles and decals after them see them too;
//   - then one blended pass over that picture (its depth tested, not written): ground decals first (telegraphs, exact hitboxes, sweet
//     spots, marks, pools, twisting ground: painted on the ground the opaque pass drew, never cut by the camera), then the effects back
//     to front (each effect's own layers in the order they were given: the drawn look is painted like the 2D one), alpha or additive;
//     billboards and particles (instanced quads that face the eye, soft where they meet the ground), ribbons / trails (strips along a
//     path, width and colour over their length, scrolling patterns), lightning beams, see-through meshes (shields, walls of wind).
// Everything moves on the real time given to Renderer::begin, every frame (no stepping, U-665). The description table that turns the
// server's effects (net::NetFx: kind × element / sub-element, the drawn or soft look, the five "Look of skills" levels, own pictures)
// into these primitives is Effects::add (effects_looks.cpp).
//
// The game calls per frame (between Renderer::begin and Renderer::end):
//   fx.set_hands(...)                        the casters' hand points (U-632: projectiles leave the hand, not the feet)
//   fx.add(netfx, view, own, poly)           every effect the server sent (the size of its look already applied, U-538)
//   fx.marked(...), fx.storm(...), fx.hit(...), fx.label(...), fx.comet(...)   the rest of what effects drew in 2D
//   after end(): fx.screen_labels()          the labels' places on the screen (the HUD writes them)
#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/elements.hpp"
#include "render3d/anim.hpp"
#include "render3d/camera.hpp"

namespace em {
struct Shape;
struct Poly;
struct FxScript;
}  // namespace em
namespace em::net {
struct NetFx;
struct NetFxPoly;
}  // namespace em::net

namespace em::r3d {

class Terrain;
struct Light;

// a colour as the 2D look gave it (sRGB bytes + alpha)
struct FxColor {
    std::uint8_t r = 255, g = 255, b = 255, a = 255;
};
[[nodiscard]] constexpr FxColor fx_hex(std::uint32_t rgb, std::uint8_t a = 255) { return {std::uint8_t(rgb >> 16), std::uint8_t(rgb >> 8), std::uint8_t(rgb), a}; }
[[nodiscard]] FxColor fx_mix(FxColor a, FxColor b, float t);  // t = 0 … 1 towards b (alpha too)
[[nodiscard]] FxColor fx_fade(FxColor c, float k);            // alpha × k

enum class FxBlend : std::uint8_t { Alpha, Add };

// ---- billboards and particles
enum class FxShape : std::uint8_t { Glow, Disc, Ring, Flame, Star, Puff, Spark, Fleck };
struct FxSprite {
    Vec3 at;                          // its middle (units)
    float size = 10;                  // half width (units)
    FxColor col, col2{0, 0, 0, 0};    // Star: col2 = its thin edge; Puff: col2 = its shadow crescent
    FxShape shape = FxShape::Glow;
    FxBlend blend = FxBlend::Alpha;
    Vec3 axis{};                      // ≠ 0: long along this world direction (half its length; Flame: from the round end to the tip)
    float rot = 0, aspect = 1;        // facing the eye: turned on the screen (radians), height / width; flat: its yaw
    float soft = 0;                   // units over which it fades into the ground / a model (soft particles; 0 = a hard edge)
    std::uint8_t param = 0;           // Star: points; Ring: its hole (0 … 255 of the radius); Puff: 1 = a lit crescent too
    bool flat = false;                // lies on the ground plane
};
// a flame / drop as the 2D look drew it: its round end at `c` (radius rw), its point at `tip`
[[nodiscard]] FxSprite fx_flame(Vec3 c, Vec3 tip, float rw, FxColor col, FxBlend blend = FxBlend::Alpha);

// ---- ribbons, trails, beams, meshes
enum class FxPattern : std::uint8_t { Flat, Streaks, Glow, Cel, CelTri, Smooth, Picture, Dashes };
struct FxPoint {
    Vec3 p;
    float half_w = 4;
    FxColor col;
};

// ---- ground decals
enum class FxDecalShape : std::uint8_t { Circles, Polygon, Ring, Box };
enum class FxDecalLook : std::uint8_t { Plain, Glow, Scorch, Frost, Cracks, Marked, Twist, LavaPool, WaterPool, Rings, Picture, Storm, Altar, Web, Hitbox, Sweet };
struct FxDecal {
    FxDecalShape shape = FxDecalShape::Circles;
    FxDecalLook look = FxDecalLook::Plain;
    FxBlend blend = FxBlend::Alpha;
    float x = 0, z = 0;                     // its middle (units; the shape's numbers are from here)
    std::array<std::array<float, 4>, 12> pts{};  // circles: x, z, r; polygon: corners in pairs (x0, z0, x1, z1); ring: x, z, R, hole
    int n = 0;                              // circles / corners
    FxColor fill{255, 255, 255, 0}, edge{255, 255, 255, 0};
    float edge_px = 0;                      // the edge line (pixels)
    float age = 0;                          // seconds (animated looks)
    float seed = 0;
    std::array<float, 4> q{};               // the look's numbers (effects.cpp FxDecalLook notes)
    int picture = -1;                       // Picture: Effects::picture id, laid over the shape's box along q[0], q[1] (fx_fit_picture)
    float pic_half_len = 0, pic_half_wide = 0, pic_off = 0, pic_side_off = 0;
};
// the exact hitbox as a decal: a union of circles (the server's Shape), a polygon (Poly), a ring, a disc
[[nodiscard]] FxDecal fx_decal(const Shape& s);
[[nodiscard]] FxDecal fx_decal(const Poly& p);
[[nodiscard]] FxDecal fx_ring_decal(float x, float z, float r, float hole);
// [U-639] a picture laid over the decal's shape along (dx, dz): the shape's own box in that direction (as the 2D fill_shape_picture)
void fx_fit_picture(FxDecal& d, int picture, float dx, float dz, int frame, int frames);
[[nodiscard]] FxDecal fx_disc_decal(float x, float z, float r);

// ---- U-632: where a projectile starts — the caster's hand
struct FxHand {
    Vec3 at;                  // the hand (units, world)
    std::uint8_t team = 0;
    int champ = -1;           // [U-684] whose hand (the champion's number): its own autoattack leaves exactly this one
};
// a model's hand: the arm joint and, in its bind space, the arm's farthest point (the fist) — found once per model
struct FxHandBone {
    int joint = -1;
    Vec3 bind_point;
};
[[nodiscard]] FxHandBone find_hand(const ModelData& m, std::string_view arm = "armR");
// where that hand is now: the posed joints (evaluate) and the model's placement
[[nodiscard]] Vec3 hand_point(const FxHandBone& h, std::span<const JointRows> joints, const Mat4& world);

// [U-720] a skill's own hue (the champion maker's vis.colour, else its champion's): how the look's colours are turned
struct FxTint {
    bool on = false, grey = false;  // grey: a palette with no hue of its own (metal, steam): its tones are coloured towards the accent
    float cs = 1, sn = 0;           // the turn in the IQ plane (cosine, sine)
    FxColor accent{};
};

// ---- the description table's inputs (Options and the view of this frame)
struct FxView {
    int level = 4;               // "Look of skills": 0 flat, 1 core, 2 + glow, 3 full, 4 the best (drawn or soft)
    bool drawn = true;           // the best level: the drawn (cel) look, else the soft one (Options / fx/style.txt)
    bool dev = false;            // the developer view: flat shapes at their real size and every hitbox's outline
    bool hitbox_line = false;    // a bright line of the real hitbox over the best look (a test: EM_HITBOX_LINE; the best look always has its thin edge)
    bool glow = true;            // every skill lights the ground round it
    bool particles = true;
    float comet = 0;             // the comet: 1 = its power is on (bigger, whiter fire)
    double tick = 0;             // [U-726] the server's tick of this frame (a fraction between two): the shapes' wobble clock, as the sim's
};
// A pack may provide up to two layers per action, with an optional textured mesh.
using FxMeshPoint = std::array<float,5>;   // right, up, forward, u, v
enum class LayerMotion : std::uint8_t { Fixed, Spin, Circuit, Strike, Surge, Pulse, Mist, Arcs, BladeTrail, Star, Blast, Bullet, Lob, Poses };
struct FxLayer {
    int picture = -1;
    int frames = 1, fps = 1;
    float duration = .4f;
    FxColor tint{};
    FxBlend blend = FxBlend::Alpha;
    std::span<const FxMeshPoint> mesh{};
    float below = 0;  // local distance from the missile axis to its lowest vertex
    LayerMotion motion = LayerMotion::Fixed;
    // Grounded vertex animation. Includes the initial mesh and preserves UVs.
    std::span<const std::span<const FxMeshPoint>> poses{};
};
using FxLayers = std::array<FxLayer,2>;
struct FxOwn {                   // [U-639] the skill's own picture (Options: own pictures; the champion pack's skills/ sheet)
    int picture = -1;            // Effects::picture id, -1 = none
    int frames = 1, fps = 12, mode = 0;  // SkillDef::Visual: mode 0 loops, 1 once over its life, 2 loops and grows with its life
    std::uint8_t auto_look = 0;  // [U-684] an autoattack's AutoLook (game/content.hpp; 0 = by its sub-element)
    FxLayers layers{};
    FxLayers formation{};  // Optional repeated meshes along a rectangular front.

};
struct FxUnit {                  // [U-682] a unit's body (the capsule from its feet to its head): the skills' effects fade over it
    Vec3 foot, top;
    float radius = 0;
};
struct FxLabel {                 // a label over the world (the HUD writes it where screen_labels() says)
    float x = 0, y = 0;          // pixels (its middle, the bottom of the text)
    std::string text;
    FxColor col;
    float alpha = 1, scale = 1;
};

class Effects {
public:
    Effects() = default;
    Effects(const Effects&) = delete;
    Effects& operator=(const Effects&) = delete;

    // ---- quality: 0 … 3 (particles, the number of flames / rocks, soft particles from 1)
    void set_quality(int q);
    // Effects drawn as coherent animated surfaces need no particle emitter.
    void set_animation_style(bool sheets, bool particles) {
        surfaces_ = sheets;
        particles_ = particles && !sheets;
        if (!particles_) parts_.clear();
    }

    // ---- primitives (between Renderer::begin and end)
    void group(Vec3 anchor);     // what follows is one effect, sorted as one by this point's distance (its own layers keep their order)
    void sprite(const FxSprite& s);
    // A light bound to a material is part of the authored effect even in sheet mode.
    void material_sprite(const FxSprite& s);
    // a strip through the points facing the eye (shift: the band's middle moved across it, × its half width; u0: where its pattern
    // starts, in units — a Picture: how many pictures it has scrolled, the picture laid once along the whole strip)
    void ribbon(std::span<const FxPoint> pts, FxBlend blend, FxPattern pat = FxPattern::Flat, float shift = 0, float u0 = 0, float soft = 0, int picture = -1);
    // a strip lying on its path's own plane (no turning to the eye): a standing wall (side = up) or a band on the ground (side = across)
    void band(std::span<const FxPoint> pts, Vec3 side, FxBlend blend, FxPattern pat = FxPattern::Flat, float soft = 0);
    // lightning: a jagged line through the points in three layers (the outer and inner glow, the white core); glow = soft additive
    // glows (the soft look), else flat bands (the drawn look)
    void bolt_line(std::span<const Vec3> pts, float width, FxColor outer, FxColor inner, FxColor core, bool glow = false);
    // solid meshes (drawn with the opaque world): a rock prism, an ice spike, a crystal / shard, a lumpy boulder
    //   mark: 0 none, 1 a glowing lava crack, 2 a black metal stripe
    void rock(Vec3 base, float h, float w, Vec3 lean, float top, FxColor lit, FxColor mid, FxColor dark, int mark, float ink_px, float yaw = 0);
    void spike(Vec3 base, Vec3 tip, float w, FxColor lit, FxColor dark, float ink_px, bool solid = true);
    void shard(Vec3 c, Vec3 dir, float len, float wide, FxColor lit, FxColor dark, float ink_px, bool solid = true, FxPattern pat = FxPattern::CelTri);
    void boulder(Vec3 c, float r, float spin, std::uint32_t seed, FxColor col, float ink_px);
    void dome(Vec3 c, float r, FxColor col, float rim);  // see-through (a shield, an orb)
    void decal(const FxDecal& d);
    void label(Vec3 at, std::string text, FxColor col, float alpha = 1, float scale = 1);
    // particles of a bending (as the 2D Particles: sparks, ice glitter, steam, embers, droplets, dust, wisps)
    void burst(Element el, SubElement sub, Vec3 at, float spread, FxColor col, float power = 1);
    void trail(Element el, SubElement sub, Vec3 at, float radius, FxColor col, float boost = 1);
    int picture(SDL_GPUTexture* t);  // a skill's own picture (made by Renderer::fx_picture) → its id

    // ---- the description table (effects_looks.cpp)
    void material(const FxLayers& layers, const FxDecal& footprint, Vec3 origin, float dx, float dz,
                  float size, float age, bool looping, bool vertical = false, float opacity = 1, float flight_radius = 0);
    void set_hands(std::span<const FxHand> hands);
    // [U-682] the units' bodies on the screen (after begin): what a skill draws in front of a body gets see-through there (down to ~45 %,
    // soft at the box's edge), so no effect hides the unit under it; rocks and spikes in front of a body stand lower
    void set_units(std::span<const FxUnit> units);
    // one effect the server sent, as the Options want it ([U-538] the size of its look already applied to radius / width / length)
    void add(const net::NetFx& f, const FxView& v, const FxOwn& own = {}, const net::NetFxPoly* poly = nullptr,
             const net::NetFx* hitbox = nullptr);
    void marked(float x, float z, float r, SubElement sub, bool weak_point = false);
    void storm(float x, float z, float r);                       // [U-562] a stormy place: a dark shadow and slanting rain
    void hit(Vec3 at, float size, FxColor col, float age, std::uint32_t seed);  // [U-633] a unit is hit (its middle, its size)
    // [U-684] an autoattack lands: the impact of its look (AutoLook), and for a melee one the swing's arc over the target (dir: from the
    // attacker to the target on the ground)
    void auto_impact(std::uint8_t look, Vec3 at, Vec3 dir, float size, bool melee, float age, std::uint32_t seed);
    void comet(float q);                                         // [U-565] the comet under the classic camera (q: 0 … 1, 1 = its power is on)
    void twist(const net::NetFx& f);                             // [U-561] twisting ground (add() calls it for its fields)
    void chain(Vec3 a, Vec3 b, FxColor col, bool links);         // [U-456][U-524] a tether / a grapple
    void shield(Vec3 at, float r, FxColor col);                  // a unit's shield
    // [U-639] a swing being cast (a cone / line from the caster): where it will land, brighter as the hit comes (q 0 … 1), its sweet
    // spot, its own picture (its last frame) when it has one
    void windup(const Shape& s, const Shape* sweet, FxColor col, float q, int picture, float dx, float dz, int frames,
                const Poly* poly = nullptr, const Poly* sweet_poly = nullptr);

    // ---- after Renderer::end
    [[nodiscard]] const std::vector<FxLabel>& screen_labels() const { return labels_out_; }
    struct Stats {
        int groups = 0, sprites = 0, vertices = 0, solid_vertices = 0, decals = 0, particles = 0, draws = 0;
    };
    [[nodiscard]] const Stats& stats() const { return stats_; }

    // ---- the renderer's side (renderer.cpp)
    bool init(SDL_GPUDevice* dev, SDL_GPUTextureFormat color);
    void release();
    void begin(const Camera& cam, double now, const Terrain* ground);
    void prepare(const Light& light);  // sort, build the GPU lists, fill the transfer buffer (before the copy pass)
    void upload(SDL_GPUCopyPass* cp);
    [[nodiscard]] bool has_solid() const { return !solid_i_.empty(); }
    [[nodiscard]] bool has_blended() const { return !runs_.empty() || !decals_.empty(); }
    struct Targets {
        SDL_GPUTexture *depth, *light, *white;  // the opaque pass's depth values, the light map, a white picture
        SDL_GPUSampler *clamp, *nearest;
        int samples;
    };
    void draw_solid(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* rp, const Targets& t);    // inside the opaque pass (2 colour targets)
    void draw_blended(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* rp, const Targets& t);  // the blended pass

private:
    struct GpuSprite {   // 64 bytes, the instance stream of fx_sprite.vert
        float pos[4], axis[4];
        std::uint8_t col[4], col2[4], info[4];
        float extra[4], pad;
    };
    struct GpuVertex {   // 32 bytes, fx_geom.vert
        float pos[3], uv[2];
        std::uint8_t col[4];
        std::int8_t nrm[4];
        std::uint8_t info[4];
    };
    struct GpuDecal {    // 320 bytes, fx_decal.glsl
        float box[4], span[4], fill[4], edge[4], p[4], q[4], r[4], pad[4], pts[12][4];
    };
    struct Item {        // a run of one kind inside a group: sprites, or geometry indices
        bool geom;
        FxBlend blend;
        int picture;
        std::uint32_t first, count;
    };
    struct Group {
        float dist;
        std::uint32_t first, count;  // items
    };
    struct Run {         // one draw of the blended pass
        bool geom;
        FxBlend blend;
        int picture;
        std::uint32_t first, count;
    };
    struct Particle {
        Vec3 p, v;
        float life, max, size, grow, gravity;
        FxColor c;
        FxShape shape;
        bool add;
    };
    // per effect id: when it was first seen and what the look keeps between frames
    struct Track {
        double born = 0, seen = 0;
        int team = -1;  // a reflection can keep its id and change team
        Vec3 start, hand;      // [U-632] its first point, the hand it left
        bool allow_hand = false, from_hand = false, burst_done = false, shatter_done = false;
        std::array<Vec3, 8> hist{};
        int nh = 0;
        float x = 0, z = 0, r = 0;   // its last place (the impact flash / mark when it vanishes)
        FxDecal shape{};             // its hitbox ([U-639] a swing's own shape): where its flash and mark lie
        FxColor col;
        std::uint8_t flash = 0, sub = 0;
        std::uint16_t mark_ms = 0;
        int picture = -1;
        bool solid_picture = false;
        double armed = -1;           // [U-726] when it was first seen landed (a blast's look plays from its hit, not from its telegraph)
    };
    struct Mark {               // an impact flash / a mark on the ground fading out
        FxDecal d;
        double t0, dur;
        bool flash;
        FxColor col;
    };

    struct UnitBox {
        float cx, cy, hx, hy, depth;  // [U-778] centre and half extents
    };
    std::vector<UnitBox> boxes_;
    bool fading_ = false;   // inside add(): the skill's own primitives fade over the bodies
    [[nodiscard]] float cover(Vec3 p) const;   // 1 = clear … ~0.45 = over a body
    void push_item(bool geom, FxBlend b, int picture, std::uint32_t first, std::uint32_t count);
    void strip(std::span<const FxPoint> pts, std::span<const Vec3> sides, FxBlend blend, FxPattern pat, float shift, float u0, float soft, int picture);
    void tri(std::vector<GpuVertex>& vb, std::vector<std::uint32_t>& ib, Vec3 a, Vec3 b, Vec3 c, FxColor col, FxPattern pat, float ink_px, bool quad_uv,
             std::array<float, 6> uv = {});
    void quad(bool solid, Vec3 a, Vec3 b, Vec3 c, Vec3 d, FxColor col, FxPattern pat, float ink_px);
    [[nodiscard]] float ground(float x, float z) const;
    [[nodiscard]] Vec3 to_eye(Vec3 p) const;
    void contact_cut(Vec3 at, float size, FxColor col, float age, float sign, bool melee);
    void spawn(Element el, SubElement sub, Vec3 at, float spread, float power, FxColor col);
    void step_particles();
    // [U-684] an autoattack's projectile in flight: its core, trail and extras by AutoLook (at: its place with the hand's glide, dir: along the ground)
    void auto_projectile(const net::NetFx& f, Track& tr, Vec3 at, Vec3 dir, std::uint8_t look);
    // the looks (effects_looks.cpp)
    void look_drawn(const net::NetFx& f, Track& tr, FxColor col, float age, Vec3 lift);
    void look_soft(const net::NetFx& f, Track& tr, FxColor col, float age, Vec3 lift);
    void look_plant(const net::NetFx& f, Track& tr, float age, Vec3 lift);  // [U-709] Wood in both looks: vines, shoots, leaves
    void look_levels(const net::NetFx& f, const FxScript& sc, const Shape& s, const FxScript& actual, const Shape& footprint,
                     const FxView& v, const FxOwn& own, Track& tr, FxColor col, float age);
    void sky_bolt(const net::NetFx& f, float age);
    void skill_object(const net::NetFx& f, FxColor col, float age);
    void fx_look(const net::NetFx& f, const FxScript& sc, const FxView& v, Track& tr,
                 const Shape& s, const FxScript& actual, const Shape& footprint, FxColor col);
    void edge(const net::NetFx& f, const FxScript& sc, const Shape& s, const FxView& v, FxColor col);  // [U-720] the exact edge, tinted inside, + the zones
    void zones(const FxScript& sc, const FxView& v, bool pictured);  // [U-720] the hole and the sweet spot on the hitbox
    void glow_on(const FxScript& sc, FxColor fill, FxBlend blend);                         // [U-720] a light on the hitbox, not past its edge
    void end_tracks();
    [[nodiscard]] SDL_GPUGraphicsPipeline* pipeline(int kind, FxBlend b, int samples);

    int quality_ = 2;
    bool particles_ = false, surfaces_ = false;
    float comet_q_ = 0;  // the comet's power on this frame's fire (FxView::comet)
    // [U-726] a look laid over a hitbox that is no disc: its sprites stay on that shape (its circles, or its polygon; + clip_margin_)
    const Shape* clip_pieces_ = nullptr;
    const Poly* clip_poly_ = nullptr;
    std::int32_t clip_margin_ = 0;
    // [U-720] a skill's own hue: the look's colours turned (in the IQ plane, so the shading and the white stay) towards the skill's colour
    // (vis.colour) or its champion's, within ±50° of the element's: two skills of one element and kind no longer look the same
    FxTint tint_;
    [[nodiscard]] FxColor tinted(FxColor c) const;
    bool clip_swap_ = false;  // [U-720] ... and a ground decal of that look is the polygon (clip_poly_)
    float disc_cap_ = 0;      // [U-720] ... and no ground disc of that look is wider than the hitbox disc it is laid on (0: no cap)
    // this frame
    Camera cam_;
    double now_ = 0, last_ = 0;
    float t_ = 0, dt_ = 0;
    const Terrain* ground_ = nullptr;
    std::vector<GpuSprite> sprites_;
    std::vector<GpuVertex> verts_, solid_v_;
    std::vector<std::uint32_t> idx_, solid_i_;
    std::vector<GpuDecal> decals_;
    std::vector<int> decal_pics_;
    std::vector<FxBlend> decal_blend_;
    std::vector<Item> items_;
    std::vector<Group> groups_;
    std::vector<std::uint32_t> group_order_;
    std::vector<FxLabel> labels_, labels_out_;
    std::vector<Vec3> label_at_;
    std::vector<FxHand> hands_;
    std::vector<Particle> parts_;
    std::uint32_t rng_ = 12345;
    std::unordered_map<std::uint32_t, Track> tracks_;
    std::vector<Mark> marks_;
    // built by prepare()
    std::vector<GpuSprite> sorted_sprites_;
    std::vector<std::uint32_t> sorted_idx_;
    std::vector<Run> runs_;
    std::vector<std::uint32_t> decal_first_;
    Stats stats_;
    // GPU
    SDL_GPUDevice* dev_ = nullptr;
    SDL_GPUTextureFormat color_ = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    SDL_GPUShader* sh_[7] = {};  // sprite v/f, geom v/f, solid f, decal v/f
    std::unordered_map<int, SDL_GPUGraphicsPipeline*> pipes_;
    std::unordered_map<int, double> pipe_retry_;  // [U-670] a pipeline that could not be made: when to try again
    SDL_GPUBuffer *sprite_buf_ = nullptr, *vert_buf_ = nullptr, *idx_buf_ = nullptr, *solid_vb_ = nullptr, *solid_ib_ = nullptr, *decal_buf_ = nullptr;
    std::uint32_t caps_[6] = {};
    SDL_GPUTransferBuffer* tb_ = nullptr;
    std::uint32_t tb_cap_ = 0;
    std::array<std::uint32_t, 6> bytes_{};
    std::vector<SDL_GPUTexture*> pics_;
    float frame_u_[72] = {};  // the FxFrame uniform block (fx.glsl)
};

}  // namespace em::r3d
