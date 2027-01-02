#pragma once
#include <array>
#include <cstdint>
#include <string>
#include "client/anim.hpp"
#include "game/attack_pose.hpp"
#include "net/protocol.hpp"

namespace em {

// Unit actions use the latest snapshot, not the delayed position history.
// The interpolated interval may overlap the next snapshot. Never rewind an
// action on packet jitter, and discard event history on an actual replay seek.
struct MotionClock {
    std::int64_t snapshot_ms = -1;
    double now = 0;

    constexpr bool sample(std::int64_t snapshot, double elapsed) {
        const bool rewind = snapshot < snapshot_ms;
        const double target = double(snapshot) * .001 + elapsed;
        if (rewind || target > now) now = target;
        snapshot_ms = snapshot;
        return rewind;
    }
};

// Only a completion newer than the observed windup can finish it. Older
// markers for the same key can still be present on a cancellation snapshot.
constexpr bool cast_released(std::uint8_t casting, std::uint8_t part, std::uint16_t hints,
                             std::int64_t snapshot_ms, std::int64_t observed_ms) {
    return casting && part == (net::kLastAction | (casting - 1)) && (hints & net::kCastFinished) &&
           snapshot_ms - (hints & net::InstantCast::age_mask) > observed_ms;
}

// A hit can arrive after the cast has ended. Only use a release from the same
// slot that predates contact. Unmarked or stale hits keep the generic layer.
constexpr int contact_stage(const net::NetUnit& u, int slot, std::int64_t snapshot_ms, std::int64_t hit_ms) {
    if (!u.alive || u.casting || slot < 1 || slot > 4 || u.cast_stage != (net::kLastAction | slot)) return 0;
    if (!(u.cast_ms & (0x8000 | net::kCastFinished))) return 0;
    const auto age = u.cast_ms & net::InstantCast::age_mask;
    if (age >= net::InstantCast::window_ms || snapshot_ms - age > hit_ms || hit_ms > snapshot_ms) return 0;
    return (u.cast_ms >> 12) & 7;
}

// Presentation time advances with the match, including pauses and replay speed.
// Normal windups carry a zero-based stage. Completed instant casts carry 1..7.
struct CastSurface {
    std::int64_t last_instant = -1, observed_ms = -1;
    double start = -1;
    std::uint8_t slot = 0, stage = 0; // slot + 1 as in NetUnit::casting
    bool casting = false, form = false;

    constexpr void observe(const net::NetUnit& u, std::int64_t snapshot_ms, double now) {
        if (!u.alive) {
            *this = {};
            return;
        }
        const bool changed_form = (u.anim_flags & 1) != 0;
        if (u.casting) {
            const auto part = std::uint8_t(u.cast_stage & ~net::kCastMulti);
            if (!casting || u.casting != slot || stage != part || form != changed_form) {
                slot = u.casting;
                stage = part;
                form = changed_form;
                start = now;
                observed_ms = snapshot_ms;
            }
            casting = true;
            return;
        }
        // The server transmits release markers only for regular Q–R casts.
        // Leave other slots and a transition into channeling alone.
        if (casting && slot > int(Slot::Q) && slot <= int(Slot::R) + 1 && u.cast_stage != net::kOtherChannel &&
            !cast_released(slot, u.cast_stage, u.cast_ms, snapshot_ms, observed_ms)) slot = 0;
        casting = false;
        const auto cue = net::InstantCast::read(u);
        const auto stamp = snapshot_ms - cue.age_ms;
        if (!cue.slot || stamp <= last_instant || stamp <= observed_ms) return;
        last_instant = stamp;
        start = double(stamp) * .001;
        slot = std::uint8_t(cue.slot + 1);
        stage = cue.stage ? std::uint8_t(cue.stage - 1) : 0;
        form = changed_form;
    }

    constexpr int frame(double now, int fps, int frames) const {
        if (!slot || now < start || fps <= 0 || frames <= 0 || now - start >= double(frames)/fps) return -1;
        return int((now - start) * fps);
    }
};

// A one-shot belongs to an observed action boundary. On interruption the
// previous destination is discarded. No delayed action is queued.
struct MotionExit {
    std::string action;
    std::uint64_t frame{};
    double from{};
    int clip = -1;
    bool form{}, released{};
    std::int64_t handled_dash = -1;

    // A slot-specific dash already played this cast. Its still-visible
    // snapshot cue must not start a second cast when movement resumes.
    constexpr bool allow_instant(std::int64_t stamp, bool dash) {
        if (dash) handled_dash = stamp;
        return stamp >= 0 && stamp != handled_dash;
    }

