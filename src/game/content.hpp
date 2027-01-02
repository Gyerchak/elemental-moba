#pragma once
// [X-13][X-59] Champion + skill content (placeholder roster, Claude idea).
// Data-driven: every skill is a SkillDef row; the sim only knows the SkillKind behaviours.
// Numbers go through core resolve() → ranks, levels, items, sky events all apply [U-110..U-114][U-123].
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "game/champions/stat_systems.hpp"  // [U-698]
#include "core/core.hpp"
#include "game/match/game_rules.hpp"
#include "game/mechanics/cast_stacks.hpp"

namespace em {

// [U-462] The SHAPE of a skill's hitbox, separate from what the skill DOES (SkillKind = delivery: projectile, instant
// at the caster, delayed at a point, a field that ticks …). Auto = the usual shape of the kind.
//   Circle  radius around its point          Ring  radius, minus a hole of `inner` in the middle
//   Line    from the caster: range × width   Rect  around its point: 2 × radius long (along the aim) × width
//   Cone    from the caster, widening        Arc   a cone with a hole of `inner` at the caster
//   [U-510] exact polygons: Square 2 × radius wide; Diamond, Hexagon, Star fit in `radius`; Ellipse radius long × width wide;
//   Triangle: tip towards the aim (a Cone skill: tip at the caster, range long, width at the far side); Custom: SkillDef::poly
//   ([avl-b5] a Wall with Custom raises its poly corners joined in order at the point, turned to the aim: a sculpture)
enum class Geo : std::uint8_t { Auto, Circle, Ring, Line, Rect, Cone, Arc, Square, Triangle, Ellipse, Diamond, Hexagon, Star, Custom };
[[nodiscard]] constexpr bool geo_is_poly(Geo g) { return g >= Geo::Line; }
// [U-461] Where the sweet spot is (+sweet_pct damage): Auto = by kind (blasts / fields: Centre 40, cones: Edge 25,
// projectiles: Tip 20). Centre = the middle sweet_size % of the shape; Edge = its outer sweet_size %; Tip = the last
// sweet_size % of a projectile's flight. [U-510] Band = custom: from sweet_from % of the shape, sweet_size % wide.
enum class SweetZone : std::uint8_t { Auto, Centre, Edge, Tip, Band };
// [U-523] fire heat levels: the hotter, the stronger and faster, the brighter and the more it melts.
struct HeatLevel {
    const char* name;
    std::int16_t dmg_pct, speed_pct, burn_pct, light_pct, melt_pct;  // (the name says its temperature)
    std::uint32_t colour, core;
};
inline constexpr HeatLevel kHeat[] = {
    {"Red 600", 70, 85, 60, 60, 40, 0x7a1408, 0xc8341a},      {"Red 800", 85, 92, 80, 80, 70, 0xb0200c, 0xe8502a},
    {"Orange 1000", 100, 100, 100, 100, 100, 0xff6a14, 0xffb050}, {"Yellow 1400", 115, 106, 125, 120, 140, 0xffc828, 0xfff0a0},
    {"White 1600", 130, 112, 150, 140, 180, 0xfff0d8, 0xffffff}, {"Blue 2000", 150, 118, 180, 160, 240, 0x8ccaff, 0xeaf6ff},
    {"Blue 2500", 170, 124, 210, 180, 300, 0x4c98ff, 0xcfe6ff}, {"Blue 3000", 190, 130, 240, 200, 380, 0x2c62f0, 0xb4d0ff},
    {"Blue 3333", 210, 136, 270, 220, 460, 0x2438d8, 0xa0b8ff},
};
[[nodiscard]] constexpr const HeatLevel* heat_of(int level) { return level >= 1 && level <= int(std::size(kHeat)) ? &kHeat[level - 1] : nullptr; }

// [U-510] what a skill relies on near the caster (SkillDef::needs, all marked ones must be there within needs_range):
inline constexpr std::uint16_t kNeedEarth = 1, kNeedWater = 2, kNeedMud = 4, kNeedRock = 8, kNeedIce = 16, kNeedLava = 32, kNeedTree = 64,
                               kNeedNight = 128, kNeedDay = 256, kNeedMetal = 512, kNeedFire = 1024,
                               kNeedBush = 2048;  // [U-614] the caster stands in a bush
inline constexpr std::string_view kNeedNames[] = {"Earth", "Water", "Mud", "Rock", "Ice", "Lava", "Tree", "Night", "Day", "Metal", "Fire", "Bush"};

// What a skill does in the world. One behaviour = one code path in sim_skills.cpp.
enum class SkillKind : std::uint8_t {
    None,
    Bolt,        // projectile, stops on first enemy (or pierces)
    Wave,        // wide projectile, pierces, pushes
    Burst,       // fluid blob at a point after a delay
    Field,       // fluid zone that stays (damage / CC ticks), can be group-fed [U-135]
    Cone,        // instant fluid fan in front
    Dash,        // caster rushes to a point, hits on the way
    Wall,        // raises a stone / ice wall line [U-18][U-24]
    Pillar,      // raises ground (temp elevation) → airborne [U-45]
    Tornado,     // moving group zone [U-135]
    Shield,      // self (or ally) shield, optional model size [U-129]
    Heal,        // allies in a blob [U-78]
    Haste,       // self move speed
    Blink,       // short teleport
    Lantern,     // light that hangs in the air [U-118][X-62]
    WindSense,   // [U-141] detect skills outside vision as waves
    Flight,      // [U-51][U-77] fly over terrain
    SelfFreeze,  // [U-143] freeze self: untouchable + no heat
    Bloodbend,   // [U-78] targeted, full moon only
    Boulder,     // [U-27] heavy stone: cast 1 raise, cast 2 push (multicast) — allies can push too
    Passive,     // always-on (seismic / heat sense specials, champion passives)
    WaterSpout,  // [U-189] ride a column of water over water: elevated, can cast, can't be hit by melee / ground
    IcePath,     // [U-188][U-189] freeze the water around you → walkable ice for a while
    Redirect,    // [U-185] lightning redirection: a well-timed window sends incoming lightning to your cursor
    AvatarState, // [U-279] fly + power + size for dur_ms
    MagicStance, // [U-264] non-benders: physical skills + autos become this skill's element (magic) for dur_ms
    StonePush,   // [U-406] push a LIFTED stone (own or anyone's boulder): click the stone, then where it flies — stronger
    Transform,   // [U-456] a transformation for dur_ms: +buff_attack_pct attack, +buff_heal_pct healing received,
                 // cc_val % move speed, size_bonus model size (e.g. a "world ender" form)
    MoveWater,   // [U-398] move water on the ground: from a chosen source (river / sea / puddle — it is taken from there)
                 // or from carried water, a puddle of `radius` appears at the target for dur_ms (cc / dmg hit there)
};

inline constexpr std::string_view kSkillKindNames[] = {"None", "Bolt", "Wave", "Burst", "Field", "Cone", "Dash", "Wall", "Pillar", "Tornado", "Shield",
                                                      "Heal", "Haste", "Blink", "Lantern", "WindSense", "Flight", "SelfFreeze", "Bloodbend", "Boulder",
                                                      "Passive", "WaterSpout", "IcePath", "Redirect", "AvatarState", "MagicStance", "StonePush", "Transform", "MoveWater"};
static_assert(std::size(kSkillKindNames) == std::size_t(SkillKind::MoveWater) + 1);

// [U-184] Where a skill aims: at the mouse cursor (normal) or where the champion faces.
enum class Aim : std::uint8_t { Cursor, Facing };

// [U-180] Champion classes for sorting in champion select.
enum class Role : std::uint8_t { Mage, Marksman, Fighter, Tank, Assassin, Support };
[[nodiscard]] constexpr const char* role_name(Role r) {
    switch (r) {
        case Role::Mage: return "Mage";
        case Role::Marksman: return "Marksman";
        case Role::Fighter: return "Fighter";
        case Role::Tank: return "Tank";
        case Role::Assassin: return "Assassin";
        case Role::Support: return "Support";
    }
    return "?";
}

enum class PassiveId : std::uint8_t {
    None,
    InnerFlame,   // skill hits burn
    Static,       // autos chain on water [X-58]
    Rooted,       // +tenacity
    MetalSkin,    // +defence
    Molten,       // lava lasts longer
    Tide,         // heals stronger near water
    Frostbite,    // autos slow
    LightFeet,    // + move speed
    MistForm,     // + skill size
    ChiFlow,      // energy regen on hit
    SeismicSense, // [U-142]
    HeatSense,    // [U-143]
    FireInHand,   // [U-228][U-244] carries fire: strong light around you at night (you are seen too)
    Lantern,      // [U-244] a lantern for non-firebenders: smaller light at night, reveals you
    WindSense,    // [U-141][U-274] always on (like the other senses): skills outside vision show as waves
    ElementalCycle, // [U-279] Avatar: 4 different elements in a row → next skill +40 %
    KeenHearing,    // [fin-bending] [U-77] hears footsteps and fights outside vision kKeenHearingPct % as far
};

inline constexpr std::uint8_t kProcOnCast = 11;
inline constexpr std::uint8_t kProcOnMobKill = 12;  // enemy minion or monster, including bosses
inline constexpr std::uint8_t kCdResetOnCast = 7;

enum class Innate : std::uint8_t {
    None, Arsenal, Stardust, SunDisc, Effigy, Grove, MartialPoise,
    DualPath, IceThrall, Scalemail, RockSurf, Possession, TimeBank
};

inline constexpr std::array<std::string_view, 13> kInnateNames{
    "none", "arsenal", "stardust", "sun_disc", "effigy", "grove", "martial_poise",
    "dual_path", "ice_thrall", "scalemail", "rock_surf", "possession", "time_bank"
};

constexpr bool innate_action(Innate key) noexcept {
    return key == Innate::Arsenal || key == Innate::SunDisc || key == Innate::Effigy ||
           key == Innate::DualPath || key == Innate::Possession || key == Innate::TimeBank;
}

static_assert(kInnateNames.size() == std::size_t(Innate::TimeBank) + 1);
static_assert(!innate_action(Innate::None) && !innate_action(Innate::IceThrall));

struct SkillDef {
    std::string_view name;
    SkillKind kind = SkillKind::None;
    SubElement sub = SubElement::Physical;
    Flow flow = Flow::Plain;
    Innate innate = Innate::None;
    bool granted_first_rank = false;  // Derived from the kit. A free rank does not consume the first level-up.
    // damage = dmg + dmg_rank × (rank−1) + ep % EP + ad % attack (+ bonus_ad %)
    std::int32_t dmg = 0, dmg_rank = 0, ep = 0, ad = 0, bonus_ad = 0;
    std::int32_t range = 0, width = 0, speed = 0, radius = 0;  // game units
    std::int32_t cast_ms = 250, cd_ms = 8'000, cd_rank = 0, cost = 0;
    std::int32_t dur_ms = 0, delay_ms = 0, tick_ms = 500;
    StatusKind cc = StatusKind::Count;
    std::int32_t cc_ms = 0, cc_val = 0;
    std::int32_t knock = 0;     // push distance (units)
    bool pierce = false;
    bool group = false;         // [U-135] same-element allies can feed it
    bool ally = false;          // targets allies (heal / shield)
    std::int32_t casts = 1, recast_ms = 0;  // [U-106] multicast
    CastMove move = CastMove::Rooted;       // [U-53]
    std::int32_t light = 0, light_ms = 0;   // [U-116]
    bool targeted = false;                  // [U-109] point-and-click (max 1 per kit [X-43])
    bool full_moon_only = false;            // [U-78]
    std::int32_t size_bonus = 0;            // [U-129] Shield: +model size (100 = 1 %)
    PassiveId passive = PassiveId::None;
    std::string_view desc;
    // ---- [U-184][U-186][U-191] behaviour switches (defaults = the usual case)
    bool turns_caster = true;    // false: cast without turning towards the target
    bool through_walls = false;  // true: passes walls / objects / trees (most skills do not)
    Aim aim = Aim::Cursor;       // Facing: fires where the champion looks, not at the cursor
    bool melee = false;          // melee skill → can't hit flying / water-raised units [U-191]
    bool ground = false;         // ground skill (quake, spikes, pillar…) → can't hit flying units [U-191]
    // [U-216] how high the skill's hitbox reaches (game units above the caster's ground). −1 = default for its kind
    // (melee / ground / dash 40, everything else 160). Raise it to hit flyers, airborne units, raised terrain.
    std::int16_t reach_height = -1;
    // [U-222] sweet spot: +this % damage in the best part of the hitbox (blast centre 40 % of the radius,
    // cone tip = outer 25 %, bolt = last 20 % of its flight). 0 = no sweet spot. NOT a crit [U-221].
    std::int16_t sweet_pct = 0;
    Geo geo = Geo::Auto;                    // [U-462] the hitbox shape (see Geo)
    std::int16_t inner = 0;                 // [U-462] Ring / Arc: the hole in the middle / at the caster
    SweetZone sweet_zone = SweetZone::Auto; // [U-461]
    std::int16_t sweet_size = 0;            // [U-461] % of the shape (0 = default of the zone: Centre 40, Edge 25, Tip 20)
    // ---- [U-225][U-227][U-229][U-244][U-249] more switches
    std::int8_t destroys_trees = -1;  // −1 = by element (fire family / lava yes), 0 no, 1 yes
    std::int8_t burns_ground = -1;    // −1 = by element (fire blasts / fields / cones yes), 0 no, 1 yes
    bool env_bend = false;            // bends the environment (air: moves steam / smoke / sand clouds away)
    bool teleport = false;            // Blink only: true = real teleport; false = a very fast dash [U-229]
    std::uint8_t air_use = 0xff;      // usable while lifted by: bit 1 self, 2 ally, 4 enemy. 0xff = default
                                      // (everything except melee / dashes, which need the same height) [U-249]
    // ---- [U-291] ranks: every skill has its own rule (defaults below; set any of them per skill / champion)
    //   ultimate:  rank 1 at unlock_level (6), then +1 every rank_step levels (12, 18, 24 …)
    //   other:     max rank = rank_cap (2) + level / rank_step (6) → 2 before 6, 3 before 12, 4 before 18 …
    bool ultimate = false;            // a champion may have 0, 1 or 2 ultimates
    std::uint8_t unlock_level = 0;    // first level it can be learned (0 = default: 6 for ultimates, 1 otherwise)
    std::uint8_t rank_step = 0;       // levels per extra rank (0 = default 6)
    std::uint8_t rank_cap = 0;        // non-ultimates: highest rank before the first step (0 = default 2)
    std::uint8_t rank_limit = 0;      // optional finite ladder, one rank at unlock, then one per rank_step
    std::string_view passive_desc{};  // [U-291] a skill's OWN passive (works while the skill is learned; PassiveId in .passive)
    std::uint32_t interrupt = 0;      // [U-337] what breaks its cast / channel (InterruptBit, core/channel_rules.hpp); 0 = default
    // [U-312] a single-target projectile (not piercing): which unit categories stop it (bit per UnitCategory,
    // 0 = every one) and on which it flies on when the hit KILLS the target (0 = never: it disappears, the default)
    std::uint16_t stop_on = 0, pass_on_kill = 0;
    std::uint16_t hits = 0;           // [U-311] which categories it can hit at all (0 = every one)
    // [U-313] + % of the TARGET's current / max / missing health (100 = 1 %), added to the damage (or the heal)
    std::int16_t pct_current_hp = 0, pct_max_hp = 0, pct_missing_hp = 0;
    std::int16_t pct_max_hp_rank = 0; // hundredths of one percent per additional rank
    std::int32_t pct_max_hp_mob_cap = 0; // points, only the maximum-health component
    // A timed flip travels pull units from the victim. An optional root checks the caster's grounding fields at landing.
    std::int16_t flip_ms = 0, ground_root_ms = 0, ground_root_ms_rank = 0;
    // [U-340] source first, then destination: first click picks the water (later: rock) source, second the target.
    // −1 = default (water bolts / waves / cones / walls yes), 0 no, 1 yes
    std::int8_t source_first = -1;
    // [U-380] wall skills: the wall is built of SEGMENTS 100 units long. 0 = the standard:
    //   wall_thick 1 / 2 / 3 = 33 / 66 / 99 units (0 = 2), wall_level 1 / 2 levels high (0 = 2),
    //   wall_hp per segment (0 = 300; ice 100), + wall_hp_rank per rank above 1
    std::uint8_t wall_thick = 0, wall_level = 0;
    std::int16_t wall_hp = 0, wall_hp_rank = 0;
    std::uint8_t wall_segs = 0;
    bool lift_beside = false;    // [U-406] Boulder: lift the stone right beside the caster (not at the cursor)
    // [U-431] a targeted skill on an enemy that is only SENSED (seismic / heat / sound, not seen): −1 = yes when the
    // caster has a sense passive, 0 = never (visible enemies only), 1 = always
    std::int8_t sensed_target = -1;
    // [U-433] charges (LoL ammo skills): up to `charges` casts stored, one comes back every charge_ms (0 = no charges);
    // between two casts at least charge_gap_ms
    std::uint8_t charges = 0;
    std::int32_t charge_ms = 0, charge_gap_ms = 300;
    // [U-746] the cost (any resource): 0 = every cast pays; 1 = only the first pays — a charge taken from a full stock, a
    // multicast's first cast — and the later charges / recasts are free
    std::uint8_t cost_first = 0;
    // [U-434] the caster stays rooted this long after the cast (−1 = default: 300 ms for skills that shape the ground —
    // pillars, walls, lifting / pushing stones — else 0)
    std::int16_t self_root_ms = -1;
    // [U-456] multicasts where every cast has its OWN shape (cast 1, 2, 3 …): kind None = the skill's own
    struct CastStage {
        SkillKind kind = SkillKind::None;
        std::int16_t range = 0, width = 0, radius = 0;  // 0 = the skill's own
        std::int16_t dmg_pct = 100;                      // of the skill's damage
        std::int16_t sweet_pct = -1;                     // −1 = the skill's own
        Geo geo = Geo::Auto;                             // [U-462] Auto = the skill's own
        std::int16_t inner = -1;                         // −1 = the skill's own
        SweetZone sweet_zone = SweetZone::Auto;          // [U-461] Auto = the skill's own
        std::int16_t sweet_size = 0;                     // 0 = the skill's own
        // [U-719] (E4, the Avatar Legends pack) this cast's own crowd control (Count = the skill's own) and its time (0 = the skill's)
        StatusKind cc = StatusKind::Count;
        std::int32_t cc_ms = 0;
        std::int32_t cost = -1; // independent of shape and crowd-control overrides
    };
    std::array<CastStage, 3> stages{};
    // [U-456] a chain / tether: a hit unit that is STILL within tether_radius of the hit point after tether_ms is pulled
    // there (pull units at most) and gets cc2 for cc2_ms
    std::int32_t tether_ms = 0, tether_radius = 0, pull = 0;
    bool tether_follow = false;  // Break continuously at the distance from the caster.
    std::uint8_t tether_pulses = 0;  // Split a single total across this many hits, including impact.
    std::int32_t cc2_ms_rank = 0;    // Growth per additional rank for the tether's completion status.
    StatusKind cc2 = StatusKind::Count;
    std::int32_t cc2_ms = 0;
    bool free_cast = false;        // [U-456] can be cast DURING another cast (it does not stop it), e.g. a dash inside a swing
    std::int16_t buff_attack_pct = 0, buff_heal_pct = 0;  // [U-456] Transform
    CastStackRule cast_stack{};
    // [U-470] every number can grow per rank (added for each rank above 1), like dmg_rank / cd_rank
    std::int32_t cc_ms_rank = 0, cc_val_rank = 0, dur_ms_rank = 0, range_rank = 0, width_rank = 0, radius_rank = 0, knock_rank = 0,
                 cost_rank = 0;
    // Explicit base values are sparse. A missing entry retains the linear formula.
    using Ranks = std::array<std::int32_t, 6>;
    Ranks exact_cost{-1,-1,-1,-1,-1,-1}, exact_dmg{-1,-1,-1,-1,-1,-1}, exact_cd{-1,-1,-1,-1,-1,-1};
    Ranks exact_ad_bp{-1,-1,-1,-1,-1,-1}, exact_bonus_ad_bp{-1,-1,-1,-1,-1,-1}, exact_ap_bp{-1,-1,-1,-1,-1,-1};
    CasterScale caster{};
    bool recovery_field = false;  // A second cast discharges damage stored during a mobile field.
    std::int32_t charge_ms_rank = 0, charges_rank = 0;
    bool charge_haste = false;           // scale timed refills, leave the fixed gap alone
    bool empower_refresh_on_use = false; // renew remaining charges on an empowered attack
    bool cooldown_from_first = false;    // later casts retain the first release's deadline
    std::int32_t hp_cost = 0, hp_cost_rank = 0, hp_cost_max_pct = 0, hp_cost_current_pct = 0;
    std::int32_t hp_cost_ad = 0, hp_min_pct = 0;
    bool arcane = false;     // [U-464] non-elemental MAGIC (arcane power); physical sub = martial; else elemental
    bool keep_windup = false;  // leave a basic attack already in progress on its original clock
    bool field_silence = false;  // silence for as long as a hostile champion overlaps this field
    bool aa_reset = false;   // [U-465] using it resets the autoattack timer (rare)
    std::int16_t ap = 0;     // [U-475] damage + this % of ability power (LoL)
    // [U-492] damage type: 0 normal (physical / elemental), 1 TRUE (ignores every defensive stat), 2 ABSOLUTE (also
    // ignores damage-reduction effects); true_pct = this % of the damage is dealt as that type (100 = all), the rest normal
    std::uint8_t dmg_type = 0;
    std::int16_t true_pct = 100;
    std::int16_t scepter_dmg_pct = 0, scepter_cd_pct = 0;  // [U-478] a scepter on an ultimate: +damage %, −cooldown % (0 = 30 / 20)
    std::uint8_t dispel = 0; // [U-476] Dota: 1 = basic dispel (soft debuffs off the caster, buffs off enemies hit), 2 = strong (stuns too)
    bool pass_units = false; // [U-471] a dash goes through units (walls: through_walls — it jumps over them)
    // [U-468] numbers the skill gives while it is learned (its own passive): stat + value at rank 1 + per rank
    struct Learned { StatKey key = StatKey::Count; std::int32_t base = 0, per_rank = 0; bool pct = false; };  // [U-482] pct: 100 = +1 % of the stat
    std::array<Learned, 3> learned{};
    // [U-457] the programmable look, layered ON the exact hitbox shape (the same shape the game hits with):
    struct Visual {
        std::uint32_t colour = 0;   // 0xRRGGBB, 0 = the element's colour
        std::uint8_t fill = 0;      // fill alpha (0 = default)
        std::uint8_t glow = 0;      // a soft glow around the shape (0 … 255)
        std::uint8_t trail = 0;     // a fading trail of this many steps behind moving skills
        std::uint8_t flash = 0;     // bit 1 = a flash where it starts, bit 2 = a flash where it ends (impact)
        std::uint8_t particles = 0; // sparks on the shape per frame
        std::uint16_t mark_ms = 0;  // a mark left on the ground this long after it ends
        // [U-510] a picture on the exact hitbox (always its size): skills/<sheet> in the resource pack, `frames` side by side.
        // mode 0: loops at fps; 1: plays once over the skill's life; 2: loops and grows from 0 to its full size over the life
        std::string_view sheet{};
        std::uint8_t frames = 1, fps = 12, mode = 0;
        std::uint16_t size_pct = 100;  // [U-538] how big it LOOKS (like a skin for the hitbox); the real hitbox stays; the developer view shows the real one
    } vis{};
    // [U-402] mouse control while the cast key is HELD: 1 = steer — the projectile turns towards the cursor (turn
    // speed steer_turn, Q14 per tick); 2 = draw — the wall follows the mouse path, raised when the key is released
    // (max length = width). Casting locks (rooted / slowed / free) stay per skill (`move`).
    std::uint8_t control = 0;
    std::int16_t steer_turn = 900;
    // [U-416] a PASSIVE with a trigger and its own cooldown (works in every rule set; LoL-like passives):
    //   proc 1 = the next autoattack hit, 2 = a skill hit, 3 = every proc_cd_ms by itself, 4 = HP falls under proc_hp_pct,
    //   [U-594] League section: 5 = a champion takedown of mine (kill or assist), 6 = a champion kill of mine (these also give the
    //   passive's own stat changes "self" and its cooldown reset of cd_reset_slots); [avl-b4] [U-719] 8 = an enemy's crowd control lands
    //   on an ally champion within range (0 = 600): it is cleansed of it at once (and healed proc_heal_ally); every proc also puts the
    //   passive's self_cc on me; [avl-b6] 10 = full speed of its momentum (momentum_ms);
    //   [avl-b5] 9 = a dash or blink of mine (every proc also empowers my next autoattacks by the passive's
    //   empower_*; a passive with `needs` procs only while what it needs is near; nor while one of its `refuse` rows holds; its "hit"
    //   stat changes land on the enemy the proc hit)
    //   effect: + proc_dmg (+ proc_pct_max_hp of the target's max HP, 100 = 1 %), heal proc_heal_pct % of that damage
    //   (+ proc_heal_max_hp % of my max HP), a shield of proc_shield, a crowd control (proc_cc for proc_cc_ms)
    // AD/AP increments are percentage points per learned rank. Self stats use hundredths, durations use ms.
    // Range growth is the gain from level 1 to 18 in game units. All rules are opt-in.
    std::int32_t ad_rank = 0;
    std::int32_t bonus_ad_rank = 0;
    std::int32_t ap_rank = 0;
    std::int32_t self_stat1_rank = 0;
    std::int32_t self_stat2_rank = 0;
    std::int32_t self_stat1_ms_rank = 0;
    std::int32_t attack_range_growth = 0;
    std::int32_t range_growth = 0;
    std::int32_t bonus_hp_per_ad = 0;
    std::int32_t defences_to_ad_pct = 0;
    std::int32_t bonus_hp_per_ap = 0;
    std::int32_t ap_to_hp_pct = 0;
    std::int32_t crit_multiplier = 0;
    std::int32_t excess_crit_ad_pct = 0;
    std::int32_t proc_mana_base100 = 0;
    std::int32_t proc_mana_growth100 = 0;
    std::int32_t proc_mana_champion_pct = 0;
    std::int32_t proc_also = 0;
    std::int32_t proc_target_below = 0;
    std::int32_t proc_skill_damage_only = 0;
    std::int32_t proc_champion_stack = 0;
    // Passive effects are opt-in. The _bp fields are hundredths of one percent.
    // Level growth is the gain from 1 to 18. radius is used for proximity rules.
    std::uint16_t speed_amp_pct = 0;
    std::uint16_t speed_amp_growth = 0;
    std::uint16_t tower_haste_pct = 0;
    std::uint16_t speed_ad_pct = 0;
    std::uint16_t speed_ad_growth = 0;
    std::uint16_t missing_as_bp = 0;
    std::uint16_t missing_as_growth_bp = 0;
    std::uint16_t missing_ls_bp = 0;
    std::uint16_t missing_ls_growth_bp = 0;
    std::uint16_t near_death_heal_bp = 0;
    std::uint16_t near_death_growth_bp = 0;
    std::uint16_t shared_xp_refund_pct = 0;
    std::uint16_t kill_gold_die = 0;
    std::uint16_t kill_skill_mana = 0;
    std::uint16_t kill_skill_mana_growth = 0;
    std::uint16_t kill_mana_once = 0;
    std::uint16_t kill_mana_once_rank = 0;  // added per rank after rank one
    std::uint16_t hit_stack_epic_pct = 0;   // stack spender damage vs epic targets (0 keeps full damage)
    std::uint16_t slow_per_100_ap = 0;      // extra slow in percentage points per 100 ability power
    std::uint16_t practice_slot = 0;
    std::uint16_t practice_ratio = 0;
    std::uint16_t practice_crit_ratio = 0;
    std::uint16_t proc_champion_only = 0;
    std::uint16_t proc_skill_slot = 0;
    std::uint16_t proc_cd_reduction = 0;
    std::uint16_t proc_heal_growth100 = 0;
    std::uint16_t proc_attached_heal = 0;
    std::uint16_t proc_speed = 0;
    std::uint16_t proc_speed_growth = 0;
    std::uint16_t proc_speed_decay_ms = 0;
    std::uint16_t proc_dot_total = 0;
    std::uint16_t proc_dot_growth = 0;
    std::uint16_t proc_dot_hp_bp = 0;
    std::uint16_t proc_dot_hp_ap_bp = 0;
    std::uint16_t proc_dot_camp_cap = 0;
    std::uint16_t proc_dot_camp_growth = 0;
    std::uint16_t proc_dot_tower_pct = 0;
    std::uint16_t proc_dot_stack_pct = 0;
    std::uint16_t proc_dot_stack_max = 0;
    std::uint16_t proc_dot_heal_pct = 0;
    std::uint16_t proc_dot_death_heal_pct = 0;
    // Dash contact uses the chosen target only, or an area at a successful landing.
    // Hit stacks belong to one caster, target and slot. Slots 1..4 = Q..R, spend 5 = any active ability.
    // Ratio fields ending in bp are hundredths of one percent.
    std::uint16_t pass_champion_ms = 0;
    std::uint16_t travel_charge_units = 0;
    std::uint16_t charge_cast_slot = 0;
    std::uint16_t charge_per_cast = 0;
    std::uint16_t charge_auto_cost = 0;
    std::uint16_t cooldown_attack_period = 0;
    std::uint16_t dash_landing = 0;
    std::uint16_t snapback_ms = 0, snapback_delay_ms = 0, snapback_queue_ms = 0;
    // The basic supplies its shape. Copy and follow-up curves use the rank of the key that paid.
    struct SpellDamage {
        std::int16_t base = 0, per_rank = 0, ap = 0;
        [[nodiscard]] constexpr bool active() const { return base || per_rank || ap; }
        [[nodiscard]] constexpr Scaling scaling() const { return {.base = base, .per_rank = per_rank, .ap_pct = ap}; }
    } copy_hit{}, follow_hit{}, copy_follow_hit{};
    std::uint16_t minion_bonus = 0, minion_bonus_growth = 0;
    std::uint16_t kill_mana_pct = 0;
    // Attach a delayed hit to each enemy struck once. Healing uses the pre-mitigation hit.
    std::uint16_t infection_ms = 0, infection_amp_pct = 0;
    std::uint16_t infection_heal_pct = 0, infection_extra_pct = 0;
    // A directed decoy runs from the caster to the aimed point. Its passive counts the owner's attacks.
    std::uint16_t decoy_arm_ms = 0, decoy_every = 0, decoy_monster = 0;
    std::uint16_t decoy_haste_bp = 0, decoy_haste_rank_bp = 0, decoy_haste_ms = 0;
    std::uint16_t dash_target_only = 0;
    std::uint16_t dash_pursuit = 0;  // follow one enemy, within the original range and time budget
    std::uint16_t mark_recast_protection = 0;  // recheck targetability and protection zones for marked dash recasts
    std::uint16_t hit_stack_max = 0;
    std::uint16_t hit_stack_ms = 0;
    std::uint16_t hit_stack_apply = 0;
    std::uint16_t hit_stack_spend = 0;
    std::uint16_t hit_stack_consume = 0;
    std::uint16_t hit_stack_skip_first = 0;
    std::uint16_t hit_stack_damage = 0;
    std::uint16_t hit_stack_rank = 0;
    std::uint16_t hit_stack_ad_bp = 0;
    std::uint16_t hit_stack_ad_rank_bp = 0;
    std::uint16_t hit_stack_bonus_ad_bp = 0;
    std::uint16_t hit_stack_ap_bp = 0;
    std::uint16_t hit_stack_magic_ap_bp = 0;
    std::uint16_t hit_stack_hp_bp = 0;
    std::uint16_t hit_stack_hp_rank_bp = 0;
    std::uint16_t hit_stack_hp_ap_bp = 0;
    std::uint16_t hit_refund_ms = 0;
    std::uint16_t hit_magic_hp_bp = 0;
    std::uint16_t hit_magic_hp_bonus_ad_bp = 0;
    std::uint16_t hit_magic_min = 0;
    std::uint16_t hit_magic_cap = 0;
    std::uint16_t kill_attack_power_pct = 0;
    std::uint16_t stealth_delay_ms = 0;
    std::uint16_t stealth_growth_ms = 0;
    [[nodiscard]] static constexpr int level_gain(int amount, int level) {
        return (amount * (std::clamp(level, 1, 18) - 1) + 8) / 17;
    }
    std::uint8_t proc = 0;
    std::int32_t proc_cd_ms = 0, proc_dmg = 0;
    // Optional on-hit and shield scaling. Growth adds the full increment by level 18.
    // _bp is 100 per percent, _pct is 1 per percent, and growth100 is hundredths of HP.
    std::uint16_t proc_dmg_growth = 0, proc_ad_pct = 0, proc_ad_growth = 0;
    std::uint16_t proc_bonus_ad_pct = 0, proc_ap_pct = 0, proc_hp_growth_bp = 0;
    std::uint16_t proc_hp_ap_bp = 0, proc_current_hp_bp = 0, proc_nonchamp_cap = 0;
    std::uint16_t proc_minion_pct = 0, proc_monster_pct = 0, proc_tower_pct = 0;
    std::uint16_t proc_new_target = 0, proc_behind = 0, proc_per_target = 0;
    std::uint16_t proc_cc_growth_ms = 0, proc_heal_below = 0, proc_heal_low_pct = 0;
    std::uint16_t proc_heal_low_below = 0, proc_heal_hp_growth_bp = 0, proc_shield_growth100 = 0;
    std::uint16_t proc_shield_ap_pct = 0, proc_shield_hp_pct = 0, proc_shield_bonus_hp_pct = 0;
    std::uint16_t proc_shield_mana_pct = 0, proc_shield_ms = 0;
    std::int16_t proc_pct_max_hp = 0, proc_heal_pct = 0, proc_heal_max_hp = 0, proc_hp_pct = 30;
    std::int32_t proc_shield = 0;
    StatusKind proc_cc = StatusKind::Count;
    std::int32_t proc_cc_ms = 0;
    // ---- [U-510] the champion maker
    // The hitbox changes with time: up to 6 keys over the skill's life (a projectile: its flight), straight lines between them.
    struct HitKey {
        std::uint8_t at = 0;       // % of the life
        std::int16_t size = 100;   // % of radius and width
        std::int16_t len = 100;    // % of length
        std::int16_t rot = 0;      // degrees turned
        std::int16_t fwd = 0;      // units moved along the aim
    };
    std::array<HitKey, 6> keys{};
    std::uint8_t nkeys = 0;
    std::int32_t key_loop_ms = 0;  // > 0: the keys repeat with this period instead of following the life
    std::int16_t sweet_from = 0;   // SweetZone::Band: where it starts, % of the shape
    std::array<std::int8_t, 48> poly{};  // Geo::Custom: forward, side pairs in % of radius (at most 24 corners; [U-536] they can be drawn with the mouse)
    std::uint8_t npoly = 0;
    std::uint16_t needs = 0;       // kNeed… bits
    // ---- [U-524] ([U-739] the same CC again: the stacking rule `stack`, at the end)
    std::int16_t sleep_delay_ms = 0, drowsy_slow = 40;  // Sleep: first drowsy this long (slowed by this %), then asleep
    std::uint8_t grapple = 0;      // a Bolt that catches the first wall or unit: 1 pulls me to it, 2 pulls it to me (units), 3 both meet
    std::int16_t grapple_speed = 1'600;  // ([U-600] also the speed of chains' and skills' pulls)
    std::int16_t pin_range = 0;    // on a hit: a wall within this range: the target is thrown into it fast (displaced, airborne) …
                                   // … then the wall slam: wall_cc (none set: the skill's cc, else Stun) for wall_cc_ms, + wall_dmg_pct
                                   // ([U-614] .champ pin_ms still loads as wall_cc_ms). No wall close: no pin
    // ---- [U-523] heat of a fire skill: 0 = its usual look (orange fire); 1 … 9 = HeatLevel (mechanics + look)
    std::uint8_t heat = 0, sweet_heat = 0;
    bool surf = false;             // [U-556] Ice Path that rides: faster, sliding, leaves a road of ice under you
    bool follow = false;           // [U-556] Field: it goes with the caster
    std::uint8_t dent = 0;         // [U-352] Pillar: the ground goes DOWN this many levels instead (2: only mobility gets out of the middle)
    bool cc_sweet_only = false;    // [U-539] its crowd control and knock only on the sweet spot
    bool burrow = false;           // [U-50] Dash: under the ground: cannot be seen or hit on the way, passes walls and units
    std::int32_t lock_ms = 0;      // [U-347] casting it puts my other skills on cooldown this long …
    std::uint16_t lock_slots = 0;  // … only these (bit per key: 1 P, 2 Q, 4 W, 8 E, 16 R, 32 T, 64 Y, 128 F, 256 G; 0 = all others)
    std::int16_t twist = 0;        // [U-561] Field: the ground turns this many degrees a second (minus: the other way); enemies on it are carried round …
    std::int16_t twist_in = 0;     // … and drawn this many units a second toward the middle
    std::int16_t needs_range = 240;    // [U-510] how near the things in `needs` must be
    // ---- casting area [U-618] dashes vs units and terrain (see dash_passes_units / dash_passes_terrain in world.hpp)
    std::int16_t dash_units = -1;    // Dash: unit kinds it goes through (bit per UnitCategory); −1 = the usual: minions pass, the rest stops it (pass_units / burrow: all)
    std::int8_t dash_terrain = -1;   // Dash: what it goes over, the dasher lands behind it: 1 cliffs / deep water, 2 trees, 4 walls; −1 = the usual (through_walls / burrow: all, else none)
    // ---- casting area [U-621] a cooldown reset when a condition passes (each enemy it applies to): cd_reset_if
    //   0 never, 1 this skill hits an enemy, 2 … hits a champion, 3 … kills a unit, 4 … kills a champion, 5 (old: "hits a
    //   target carrying a status" is now the condition row {Status → CdReset}; .champ cd_reset_if = 5 + cd_reset_mark still
    //   load as that row), 6 a champion it hit dies within cd_reset_window_ms, 7 the cast completes
    std::uint8_t cd_reset_if = 0;
    std::int16_t cd_reset_pct = 100;            // % of the cooldown still left taken away (100 = ready at once) …
    std::int32_t cd_reset_ms = 0;               // … and this many ms more (a flat refund)
    std::int32_t cd_reset_floor_ms = 0;         // stop reducing a cooldown when it reaches this value
    // Optional historical rules for a health-spending or transformed duelist.
    // Set on the passive, independent of the champion's name or appearance.
    std::uint16_t duelist_era = 0;
    bool terrain_blade = false;  // the weapon borrows a terrain effect until the next slash
    std::uint16_t cd_reset_slots = 0;           // which skills (bit per key like lock_slots); 0 = this one
    std::int32_t cd_reset_window_ms = 3'000;
    // ---- [U-599 … U-624] mechanics worker
    std::int16_t shield_break = 0;     // [U-612] League section: a hit destroys this % of the target's shields at once (the debuff: cc = ShieldBreak)
    std::uint8_t pull_to = 0;          // [U-600] a hit pulls the unit `pull` units at once (grapple_speed): 1 toward me, 2 toward the skill's middle
                                       //         (0: `pull` belongs to a chain, tether_ms); [U-614] 3 a flip: thrown over me, it lands
                                       //         `pull` units behind me (over walls too)
    // [U-599] it leaves a thing on the ground where it ends (like an axe), for drop_ms: drop_radius big; drop_solid = units
    // cannot walk through it; drop_pick (bits) who takes it by walking over it: 1 me, 2 allies, 4 enemies (they only
    // remove it), 8 my skills with `collects`. When I (or my collecting skill) take it: −drop_refund_ms of this skill's
    // cooldown (−1 = all of it)
    std::int32_t drop_ms = 0, drop_refund_ms = 0;
    std::int16_t drop_radius = 40;
    bool drop_solid = false, collects = false;
    std::uint8_t drop_pick = 1;
    // [U-622] marks: a hit puts my mark `mark` (an id 1 … 255) for mark_ms; a hit on a unit with my mark `mark_use` takes it
    // away for + mark_dmg_pct % damage (that hit puts no new mark). ([U-602] "dash to the marked" is a condition row:
    // {Mark id → DashTo}; the .champ key mark_dash = 1 still loads as that row.) E.g. Q: casts 2, stage 1 Bolt, stage 2 Dash.
    std::uint8_t mark = 0, mark_use = 0;
    std::int32_t mark_ms = 0;
    std::int16_t mark_dmg_pct = 0;
    // [U-614] the groups of cc (and self_cc) when it is DebuffImmune (kCc… bits), SpellShield (kSpell…), DamageReduction
    // (kDr…, cc_val = the %); self_cc: a status the caster gets when casting it (self_cc_val its strength)
    std::uint16_t cc_groups = 0;
    StatusKind self_cc = StatusKind::Count;
    std::int32_t self_cc_ms = 0, self_cc_val = 0;
    // [U-614] stat changes for a time (attack / attack speed / cooldown debuffs, defence shred flat or %, stealing, buffs):
    // how 0 = on the unit hit, 1 = on me when cast, 2 = stolen: the unit hit loses it, I gain it; stacks = up to this many
    struct StatChange { StatKey key = StatKey::Count; std::int32_t value = 0; bool pct = false; std::uint8_t how = 0, stacks = 1; std::int32_t ms = 0; };
    std::array<StatChange, 2> stat_changes{};
    std::uint8_t zone = 0;      // [U-614] Field: 1 my team inside cannot be hit from outside (Gwen W), 2 my team inside takes no damage
    std::int32_t bush_ms = 0;   // [U-614] Burst / Field: grows bushes on the free ground under it for this long (Ivern W)
    std::int32_t trap_ms = 0;   // [U-614] Burst: a trap — it waits this long until an enemy touches it, then goes off (after delay_ms) …
    bool trap_hidden = false;   // … unseen by enemies (true sight within its range shows it)
    // ---- [U-602][U-607][U-603] conditions worker: "if … then …" rows, scaling, marked ground (mechanics/conditions.cpp)
    // A row: if `what` (CondIf, with its `value`) passes — or does NOT pass when `negate` — then `then` (CondDo, with its
    // `amount`). Two rows with the same condition, one negated, give "if … else …". Unused rows: what = None.
    struct Cond {
        std::uint8_t what = 0;    // CondIf
        std::int32_t value = 0;   // what the condition compares with (see Cond)
        std::uint8_t then = 0;    // CondDo
        std::int32_t amount = 0;  // how much (see CondDo)
        bool negate = false;
    };
    std::array<Cond, 4> conds{};
    // [U-607] scaling beyond ranks and stats: + scale_pm ‰ damage per step of scale_by (ScaleBy), at most + scale_max %
    std::uint8_t scale_by = 0;
    std::int16_t scale_pm = 0, scale_max = 100;
    // [U-603] marked ground: the skill leaves a faint mark on the ground (id ground_mark 1 … 255) for ground_ms
    // (+ ground_ms_rank per rank above 1, stretched like durations by the sky), ground_radius big (0 = the skill's radius,
    // else 150). It lies where the skill lands (point skills) or where the caster stands (all other skills).
    // Other skills react to it with the conditions OnGround / MeOnGround / OverGround.
    std::uint8_t ground_mark = 0;
    std::int32_t ground_ms = 0, ground_ms_rank = 0;
    std::int16_t ground_radius = 0;
    // ---- [U-588 … U-591] rules worker: chances, evasions, criticals (game/mechanics/chances.cpp)
    // [U-588] "X % chance for an effect": each roll (pct 1 … 100, + the caster's effect_chance) decides, per unit hit,
    // whether the effects in `on` happen (kFx… bits: damage, crowd control, movement, stat changes, marks, dispel)
    struct Chance { std::uint8_t pct = 0, on = 0; };
    std::array<Chance, 2> chances{};
    std::uint8_t chance_off = 0;  // [U-591] where chances are not allowed, those effects: 0 never happen, 1 always happen
    // [U-588] unavoidable: this % of the damage lands even when the unit evades (100 = it cannot be evaded at all) …
    std::int16_t unavoidable = 0;
    bool unavoidable_cc = false;  // … its crowd control lands even when the unit evades (CC evasion too)
    // [U-590] Smite-like critical skill damage: crit 0 = it can crit, 1 = never, 2 = only its sweet spot; crit_pct = its
    // own crit damage % (0 = the caster's skill_crit_damage)
    std::uint8_t crit = 0;
    std::int16_t crit_pct = 0;
    // ---- [U-614] attacks / states / resources worker (coreB)
    std::uint8_t auto_mode = 0;      // casting it switches the autoattack mode: 1 the next one, 2 … 5 = mode 1 … 4 (ChampionDef autos / auto_modes)
    std::int32_t auto_mode_ms = 0;   // … for this long, then the mode before comes back (0 = it stays)
    // [U-614] hit counters: the passive (proc) fires on every proc_every-th counted hit (three-hit passives) …
    std::uint8_t proc_every = 0;     // … 0 / 1 = on every hit of its trigger
    std::uint8_t proc_counts = 0;    // what counts: 1 autoattack hits, 2 skill hits (bits; 0 = the trigger's own kind)
    std::int32_t proc_window_ms = 0; // the count starts again after this long without a counted hit (0 = it waits)
    bool proc_same_target = false;   // only hits on the same unit count (a new target starts again)
    // [U-614] the next N autoattacks are empowered (a skill that empowers the next one: 1; with aa_reset it comes at once)
    std::uint8_t empower_hits = 0;
    std::int16_t empower_pct = 0;    // + % damage of each empowered autoattack …
    std::int32_t empower_dmg = 0;    // … + flat damage
    std::int32_t empower_ms = 0;     // they wait this long (0 = 6 s)
    std::int16_t empower_range = 0;  // + autoattack range while they wait
    bool empower_cc = false;         // the empowered autoattacks put this skill's crowd control (cc, cc_ms, cc_val)
    std::uint8_t empower_max = 0;    // > 0: a new cast (or a caught thing) adds to those left, up to this many (0 = it starts again)
    // [U-614] charges (`charges`) also come back when (bits): 1 my autoattack hits, 2 this skill hits an enemy, 4 any of my
    // skills hits, 8 a champion takedown, 16 a last hit on a minion / monster. charge_ms 0 = ONLY that way
    std::uint8_t charge_on = 0;
    // [U-614] charge-up: the key is HELD up to charge_up_ms (the cast goes when it is let go, or when full); range and damage
    // grow from the skill's own to charge_range_pct / charge_dmg_pct % of it. While charging the cast's `move` rule holds
    std::int32_t charge_up_ms = 0;
    std::int16_t charge_range_pct = 100, charge_dmg_pct = 100;
    bool charge_cc_full = false;     // its crowd control only when fully charged
    // [U-614] casting it empowers my next skills (an empowering ultimate): the next empower_skills casts (keys empower_slots,
    // bit per key like lock_slots; 0 = all the others) within empower_skill_ms (0 = 8 s) deal + empower_skill_pct % damage
    // and are empower_skill_size % bigger (range, width, radius)
    std::uint8_t empower_skills = 0;
    std::int16_t empower_skill_pct = 0, empower_skill_size = 0;
    std::int32_t empower_skill_ms = 0;
    std::uint16_t empower_slots = 0;
    // ([U-614] isolated targets are condition rows: {Isolated / Alone → Damage}, {not Isolated / Alone → Cc None}; the .champ
    // keys isolated, isolated_pct, isolated_range, isolated_cc still load as those rows)
    // [U-614] detection: the caster sees invisible enemies within true_sight for true_sight_ms; a hit reveals the unit for reveal_ms
    std::int16_t true_sight = 0;
    std::int32_t true_sight_ms = 0, reveal_ms = 0;
    // [U-614] the champion's own currency (ChampionDef coins): a kill by this skill gives coins_on_kill more; in the shop the skill
    // can be upgraded up to upgrade_max times for upgrade_cost coins each: + upgrade_pct % damage, − upgrade_cd_pct % cooldown each
    std::int16_t coins_on_kill = 0, upgrade_cost = 0;
    std::uint8_t upgrade_max = 0;
    std::int16_t upgrade_pct = 0, upgrade_cd_pct = 0;
    // [U-614] gold as a skill effect: every champion it reaches gets gold_give (allies of an ally skill; on enemies: I get it);
    // gold_own: the gold comes out of my own purse (a gift; nothing when I do not have it). xp_on_hit: XP for every enemy champion hit
    std::int16_t gold_give = 0;
    bool gold_own = false;
    std::int16_t xp_on_hit = 0;
    // [U-614] repeated damage later: a hit marks the unit; echo_pct % of all the damage I deal to it for echo_ms is dealt again
    // (as true damage) when the time ends — or at once when this skill is cast again (echo_pop)
    std::int16_t echo_pct = 0;
    std::int32_t echo_ms = 0;
    bool echo_pop = false;
    bool cuts_bushes = false;        // [U-614] its hitbox cuts the bushes it touches (they grow back later)
    // ---- [U-614] core, worker coreA: movement / terrain / objects
    // the walked path: every champion's last 10 s of positions are kept. path_use 1 = a Wall raises its segments along the
    // path I walked in the last path_ms (up to its width long; e.g. cast 1 a haste, cast 2 the wall); 2 = it takes me back
    // to where I was path_ms ago (then the skill acts there, e.g. a Burst with range 0)
    std::int32_t path_ms = 0;
    std::uint8_t path_use = 0;
    std::int32_t trail_ms = 0;  // a trail: for dur_ms I leave pieces of this skill's field (radius) on my way, each stays trail_ms
    // a Field where enemies (bit 16: everybody) cannot use these movement skills, and their dashes stop on entering it:
    // 1 dashes, 2 blinks and teleports, 4 flights (Flight, Avatar State, Water Spout), 8 grapples that pull the caster
    std::uint8_t no_dash = 0;
    // catchable things (the [U-599] drops): the thing first flies drop_fly_ms and lands drop_ahead units further along the
    // skill's way (minus: back toward me); where and when is shown; it can be caught only after landing. Catching it gives
    // me drop_buff for drop_buff_ms (strength drop_buff_val) and, with empower_hits, holds it again
    std::int32_t drop_fly_ms = 0;
    std::int16_t drop_ahead = 0;
    StatusKind drop_buff = StatusKind::Count;
    std::int32_t drop_buff_ms = 0, drop_buff_val = 0;
    // (holding a thing is the empowered autoattacks of coreB: casting it or catching its thing gives empower_hits more, up
    // to empower_max; with drop_ms each empowered hit throws the thing up again. The .champ keys hold_ms, hold_pct, hold_max
    // load as empower_ms, empower_pct, empower_max)
    std::uint8_t knock_from = 0;  // the push (knock) goes: 0 the usual way, 1 out from the skill's middle (all directions), 2 away from me
    std::int32_t carry_ms = 0;    // a hit enemy is carried along beside me this long (held, cannot act), like a scorpion's grab
    // a kick: the unit hit flies `kick` units along the skill's way (grapple_speed); enemies it passes take kick_pct % of the
    // hit and are knocked up kick_up_ms. kick_bodies: 1 a unit the hit kills flies on as a body, 2 the skill also kicks the
    // dead bodies it touches (moving bodies)
    std::int16_t kick = 0, kick_pct = 100;
    std::int32_t kick_up_ms = 1'000;
    std::uint8_t kick_bodies = 0;
    // a condition on its displacements (push, pull, kick): a unit that a wall stops on the way gets wall_cc for wall_cc_ms
    // (strength cc_val) and + wall_dmg_pct % of the hit as damage (a wall slam; also the end of a pin, pin_range)
    StatusKind wall_cc = StatusKind::Count;
    std::int32_t wall_cc_ms = 0;
    std::int16_t wall_dmg_pct = 0;
    std::uint8_t base_dirs = 0;  // 4 / 8: its way snaps to the nearest of the 4 (map sides) / 8 base directions; its push goes straight that way
    // walls of every kind: a barrier (a walkable line, `width` long, of the skill's element) for dur_ms: 1 held in front of me
    // (it moves with me), 2 standing where cast, across the aim. It destroys what it blocks (barrier_blocks): 1 enemy skill
    // projectiles, 2 enemy autoattacks and tower shots, 4 enemy dashes (they stop), 8 also my team's; barrier_elems: only
    // these elements (1 water, 2 earth, 4 fire, 8 air, 16 no element; 0 = all). A Wall skill with a barrier raises only it.
    std::uint8_t barrier = 0, barrier_blocks = 1, barrier_elems = 0;
    // what this projectile / dash passes: 1 stone walls and rocks, 2 ice walls, 4 metal walls, 8 trees, 16 barriers
    std::uint8_t pass_walls = 0;
    std::int32_t phase_ms = 0;   // a state: after the cast I walk through walls and trees (those in dash_terrain, else all) this long
    std::int16_t wall_hit_pct = 0;  // damage to walls: this % of the usual (0 = usual); area skills with it hit the wall cells they cover
    // summons: `summon` own minions (spirits, animals) at the aimed point (range 0: beside me) for summon_ms: they follow me,
    // attack what I attack (else the nearest enemy close to me) and vanish when the time ends or I die. summon_hp / summon_atk:
    // their HP / attack (0 = summon_pct % of mine); summon_look: 0 a minion of my team, 1 … 13 a spirit / animal look (the
    // monster names). clone: they are copies of me (my picture, name, attack range; enemies see a champion) — a decoy
    std::uint8_t summon = 0, summon_look = 0;
    std::int32_t summon_ms = 0, summon_hp = 0, summon_atk = 0;
    std::int16_t summon_pct = 40;
    bool clone = false;
    // a controlled ball (an object of mine that lasts): 1 this skill moves it (it flies to the aimed point at the skill's speed;
    // made there from me if I have none), 2 this skill is cast FROM the ball, 4 it attaches the ball to the ally nearest the
    // aimed point (it follows them). Too far from me (1 300), it comes back to me.
    std::uint8_t ball = 0;
    // vanish: for vanish_ms I am gone (untargetable, unseen even by true sight); I come out where I last clicked to move, or
    // where I recast this skill, within vanish_range of where I vanished. enter: instead I go INTO the unit nearest the aimed
    // point (1 an enemy, 2 an ally, 3 either) and move with it; coming out of an enemy deals this skill's damage again
    std::int32_t vanish_ms = 0;
    std::int16_t vanish_range = 400;
    std::uint8_t enter = 0;
    // revive (a passive or any learned skill; items have the same): dying, I come back after revive_ms 1 at my base, 2 where I
    // died, with revive_hp_pct % HP; then this skill's cooldown runs
    std::uint8_t revive = 0;
    std::int32_t revive_ms = 0;
    std::int16_t revive_hp_pct = 30;
    // taking an element from the ground at the aimed point (within needs_range): water / a puddle → Water, ice → Ice, lava →
    // Lava, fire nearby → Fire, a tree → Wood, mud → Mud, metal → Metal, rock / stone → Earth. The skill becomes that element
    // (with its rules) and, without its own crowd control, gets the element's effect (water slows, ice / wood roots, mud
    // slows more, fire / lava burn, earth / metal hit harder). ground_elem_ms > 0: I keep the element that long for these skills
    // (not ground_ms: that is the marked ground of the conditions)
    bool ground_elem = false;
    std::int32_t ground_elem_ms = 0;
    // ---- [U-614] Dota-like / Smite-like sections (worker dota): mechanics/dota.cpp, mechanics/smite.cpp; each behind its Mech
    // skill stealing: a hit on an enemy champion takes one of its skills onto my key steal_to (Slot number 1 Q … 8 G; 0 = T,
    // else Y when that key has no skill of its own, else this skill's own key) for steal_ms (0 = until the next steal).
    // steal 1 = its last cast skill, 2 = the skill on the key I press next (within 3 s; not an ultimate; no press = its last
    // cast), 3 = the same, ultimates too, 4 = its ultimate at once (Sylas-like). The stolen skill has this skill's rank and the
    // cooldown of its new key. steal_to 9 = this skill's own key; steal_once: it goes back after one cast (or at steal_ms)
    std::uint8_t steal = 0, steal_to = 0;
    std::int32_t steal_ms = 0;
    bool steal_once = false;
    // random damage: each cast rolls its damage between roll_lo and roll_hi % (both 0 = no roll); roll_cc 1 = its crowd
    // control time rolls the same way, 2 = the other way (a weak hit holds longer). Random effects: condition rows "random"
    std::int16_t roll_lo = 0, roll_hi = 0;
    std::uint8_t roll_cc = 0;
    // multicast: multicast_pct % chance that the cast comes once more (rolled again for each, up to multicast_max more,
    // 0 = 3), 0.3 s apart. On a passive (P) it is the chance of every skill of the champion
    std::uint8_t multicast_pct = 0, multicast_max = 0;
    // spell immunity: immune_ms of immunity to magic damage, enemy debuffs and enemy targeted skills; each cast lasts
    // immune_less_ms less, down to immune_min_ms (skill damage reduction for a time: self_cc DamageReduction + cc_groups Skills)
    std::int32_t immune_ms = 0, immune_less_ms = 0, immune_min_ms = 0;
    // attaching (League- and Dota-like): attach 1 = I ride inside the ally nearest the point (untargetable, moving with them,
    // casting from there), 2 = a tether: I stay tied to them (pulled after them when farther than attach_range, it breaks
    // at twice that). It ends when cast again, when they die or after dur_ms (0 = no end). attach_share % of all the healing I
    // get goes to them too
    std::uint8_t attach = 0;
    std::int16_t attach_range = 600, attach_share = 0;
    std::int16_t aura = 0;        // the stats it gives while learned (learned) also go to allied champions within this range
    std::int32_t mana_burn = 0;   // a hit burns this much mana (points) …
    std::int16_t mana_burn_pct = 0;  // … and deals this % of the burned mana as damage
    bool ward = false;            // its summons are wards: they stand still, do not attack, are hidden from enemies (true sight
                                  // shows them) and see around (radius; true_sight > 0: they see invisible enemies too)
    // ---- [U-589 … U-614] League section worker (mechanics/lol.cpp): each block works only where its League mechanic is allowed
    // [U-594] execution: a hit that leaves an enemy champion under execute_pct % health kills it (execute_sweet: only on the sweet spot)
    std::int16_t execute_pct = 0;
    bool execute_sweet = false;
    // [U-594] devour: the unit nearest the aimed point (1 an enemy, 2 an ally, 3 either) goes inside me for devour_ms: an ally rides
    // safe (nobody can hit it, it moves with me), an enemy is swallowed (it cannot act). It comes out when the time ends, or the
    // recast spits it out toward the point (within vanish_range)
    std::uint8_t devour = 0;
    std::int32_t devour_ms = 0;
    // [U-614] brittle: units this skill's crowd control holds become brittle; my next hit on one deals + brittle_pct % of its max HP
    std::int16_t brittle_pct = 0;
    // [U-614] borrowed skills: 2 = aimed at a fallen enemy champion's body: I take its form (its look, its Q W E) for borrow_ms;
    // 3 = mimic: it casts again the last skill I cast (on this key's rank). (1, taking an enemy's ultimate for one cast, is skill
    // stealing: the .champ key borrow = 1 loads as steal 4, steal_to 9, steal_once, steal_ms = borrow_ms or 60 s)
    std::uint8_t borrow = 0;
    std::int32_t borrow_ms = 0;
    std::int32_t disguise_ms = 0;   // [U-614] enemies see me as the ally champion nearest the aimed point this long (a champion's hit ends it)
    std::int32_t grant_ms = 0;      // [U-614] picking up this skill's thing on the ground gives me a random special skill on a free key (T / Y) this long
    // [U-614] bailout: the ally it reaches (a Shield) — or me, on a passive — does not die within bailout_ms: it comes back to full health
    // that drains away over 3 s (a passive: over bailout_ms); a takedown in that time saves it
    std::int32_t bailout_ms = 0;
    // [U-614] teleports: a Blink brings my allies within team_radius along; reveal_all_ms: every enemy champion is seen this long
    std::int16_t team_radius = 0;
    std::int32_t reveal_all_ms = 0;
    // [U-614] cards: the cast starts a cycle through the cast stages (cycle_ms each); casting again picks the one shown, and the next
    // autoattack deals that stage's dmg_pct % of the skill's damage: stage 1 gives the cost back, 2 hits all around (radius, cc2), 3 puts cc
    std::int32_t cycle_ms = 0;
    // [U-614] style (a passive): every hit with another key than the last one (autoattacks are one key) adds a grade, up to style_max,
    // lost after style_ms without a hit; each grade + style_pct % move speed. style_need: castable only at the full grade
    std::uint8_t style_max = 0;
    std::int32_t style_ms = 0;
    std::int16_t style_pct = 0;
    bool style_need = false;
    // [U-614] forging: casting it upgrades one item of mine and of every ally champion within radius into its masterwork (ItemDef
    // upgrade); forge_anywhere (a passive): I buy anywhere after 3 s without taking damage
    bool forge = false, forge_anywhere = false;
    // [U-614] a portal for dur_ms from where I stand to the aimed point: every unit that walks into its start (radius) comes out at its end
    bool portal = false;
    bool shroud = false;            // [U-614] a Field that hides my team inside it (invisible while there)
    // [U-614] permanent stacks: a kill by this skill (a passive: by me; with proc 5 / 6 at its takedowns / kills) gives + stack_value of stack_key
    // for good (and + stack_size model size, 100 = 1 %)
    StatKey stack_key = StatKey::Count;
    std::int32_t stack_value = 0;
    std::int16_t stack_size = 0;
    std::int16_t drain_pct = 0;      // [U-614] I heal this % of the damage this skill deals
    std::int16_t heal_taken_pct = 0; // [U-614] I heal this % of the damage I took in the last path_ms (0: 4 s) — a rewind
    std::int32_t untargetable_ms = 0; // [U-614] after the cast nobody can target or hit me this long (I still walk), like a pool of blood
    // [U-614] seeking (a passive): champions under seek_pct % health (seek_who 1 enemies — sensed by me too —, 2 allies) within 2 500
    // make me seek_haste % faster while I walk toward them
    std::int16_t seek_pct = 0, seek_haste = 0;
    std::uint8_t seek_who = 0;
    // [U-614] grit (a passive): grit_pct % of the damage I take is stored (up to 25 % of my max HP, lost 4 s after the last hit);
    // a skill with grit_use turns it into a shield of grit_use % of it
    std::int16_t grit_pct = 0, grit_use = 0;
    bool avenge = false;             // [U-614] a passive: killing the champion that killed an ally in the last 60 s brings that ally back at once
    std::int16_t drop_heal_pct = 0;  // [U-614] picking up this skill's thing on the ground heals me this % of my max HP
    // ([U-639] a cast stage's own picture, stageN.sheet: now stage_vis below, [U-763])
    // ---- [fin-sections] sections worker
    std::uint8_t summoner = 0;         // [U-575] a League-like summoner spell (Summoner, game/skills/summoners.hpp): World::cast_summoner acts
    // [U-657] Dota-like scepter (Mech::Scepter): the skill (by name, any champion's, Q option or special) this ultimate becomes while its
    // champion carries a scepter (scepter_add 0), or that is added on a free key (Y, else T; scepter_add 1) — on top of the stat upgrade
    std::string_view scepter_skill{};
    std::uint8_t scepter_add = 0;
    // [U-614] Smite-like god passives (Mech::ItemCountStats): while learned (a passive: always) + item_stat_value of item_stat for every
    // item carried (e.g. defence per item, like the gods whose protections grow with their build)
    StatKey item_stat = StatKey::Count;
    std::int32_t item_stat_value = 0;
    // ---- [fin-kits] [U-614] the kit mechanics still missing from the League and core lists (kit.cpp, companions.cpp, lol.cpp, conditions.cpp)
    // marks others set off: who sets my mark (`mark`) off by hitting the marked unit (bits): 1 ally champions' autoattacks, 2 ally champions'
    // skills, 4 my autoattacks, 8 my other skills (0 = only my skills with mark_use, the usual). Set off, it deals mark_pop (+ mark_pop_lvl per
    // my level above 1) + mark_pop_hp of the unit's max HP (100 = 1 %) with this skill's damage type and element; I heal mark_pop_heal % of it
    std::uint8_t mark_trigger = 0;
    std::int16_t mark_pop = 0, mark_pop_lvl = 0, mark_pop_hp = 0, mark_pop_heal = 0;
    // marks on a side (vitals): 1 on a random side of the unit hit (north, east, south or west on the map), 4 on all four sides. Shown on the
    // ground beside it (it follows the unit), each one is set off (mark_trigger; 0 = my autoattacks and skills) only by a hit from its side and
    // lasts mark_ms. A passive with proc 3 puts one on the nearest enemy champion within 1 000 every proc_cd_ms
    std::uint8_t mark_sides = 0;
    // a recast of this skill (casts 2+) sets off my waiting blasts of it at once and splits my flying projectiles of it (nothing new is cast)
    bool pop_recast = false;
    // a splitting projectile: where it ends (a hit, the end of its way or pop_recast) it splits into 2 pieces at ± split_deg (0 = 90°, right
    // angles) of its way; each flies split_range (0 = its range) with split_pct % of its damage
    bool split = false;
    std::int16_t split_deg = 0, split_pct = 100, split_range = 0;
    // bounces: a Bolt jumps after each hit to the nearest other enemy within bounce_range (champions first), `bounce` times; a Burst lands
    // `bounce` more times further along its way (each jump half as far as the one before, 0.3 s later)
    std::uint8_t bounce = 0;
    std::int16_t bounce_range = 600;
    bool empower_skill = false;  // the empowered strike carries the learned skill's damage type and ratios
    std::int16_t proc_pct_max_hp_rank = 0;  // ranked on-hit passives, hundredths of one percent per additional rank
    // Per tick of a learned attack passive. Reapplying refreshes dur_ms without restarting tick_ms.
    std::int32_t proc_dot = 0, proc_dot_rank = 0;
    std::int32_t proc_dot_bonus_ad_bp = 0, proc_dot_ap_bp = 0;  // basis points (250 = 2.5%)
    bool return_true = false;  // A returning bolt switches to true damage on the homeward leg.
    bool returns = false;       // a Bolt flies back to me at the end of its way (it can hit everything again on the way back)
    bool recall_drops = false;  // calls my things on the ground (drop_ms of my skills) back to me: each flies to me as this skill, hitting
    // summons: how they act. summon_ai 0 follow me (the usual); 1 stand where made and guard: attack what I attack within summon_reach, else
    // the nearest enemy in it (summon_reach over 150 = they shoot); 2 a hidden trap: an enemy within summon_reach makes it rush there and
    // burst (this skill's damage, crowd control and radius); 3 a striker: every summon_every_ms it slams a line summon_reach long and `width`
    // wide toward the nearest enemy in reach (a 0.6 s warning; this skill's damage and crowd control). summon_move: this skill sends my
    // standing summons (1) to the aimed point: each flies there as this skill, hitting on the way
    std::uint8_t summon_ai = 0;
    std::int16_t summon_reach = 0;
    std::int32_t summon_every_ms = 0;
    bool summon_move = false;
    // evolution: this skill is the EVOLVED form of a key (ChampionDef evolved): the key becomes it for good when my evolve_stat reaches
    // evolve_at (stat_value units: 100 = 1 point or 1 %; attack speed: 10 000 + bonus %), or at my level evolve_level
    StatKey evolve_stat = StatKey::Count;
    std::int32_t evolve_at = 0;
    std::uint8_t evolve_level = 0;
    // map pickups for me (a passive, League section): every pickup_ms one appears (pickup_at 0 anywhere on the map, 1 by my fountain), at
    // most pickup_max at once (0 = 1), seen by my team only. Walking over it takes it: my count grows (ScaleBy::Pickups), and I get this
    // passive's drop_buff (drop_buff_ms, drop_buff_val), drop_heal_pct, gold_give, xp_on_hit and empower_skills (my next skills stronger)
    std::int32_t pickup_ms = 0;
    std::uint8_t pickup_at = 0, pickup_max = 0;
    // ---- [fin-bending] bending worker: [U-247] snow, [U-314] wall weight
    bool snow_bend = false;          // [U-247] air: takes snow near me (a snow cloud, glacier, ice; needs_range) and throws it: a snow cloud
                                     // of the skill's radius at the point for dur_ms (it blocks sight; the skill's hits: a weak blind)
    std::int16_t bend_strength = 0;  // [U-314] the heaviest wall it can bend (push), 100 = weight 1.00 = a standard wall; 0 = 100.
                                     // × the caster's elemental strength for the skills it covers (World::bend_power)
    // ([U-242] how its effects meet the same effect already on the unit: [U-739] `stack`, at the end)
    // ---- [fin-world] [U-686] drawn moving skills (control 1, a Bolt / Wave: effects.cpp). draw_speed 0 = steered (it turns toward the
    // cursor at steer_turn); 1 = drawn at a fixed speed: while the key is held its head follows the path the mouse draws, always at the
    // skill's own speed; 2 = drawn at a changeable speed: it follows the mouse as fast as the mouse moves, at most draw_cap units a second
    // (0 = the skill's speed), and waits where the mouse rests. It can be drawn for draw_ms (0 = 3 s), then it flies on by itself
    std::uint8_t draw_speed = 0;
    std::int16_t draw_cap = 0;
    std::int16_t draw_ms = 0;
    // ---- [sec-vision] [U-688] vision and stealth (mechanics/stealth.cpp; League parts: mechanics/lol_vision.cpp)
    // stealth: casting it hides me (a passive: by itself, while it is learned): 1 invisible (only true sight shows me), 2 camouflaged
    // (seen only with an enemy champion within camo_r, or true sight). stealth_ms how long (0 on a passive: it stays); stealth_wait_ms:
    // it hides me again this long after an attack, a cast or what stealth_rules says broke it (Teemo 1.5 s, Evelynn 4 s, Senna 1.75 s).
    // stealth_rules (bits): 1 my casts keep it, 2 my autoattacks keep it, 4 walking ends it (not inside a bush), 8 damage from a champion
    // or a turret ends it. stealth_leap: from it my autoattack reaches this much farther and I leap at the target (an ambush)
    std::uint8_t stealth = 0, stealth_rules = 0;
    std::int32_t stealth_ms = 0, stealth_wait_ms = 0;
    std::int16_t camo_r = 0, stealth_leap = 0;
    // a Field that camouflages my allied champions inside it (camo_r; 0 = 400) until it ends; outside it enemies who see the place see
    // a silhouette of them (Cloak of Mist). veil_haste: + % move speed while they have it
    bool veil = false;
    std::int16_t veil_haste = 0;
    std::uint8_t true_sight_sees = 0;  // what its true sight shows (kSee… bits: hidden, camouflaged, wards, traps; 0 = all)
    // traps (a Burst with trap_ms, or summons with summon_ai 2): seen by everybody for trap_arm_ms, then hidden; trap_hits: killed by
    // that many champion autoattacks (true sight that shows traps makes them targetable); trap_limit: at most this many, the oldest goes
    std::int32_t trap_arm_ms = 0;
    std::uint8_t trap_hits = 0, trap_limit = 0;
    // point-and-click on allies: target_side −1 by its kind (ally skills: allies; dashes, blinks: either side; the rest enemies),
    // 0 enemies, 1 allies, 2 either side, 3 only me. On an ally (Mech ally_targets for "either side"): no damage, no enemy crowd control;
    // it gives them ally_cc for ally_cc_ms (strength ally_cc_val), a dash / blink goes to them. [avl-b5] A skill that is not targeted
    // (and not an ally skill) gives its ally_cc to the allied champions it touches: a Field at every tick, the others once per pass
    // (DebuffImmune / DamageReduction groups: cc_groups)
    std::int8_t target_side = -1;
    StatusKind ally_cc = StatusKind::Count;
    std::int32_t ally_cc_ms = 0, ally_cc_val = 0;
    // Opt-in ally payloads. Mobility shield 1 applies on release, 2 at channel start.
    std::uint8_t ally_mobility_shield = 0, ally_shield_amp_pct = 0, ally_shield_threshold_pct = 0;
    std::uint8_t ally_hit_charges = 0, ally_hit_slow_ap = 0, ball_defence = 0;
    // ---- [sec-roles] [U-614] the Zaahen-like kit mechanics (core, everywhere: mechanics/kit.cpp)
    // champion stacks (a passive): every enemy champion my autoattack or skill damages gives a stack (a skill: one per champion it hits),
    // up to champ_stacks; each new one refreshes champ_stack_ms, after that they fall 1, 2, 3 … every 0.5 s. Each stack + champ_stack_lo
    // (my level 1) … champ_stack_hi (level 18) % of champ_stack_key (100 = 1 %); champ_stack_double: twice that at the most stacks
    std::uint8_t champ_stacks = 0;
    std::int32_t champ_stack_ms = 0;
    StatKey champ_stack_key = StatKey::Count;
    std::int16_t champ_stack_lo = 0, champ_stack_hi = 0;
    bool champ_stack_double = false;
    // values by my level: brackets start at level 1, lvl_at[0], lvl_at[1], lvl_at[2] (0 = no more brackets); lvl_cd_ms: its cooldown
    // in each (0 = cd_ms), lvl_revive_hp: revive_hp_pct in each (0 = revive_hp_pct)
    std::array<std::uint8_t, 3> lvl_at{};
    std::array<std::int32_t, 4> lvl_cd_ms{};
    std::array<std::int16_t, 4> lvl_revive_hp{};
    // revive 3 (a passive, with its cooldown): damage that would kill me leaves me alive — invulnerable, untargetable and unable to act for
    // revive_ms while I heal revive_hp_pct % of my max health over that time; revive_stacks: only at the most champion stacks (they are
    // full again when I rise). Summoner spells that are ready wait 5 s
    bool revive_stacks = false;
    // a returning Bolt (returns): the way back deals return_pct % of the damage (0 = the same); where it turns, the enemies it touches get
    // turn_cc for turn_cc_ms and are pulled turn_pull units toward me
    std::int16_t return_pct = 0, turn_pull = 0;
    StatusKind turn_cc = StatusKind::Count;
    std::int32_t turn_cc_ms = 0;
    // a leap (a Burst with leap_ms): I fly to the aimed point over walls in leap_ms (the Burst's delay should match): meanwhile no other
    // skill, no displacement or crowd control on me, leap_dr % less damage taken (until the slam + 250 ms). heal_champ: I heal this much (+
    // heal_champ_ad % of my bonus attack) for every enemy champion the skill hits
    std::int32_t leap_ms = 0;
    std::int16_t leap_dr = 0;
    std::int32_t heal_champ = 0;
    std::int16_t heal_champ_ad = 0;
    // empowered autoattacks (empower_hits): each heals me empower_heal of my max health (100 = 1 %; half on non-champions), + empower_crit
    // % critical chance; monster_pct: they deal this % to monsters (0 = 100)
    std::int16_t empower_heal = 0, empower_crit = 0, monster_pct = 0;
    // ---- [sec-dota] [U-692] Dota-like section: the Avatar Shard (Mech::Shard) upgrades this skill (shard 1; none marked: the champion's
    // E): + shard_dmg_pct % damage, − shard_cd_pct % cooldown (0 = 20 / 15), + 10 % size
    std::uint8_t shard = 0;
    std::int16_t shard_dmg_pct = 0, shard_cd_pct = 0;
    // ---- [U-694] League section: on-attack effects (Mech::OnAttack, mechanics/lol.cpp lol_on_attack). applies_on_attack: a hit of this
    // skill also sets off my on-attack effects (Ezreal Q-like), at on_attack_pct % of their strength (Katarina R-like: 25-35); a passive
    // with proc 7 fires the moment my autoattack leaves (a miss too) — attack_bolts: a companion then fires this many bolts at what I
    // attack (Lulu Pix-like), each proc_dmg + ap % of my elemental power, magic (proc 7 without bolts: the passive's usual proc effect)
    bool applies_on_attack = false;
    std::uint8_t on_attack_pct = 100;
    std::uint8_t attack_bolts = 0;
    // A companion follows the last recipient for a limited time. Passive
    // bolts inherit the attacker's target and the companion owner's power.
    std::uint16_t companion_ally_ms = 0, companion_enemy_ms = 0;
    bool companion_shot = false;
    std::uint16_t slow_step_ms = 0;
    std::int16_t slow_step = 0, slow_step_rank = 0, ally_cc_ms_rank = 0;
    std::uint16_t slow_attack_pct = 0, ally_attack_bp = 0, ally_attack_rank_bp = 0, ally_haste_ap = 0;
    // ---- [U-719] the Avatar Legends pack (core): a passive's proc also heals the ally champion nearest to me (within 700) for
    // proc_heal_ally of ITS max health (100 = 1 %; Katara's Hope)
    std::int16_t proc_heal_ally = 0;
    // ---- [avl-b2] [U-719] Avatar Legends engine work (core, everywhere)
    // E1 spirit projection (project_ms): my spirit leaves my body that long. The body stays where I stood (a still copy: any damage to it
    // reaches me and ends the projection), the spirit cannot be targeted, walks through walls and trees, sees project_sight around it
    // (0 = 2 400) and cannot attack or cast; the recast (or the end) wakes me in my body
    std::int32_t project_ms = 0;
    std::int16_t project_sight = 0;
    // E2 bending loss (bend_loss_ms): an enemy champion this hits loses the bending of one key — its last cast bending skill of W E R T —
    // that long (−1: the rest of the match). Only an ally Avatar's skill with restore_bending gives it back (the allies within its radius)
    std::int32_t bend_loss_ms = 0;
    bool restore_bending = false;
    // E3 puppet control (puppet): the Bloodbound this skill gives makes puppets, at most this many at once. A puppet's feet and autoattacks
    // are its bloodbender's: my move clicks walk it, my attack clicks make it strike that unit (its own allies too); with casts 2 the recast
    // makes each puppet cast its first ready skill at the point, against its own team
    std::uint8_t puppet = 0;
    // E7 giant form (giant, with size_bonus): the bigger body counts in every hitbox system, it walks over units and through trees, and its
    // player's camera pulls back with it
    bool giant = false;
    // ---- [avl-b3] [U-719] Avatar Legends batch 3 (core, everywhere: mechanics/casting.cpp, kit.cpp, companions.cpp)
    // E10 several elements at once: casting it puts me for dur_ms into a state where every Bolt / Wave / Burst / Cone skill I cast fires
    // elem_all versions (2 … 4) at once, each of another element (its own first, then the next of the Avatar cycle Fire → Air → Water →
    // Earth), each elem_all_pct % of the damage (0 = 40), the others with their element's effect when the skill has no crowd control
    // of its own (fire burns, water slows, earth hits 20 % harder, air pushes)
    std::uint8_t elem_all = 0;
    std::int16_t elem_all_pct = 0;
    // E10 element copy (a passive): an enemy skill with an element that hits me gives my NEXT damaging skill its element (and that
    // element's effect, like a taken ground element) if I cast it within copy_elem_ms
    std::int32_t copy_elem_ms = 0;
    // E6 the summons' attacks are of this skill's element (a dragon's fire breath); summon_reach over 150 makes followers shoot from
    // that far too. (A passive with summon: its summons stay by me while I live; one that falls comes back after the passive's cd_ms.)
    bool summon_elem = false;
    // ---- [avl-b4] [U-719] Avatar Legends batch 4 (core, everywhere: mechanics/legends.cpp, kit.cpp, combat.cpp)
    // E8 a chakra: an evolved skill (ChampionDef evolved, evolve_level) that opens at that level in every rule set (skills that evolve
    // are a League-section mechanic; a chakra is not)
    bool chakra = false;
    // E9 a personal comet: casting it puts me for its time (a Transform's, else dur_ms) under my own comet at `comet` % of its strength:
    // my firebending's power, sizes, cooldowns and fuel as the comet makes them, the condition "sky comet" passes for me, my screen is red
    std::uint8_t comet = 0;
    // borrow 4 = a mimic of what I saw: it casts the last skill another champion cast within its radius (0 = 1 000) of me in the last
    // 6 s (an enemy's too, never an ultimate) as mine, on this key's rank. borrow_pct: a mimicked skill (borrow 3 / 4) deals this % (0 = 100)
    std::int16_t borrow_pct = 0;
    // absorb: for the skill's dur_ms no damage reaches me — it is stored — and each hit of this skill (its blast when the time ends)
    // deals + absorb_pct % of what was stored (at most kAbsorbCapPct % of the unit's max health)
    std::int16_t absorb_pct = 0;
    // quench: casting it destroys the enemy projectiles, the enemy blasts still to land and the enemy zones within its radius of the point
    bool quench = false;
    // guard (a passive): guard_pct % of the damage that ally champions within guard_range (0 = 600) take from enemies is taken by me instead
    std::int16_t guard_pct = 0, guard_range = 0;
    // (a passive with drop_ms drops its thing at my feet at every cast of mine (casting.cpp); drop_heal_pct heals whoever of my team takes it;
    //  a passive's condition rows with "damage" count for every skill hit of mine (conditions.cpp))
    // ---- [avl-b5] [U-719] Avatar Legends batch 5 (core, everywhere: mechanics/legends.cpp, combat.cpp, casting.cpp)
    // a passive's proc also shields the ally champion nearest to me (within 700) with proc_shield_ally (hundredths of HP; Gyatso's gift)
    std::int32_t proc_shield_ally = 0;
    // (no new fields for the rest: proc 9 = a dash of mine, and a passive's empower_* at its proc; a passive with `needs` procs only
    //  while that is near; a passive's reveal_ms: an enemy champion I hurt is shown to my team wherever it is, and revealed, that long;
    //  a summon skill with proc_every N: every N-th hit of each summon puts the skill's cc on what it hits; an ally shield gives its
    //  "hit" stat changes to the allies it shields; a condition `ally <name>` of a champion not built in is found by its name in the match;
    //  a passive's scale counts for every skill hit of mine, like its damage rows (conditions.cpp))
    // ---- [avl-b6] [U-719] Avatar Legends batch 6 (core, everywhere: mechanics/legends.cpp, combat.cpp, world.cpp)
    // E5 passengers: casting it takes up to `passengers` allied champions within passenger_range (0 = 250) of me along for the skill's
    // time (a Dash: its way): they ride on me (moved with me, flying when I fly or ride water: ground skills miss them).
    // passenger_cast 0 = they only ride, 1 = they cast, 2 = they cast and autoattack. On the ground a rider's move click steps off.
    std::uint8_t passengers = 0, passenger_cast = 0;
    std::int16_t passenger_range = 0;
    // momentum (a passive): running on in one direction builds a haste up to momentum_pct % over momentum_ms (a turn of more than 45°
    // halves it, standing loses it); reaching full speed is its proc 10 (its empower_* on my next autoattacks: a charge at speed)
    std::int32_t momentum_ms = 0;
    std::int16_t momentum_pct = 0;
    // (a passive's proc_heal_ally / proc_shield_ally with a radius go to EVERY ally champion within it, not the nearest one)
    // ---- [looks2] [U-763] per-stage looks and a proc's reach (core, everywhere)
    // the look of each cast stage of a multicast (stage1 … stage3: stageN.vis.<key>, the keys of vis): only the keys a stage sets are its
    // own (stage_vis_set: bit per key, kLook…), every other one is the skill's vis (stage_look); a 4th cast and later ones look like the skill
    std::array<Visual, 3> stage_vis{};
    std::array<std::uint16_t, 3> stage_vis_set{};
    // a passive with a proc: + this much autoattack range while the proc is ready (its own cooldown passed, not broken): a charged
    // autoattack that reaches farther
    std::int16_t proc_ready_range = 0;
    // ---- [U-734] champion maker: skills made of parts, their damage numbers (docs/champion-file.md "Parts (phases)")
    // a part (ChampionDef parts: .champ part1 … part4) is cast by the cast of the skill on key part_key (1 + Slot; 0 = no key) part_at_ms
    // later, from part_from: 0 the caster (towards the aimed point), 1 the aimed point (on along the aim)
    std::uint8_t part_key = 0, part_from = 0;
    std::int32_t part_at_ms = 0;
    std::uint8_t popup = 0;  // the floating numbers of its damage (kPopupNames): 0 as usual, 1 small, 2 big, 3 quiet, 4 none
    // ---- [stacking] [U-739] ONE stacking rule (core/stat_rules.hpp) for everything this skill puts on a unit: its crowd control and
    // other statuses (on the target, on me, on allies, on catching its thing), its stat changes, its overlapping areas (a Field of it
    // again), its aura. .champ: same_source, other_source, max_stacks, source_is, values. Usual parts: the unit's, the version's table,
    // the game's table (core/status.hpp usual_stack). Replaces cc_rule [U-524] and fx_stack / fx_reapply / fx_source [U-242].
    StackRule stack{};
    // ---- [skillsync] [U-726] the skill's own LOOK script (game/fx_script.hpp): keys like `keys` (the hitbox script) that change only how
    // it looks, on top of the hitbox now and at the same phase (its life, its flight, or key_loop_ms: one clock for both). None = the look
    // is exactly the hitbox. .champ look.key1 … look.key6, look.key_count, look.script (a named script: kNamedScripts)
    std::array<HitKey, 6> look_keys{};
    std::uint8_t look_nkeys = 0;

