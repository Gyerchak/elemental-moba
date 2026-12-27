#pragma once
// [U-726] ONE shape script per skill effect: the hitbox the sim tests and the look the client draws are evaluated from the same
// resolved numbers by the same code (this header; the sim fills an FxScript from its Effect: World::script_of, the client from the
// snapshot: net::fx_script). What a script holds:
//   shape  its point, direction, Geo and the resolved radius / width / length / inner / poly (fx_shape, fx_poly)
//   motion the server's place and turn of every tick (the client glides between two snapshots)
//   time   q, the phase of its keys (0 … 1000: its life, its flight or key_loop_ms; script_q) and the flight for the Tip sweet spot
//   zones  the sweet spot (script_sweet: what is drawn; script_sweet_at: what the sim tests)
//   keys   the HITBOX script (SkillDef keys) changes the shape over q (the sim: World::animate_hitbox); a skill's own LOOK script
//          (SkillDef look_keys) changes only how it looks, on top of the hitbox now, at the same q (the client: posed)
// By default the look IS the hitbox script (every modification of the hitbox is in the numbers the server sends); a look differs only
// by the skill's own look script and vis.size_pct (U-538), both on top of the hitbox, so they stay in sync with it.
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include "core/hitbox.hpp"
#include "game/content.hpp"