    constexpr void change(std::string_view next, bool transformed, std::uint64_t current_frame,
                          double now, bool confirmed, const auto& exact, bool current_released = false) {
        const bool finished = confirmed || released;
        released = current_released;
        if (!frame || current_frame != frame + 1 || form != transformed) {
            action.clear();
            clip = -1;
        }
        frame = current_frame;
        form = transformed;
        if (action == next) return;
        clip = -1;
        from = now;
        const bool moving = next.starts_with("run");
        if ((moving || next == "idle") && !action.empty()) {
            if (action.starts_with("attack") || (action.starts_with("cast_") && finished)) {
                const auto suffix = moving ? "_to_run" : "_to_idle";
                clip = exact(action + suffix);
                if (clip < 0 && action.size() > 6) clip = exact(action.substr(0, 6) + suffix);
            }
            if (clip < 0 && next == "run_homeguard") clip = exact("run_homeguard_start");
            if (clip < 0 && moving && action == "run_homeguard") clip = exact("run_homeguard_end");
            if (clip < 0 && moving && action == "idle") clip = exact("run_in");
            if (clip < 0 && next == "idle" && action.starts_with("run")) clip = exact("idle_in");
        }
        action = next;
    }
};

constexpr std::string_view running_action(std::uint16_t hints, bool haste, bool slow) {
    if (slow) return "run_slow";
    if (hints & net::kHomeguard) return "run_homeguard";
    if (haste) return "run_haste";
    if (hints & net::kFastRun) return "run_fast";
    return "run";
}

// Event edges are sampled once per visible unit. Keep short transition
// animations only while idle. Never infer a successful recall from a timer.
struct MotionEvents {
    double cast_from = -10, channel_from = -10, emote_from = -10, transition_from = -10;
    std::uint8_t casting = 0, stage = 0, emote = 255;
    bool channel = false, recalling = false, at_home = false;
    std::uint64_t frame = 0;
    unsigned swings = 0, criticals = 0, deaths = 0;
    char empowered_by = 0;
    std::array<unsigned, std::size(kEmoteNames)> gestures{};
    std::string transition;

    std::int64_t last_instant = -1, casting_ms = -1;
    bool completed = false;
    double instant_from = -10;
    std::string instant_key;

    constexpr void instant(net::InstantCast cue, std::int64_t snapshot_ms, double now, bool allowed) {
        // The wire marker expires after 450 ms. Let the displayed clip finish
        // locally until another action actually interrupts it.
        if (!allowed || now < instant_from || now - instant_from >= 1.25) instant_key.clear();
        const auto began = snapshot_ms - cue.age_ms;
        if (!cue.slot || began <= last_instant) return;
        // A cancellation consumes this event even if the next snapshot still
        // carries it. Only a newer completion may start the same stage again.
        last_instant = began;
        if (!allowed) return;
        instant_from = now - cue.age_ms * .001;
        instant_key = "cast_";
        instant_key += "pqwer"[cue.slot];
        if (cue.stage) instant_key += char('0' + cue.stage);
    }

    constexpr void strike(const AttackPose& prev, const AttackPose& next, char source = 0) {
        if (!next.active()) {
            empowered_by = 0;
            return;
        }
        const bool fresh = !prev.active() || prev.alternate != next.alternate ||
            (prev.released && !next.released) || (prev.released == next.released && prev.step > next.step);
        // The last empowered charge is consumed at contact. Its source is
        // valid for this release only, even when two attacks have no idle gap.
        if (fresh || !next.released) empowered_by = source;
        if (fresh) ++swings;
        if (next.crit && (fresh || !prev.crit)) ++criticals;
    }

    constexpr void cast(std::uint8_t slot, std::uint8_t part, double now, std::int64_t snapshot_ms = -1, std::uint16_t hints = 0) {
        // World::step advances the tick before finishing windups. A release
        // at the first observed windup tick belongs to the previous cast.
        completed = !slot && cast_released(casting, part, hints, snapshot_ms, casting_ms);
        if (slot && (slot != casting || part != stage)) cast_from = now, casting_ms = snapshot_ms;
        casting = slot;
        stage = part;
    }

    constexpr void observe(std::uint64_t current_frame, double now, bool opening, bool alive, bool was_alive,
                           bool form, bool was_form, bool channeling, bool to_base, bool home, std::uint8_t gesture) {
        const bool continuous = frame && frame + 1 == current_frame;
        if (!continuous) transition.clear();
        if (channeling && (!continuous || !channel || recalling != to_base)) channel_from = now;
        if (alive && was_alive && continuous && !channeling && recalling && home && !at_home)
            transition = "recall_end", transition_from = now;
        else if (alive && !was_alive)
            transition = "respawn", transition_from = now;
        else if (alive && !frame && opening)
            transition = "spawn", transition_from = now;
        else if (alive && continuous && form != was_form)
            transition = form ? "form_enter" : "form_exit", transition_from = now;
        else if (alive && continuous && gesture == 255 && emote < gestures.size())
            transition = "emote_" + std::string(kEmoteNames[emote]) + "_end", transition_from = now;
        if (gesture < gestures.size() && (!continuous || gesture != emote)) {
            ++gestures[gesture];
            emote_from = now;
        }
        frame = current_frame;
        channel = channeling;
        recalling = channeling && to_base;
        at_home = home;
        emote = gesture;
    }
};
} // namespace em