    // Opt-in passive coefficients. Resource, AP and healing use hundredths at runtime.
    std::int16_t proc_heal_base = 0, proc_heal_growth = 0, proc_heal_ap = 0, mana_pct_per_100_ap = 0;
    std::int32_t fixed_recast_gap_ms = 0;  // nonzero also anchors the window to the first cast
    bool parts_on_recast = false;
    std::uint8_t part_targets = 0;  // targeted bolt part: up to N distinct nearby enemies
    // Optional transport and contact rules. The travel body and area of
    // effect have independent sizes. When a polygon is present the burst
    // uses that footprint, rotated by the projectile direction.
    bool impact_field = false;
    std::uint8_t volley_per_rank = 0;
    std::int32_t lob_ms = 0;
    std::int32_t impact_radius = 0, impact_cc_delay_ms = 0;
    bool impact_hit_only = false, impact_champions = false, impact_primary_cc = false;
    std::int32_t impact_sight = 0, impact_sight_ms = 0;
    // A recall starts a return leg at each marked target. An armed curse
    // defers its control and monster-only damage until a later attack.
    bool recall_marks = false;
    // Return damage increases linearly with missing health. Simultaneous shots
    // of one cast may have a separate multiplier after the first connection.
    std::uint8_t return_missing_pct = 0, return_minion_pct = 100;
    std::uint8_t repeat_shot_pct = 100, repeat_minion_pct = 100;
    std::int32_t return_speed = 0, mark_arm_ms = 0, mark_slow_ms = 0, mark_stat_rank = 0, mark_monster_ms = 0;
    std::int32_t mark_haste = 0, mark_haste_rank = 0, mark_haste_ms = 0;
    std::uint8_t hit_limit = 0;
    bool shield_pass = false, direct_hit = false, field_once = false;
    // Rectangular fronts start behind the caster, retain their forward reach,
    // and may persist at the endpoint as a wall only enemies must walk around.
    std::uint16_t wave_behind = 0, wave_catch = 0, wave_wall_ms = 0, wave_sight = 0;
    std::uint16_t wave_heal = 0, wave_heal_rank = 0, wave_heal_bonus_ad = 0, wave_heal_ap = 0;
    std::uint16_t wave_minion_pct = 0;
    // Two hits against a champion within this window earn a permanent stack.
    std::uint16_t stack_mark_ms = 0, stack_lock_ms = 0, shield_per_stack = 0;
    // A delayed burst can shield its caster on contact. An entry window
    // defers detonation and slows enemies until the caster steps inside.
    std::uint16_t area_shield = 0, area_shield_rank = 0, area_shield_ap = 0, area_shield_hp_bp = 0, area_shield_ms = 0;
    std::uint16_t area_entry_ms = 0, area_slow_pct = 0, area_hidden_ms = 0, area_sight_delay_ms = 0;

