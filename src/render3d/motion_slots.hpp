#pragma once
#include <algorithm>
#include <string>
#include <string_view>

namespace em::r3d {

// Some imported armatures have multiple roots. Moving only the upper-body
// root can separate the torso from legs controlled by a second root.
constexpr float take_translation_limit(bool root, float height, float rest_length,
                                       float local_delta, float root_delta) {
    if (root) return height * (root_delta > 0.f ? std::min(.67f, root_delta) : .67f);
    const float limit = height * 2.3f;
    if (local_delta <= 0.f) return limit;
    return std::min(limit, local_delta * std::max(rest_length, height * .015f));
}

// The combat phase is authoritative. Only the local sample time changes
// when a supplied throw releases its prop earlier or later in the clip.
constexpr float strike_phase(float phase, float contact, float hide_at, float duration) {
    if (!(contact > 0 && contact < 1 && hide_at > 0 && hide_at < duration)) return phase;
    const float cut = hide_at / duration;
    return phase < contact ? cut * (phase / contact)
                           : cut + (1.f - cut) * ((phase - contact) / (1.f - contact));
}

// The normalized phase can reach the strike before the release packet.
// Keep a small margin around the prop boundary through the subsequent
// phase -> start time -> float clip time round trip.
constexpr float attack_sample(float phase, float contact, float hide_at, float duration, bool awaiting_release) {
    const float sample = strike_phase(phase, contact, hide_at, duration);
    if (!(contact > 0 && contact < 1 && hide_at > 0 && hide_at < duration)) return sample;
    const float cut = hide_at / duration;
    constexpr float margin = .000001f;
    if (awaiting_release) return std::min(sample, std::max(0.f, cut - margin));
    return phase >= contact ? std::max(sample, std::min(1.f, cut + margin)) : sample;
}

constexpr bool prop_hidden(float sample, float hide_at, float return_at) {
    return sample >= hide_at && sample < return_at;
}

constexpr bool emote_slot(std::string_view key) {
    return key == "emote_laugh" || key == "emote_taunt" || key == "emote_dance" ||
           key == "emote_joke" || key == "emote_wave" || key == "emote_cheer";
}

constexpr bool stance_slot(std::string_view key) {
    if (!key.starts_with("stance_") || key.size() <= 9 || key[8] != '_' ||
        std::string_view("qwer").find(key[7]) == std::string_view::npos) return false;
    const auto action = key.substr(9);
    return action == "idle" || action == "walk" || action == "attack" || action == "attack2" || action == "attack_empowered";
}

// Input is an action key after stripping the optional form_ prefix. Numbers
// on casts are server stages. Only the families below cycle between takes.
constexpr bool motion_slot(std::string_view key) {
    if (key == "run_homeguard" || key == "run_fast" || key == "run_haste" || key == "run_slow" ||
        key == "run_homeguard_start" || key == "run_homeguard_end" || key == "idle_in" ||
        key == "run_in" || key == "channel_start") return true;
    if (key.ends_with("_to_idle") || key.ends_with("_to_run")) {
        key.remove_suffix(key.ends_with("_to_idle") ? 8 : 7);
        if (key.size() == 7 && key.back() >= '1' && key.back() <= '9') key.remove_suffix(1);
        return key == "attack" || key == "cast_q" || key == "cast_w" || key == "cast_e" || key == "cast_r";
    }
    if (stance_slot(key) || key == "spawn" || key == "respawn" || key == "walk" || key == "run" ||
        key == "airborne" || key == "stunned" || key == "channel" || key == "recall" || key == "recall_start" || key == "recall_loop" ||
        key == "recall_end" || key == "attack_empowered" || key == "dash" || key == "cast") return true;
    if (key.starts_with("cast_")) {
        key.remove_prefix(5);
        if (key.empty() || std::string_view("pqwertyfg").find(key.front()) == std::string_view::npos) return false;
        key.remove_prefix(1);
        if (key.ends_with("_start")) key.remove_suffix(6);
        return key.empty() || (key.front() != '0' && key.size() <= 3 && key.find_first_not_of("0123456789") == key.npos);
    }
    if (key.starts_with("dash_") || key.starts_with("attack_empowered_"))
        return key.size() == (key.starts_with("dash_") ? 6u : 18u) &&
               std::string_view("qwer").find(key.back()) != std::string_view::npos;
    if (key.ends_with("_start")) return emote_slot(key.substr(0, key.size() - 6));
    if (key.ends_with("_end")) return emote_slot(key.substr(0, key.size() - 4));
    if (!key.empty() && key.back() >= '2' && key.back() <= '9') key.remove_suffix(1);
    return key == "idle" || key == "attack" || key == "crit" || key == "death" || emote_slot(key);
}

// Contiguous variant slots, stopping at the first missing number. Return
// the original index when there is no variant, even for an absent base.
constexpr int motion_variant(const auto& model, std::string key, unsigned sequence) {
    const int first = model.clip(key);
    if (!sequence || first < 0) return first;
    int clips[9]{first};
    unsigned count = 1;
    key.push_back('2');
    for (; count < 9; ++count, ++key.back()) {
        clips[count] = model.clip(key);
        if (clips[count] < 0) break;
    }
    return clips[sequence % count];
}

} // namespace em::r3d
