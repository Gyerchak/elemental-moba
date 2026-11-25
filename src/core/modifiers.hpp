#pragma once
// [U-237][U-255] Modifiers that are NOT statuses (status.hpp): keystone / item / ability buffs the server sends
// for my own champion. On the wire (NetMe::status) a kind < kModWireBase is a StatusKind, a kind ≥ kModWireBase is
// kModWireBase + ModKind. Environment modifiers (sky) and terrain modifiers are worked out by the client itself
// from the clock and the map, so they cost no bandwidth.
#include <cstdint>

namespace em {

enum class ModKind : std::uint8_t {
    SurgeStacks,    // keystone Elemental Surge: hits counted on one champion (value = count)
    StoneheartCd,   // keystone Stoneheart: cooling down
    ChiRush,        // keystone Chi Rush: next autoattack +30 %
    Lotus,          // item active: +cast speed
    Flask,          // item active: immortal healing window
    Untargetable,   // cannot be targeted
    WindSense,      // active wind sense
    Bigger,         // temporary size bonus (value = %)
    SkillStolen,    // a skill was stolen (value = slot)
    AvatarState,    // [U-279]
    Cycle,          // [U-279] Elemental Cycle: elements used (value = count), or READY (value = 4)
    MagicStance,    // [U-264] non-bender magic stance (value = SubElement)
    SourceIce,      // [U-674] unused: the water / ice switch is gone (kept so the kinds after it keep their wire numbers)
    StatUp,         // [U-614] a timed stat change up (value = StatKey)
    StatDown,       // [U-614] … down (debuff, shred, stolen)
    AutoMode,       // [U-614] coreB: the autoattack mode in use (value = 1 … 4)
    Ammo,           // [U-614] coreB: shots left in this autoattack mode
    HitCount,       // [U-614] coreB: hits counted for a passive (value = count)
    Empowered,      // [U-614] coreB: empowered autoattacks left (value)
    SkillEmpowered, // [U-614] coreB: my next skills are empowered (value = how many)
    Overheated,     // [U-614] coreB: the own bar overheated (silenced, stronger autoattacks)
    DangerZone,     // [U-614] coreB: the own bar is in its danger zone (value = + % skill damage)
    StolenSkill,    // [U-614] dota: a stolen skill (value = skill_ref × 16 + its key)
    StealPick,      // [U-614] dota: press a key to pick the skill to steal
    SpellImmune,    // [U-614] dota: spell immunity
    Attached,       // [U-614] dota: attached to an ally
    ExtraLife,      // [U-614] dota: an extra life from a boss
    CcImmune,       // [U-614] smite: no hard crowd control for a moment
    // [U-614] League section (lol.cpp)
    Card,           // the cards turn (value = the card shown 1 … 3) / a card waits for the next autoattack (value = 10 + the card)
    Style,          // style grades (value)
    Grit,           // stored grit (value = HP)
    Borrowed,       // a borrowed skill on a key (value = the key)
    Disguised,      // seen as another champion
    Saved,          // saved from death: the health drains away
    // [U-689] [sec-epic] the League-like objectives (lol_objectives.cpp): my team's / my own buffs from them
    DrakeSlayer,    // Drake Slayer stacks (value = drakes taken)
    DrakeSoul,      // the team's soul (value = DrakeKind)
    GloomHand,      // the Great Gloom's Hand (value = attack damage)
    DragonAspect,   // the Elder's Dragonfire Aspect
    TouchOfGloom,   // Touch of the Gloom (value = stacks)
    HungerOfGloom,  // Hunger of the Gloom
    CrimsonPetals,  // Crimson Petals (value = stacks)
    SpiritEye,      // holding the Spirit Eye
    EmpoweredRecall,// the next recall is faster
    BorrowedLife,   // Borrowed Life: back once
    HeraldBuff,     // the old Herald buffs (2015 / 2016: value = corruption stacks)
    Cinders,        // Ember rift cinders (value)
    MothersWrath,   // the Web Mother's buff
    // [U-690] (sec-smite) Smite section
    SmiteBuff,      // a Smite buff (value = smite::BuffId)
    Burden,         // the gold boss's curse (value = smite::Burden × 100 + stacks)
    Count
};

inline constexpr std::uint8_t kModWireBase = 64;

}  // namespace em