    std::int32_t trap_trigger_radius = 0, lob_speed = 0;
    // Timed lob payloads. 1 catches a nearby unit after landing and chains
    // with an earlier fuse. 2 latches onto the first enemy champion in flight.
    std::uint8_t fuse_attach = 0;
    // Passive flat prevention before mitigation, capped at half each hit.
    std::uint16_t damage_block = 0, monster_block = 0, damage_block_ap = 0;
    std::uint16_t path_sight_step = 0, path_sight_ms = 0;
    struct FuseTier {
        std::uint16_t distance = 0, radius = 0, damage_pct = 100, knock = 0, slow = 0;
    };
    std::array<FuseTier, 2> fuse_tiers{};
    std::int32_t recoil_distance = 0, recoil_speed = 0;
    std::int32_t accelerate_at = 0, accelerate_speed = 0, accelerate_width = 0;
    bool part_follow_target = false;
    std::int32_t beam_length = 0;  // Extension through a selected target. Lock range is unchanged.
    std::uint8_t volley_rounds = 0;
    bool volley_crit = false;
    std::int32_t volley_cancel_ms = 0;
    std::int32_t extra_shot_ms = 0, extra_shot_refund_ms = 0, extra_shot_champ_ms = 0;
    bool part_after_dash = false;  // wait until the parent dash ends before placing this part
    std::uint8_t part_round_robin = 0;  // distribute all shots evenly, repeat hits deal this percentage
    [[nodiscard]] constexpr std::int64_t proc_healing(int level, std::int32_t ap) const {
        return proc_heal_base * 100 + proc_heal_growth * 100 * (std::clamp(level, 1, 18) - 1) / 17 +
               std::int64_t(std::max(0, ap)) * proc_heal_ap / 100;
    }
    [[nodiscard]] constexpr std::int32_t mana_with_power(std::int32_t mana, std::int32_t ap) const {
        const auto factor = std::int64_t(std::max(0, ap)) * mana_pct_per_100_ap;
        const auto bonus = std::int64_t(mana) * (factor / 1'000'000) + std::int64_t(mana) * (factor % 1'000'000) / 1'000'000;
        return std::int32_t(std::clamp<std::int64_t>(mana + bonus, 0, INT32_MAX));
    }
};
inline constexpr std::string_view kPopupNames[] = {"Usual", "Small", "Big", "Quiet", "None"};  // [U-734] SkillDef popup
// [U-763] the bits of SkillDef::stage_vis_set, one per look key (vis.colour, vis.fill … vis.mode)
enum LookBit : std::uint16_t {
    kLookColour = 1, kLookFill = 2, kLookGlow = 4, kLookTrail = 8, kLookFlash = 16, kLookParticles = 32, kLookMarkMs = 64, kLookSize = 128,
    kLookSheet = 256, kLookFrames = 512, kLookFps = 1024, kLookMode = 2048
};
// [U-763] a look laid over another: the keys `on` says (kLook… bits) come from `s`, the rest from `base`
[[nodiscard]] constexpr SkillDef::Visual look_over(const SkillDef::Visual& base, const SkillDef::Visual& s, std::uint16_t on) {
    SkillDef::Visual v = base;
    if (on & kLookColour) v.colour = s.colour;
    if (on & kLookFill) v.fill = s.fill;
    if (on & kLookGlow) v.glow = s.glow;
    if (on & kLookTrail) v.trail = s.trail;
    if (on & kLookFlash) v.flash = s.flash;
    if (on & kLookParticles) v.particles = s.particles;
    if (on & kLookMarkMs) v.mark_ms = s.mark_ms;
    if (on & kLookSize) v.size_pct = s.size_pct;
    if (on & kLookSheet) v.sheet = s.sheet;
    if (on & kLookFrames) v.frames = s.frames;
    if (on & kLookFps) v.fps = s.fps;
    if (on & kLookMode) v.mode = s.mode;
    return v;
}
// [U-763] the look of one cast of a skill: stage 0 = the first cast, 1 the second … — its stage's own keys over the skill's vis (a skill
// without casts, or a 4th cast and later ones: the skill's vis)
[[nodiscard]] constexpr SkillDef::Visual stage_look(const SkillDef& d, std::size_t stage) {
    if (d.casts < 2 || stage >= d.stage_vis.size()) return d.vis;
    return look_over(d.vis, d.stage_vis[stage], d.stage_vis_set[stage]);
}
inline constexpr std::int16_t kAbsorbCapPct = 40;  // [avl-b4] [U-719] the most a stored-damage blast adds to one unit, % of its max health
// [sec-vision] [U-688] stealth_rules bits
inline constexpr std::uint8_t kStealthKeepCasts = 1, kStealthKeepAutos = 2, kStealthStill = 4, kStealthHurt = 8;
inline constexpr const char* kStealthRuleNames[] = {"Casts keep it", "Autoattacks keep it", "Walking ends it (not in a bush)", "Champion damage ends it"};
// Other flips keep their original cone and landing distance.
[[nodiscard]] constexpr bool targeted_flip(const SkillDef& d) {
    return d.targeted && d.pull_to == 3 && d.flip_ms > 0;
}
// [sec-vision] [U-688] the side a point-and-click skill may be cast on (target_side −1: by its kind)
[[nodiscard]] constexpr int target_side_of(const SkillDef& d) {
    if (d.target_side >= 0) return d.target_side;
    if (d.ally) return 1;
    return d.kind == SkillKind::Dash || d.kind == SkillKind::Blink ? 2 : 0;  // (a dash / blink to a unit: to an ally too, like Jax / Lee Sin)
}
[[nodiscard]] constexpr bool pursuit_dash(const SkillDef& d) {
    return d.dash_pursuit && d.kind == SkillKind::Dash && d.targeted && d.dash_target_only &&
           !d.dash_landing && !d.ally && target_side_of(d) == 0 && !d.control && !d.returns;
}
[[nodiscard]] constexpr std::int32_t drawn_ms(const SkillDef& d) { return d.draw_ms > 0 ? d.draw_ms : 3'000; }  // [U-686]
// [fin-bending] [U-242] a skill's number for "one source = one skill" (its name: the same skill on every champion)
[[nodiscard]] constexpr std::uint16_t skill_tag(const SkillDef& d) { return stack_tag(d.name); }  // ([U-739] core/stat_rules.hpp)
// [U-739] the stacking rule of what this skill puts on a unit (World::apply_cc, StatusSet::add, add_timed_stat): its own, with its
// number for "one source = the skill"
[[nodiscard]] constexpr StackRule status_rule(const SkillDef& d) {
    StackRule r = d.stack;
    r.tag = skill_tag(d);
    return r;
}
// [U-588] the effects of a skill hit a chance (SkillDef::Chance::on) or an evasion can take away
inline constexpr std::uint8_t kFxDamage = 1, kFxCc = 2, kFxMove = 4, kFxStats = 8, kFxMark = 16, kFxDispel = 32, kFxAll = 63;
inline constexpr const char* kFxNames[] = {"Damage", "CC", "Movement", "Stats", "Mark", "Dispel"};

// [U-602][U-607] what a condition row checks. "Target" = the unit the skill hits (on a cast: the clicked unit, else any
// enemy in range that passes); "me" = the caster.
enum class CondIf : std::uint8_t {
    None,
    Status,       // the target carries the status `value` (StatusKind)
    Mark,         // the target carries my mark `value` (0 = any of my marks)
    HitBy,        // the target was hit by my key `value` in the last kRecentHitMs (1 Q … 8 G, 9 my autoattack, 0 any of my skills)
    Hits,         // the target took at least `value` hits from me (skills + autoattacks) in the last kRecentHitMs, before this one
    Facing,       // the target faces me (within 60°); negate = it does not (sideways or its back)
    Element,      // the target champion's element is `value` (Element)
    Role,         // the target champion's class is `value` (Role)
    Group,        // the target champion is in group `value` (bit index of kChampGroupNames)
    UnitIs,       // the target is one of the unit kinds in `value` (bits per UnitCategory)
    Ranged,       // the target is ranged
    Ally,         // the ally champion `value` (champion index) is within kAllyNear of me
    AllyElement,  // an ally champion of element `value` is within kAllyNear of me
    AllyRole,     // an ally champion of class `value` is within kAllyNear of me
    Sky,          // the sky now: `value` SkyIs (day, night, full moon, new moon, eclipse, comet, alignment)
    Level,        // my level is at least `value`
    TargetLevel,  // the target's level is at least `value`
    HpBelow,      // the target's health is below `value` %
    HpAbove,      // the target's health is above `value` %
    MyHpBelow,    // my health is below `value` %
    Isolated,     // no other unit of the target's team within `value` of it (0 = 400)
    Grouped,      // at least `value` other units of the target's team within 400 of it (0 = 2)
    Farther,      // the target is farther than `value` from me (negate = closer)
    OnGround,     // the target (on a cast without one: the aimed point) stands on my marked ground `value` (0 = any of mine)
    MeOnGround,   // I stand on my marked ground `value`
    OverGround,   // the skill goes over my marked ground `value`: in flight it passed it; a cast that lands at a point lands on
                  // it; other casts: the aimed line (range) crosses it
    InField,      // the target is inside one of my Field skills now
    Alone,        // [U-614] the skill reaches only this one enemy (with the ones it already hit)
    Random,       // [U-614] Dota-like random effects: each cast rolls ONE of its "random" rows (value = its weight, 0 = 1)
    Takedown,     // [U-594] League section: I killed or helped kill an enemy champion in the last `value` ms (0 = 10 s)
    Kill,         // [U-594] League section: I killed an enemy champion myself in the last `value` ms (0 = 10 s)
    AllyUnit,     // [U-614] League section: an ally unit of the kinds in `value` (UnitCategory bits, 0 = champions); a cast picks the
                  // ally nearest the aimed point within range (e.g. {ally_unit : dash_to} = a dash to an ally)
    Vital,        // [fin-kits] the target carries my side mark `value` (0 = any of mine; SkillDef mark_sides) and I stand on that side of it
    MySummon,     // [fin-kits] the unit is a summon of mine; a cast picks the one nearest the aimed point within range ({my_summon : dash_to})
    MyForm,       // [avl-b5] [U-719] my own form is on: a Transform, a Magic Stance, the Avatar State ({not my_form : refuse} = only in it)
    Fighting,     // [avl-b6] [U-719] I hurt or was hurt by an enemy (or hit an enemy champion) in the last `value` ms (0 = 5 s)
                  // ({fighting : refuse} on a passive = only out of combat)
    NotBeen,      // [U-740] the target has not been <event> (Quiet) for a time: value = event + 64 × ms (ms 0 = 5 s)
    MeNotBeen,    // [U-740] I have not been <event> for a time ({me_not_been damaged 4000 : damage 20})
    Count
};
// [U-740] the events of "not been … for a time" (CondIf NotBeen / MeNotBeen; Unit's last time of each: last_event_ms in world.hpp)
enum class Quiet : std::uint8_t {
    Combat,         // hurt something or was hurt (as `fighting`)
    Damaged,        // took damage (any source; a hit a shield ate too)
    Attacking,      // damaged an enemy (skills and autoattacks)
    Autoattacking,  // made an autoattack
    Cc,             // carried crowd control from another unit
    Casting,        // cast a skill
    Moving,         // walked
    UsingItem,      // used an item's active
    Healed,         // was healed (health went up; not regeneration)
    HitByWater, HitByEarth, HitByFire, HitByAir,  // took damage of that element (its sub-elements too)
    Count
};
inline constexpr std::string_view kQuietNames[] = {"combat", "damaged", "attacking", "autoattacking", "cc", "casting", "moving", "using_item",
                                                   "healed", "hit_by_water", "hit_by_earth", "hit_by_fire", "hit_by_air"};
static_assert(std::size(kQuietNames) == std::size_t(Quiet::Count) && std::size_t(Quiet::Count) <= 64);
inline constexpr std::int32_t kQuietMs = 5'000;  // [U-740] the time when a row gives none
[[nodiscard]] constexpr std::int32_t quiet_value(Quiet e, std::int32_t ms) { return std::int32_t(e) + 64 * ms; }
[[nodiscard]] constexpr Quiet quiet_event(std::int32_t value) { return (value & 63) < int(Quiet::Count) ? Quiet(value & 63) : Quiet::Combat; }
[[nodiscard]] constexpr std::int32_t quiet_ms(std::int32_t value) { return value >> 6 > 0 ? value >> 6 : kQuietMs; }
// [U-602] what a passing row does. Hit: on each unit hit. Cast: when it is cast. Flight: once, when the moving skill passes.
enum class CondDo : std::uint8_t {
    None,
    Damage,   // hit: + amount % damage (negative = less)
    Cc,       // hit: the crowd control becomes amount & 255 (StatusKind; Count = none), strength amount >> 8 (0 = the skill's)
    CcTime,   // hit: + amount % crowd-control time
    Knock,    // hit: + amount units of push
    CdReset,  // hit (enemies): the skill's cooldown reset (cd_reset_pct / cd_reset_ms / cd_reset_slots)
    Kind,     // cast: it acts as SkillKind amount this time (e.g. a spear that becomes a dash to the flag)
    Skill,    // cast: the skill of my key `amount` (1 Q … 8 G) is cast instead, on this key's rank and cooldown
    DashTo,   // cast: a dash goes to the nearest thing in range that passes (the unit, or the marked ground)
    Recast,   // cast: its 2nd, 3rd … cast only when something in range passes (e.g. a mark from the 1st cast)
    Refuse,   // cast: it cannot be cast while it passes (checked at the caster: my level, the sky, my ground …)
    Copies,   // cast: amount more copies of a projectile / blast, fanned out (e.g. more stones on worked ground)
    Speed,    // flight: + amount % speed (and the same % more way to fly)
    Size,     // flight: + amount % size (radius and width)
    Throw,    // [fin-kits] cast: the enemy the row passes for (e.g. my mark) is thrown up to `amount` units (0 = 500) toward the aimed point;
              // it takes the cast's damage, the enemies it passes take kick_pct % of it and are knocked up kick_up_ms
    Count
};
// [U-607] what a skill's damage scales with (SkillDef::scale_by); the step:
enum class ScaleBy : std::uint8_t {
    None,
    Moon,          // per 10 % of the moon's light (0 new … 10 full)
    Sun,           // per 10 % of the sun's height (0 night … 10 noon)
    Hits,          // per hit the target took from me in the last kRecentHitMs (before this one)
    Level,         // per my level above 1
    Marks,         // per mark of mine on the target
    MissingHp,     // per 1 % of the target's missing health
    MyMissingHp,   // per 1 % of my missing health
    Waited,        // [fin-kits] per 0.1 s waited: a later cast of a multicast since the cast before, a held charge-up since it started,
                   // anything else since it was cast (a blast waiting on the ground, a trap, a field, a flight)
    Pickups,       // [fin-kits] per map pickup of mine I took (SkillDef pickup_ms)
    Count
};
enum class SkyIs : std::uint8_t { Day, Night, FullMoon, NewMoon, Eclipse, Comet, Alignment, Count };
inline constexpr std::int32_t kRecentHitMs = 4'000;  // [U-602] how long a hit counts for HitBy / Hits / ScaleBy::Hits
inline constexpr std::int32_t kAllyNear = 1'000;     // [U-602] an ally "present" = this close to me
inline constexpr std::int32_t kPassengerReach = 250;  // [avl-b6] [U-719] E5: how near an ally boards when passenger_range is 0
// names in the .champ file (and the champion maker), index = the enum value
inline constexpr std::string_view kCondNames[] = {"none", "status", "mark", "hit_by", "hits", "facing", "element", "role", "group", "unit",
                                                  "ranged", "ally", "ally_element", "ally_role", "sky", "level", "target_level", "hp_below",
                                                  "hp_above", "my_hp_below", "isolated", "grouped", "farther", "on_ground", "me_on_ground",
                                                  "over_ground", "in_field", "alone", "random", "takedown", "kill", "ally_unit",
                                                  "vital", "my_summon", "my_form", "fighting",  // ([fin-kits] vital, my_summon; [avl-b5] my_form; [avl-b6] fighting)
                                                  "not_been", "me_not_been"};                    // ([U-740])
inline constexpr std::string_view kCondDoNames[] = {"none", "damage", "cc", "cc_time", "knock", "cd_reset", "kind", "skill", "dash_to",
                                                    "recast", "refuse", "copies", "speed", "size", "throw"};  // ([fin-kits] throw)
inline constexpr std::string_view kScaleNames[] = {"none", "moon", "sun", "hits", "level", "marks", "missing_hp", "my_missing_hp",
                                                   "waited", "pickups"};  // ([fin-kits] the last two)
inline constexpr std::string_view kSkyNames[] = {"day", "night", "full_moon", "new_moon", "eclipse", "comet", "alignment"};
// [U-607] champion groups (ChampionDef::groups bits) a condition can ask for
inline constexpr std::string_view kChampGroupNames[] = {"Monk", "Noble", "Soldier", "Spirit", "Pirate", "Bandit", "Sage", "Hunter",
                                                        "Healer", "Warrior", "Rebel", "Scholar", "Beast", "Machine", "Avatar", "Dark"};
static_assert(std::size(kCondNames) == std::size_t(CondIf::Count) && std::size(kCondDoNames) == std::size_t(CondDo::Count) &&
              std::size(kScaleNames) == std::size_t(ScaleBy::Count) && std::size(kSkyNames) == std::size_t(SkyIs::Count));
// [U-602] when a row's effect works
[[nodiscard]] constexpr bool cond_on_cast(CondDo d) { return (d >= CondDo::Kind && d <= CondDo::Copies) || d == CondDo::Throw; }  // ([fin-kits] throw)
[[nodiscard]] constexpr bool cond_in_flight(CondDo d) { return d == CondDo::Speed || d == CondDo::Size; }
[[nodiscard]] constexpr bool cond_uses_ground(CondIf c) { return c == CondIf::OnGround || c == CondIf::MeOnGround || c == CondIf::OverGround; }
inline constexpr std::uint8_t kMoveDash = 1, kMoveBlink = 2, kMoveFlight = 4, kMoveGrapple = 8, kNoDashAllies = 16;  // [U-614] SkillDef::no_dash
// [U-614] what kind of movement skill this is (kMove… bit; 0 = not one). kind: the kind of the cast now (a multicast's stage)
[[nodiscard]] constexpr std::uint8_t movement_kind(const SkillDef& d, SkillKind kind) {
    if (kind == SkillKind::Dash) return kMoveDash;
    if (kind == SkillKind::Blink) return kMoveBlink;
    if (kind == SkillKind::Flight || kind == SkillKind::AvatarState || kind == SkillKind::WaterSpout) return kMoveFlight;
    return d.grapple == 1 || d.grapple == 3 ? kMoveGrapple : 0;
}

// [U-340] does this skill ask for a source first?
[[nodiscard]] constexpr bool source_first(const SkillDef& d) {
    if (d.source_first >= 0) return d.source_first == 1;
    const bool water = d.sub == SubElement::Water || d.sub == SubElement::Ice;
    if (d.sub == SubElement::Earth && (d.kind == SkillKind::Bolt || d.kind == SkillKind::Wave)) return true;  // [U-378] rock bending
    if (d.kind == SkillKind::MoveWater) return true;  // [U-398] pick the water, then where it goes
    if (d.kind == SkillKind::StonePush) return true;  // [U-406] pick the lifted stone, then where it flies
    return water && (d.kind == SkillKind::Bolt || d.kind == SkillKind::Wave || d.kind == SkillKind::Cone || d.kind == SkillKind::Wall);
}

// [U-581] does this skill land at the aimed point? (blasts, fields, heals, walls, pillars, moved water, lights, lifted
// stones, ally shields in a circle; the others fly / act from me). [U-654] walking into range: World::aim_range (every kind)
[[nodiscard]] constexpr bool lands_at_point(const SkillDef& d) {
    if (d.range <= 0 || d.aim == Aim::Facing || d.targeted) return false;
    switch (d.kind) {
        case SkillKind::Burst: case SkillKind::Field: case SkillKind::Heal: case SkillKind::Wall: case SkillKind::Pillar:
        case SkillKind::MoveWater: case SkillKind::Lantern: return true;
        case SkillKind::Boulder: return !d.lift_beside;
        case SkillKind::Shield: return d.ally && d.radius > 0;
        default: return false;
    }
}

// Q through Y may include a learned passive with explicit ranks. Innate passives stay free.
[[nodiscard]] constexpr bool skill_rankable(const SkillDef& d) {
    return d.kind != SkillKind::None && (d.kind != SkillKind::Passive || d.rank_limit > 0);
}
static_assert(!skill_rankable(SkillDef{}) && !skill_rankable(SkillDef{.kind = SkillKind::Passive}) &&
              skill_rankable(SkillDef{.kind = SkillKind::Passive, .rank_limit = 5}) && skill_rankable(SkillDef{.kind = SkillKind::Bolt}));

// [U-291] the highest rank a skill may have at this champion level
[[nodiscard]] constexpr int skill_max_rank(const SkillDef& d, int level) {
    const int step = d.rank_step ? d.rank_step : 6;
    const int unlock = d.unlock_level ? d.unlock_level : d.ultimate ? 6 : 1;
    if (level < unlock) return 0;
    const int incremental = 1 + int(d.granted_first_rank) + (level - unlock) / step;
    if (d.rank_limit) return std::min(int(d.rank_limit), incremental);
    if (d.ultimate) return incremental;
    return (d.rank_cap ? d.rank_cap : 2) + level / step;
}
static_assert(skill_max_rank(SkillDef{.ultimate = true}, 5) == 0 && skill_max_rank(SkillDef{.ultimate = true}, 6) == 1 &&
              skill_max_rank(SkillDef{.ultimate = true}, 12) == 2 && skill_max_rank(SkillDef{.ultimate = true}, 18) == 3);
static_assert(skill_max_rank(SkillDef{}, 1) == 2 && skill_max_rank(SkillDef{}, 5) == 2 && skill_max_rank(SkillDef{}, 6) == 3 &&
              skill_max_rank(SkillDef{}, 12) == 4);
inline constexpr std::uint8_t kAirSelf = 1, kAirAlly = 2, kAirEnemy = 4;

// [U-217] What a right click does. Defaults = a plain single-target hit. Mechanic ready; nothing uses
// the special shapes yet (special autoattacks can be built from these).
enum class AutoShape : std::uint8_t { Single, Splash, Line, Chain };
struct AutoAttackDef {
    bool move_while_attacking = false;   // fire at the closest enemy in range while walking
    AutoShape shape = AutoShape::Single;
    std::int16_t splash_radius = 0, splash_pct = 50;  // Splash: units around the target take this %
    std::int16_t line_length = 0, line_width = 60;    // Line: everything on a line behind the target
    std::int8_t chain_count = 0;                      // Chain: jumps to this many more enemies …
    std::int16_t chain_range = 0, chain_pct = 60;     // … within this range, each jump this % of the last
    bool hits_walls = false;   // [U-393] right click on a wall cell attacks the wall (bent walls, map rocks)
    std::int16_t wall_pct = 100;  // … with this % of the autoattack damage
    // ---- [U-614] attacks worker (coreB): one autoattack as several hits or one big hit, its element(s), heavy shots, range, ammo
    std::uint8_t hits = 1;           // one autoattack lands as this many hits …
    std::int16_t hit_pct = 100;      // … each this % of the autoattack (3 × 35 = split; 1 × 150 = two merged into one)
    std::int16_t hit_gap_ms = 90;    // time between the split hits
    std::int16_t period_pct = 100;   // time between autoattacks, % (200 = the time of two: use it for a merged hit)
    std::uint8_t sub = 255;          // what the autoattack is made of (SubElement; 255 = the champion's usual)
    std::uint8_t sub2 = 255;         // divided: this second element (255 = none) …
    std::int16_t sub2_pct = 0;       // … takes this % of every hit
    std::uint8_t pellets = 0;        // heavy shot: 0 = a normal autoattack; N = N straight projectiles in a fan, each stops on the first enemy
    std::int16_t spread = 0;         // the fan in degrees
    std::int16_t land_ms = 0;        // > 0: the shot lands as an area (land_radius) where the target stood, this long after it leaves
    std::int16_t land_radius = 0;
    std::int16_t range_add = 0, range_pct = 0;  // autoattack range + flat / + %
    std::uint8_t ammo = 0;           // shots in this mode (0 = no ammo); empty: the next mode comes, full
    bool hits_bushes = false;        // right click on a bush attacks it: every hit cuts it (it grows back later)
    // [U-614] Smite-like autoattack progression (worker dota): each autoattack in a row deals prog[step] % (0 = the chain ends
    // there and starts again; all 0 = none), e.g. 100 / 100 / 200; prog_reset_ms without an autoattack starts it again
    std::array<std::int16_t, 4> prog{};
    std::int16_t prog_reset_ms = 2'000;
    // [U-650] (worker hunt-sim) autoattacks from inside deep water (swimming): 0 = only waterbending autoattacks (they bend the water
    // around), 1 = this autoattack can too, 2 = never
    std::uint8_t from_water = 0;
    // [U-765] (worker autoattack) the windup: % of the attack time before the hit leaves; the animation's hit frame lands then (0 = the
    // rule's default: attack.windup_melee_pct 20, attack.windup_ranged_pct 15)
    std::uint8_t windup_pct = 0;
};

constexpr bool has_curve(const SkillDef::Ranks& entries) {
    for (auto v : entries) if (v >= 0) return true;
    return false;
}
constexpr int rank_amount(const SkillDef::Ranks& entries, int base, int per, int rank) {
    if (rank > 0 && rank <= int(entries.size()) && entries[rank - 1] >= 0) return entries[rank - 1];
    return int(std::clamp<std::int64_t>(base + std::int64_t(per) * std::max(0,rank - 1),0,2'000'000'000));
}
constexpr int skill_charges(const SkillDef& d,int rank) {
    return d.charges ? std::clamp(int(d.charges) + std::max(0,rank-1)*d.charges_rank,1,9) : 0;
}
constexpr int skill_recharge(const SkillDef& d,int rank) {
    if (!d.charge_ms) return 0;
    return int(std::clamp<std::int64_t>(d.charge_ms + std::int64_t(std::max(0,rank-1))*d.charge_ms_rank,1,600'000));
}
// Called at the start of each refill. Event-only charges have no refill timer.
constexpr int timed_recharge(const SkillDef& d, int rank, Slot slot, const Stats& stats) {
    const int base = skill_recharge(d, rank);
    if (!base || !d.charge_haste || d.summoner) return base;
    const auto kind = d.ultimate ? stats.ultimate_haste : slot < Slot::F ? stats.basic_haste : 0;
    const auto haste = base_element(d.sub) == Element::None ? stats.non_elemental_haste : stats.elemental_haste;
    return int(std::clamp<std::int64_t>(hasted_duration_ms(base, std::int64_t(haste) + kind), 1, INT32_MAX));
}

constexpr std::int64_t empower_deadline(const SkillDef& d, std::int64_t now) {
    return now + (d.empower_ms > 0 ? d.empower_ms : 6'000);
}

constexpr std::int64_t empower_after_use(const SkillDef& d, std::int64_t now, std::int64_t deadline, int remaining) {
    return remaining && d.empower_refresh_on_use && now < deadline ? empower_deadline(d, now) : deadline;
}

constexpr std::int64_t multicast_deadline(const SkillDef& d, const MulticastState& mc, std::int64_t now,
                                          std::int64_t previous, std::int64_t cooldown) {
    // Preserve any refund, lock or reset applied while the recast was open.
    if (d.cooldown_from_first) return mc.casts_used > 1 ? previous : now + cooldown;
    return (mc.casts_used >= d.casts ? now : mc.window_end_ms) + cooldown;
}

// HP, maximum HP, AD and the result are expressed in hundredths. A health
// payment is not damage and cannot kill the payer.
constexpr int health_payment(const SkillDef& d,int rank,int hp,int maximum,int ad,int mode_pct = 100) {
    const auto flat = std::max(0LL, d.hp_cost + 1LL*d.hp_cost_rank*std::max(0,rank-1));
    const auto total = flat*100 + (1LL*d.hp_cost_max_pct*maximum + 1LL*d.hp_cost_current_pct*hp +
                                1LL*d.hp_cost_ad*std::max(0,ad))/100;
    return int(std::clamp<std::int64_t>(total * mode_pct / 100,0,std::max(0,hp-100)));
}
constexpr bool health_available(const SkillDef& d,int hp,int maximum) {
    return !d.hp_min_pct || 100LL*hp >= 1LL*maximum*d.hp_min_pct;
}

// Bridge to the core numbers → resolve() does ranks, levels, items, sky [U-110..U-114][U-123].
[[nodiscard]] constexpr AbilityDef to_ability(const SkillDef& s, Slot slot) {
    const Delivery d = s.targeted ? Delivery::PointClick
                     : (s.kind == SkillKind::Bolt || s.kind == SkillKind::Wave) ? Delivery::Projectile
                                                                                 : Delivery::Skillshot;
    return AbilityDef{
        .slot = slot,
        .sub = s.sub,
        .delivery = d,
        .damage = {.base = s.dmg, .per_rank = s.dmg_rank, .ep_pct = std::int16_t(s.ep), .ad_pct = std::int16_t(s.ad),
                   .bonus_ad_pct = std::int16_t(s.bonus_ad), .ap_pct = s.ap},
        .range = {.base = s.range, .per_rank = s.range_rank},  // [U-470]
        .width = {.base = s.width, .per_rank = s.width_rank},
        .radius = {.base = s.radius, .per_rank = s.radius_rank},
        .speed = {.base = s.speed},
        .cast_time_ms = {.base = s.cast_ms},
        .cooldown_ms = {.base = s.cd_ms, .per_rank = s.cd_rank},
        .cost = {.base = s.cost, .per_rank = s.cost_rank},
        .light_radius = {.base = s.light},
        .light_ms = {.base = s.light_ms},
        .changes_water_state = s.sub == SubElement::Ice || s.sub == SubElement::Steam,  // [U-28]
        .caster = s.caster,
    };
}

// Apply the selected base before AP, AD, haste and match multipliers.
constexpr AbilityDef at_rank(const SkillDef& d, Slot slot, int rank, unsigned stage = 0) {
    AbilityDef a = to_ability(d,slot);
    auto choose = [rank](Scaling& number,const SkillDef::Ranks& curve) {
        if (rank > 0 && rank <= int(curve.size()) && curve[rank-1] >= 0) {
            number.base = curve[rank-1];
            number.per_rank = 0;
        }
    };
    // Rank-zero previews show the first ratio. Bound the growth in uncapped modes.
    const int steps = std::clamp(rank, 1, d.rank_limit ? int(d.rank_limit) : 18) - 1;
    const auto ratio = [steps](int base, int delta) {
        return std::int16_t(std::clamp(base + steps * delta, -32768, 32767));
    };
    a.damage.ad_pct = ratio(a.damage.ad_pct, d.ad_rank);
    a.damage.bonus_ad_pct = ratio(a.damage.bonus_ad_pct, d.bonus_ad_rank);
    a.damage.ap_pct = ratio(a.damage.ap_pct, d.ap_rank);
    const auto exact_ratio = [&](const SkillDef::Ranks& values, std::int16_t& pct, std::int8_t& remainder) {
        if (rank <= 0 || rank > int(values.size()) || values[rank-1] < 0) return;
        pct = std::int16_t(values[rank-1] / 100);
        remainder = std::int8_t(values[rank-1] % 100);
    };
    exact_ratio(d.exact_ad_bp, a.damage.ad_pct, a.damage.ad_bp);
    exact_ratio(d.exact_bonus_ad_bp, a.damage.bonus_ad_pct, a.damage.bonus_ad_bp);
    exact_ratio(d.exact_ap_bp, a.damage.ap_pct, a.damage.ap_bp);
    choose(a.damage,d.exact_dmg);
    choose(a.cooldown_ms,d.exact_cd);
    choose(a.cost,d.exact_cost);
    if (d.casts > 0 && stage < unsigned(d.casts) && stage < d.stages.size() && d.stages[stage].cost >= 0) {
        a.cost.base=d.stages[stage].cost;
        a.cost.per_rank=0;
    }
    return a;
}

// ---- [U-680] [fin-aspects] ASPECTS (game/loadout/aspects.hpp): a champion offers kAspectOptions of them in its loadout, the
// player picks 2. Each changes ONE skill the champion already has (P W E R T Y; never Q / F / G) with .champ skill lines.
struct AspectDef {
    std::string_view id;      // the key game versions use (empty = made from the name)
    std::string_view name;    // empty = no aspect in this place
    std::string_view desc;    // what it does, in words
    std::string_view change;  // the skill lines, ";" between them: "w.radius = +30%; w.cc_ms = +500"
    std::uint8_t group = 0;   // > 0: the aspects with the same group exclude each other (variants of a skill); 0 = it stacks
    bool ultimate = false;    // it may change an ultimate (rare: at most one per champion)
};
inline constexpr int kAspectOptions = 6;
// ---- [U-732] TALENTS (game/champions/talents.hpp): four tiers of two, picked during the match. A talent gives a stat bonus (flat or
// %, [X-287] order) and / or changes ONE skill of mine with skill lines like an aspect's (P W E R T Y: "w.dmg = +20%; w.charges = 2").
// An empty one (no stat, no change) = the default made from the champion's role, stats and skills.
struct TalentDef {
    SkillDef::Learned stat{};    // key Count = no stat bonus
    std::string_view change{};   // the skill lines, ";" between them ("" = no skill change)
    std::string_view name{};     // what the HUD shows ("" = made from what it does)
    [[nodiscard]] constexpr bool empty() const { return stat.key == StatKey::Count && change.empty(); }
};
inline constexpr int kTalentTiers = 4;
using TalentTree = std::array<std::array<TalentDef, 2>, kTalentTiers>;  // [tier][0 left, 1 right]
// [U-684] what an autoattack looks like in flight (ranged: the projectile) and on landing (melee: the swing's impact); 0 = by the champion's
// theme (auto_look_of: the champion's key, else its name's entry, else its sub-element)
enum class AutoLook : std::uint8_t {
    Auto, Fireball, BlueFlame, Spark, Powder, WaterOrb, IceShard, Steam, Thorn, Blood, RockShard, Lava, MetalShard, MudBall, Gust, WindBlade, Arrow,
    Bullet, ChiDart, Dagger, Count
};
inline constexpr std::string_view kAutoLookNames[] = {"Auto", "Fireball", "BlueFlame", "Spark", "Powder", "WaterOrb", "IceShard", "Steam", "Thorn", "Blood",
                                                      "RockShard", "Lava", "MetalShard", "MudBall", "Gust", "WindBlade", "Arrow", "Bullet", "ChiDart", "Dagger"};
static_assert(std::size(kAutoLookNames) == std::size_t(AutoLook::Count));

// [U-766] a champion's autoattack is melee by its melee / ranged flag alone (`range`; U-762's "below 260" no longer fits: the melee
// ranges doubled, 140 … 500; the ranged ones grew 50 %). Other units: below 200.
struct ChampionDef {
    std::string_view name;
    Element element = Element::None;
    SubElement sub = SubElement::Physical;  // elemental autoattack sub-element
    const BodyDef* body = &kHumanoidBody;
    Range range = Range::Melee;
    ResourceKind resource = ResourceKind::None;
    bool mage = true;           // [U-110] non-mages scale with attack
    bool league_kit = false;    // uses authored targeting and ratios, independent of the roster load order
    std::int32_t ep_lvl = 0;
    std::int32_t hp = 58'000, hp_lvl = 9'500;           // hundredths
    std::int32_t attack = 6'000, attack_lvl = 350;
    std::int32_t def = 3'000, def_lvl = 420, edef = 3'000, edef_lvl = 130;
    std::int32_t as = 65, as_lvl = 200;                 // attacks/s × 100; per level +% × 100
    std::int32_t ms = 33'500;                           // units/s × 100
    std::int32_t attack_range = 140;                    // EDGE to edge [U-133] ([U-762] melee +30 % + 20: was 40; [U-766] melee × 2: was 70)
    std::int32_t res_max = 0, res_regen = 0;            // per second, hundredths
    // Optional authored growth. Regeneration is in hundredths per second.
    std::int32_t stat_curve = 0;                         // 0 linear, 1 ramp over levels 1–18
    std::int32_t base_hp_regen = -1, hp_regen_lvl = 0;   // -1 keeps the default regeneration rule
    std::int32_t res_max_lvl = 0, res_regen_lvl = 0;
    // Q is NOT here: Q options belong to the element (game/skills/q_options.hpp) [U-11][U-183]
    SkillDef w, e, r, t, y;                             // [U-70][U-289] y = the sixth skill (key Y)
    SkillDef p;                                         // [U-104]
    bool stance = false;                                // [U-72] Space = switch stance
    bool crits = false;                                 // [U-463] its autoattacks can crit (crit stats shown)
    // [U-476] Dota 2 attributes (dota.cpp): primary 0 none, 1 Strength, 2 Agility, 3 Intelligence, 4 Universal;
    // points at level 1 and gain per level, hundredths of a point (Dota numbers 1:1, e.g. 2.8 per level = 280)
    std::uint8_t attr = 0;
    std::int32_t str = 0, agi = 0, intel = 0, str_lvl = 0, agi_lvl = 0, int_lvl = 0;
    // [U-478] own talents (feature Talents) at levels 10 / 15 / 20 / 25, left / right; [U-732] an empty one = the default one
    TalentTree talents{};
    std::uint8_t auto_heat = 0;                         // [U-534] autoattack: 1 … 9 = HeatLevel (0 = the usual fire of its sub-element)
    std::uint8_t auto_look = 0;                         // [U-684] AutoLook of its autoattack's projectile / impact (0 = by its theme)
    std::int32_t model_size = 0;                        // [U-510][U-517] +model and hitbox size together (100 = 1 %)
    std::int16_t hitbox_pct = 100;                      // [U-536] the hitbox alone, %: the normal way to change a size
    std::int16_t collision_pct = 50;                    // [U-761] the collision box, % of the hitbox (Elemental-Moba system): what blocks
    std::int16_t model_scale = 100;                     // [U-536] the picture alone, % (only seen; a special setting in the maker)
    SkillDef q_own, f_own, g_own;                       // [U-520] its OWN Q / F / G skill (kind None = none): only this champion can pick it
    std::uint32_t colour = 0xffffff;
    Role role = Role::Mage;                             // [U-180]
    std::uint16_t groups = 0;                           // [U-607] bits of kChampGroupNames (conditions can ask for them)
    bool auto_projectile = true;                        // [U-186] ranged autos fly as projectiles (melee: never)
    AutoAttackDef autos{};                              // [U-217]
    bool avatar = false;                                 // [U-279][U-07] Avatar type: max one per team
    bool dark = false;                                   // [U-07] a Dark Avatar (avatar = true too); max one per team
    std::uint8_t unique_group = 0;                       // [U-08] normal + dark versions share a group ≠ 0: one per game
    std::array<std::string_view, 6> q_pool{};  // [U-270][U-437] the Q options of this champion (3 … 6)
    // [U-296] non-benders awaken at the planetary alignment (60:00): this element (None = from the damage taken from
    // champions: rest of ÷ 4 → 0 air, 1 water, 2 earth, 3 fire) and this own set for Q W E R (empty = the element's
    // basic set). Predisposed non-benders can have their own set here.
    Element awaken_element = Element::None;
    std::array<std::string_view, 4> awaken_skills{};           // [U-270] this champion's Q options (names); empty = every Q of its element
    // [U-579] skill combinations: these keys pressed within window_ms (in this order, or in any order) cast `skill` instead
    // of the last key pressed — on that key (its rank, its cooldown); the first skill is stopped if it is still being cast
    // [U-640][U-641] combined abilities: with `meet` parts it is instead a rule of skills that MEET in the world (core/combos.hpp):
    // these parts meet (own keys, another champion's skill, an element / sub-element / kind) → the rule's level, and `skill`
    // (kind None = none) is the unique outcome: it appears where they meet, cast by this champion, or replaces them
    struct Combo {
        std::array<std::uint8_t, 3> keys{};  // Slot numbers (1 Q … 8 G), 0 = unused; 2 or 3 keys
        std::int32_t window_ms = 400;
        bool any_order = false;
        SkillDef skill{};                    // kind None = no combination here (a meet rule: no unique outcome)
        MixRule meet{};                      // [U-640] parts set: a meet rule (keys unused)
        [[nodiscard]] constexpr bool meets() const { return meet.nparts() >= 2; }
    };
    std::array<Combo, 6> combos{};  // ([U-641] 6: key combinations and combined abilities together)
    RuleValues rules{};  // [U-590] its own rule values (level 2 of game_rules.hpp): .champ rule.<key> = value
    // ---- [U-614] attacks / states / resources worker (coreB)
    std::array<AutoAttackDef, 3> auto_modes{};  // autoattack modes 2 … 4 (mode 1 = autos); a skill (SkillDef auto_mode) or empty ammo switches
    std::uint8_t modes = 1;                      // how many modes it has (1 = only autos)
    // its own resource rules for the bar (res / res_max): what fills it (hundredths of a point) and what a full bar does.
    // Any of them on: the normal regeneration stops (a decay instead) and the bar starts empty
    struct OwnResource {
        std::int32_t per_cast = 0, per_auto = 0, per_skill_hit = 0, per_takedown = 0;
        std::int32_t decay = 0;      // lost per second …
        std::int32_t decay_ms = 0;   // … after this long without gaining
        std::uint8_t at_full = 0;    // 0 nothing, 1 the next skill is empowered (it uses the bar up), 2 overheat: silenced full_ms, then empty,
                                     // 3 the second form (below) for full_ms (the bar empties)
        std::int16_t full_pct = 0;   // 1: the empowered skill + % damage; 2: autoattacks + % damage while overheated
        std::int32_t full_ms = 0;
        std::int16_t high_from = 0;  // from this % of the bar …
        std::int16_t high_pct = 0;   // … skills deal + % damage (a danger zone, like heat)
        [[nodiscard]] constexpr bool on() const { return per_cast || per_auto || per_skill_hit || per_takedown || at_full || high_pct; }
    } own{};
    // a second form (Transform skills, or a full own bar with at_full 3): its own Q W E R (kind None = the normal one; the
    // cooldowns of each form are kept apart), stats while in it, a bigger / smaller model, and its look: another champion's
    // model (empty = its own `form_` animations)
    std::array<SkillDef, 4> form{};
    std::array<SkillDef::Learned, 3> form_stats{};
    std::int32_t form_size = 0;     // + model and hitbox size (100 = 1 %)
    std::string_view form_look{};
    // its own currency (upgrades skills in the shop, SkillDef upgrade_…): coins for each last hit / takedown; and XP rules:
    // + xp_pct % of all XP, xp_keep_pct % of what sharing a kill's XP would take away is kept (100 = always the full XP)
    std::int16_t coin_last_hit = 0, coin_takedown = 0;
    std::string_view coin_name{};
    std::int16_t xp_pct = 0, xp_keep_pct = 0;
    // [fin-kits] [U-614] evolved skills of Q W E R (kind None = none): the key becomes it for good when its evolve_stat / evolve_level is
    // reached (SkillDef evolve_…; kit.cpp)
    std::array<SkillDef, 4> evolved{};
    // ---- [U-680] [fin-aspects] its aspects (.champ aspect1 … aspect6)
    std::array<AspectDef, kAspectOptions> aspects{};
    // ---- [sec-dota] [U-692] Dota-like section (Mech::Innates): its Birthright (innate) skill's key — Slot (0 = the passive, always on);
    // another key starts learned with a free point at level 1
    std::uint8_t innate = 0;
    // ---- [U-707] an own champion: the built-in one it started from (its model is drawn until it has its own, as the maker shows it)
    std::string_view based_on{};
    // ---- [U-698] (core-config) its own hand-written base stats in each stat system (.champ "<system>.<key> = value": league.hp,
    // dota.strength …; game/champions/stat_systems.hpp); unset ones come from the conversion
    std::array<ProfileValues, std::size_t(StatSystem::Count)> sys_stats{unset_profile(), unset_profile(), unset_profile(), unset_profile()};
    // ---- [avl-b6] [U-719] a spirit that is never shown killed (.champ spirit_return = 1; the Ocean and the Moon): the feed and the
    // banners say it returns to the Spirit World, its body does not lie dead but sinks away into a glow of water (client)
    bool spirit_return = false;
    // ---- [U-734] champion maker: the parts of its skills (SkillDef part_key …; .champ part1 … part4; kind None = none)
    std::array<SkillDef, 4> parts{};
    // [U-734] the 2nd and 3rd evolution of Q W E R after evolved (.champ evolved2.q, evolved3.q): [key * 2 + evolution - 2]
    std::array<SkillDef, 8> evolved_more{};
};

[[nodiscard]] std::span<const ChampionDef> champions();
// [U-614] a skill as a number and back (a stolen skill on the wire): Q options, specials, then each champion's own skills; −1 / nullptr = none
[[nodiscard]] int skill_ref(const SkillDef* d);
[[nodiscard]] const SkillDef* skill_by_ref(int ref);

// [U-11][U-183] Q options of every element in one table (index = "Q id").
[[nodiscard]] std::span<const SkillDef> q_options();
[[nodiscard]] Element q_option_element(int q);
// May this champion take this Q? (same element; non-mages only attack-scaling skills [U-110])
[[nodiscard]] bool q_allowed(int champ, int q);
[[nodiscard]] int default_q(int champ);  // [U-178] first allowed Q
// [U-71][U-76..U-79] Special skills (F/G) that this element may pick.
[[nodiscard]] std::span<const SkillDef> specials();
[[nodiscard]] const SkillDef* item_skill(std::string_view name);  // [U-657] what an item's active casts (game/skills/item_skills.hpp; nullptr = none)
// [U-296] the awakened element of a non-bender and its skill for Q (1) … R (4); nullptr = keep the old one
[[nodiscard]] Element awaken_element_for(const ChampionDef& c, std::int64_t damage_taken_from_champions);
[[nodiscard]] const SkillDef* awakened_skill(const ChampionDef& c, Element e, int slot);
[[nodiscard]] bool special_allowed(int special, Element e);
[[nodiscard]] bool special_allowed(int special, const ChampionDef& c);  // [U-279] the Avatar may take any bender special
// [fin-sections] [U-575] the summoner spells sit in specials() right after the elemental specials (allowed where Mech::SummonerSpells is)
[[nodiscard]] bool is_summoner_special(int special);
[[nodiscard]] int summoner_special(std::uint8_t summoner);  // its index in specials() (−1: none)
// [fin-bending] [U-76] this special with `first` as the first pick (−1 = it is the first): Iron Armour only after a metalbending special
// (or for a metalbender champion)
[[nodiscard]] bool special_after_ok(int special, int first, const ChampionDef& c);

// sub-element names as players read them (index = SubElement)
inline constexpr std::string_view kSubElementNames[] = {"Water", "Ice", "Wood", "Blood", "Mud", "Steam", "Air", "Earth", "Lava", "Metal", "Earth armour",
                                                        "Metal armour", "Fire", "Blue fire", "Lightning", "Combustion", "Physical"};
static_assert(std::size(kSubElementNames) == std::size_t(SubElement::Physical) + 1);
[[nodiscard]] constexpr const char* element_name(Element e) {
    switch (e) {
        case Element::Water: return "Water";
        case Element::Earth: return "Earth";
        case Element::Fire: return "Fire";
        case Element::Air: return "Air";
        case Element::None: return "Non-bender";
    }
    return "?";
}

// [roster16] a champion's number (index into champions(), −1 = none): this type in the sim, on the wire, in replays and saved files
using ChampId = std::int16_t;
// [roster16] the roster's cap (built-ins + own + pack champions; was 127 while the number was an int8). The roster is reserved for it,
// so pointers into champions() stay valid (≈ 39 KB per champion of address space: pages are only used when a champion fills them).
inline constexpr std::size_t kMaxChampions = 1'000;
static_assert(kMaxChampions <= std::size_t(INT16_MAX));
// [leftovers] a Q option's / a special's number (index into q_options() / specials(), −1 = none): this type in the sim, on the wire and in
// saved match histories (was int8: past 127 an own skill wrapped to a wrong or negative number)
using PickId = std::int16_t;
// [leftovers] own Q / F / G skills join each table at its end, this many at most per table (roster.cpp ties both table caps to PickId)
inline constexpr std::size_t kMaxOwnSkills = 300;
// [U-210] Own champions: add one more to the roster (before any match starts). Returns its index or −1.
// [roster16] −1: the reason goes into *why — the caller reports it (champion_refused, with the file); without why it is logged here.
int register_champion(const ChampionDef& c, std::string* why = nullptr);
// [roster16] a champion (file) that does not join the roster, for any reason: logged once per name and reason (stderr); returns the
// line "Champion <name> did not join: <reason>" that the lobby / pack messages show (name: "<champion> (<file>)", or the file)
std::string champion_refused(std::string_view name, std::string_view reason);
void reset_custom_champions();
// [U-95] own game versions change numbers in these tables (only from the menu / server start, never in a match)
std::span<ChampionDef> champions_mut();
std::span<SkillDef> q_options_mut();
std::span<SkillDef> specials_mut();
void restore_official_numbers();  // [U-95] every champion as it joined, the Q options and specials as the code has them ([U-769])
// [U-684] the look of a champion's autoattack: its own key, else by its sub-element (a non-bender: ranged = arrow)
[[nodiscard]] AutoLook auto_look_of(const ChampionDef& c);
[[nodiscard]] AutoLook auto_look_for(SubElement sub, bool ranged);  // the default of a sub-element (minions, monsters, a champion without a theme)

// Element of a champion's skills for UI colour.
[[nodiscard]] constexpr std::uint32_t element_colour(Element e) {
    switch (e) {
        case Element::Water: return 0x3aa0ff;
        case Element::Earth: return 0x9a7a3a;
        case Element::Fire: return 0xff5a1e;
        case Element::Air: return 0xe8f0ff;
        case Element::None: return 0xb0b0b0;
    }
    return 0xffffff;
}
[[nodiscard]] constexpr Flow flow_of(SubElement s) {
    switch (base_element(s)) {
        case Element::Water: return Flow::Water;
        case Element::Fire: return Flow::Fire;
        case Element::Earth: return Flow::Earth;
        case Element::Air: return Flow::Air;
        case Element::None: return Flow::Plain;
    }
    return Flow::Plain;
}

}  // namespace em
