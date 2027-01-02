// Compile-time checks for visual event timing and slot fallback.
#include "client/motion_events.hpp"
#include "render3d/motion_slots.hpp"
#include "render3d/gait.hpp"
#include "render3d/paint_uv.hpp"

namespace {
using namespace em;
using namespace em::r3d;
static_assert([] {
    using Extra = net::ExtraCues;
    for (int id=14; id<=29; ++id) {
        const int slot = id < 18 ? id-13 : id < 26 ? (id-18)/2+1 : id-25;
        if (Extra::source(-id,slot)!=id || Extra::source(-id,slot%4+1)!=0 || Extra::source(id,slot)) return false;
    }
    if (Extra::source(-13,1) != 0 || Extra::source(-30,4) != 0 || Extra::source(-29,0) != 0) return false;
    constexpr std::array<std::int64_t,5> t{0,32,64,-1,96};
    if (Extra::encode({-1,-1,-1,-1,-1},0) != 0 || Extra::encode(t,256) != 0) return false;
    const auto a = Extra::encode(t,64), b = Extra::encode(t,96), c = Extra::encode(t,160);
    for (unsigned i = 0; i < 5; ++i) {
        if (Extra::started(0,a,i) != (i < 3) || Extra::started(a,b,i) != (i == 4)) return false;
        if (Extra::started(b,b,i) || Extra::started(b,c,i) || Extra::started(c,0,i)) return false;
    }
    return !Extra::started(0,7,0) && !Extra::started(0,0xffff,5) &&
           Extra::started(b,Extra::encode({128,32,64,-1,96},128),0);
}());
static_assert([] {
    net::NetUnit u{};
    u.alive = 1;
    u.cast_stage = net::kLastAction | 1;
    for (int i=0; i<=7; ++i) {
        u.cast_ms = net::InstantCast::finished(449,i) | net::kFastRun | net::kHomeguard;
        if (net::InstantCast::read(u).slot || !(u.cast_ms & net::kCastFinished) ||
            ((u.cast_ms >> 12) & 7) != i || (u.cast_ms & net::InstantCast::age_mask) != 449) return false;
    }
    for (int i=8; i<=10; ++i)
        if (net::InstantCast::finished(449,i) != (net::kCastFinished | 449)) return false;
    return !net::InstantCast::finished(450,1) && !net::InstantCast::finished(1,-1);
}());
static_assert([] {
    constexpr float origin[] = {0,0,0};
    auto valid = paint::parse("EMUV1 1 1253111735 1024 1024\n0 65535\n",origin);
    return valid.uv.size()==2 && valid.uv[0]==0.f && valid.uv[1]==1.f && valid.width==1024 &&
           valid.accepts(1024,1024,false) && valid.accepts(2048,2048,true) &&
           !valid.accepts(2048,2048,false) && !valid.accepts(1024,1024,true) &&
           !valid.accepts(2048,1024,true) && !valid.accepts(2049,2048,true) &&
           !paint::Chart{}.accepts(0,0,false) &&
           !paint::parse("EMUV1 1 1253111735 4096 4096 0 0",origin).accepts(8192,8192,true) &&
           paint::parse("EMUV1 1 1253111735 1024 1024 1 65536",origin).uv.empty() &&
           paint::parse("EMUV1 1 1253111735 32 32 9",origin).uv.empty() &&
           paint::parse("EMUV1 1 1253111735 32 32 0 0 7",origin).uv.empty() &&
           paint::parse("EMUV1 1 123 1024 1024 0 0",origin).uv.empty();
}());
static_assert(take_translation_limit(true, 100, 1, .1f, 0) == 67.f);
static_assert(take_translation_limit(true, 100, 1, .1f, .03f) == 3.f);
static_assert(take_translation_limit(true, 100, 1, 0, 1.f) == 67.f);
static_assert(take_translation_limit(false, 100, 0, .2f, .03f) == .3f);
static_assert(take_translation_limit(false, 100, 40, .2f, 0) == 8.f);
static_assert(Gait::steps(7.2f) == 18);
static_assert(Gait::transition_limit(1.9333f, .8f, true) == .4f);
static_assert(Gait::transition_limit(.2f, .8f, true) == .2f);
static_assert(Gait::transition_limit(1.9333f, .8f, false) == 1.9333f);
static_assert(attack_sample(kStrikeAt, kStrikeAt, .25f, 1, true) < .25f);
static_assert(attack_sample(kStrikeAt, kStrikeAt, .25f, 1, false) >= .25f);
static_assert(attack_sample(kStrikeAt, kStrikeAt, 0, 1, true) == kStrikeAt);
static_assert(attack_sample(.75f, kStrikeAt, .25f, 1, false) == strike_phase(.75f, kStrikeAt, .25f, 1));
static_assert(strike_phase(0, kStrikeAt, .25f, 1) == 0);
static_assert(strike_phase(kStrikeAt, kStrikeAt, .25f, 1) == .25f);
static_assert(strike_phase(1, kStrikeAt, .25f, 1) == 1);
static_assert(strike_phase(.9f, kStrikeAt, 0, 0) == .9f);
static_assert(!prop_hidden(.24f, .25f, .8f) && prop_hidden(.25f, .25f, .8f) && !prop_hidden(.8f, .25f, .8f));
static_assert(motion_slot("cast_q1") && motion_slot("cast_r4") && !motion_slot("cast_q0"));
static_assert(motion_slot("attack_empowered_q") && !motion_slot("attack_empowered_t"));
static_assert(motion_slot("dash_e") && !motion_slot("dash_f"));
static_assert(!motion_slot("stance_t_walk") && !motion_slot("emote_taunt_attack"));
static_assert(!motion_slot("attack1") && !motion_slot("idle10"));
struct Model {
    constexpr int clip(std::string_view key) const {
        return key == "attack" ? 11 : key == "attack2" ? 17 : key == "attack3" ? 7 :
               key == "attack5" ? 9 : key == "crit" ? 25 : -1;
    }
};
static_assert(motion_variant(Model{}, "attack", 0) == 11);
static_assert(motion_variant(Model{}, "attack", 1) == 17);
static_assert(motion_variant(Model{}, "attack", 2) == 7);
static_assert(motion_variant(Model{}, "attack", 3) == 11);
static_assert(motion_variant(Model{}, "crit", 2) == 25);
static_assert(motion_variant(Model{}, "form_attack", 0) == -1);

constexpr bool timing() {
    MotionEvents m{};
    m.cast(2, 128, 1);
    m.cast(2, 128, 2);
    if (m.cast_from != 1) return false;
    m.cast(2, 129, 3);
    if (m.cast_from != 3) return false;
    m.cast(3, 129, 4);
    if (m.cast_from != 4) return false;
    AttackMotion atk{};
    atk.begin(100);
    auto a = atk.snapshot(130, 280).sample(0);
    auto b = atk.snapshot(160, 280).sample(0, a);
    m.strike({}, a);
    m.strike(a, b);
    atk.release(280, 540, true);
    auto c = atk.snapshot(280, 0).sample(0, b);
    m.strike(b, c);
    m.strike(c, c);
    if (m.swings != 1 || m.criticals != 1 || c.phase != kStrikeAt) return false;
    atk.begin(540);
    m.strike(c, atk.snapshot(550, 710).sample(0, c));
    return m.swings == 2 && m.criticals == 1;
}
static_assert(timing());

constexpr bool replay_clock() {
    MotionClock clock;
    if (clock.sample(1000, .025) || clock.now != 1.025) return false;
    // Pausing and a packet behind the extrapolated pose must not rewind it.
    if (clock.sample(1000, 0) || clock.sample(1010, 0) || clock.now != 1.025) return false;
    if (clock.sample(1250, .0625) || clock.now != 1.3125) return false;
    return clock.sample(500, 0) && clock.now == .5;
}
static_assert(replay_clock());

constexpr bool motion_sources() {
    SkillDef q{}, e{}, flash{};
    std::array<const SkillDef*, kSkillSlots> skills{};
    skills[int(Slot::Q)] = &q;
    skills[int(Slot::E)] = &e;
    skills[int(Slot::F)] = &flash;
    net::NetUnit u{};
    u.alive = true;
    u.cast_stage = net::kLastAction | int(Slot::Q);
    u.anim_flags = 2;
    auto sample = [&](const SkillDef* dash) {
        u.cast_range = net::motion_source(u, skills, dash, &e);
        return net::motion_skill(u);
    };
    if (net::motion_skill(u) || sample(&flash) || sample(nullptr) || sample(&e) != 'e') return false;
    skills[int(Slot::W)] = &e;
    if (sample(&e)) return false;
    skills[int(Slot::W)] = nullptr;
    u.alive = false;
    if (net::motion_skill(u) || sample(&e)) return false;
    u.alive = true;
    u.casting = 2;
    if (net::motion_skill(u) || sample(&e)) return false;
    u.casting = 0;
    u.anim_flags = 8;
    if (sample(nullptr)) return false;
    AttackMotion atk{};
    MotionEvents m{};
    AttackPose previous{};
    auto strike = [&](AttackFrame f) {
        u.attack_phase = f.phase;
        u.attack_span = f.span;
        const auto next = f.sample(0, previous);
        m.strike(previous, next, sample(nullptr));
        previous = next;
        return m.empowered_by;
    };
    atk.begin(100);
    if (strike(atk.snapshot(150, 280)) != 'e') return false;
    atk.release(280, 540, false);
    u.anim_flags = 0;
    if (strike(atk.snapshot(280, 0)) != 'e' || u.cast_range) return false;
    atk.begin(540);
    if (strike(atk.snapshot(560, 720)) || u.cast_range) return false;
    u.anim_flags = 8;
    if (strike(atk.snapshot(570, 720)) != 'e') return false;
    return !strike(atk.snapshot(730, 0)) && !u.cast_range;
}
static_assert(motion_sources());

constexpr bool recall(bool success, bool home_order, bool interrupted) {
    MotionEvents m{};
    m.observe(1,1,false,true,true,false,false,true,home_order,false,255);
    m.observe(2,2,false,true,true,false,false,true,home_order,false,255);
    m.observe(interrupted ? 4 : 3,3,false,true,true,false,false,false,false,success,255);
    return m.channel_from == 1 && m.transition == "recall_end";
}
static_assert(recall(true,true,false));
static_assert(!recall(false,true,false));
static_assert(!recall(true,false,false));
static_assert(!recall(true,true,true));
constexpr bool gestures() {
    MotionEvents m{};
    m.observe(1,1,true,true,true,false,false,false,false,false,255);
    if (m.transition != "spawn") return false;
    m.observe(2,2,false,true,false,false,false,false,false,false,255);
    if (m.transition != "respawn") return false;
    m.observe(3,3,false,true,true,true,false,false,false,false,255);
    if (m.transition != "form_enter") return false;
    m.observe(4,4,false,true,true,false,true,false,false,false,255);
    if (m.transition != "form_exit") return false;
    m.observe(5,5,false,true,true,false,false,false,false,false,2);
    m.observe(6,6,false,true,true,false,false,false,false,false,2);
    m.observe(7,7,false,true,true,false,false,false,false,false,255);
    return m.transition == "emote_dance_end" && m.gestures[2] == 1 && m.emote_from == 5;
}
static_assert(gestures());

constexpr bool instant_frames() {
    net::NetUnit u{};
    u.alive = true;
    for (int slot = int(Slot::Q); slot <= int(Slot::R); ++slot) {
        u.cast_stage = net::kLastAction | slot;
        if (net::InstantCast::read(u).slot) return false;
        for (int stage = 0; stage <= 7; ++stage) {
            for (int age : {0, 97, 449}) {
                u.cast_ms = net::InstantCast::pack(age, stage);
                const auto c = net::InstantCast::read(u);
                if (c.slot != slot || c.stage != stage || c.age_ms != age) return false;
            }
        }
        u.casting = 2;
        if (net::InstantCast::read(u).slot) return false;
        u.casting = 0;
        u.cast_ms = 0;
    }
    u.cast_ms = net::InstantCast::pack(100, 4);
    u.alive = false;
    if (net::InstantCast::read(u).slot) return false;
    u.alive = true;
    u.cast_stage = net::kOtherChannel;
    return !net::InstantCast::read(u).slot;
}
static_assert(instant_frames());
static_assert([] {
    net::NetUnit u{};
    u.alive = 1;
    u.casting = std::uint8_t(Slot::Q) + 1;
    CastSurface interrupted{};
    interrupted.observe(u, 1000, 1.0);
    auto finished = interrupted;
    auto stale = interrupted;
    auto old_instant = interrupted;
    u.casting = 0;
    u.cast_stage = net::kLastAction | int(Slot::Q);
    interrupted.observe(u, 1100, 1.1);
    u.cast_ms = net::InstantCast::finished(100, 0);
    stale.observe(u, 1100, 1.1);
    u.cast_ms = net::InstantCast::pack(110, 0);
    old_instant.observe(u, 1100, 1.1);
    u.cast_ms = net::InstantCast::finished(25, 0);
    finished.observe(u, 1100, 1.1);
    return !interrupted.slot && !stale.slot && !old_instant.slot && finished.frame(1.1, 18, 12) == 1;
}());
static_assert([] {
    CastSurface effect{};
    net::NetUnit u{};
    u.alive = 1;
    u.casting = std::uint8_t(Slot::Q) + 1;
    u.cast_stage = net::kCastMulti;
    effect.observe(u,1000,1.0);
    effect.observe(u,1100,1.1);
    if (effect.frame(1.1,18,12)!=1 || effect.start!=1.0) return false;
    u.cast_stage |= 1;
    effect.observe(u,1150,1.15);
    if (effect.stage!=1 || effect.frame(1.15,18,12)!=0) return false;
    u.casting = 0;
    u.cast_stage = net::kLastAction | std::uint8_t(Slot::E);
    u.cast_ms = net::InstantCast::pack(100,3);
    effect.observe(u,2100,2.1);
    if (effect.slot!=std::uint8_t(Slot::E)+1 || effect.stage!=2 || effect.frame(2.1,18,12)!=1) return false;
    u.cast_ms = net::InstantCast::pack(200,3);
    effect.observe(u,2200,2.2);
    if (effect.start!=2. || effect.frame(2.2,18,12)!=3 || effect.frame(2.7,18,12)!=-1) return false;
    u.cast_ms = net::InstantCast::pack(0,3);
    effect.observe(u,2250,2.25);
    if (effect.start!=2.25 || effect.frame(2.25,18,12)!=0) return false;
    u.alive = 0;
    effect.observe(u,2260,2.26);
    return effect.frame(2.27,18,12)==-1;
}());
static_assert(net::InstantCast::pack(-1, 0) == 0 && net::InstantCast::pack(450, 2) == 0);
static_assert(!net::InstantCast::pack(1, 8) && !net::InstantCast::pack(1, -1));
constexpr bool instant_order() {
    MotionEvents m{};
    m.instant({1, 1, 0},100,1,true);
    if (m.instant_key != "cast_q1") return false;
    m.instant({1, 1, 45},145,2,true);
    if (m.instant_from != 1) return false;
    m.instant({1, 2, 0},200,3,true);
    m.instant({1, 1, 20},120,4,true);
    if (m.instant_from != 3 || m.instant_key != "cast_q2") return false;
    m.instant({1, 2, 0},300,5,true);
    if (m.instant_from != 5) return false;
    m.instant({1, 2, 30},330,6,false);
    m.instant({1, 2, 40},340,7,true);
    if (!m.instant_key.empty()) return false;
    m.instant({4, 0, 0},450,8,false);
    m.instant({4, 0, 50},500,9,true);
    if (!m.instant_key.empty()) return false;
    m.instant({4, 0, 0},550,10,true);
    return m.instant_key == "cast_r";
}
// A delayed contact keeps its own stage and may not borrow the next
// release, an unrelated slot or a cast that was cancelled.
static_assert([] {
    net::NetUnit u{};
    u.alive = 1;
    u.cast_stage = net::kLastAction | 1;
    u.cast_ms = net::InstantCast::finished(25, 2);
    if (contact_stage(u, 1, 1500, 1490) != 2 || contact_stage(u, 1, 1500, 1450)) return false;
    if (contact_stage(u, 2, 1500, 1490) || contact_stage(u, 1, 1500, 1501)) return false;
    u.cast_ms = net::InstantCast::pack(100, 3);
    if (contact_stage(u, 1, 1500, 1400) != 3) return false;
    u.casting = 2;
    if (contact_stage(u, 1, 1500, 1400)) return false;
    u.casting = 0;
    u.cast_ms = net::InstantCast::finished(450, 3);
    return contact_stage(u, 1, 1500, 1400) == 0;
}());
static_assert(instant_order());
// Expiry of the wire cue must not truncate an ongoing local animation.
// A change of action, an elapsed window and a replay rewind must cancel it.
static_assert([] {
    MotionEvents m{};
    m.instant({4,0,0}, 1000, 1., true);
    m.instant({}, 1500, 1.5, true);
    if (m.instant_key != "cast_r" || m.instant_from != 1.) return false;
    m.instant({}, 2250, 2.25, true);
    if (!m.instant_key.empty()) return false;
    m.instant({2,0,0}, 3000, 3., true);
    m.instant({}, 3100, 3.1, false);
    if (!m.instant_key.empty()) return false;
    m.instant({2,0,0}, 4000, 4., true);
    m.instant({}, 3700, 3.7, true);
    return m.instant_key.empty();
}());

static_assert(motion_slot("cast_q3_to_idle") && !motion_slot("cast_q0_to_run"));
static_assert(motion_slot("attack1_to_run") && !motion_slot("attack1_to_cast"));
static_assert(running_action(net::kHomeguard | net::kFastRun, true, true) == "run_slow");
static_assert(running_action(net::kHomeguard | net::kFastRun, true, false) == "run_homeguard");
static_assert(running_action(net::kFastRun, true, false) == "run_haste");
static_assert(running_action(net::kFastRun, false, false) == "run_fast");
static_assert(running_action(0, false, false) == "run");

constexpr bool age_and_hints() {
    net::NetUnit u{};
    u.alive = true;
    u.cast_stage = net::kLastAction | 1;
    u.cast_ms = net::kHomeguard | net::kFastRun | net::InstantCast::pack(449, 7);
    auto c = net::InstantCast::read(u);
    if (c.slot != 1 || c.stage != 7 || c.age_ms != 449) return false;
    u.cast_ms = net::kCastFinished | net::kHomeguard | 200;
    if (net::InstantCast::read(u).slot) return false;
    MotionEvents m{};
    m.cast(2, 128, 1, 200);
    m.cast(0, u.cast_stage, 2, 450, u.cast_ms);
    if (!m.completed) return false;
    m.cast(2, 129, 3, 500);
    m.cast(0, u.cast_stage, 4, 600, u.cast_ms);
    if (m.completed) return false;
    m.cast(2, 129, 4, 650);
    m.cast(0, u.cast_stage, 4, 850, u.cast_ms);
    if (m.completed) return false;
    m.cast(3, 128, 5, 800);
    m.cast(0, u.cast_stage, 6, 1050, u.cast_ms);
    return !m.completed;
}
static_assert(age_and_hints());

constexpr bool transitions() {
    MotionExit e;
    auto find = [](std::string_view k) {
        return k == "attack1_to_run" ? 1 : k == "attack_to_idle" ? 2 : k == "cast_q2_to_idle" ? 3 :
               k == "cast_q_to_run" ? 4 : k == "run_homeguard_start" ? 5 : k == "run_homeguard_end" ? 6 :
               k == "run_in" ? 7 : k == "idle_in" ? 8 : -1;
    };
    unsigned frame = 0;
    auto play = [&](std::string_view action, bool completed = false, bool form = false) {
        ++frame;
        e.change(action, form, frame, frame, completed, find);
        return e.clip;
    };
    if (play("idle") != -1 || play("run") != 7 || play("run") != 7 || e.from != 2) return false;
    if (play("idle") != 8 || play("") != -1 || play("run") != -1) return false;
    if (play("run_homeguard") != 5 || play("run") != 6) return false;
    if (play("attack1") != -1 || play("run") != 1 || play("attack2") != -1 || play("idle") != 2) return false;
    if (play("cast_q2") != -1 || play("idle", false) != -1) return false;
    if (play("cast_q2") != -1 || play("idle", true) != 3) return false;
    if (play("cast_q2") != -1 || play("run", true) != 4) return false;
    if (play("cast_q10") != -1 || play("run", true) != 4) return false;
    play("attack1");
    ++frame;
    if (play("run") != -1) return false;
    play("attack1");
    return play("run", false, true) == -1;
}
static_assert(transitions());

static_assert(!net::newer_action(-1, -1, true));
static_assert(net::newer_action(0, -1, false));
static_assert(net::newer_action(180, 180, true));
static_assert(!net::newer_action(180, 180, false));
static_assert(!net::newer_action(140, 180, true));
static_assert(net::newer_action(181, 180, false));

constexpr bool dash_and_instant_recovery() {
    MotionExit e;
    auto find = [](std::string_view key) {
        return key == "cast_e_to_run" ? 11 : key == "cast_q2_to_idle" ? 12 : -1;
    };
    if (e.allow_instant(500, true)) return false;
    e.change("cast_e", false, 1, 1, false, find, true);
    if (e.allow_instant(500, false)) return false;
    e.change("run", false, 2, 1.15, false, find);
    if (e.clip != 11 || !e.allow_instant(700, false)) return false;
    e.change("cast_q2", false, 3, 1.2, false, find, true);
    e.change("idle", false, 4, 1.65, false, find);
    if (e.clip != 12) return false;
    e.change("cast_e", false, 5, 2, false, find, true);
    e.change("", false, 6, 2.2, false, find);
    e.change("run", false, 7, 2.3, false, find);
    if (e.clip != -1) return false;
    // A second timed windup of the same slot cancels the previous release.
    e.change("cast_q2", false, 8, 3, false, find, true);
    e.change("cast_q2", false, 9, 3.1, false, find);
    e.change("idle", false, 10, 3.2, false, find);
    return e.clip == -1;
}
static_assert(dash_and_instant_recovery());

} // namespace
