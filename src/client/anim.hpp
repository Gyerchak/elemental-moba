#pragma once
// [U-226] Animation slots. Every unit is always in exactly one slot (plus an optional emote): the client picks its model's animation
// key from it (world_draw.cpp anim_key) and draws a cue for some slots over the model; the developer view shows the slot's name.
#include <cstdint>
#include <string_view>

namespace em {

enum class AnimSlot : std::uint8_t {
    Walk,                             // standing or moving (anim_key tells idle / walk / run apart)
    Swim,                             // [U-188] own slot
    FlySelf, FlyEnemy,                // [U-224][U-249] lifted by myself / an enemy
    Cast, Recall, Death,
    Stunned, Frozen, Bloodbent, Blinded, Slowed, Silenced, Burning,
    Asleep, Feared, Charmed,          // [U-524]
    Emote,                            // laugh / taunt / dance / joke / wave / cheer [U-246]
    Count
};

[[nodiscard]] constexpr std::string_view anim_name(AnimSlot s) {
    constexpr std::string_view n[] = {"walk", "swim", "fly_self", "fly_enemy", "cast", "recall", "death", "stunned", "frozen",
                                      "bloodbent", "blinded", "slowed", "silenced", "burning", "asleep", "feared", "charmed", "emote"};
    static_assert(std::size(n) == std::size_t(AnimSlot::Count));
    return n[std::size_t(s)];
}

// [U-486][U-667] ANIMATION KEYS — what a model may play (a 3D model's clips by these names). A model needs only "idle"; a missing key
// falls back step by step (world3d.cpp clip_for) until one exists.
//   idle idle2 walk run dash | attack attack2 attack3 crit | cast cast_<slot> cast_<slot><stage 1-3>  (slot: p q w e r t y)
//   death recall channel | emote_<laugh|taunt|dance|joke|wave|cheer> | stunned frozen airborne flying swim silenced
//   blinded bloodbent burning slowed | form_<any key> = the same while transformed (e.g. form_walk, form_cast_w2)

inline constexpr std::string_view kEmoteNames[] = {"laugh", "taunt", "dance", "joke", "wave", "cheer"};
inline constexpr std::string_view kPingNames[] = {"ping", "danger", "enemy missing", "on my way", "assist me", "bait"};

}  // namespace em