namespace em {

enum class FxKind : std::uint8_t { Bolt, Wave, Burst, Field, Cone, Tornado, Lantern, Auto, TowerShot, Boulder, Heal, Steam,
                                   Dropped,   // [U-599] a thing a skill left on the ground (SkillDef drop_ms): picked up, or it ends
                                   Barrier,   // [U-614] a walkable wall that destroys what it blocks (SkillDef barrier)
                                   Orb };     // [U-614] a controlled ball: skills are cast from it, it is moved, attached to an ally (SkillDef ball)

// Shared by server and client: the exact fluid shape of an effect at a tick [U-131] — the client
// draws precisely what the server tests [U-132].
[[nodiscard]] Shape fx_shape(FxKind kind, std::int32_t ux, std::int32_t uy, std::int32_t radius, std::int32_t width,
                             std::int32_t length, Dir dir, Flow flow, std::uint32_t seed, std::uint32_t tick,
                             std::uint8_t geo = 0, std::int32_t inner = 0);  // [U-462]
// [U-461] the sweet spot rules, shared by the server (damage) and the client (drawing)
[[nodiscard]] SweetZone sweet_zone_for(FxKind kind, Geo geo, SweetZone z);
[[nodiscard]] int sweet_size_for(SweetZone z, int size);
[[nodiscard]] bool from_caster(FxKind kind, Geo geo);  // Line / Cone / Arc start at the caster
// the sweet part of a shape as circles (empty for Tip: that is a moment of the flight, script_sweet)
[[nodiscard]] Shape sweet_shape(FxKind kind, Geo geo, SweetZone z, int size, std::int32_t x, std::int32_t y, std::int32_t radius,
                                std::int32_t width, std::int32_t length, Dir dir, int from = 0);
// [U-510] the exact outline of a polygon shape (Geo::Square …); pts = Geo::Custom's forward, side pairs in % of the radius
[[nodiscard]] Poly fx_poly(FxKind kind, std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t width, std::int32_t length, Dir dir, Geo geo,
                           const std::int8_t* pts = nullptr, int npts = 0, std::int32_t inner = 0);
// [U-510] where a skill's hitbox keys are at this moment (q = 0 … 1000 of its life); also used by the champion maker's preview
struct HitPose { std::int32_t size = 100, len = 100, rot = 0, fwd = 0; };
[[nodiscard]] HitPose hit_pose(std::span<const SkillDef::HitKey> keys, std::int32_t q);  // [U-726] any key list (the hitbox's, the look's)
[[nodiscard]] HitPose hit_pose(const SkillDef& d, std::int32_t q);                      // the hitbox script

// [U-726] an effect's shape script now
struct FxScript {
    FxKind kind = FxKind::Bolt;
    Geo geo = Geo::Auto;
    Flow flow = Flow::Plain;
    std::int32_t x = 0, y = 0;                                  // its point (units)
    std::int32_t radius = 0, width = 0, length = 0, inner = 0;  // the resolved numbers now (after the hitbox keys)
    Dir dir;
    std::uint32_t seed = 0;
    const std::int8_t* poly = nullptr;                          // Geo::Custom: the skill's corners (SkillDef poly)
    int npoly = 0;
    SweetZone zone = SweetZone::Auto;
    int sweet_size = 0, sweet_from = 0, sweet_pct = 0;
    std::int64_t left = 0, total = 0;                           // its flight still to go / at launch (0: no flight); the Tip sweet spot
    std::int32_t q = 0;                                         // the phase of its keys, 0 … 1000
    std::int32_t life = 0;                                      // how far its life is, 0 … 1000 (its flight, else its time)
};

// the phase of a skill's keys: over key_loop_ms when it loops, else over its flight (a projectile), else over its life (0 … 1000)
[[nodiscard]] std::int32_t script_q(const SkillDef& d, std::int64_t now_ms, std::int64_t born_ms, std::int64_t end_ms, std::int64_t total,
                                    std::int64_t left);
// a direction turned by whole degrees (the 64 table directions, as the hitbox keys turn)
[[nodiscard]] Dir turned(Dir d, std::int32_t deg);
// a pose of keys laid on a script: radius and width × size %, length × len %, turned rot degrees, moved fwd along its direction (the
// hole stays, as the hitbox keys keep it)
[[nodiscard]] FxScript posed(FxScript s, const HitPose& p);
// the LOOK script of a hitbox script now: the skill's own look keys at the same q, then the whole look × vis.size_pct (U-538)
[[nodiscard]] FxScript look_script(const FxScript& hit, const SkillDef& d, const SkillDef::Visual& look);
// where a skill's own picture lies: the look; a picture that grows with its life (vis.mode 2) is the named script "appears" at its life
[[nodiscard]] FxScript picture_script(const FxScript& look, int mode);

[[nodiscard]] Shape script_shape(const FxScript& s, std::uint32_t tick);
[[nodiscard]] Shape script_shape_at(const FxScript& s, double tick);  // between two ticks (the client's frames: the wobble glides)
[[nodiscard]] Poly script_poly(const FxScript& s);                    // its exact outline (empty: not a polygon)
// the sweet spot as it is drawn now: its part of the shape; Tip: the whole shape while the flight is in its last part (empty: none now)
[[nodiscard]] Shape script_sweet(const FxScript& s, std::uint32_t tick);
// the sim's test: a unit standing at (ux, uy) is in the sweet spot now (World::effect_hits)
[[nodiscard]] bool script_sweet_at(const FxScript& s, std::int32_t ux, std::int32_t uy);
// the plain (still) shape tiled by circles: where a look puts its pieces so it covers exactly the hitbox (a disc: one circle)
[[nodiscard]] Shape script_pieces(const FxScript& s);
// a circle round the whole plain shape (its middle): where a glow, a flash or the sparks of the look lie
[[nodiscard]] Circle script_bounds(const FxScript& s);
// the hitbox is one plain disc round its point (a look drawn on a disc of its radius covers exactly it)
[[nodiscard]] bool script_is_disc(const FxScript& s);

// [U-726] a multicast's cast (0 = the first): its own shape when it has one (null: the skill's)
[[nodiscard]] const SkillDef::CastStage* cast_stage_of(const SkillDef& d, std::size_t stage);
// [U-726] that cast's own range / width / radius from the resolved ones, keeping their scaling (items, ranks, stats): one rule for the
// sim's cast, the wind-up the clients see and my aim preview
void stage_sized(const SkillDef& d, const SkillDef::CastStage& st, std::int64_t& range, std::int64_t& width, std::int64_t& radius);

// [U-720] the numbers the effect of a cast gets from its resolved range / width / radius, by the skill's kind: ONE rule for the sim's cast
// (casting.cpp) and the aim preview (game_view.cpp), so the preview shows exactly the shape the cast will make
struct CastShape {
    FxKind kind = FxKind::Burst;
    std::int32_t radius = 0, width = 0, length = 0;
};
[[nodiscard]] CastShape cast_shape(SkillKind kind, std::int64_t range, std::int64_t width, std::int64_t radius);

// [U-726] named scripts: ready-made keys for the hitbox (.champ `script = <name>`) or the look (`look.script = <name>`); the champion
// maker's quick buttons write the same
struct NamedScript {
    std::string_view name;
    std::array<SkillDef::HitKey, 3> keys;
    std::uint8_t n;
    std::int32_t loop_ms;  // > 0: it repeats (key_loop_ms: the look and the hitbox share one clock)
};
inline constexpr NamedScript kNamedScripts[] = {
    {"grows", {{{0, 40, 40, 0, 0}, {100, 150, 150, 0, 0}, {}}}, 2, 0},
    {"shrinks", {{{0, 150, 150, 0, 0}, {100, 40, 40, 0, 0}, {}}}, 2, 0},
    {"sweeps", {{{0, 100, 100, -60, 0}, {100, 100, 100, 60, 0}, {}}}, 2, 0},
    {"pulses", {{{0, 70, 70, 0, 0}, {50, 130, 130, 0, 0}, {100, 70, 70, 0, 0}}}, 3, 800},
    {"appears", {{{0, 0, 0, 0, 0}, {100, 100, 100, 0, 0}, {}}}, 2, 0},  // from nothing to full over its life (vis.mode 2's growth)
};
[[nodiscard]] constexpr const NamedScript* named_script(std::string_view name) {
    for (const NamedScript& s : kNamedScripts)
        if (s.name == name) return &s;
    return nullptr;
}

}  // namespace em
