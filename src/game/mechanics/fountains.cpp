// [U-710] Fountains. The core one is the fountain spirit (FountainSpirit, world.hpp): each team's guardian over its fountain — Raava-like
// to its own team, Vaatu-like to the enemies (the client's picture). A section that is on uses its own fountain instead (the League-like
// laser: lol.cpp, the Dota-like attack and aura: dota.cpp, the Smite-like fountain: smite_rules.cpp). Every number is a rule value
// (game_rules.hpp guardian_*, lol_fountain_*, dota.fountain_*, smite_fountain_*: map files and versions may change each one).
#include <algorithm>
#include <limits>
#include <tuple>

#include "game/match/dota_rules.hpp"
#include "game/match/game_rules.hpp"
#include "game/world.hpp"

namespace em {

namespace {
constexpr std::int64_t kForever = std::numeric_limits<std::int64_t>::max() / 4;
std::int64_t rule_plain(RuleKey k) { return rule_value(k) / 100; }  // (a value written plain: units, ms, counts)
std::int32_t champ_reach() { return body_reach(kHumanoidBody, rule_value(RuleKey::SizeChampion) / 100); }
}  // namespace

// the first section that is on brings its own fountain (no two fountains at once); else the core spirit, unless switched off. [U-742] The
// fountain part's version picks one outright (rule fountain.kind: 1 the spirit, 2 League's, 3 Dota's, 4 Smite's, 5 only the heal).
FountainKind World::fountain_kind() {
    switch (rule_value(RuleKey::FountainKind) / 100) {
        case 1: return FountainKind::Spirit;
        case 2: return FountainKind::League;
        case 3: return FountainKind::Dota;
        case 4: return FountainKind::Smite;
        case 5: return FountainKind::None;
        default: break;
    }
    if (allows(Mech::LolFountain)) return FountainKind::League;
    if (allows(Mech::DotaFountain)) return FountainKind::Dota;
    if (allows(Mech::SmiteFountain)) return FountainKind::Smite;
    return allows(Mech::FountainGuardian) ? FountainKind::Spirit : FountainKind::None;
}

// a fountain's reach stops two champions short of its own nexus (a map with the nexus near the fountain: the nexus can still be taken)
std::int32_t World::fountain_reach(Team t, std::int32_t want) const {
    const auto [fx_, fy_] = fountain(t);
    for (const Unit& n : units)
        if (n.kind == UnitKind::Nexus && n.team == t && n.alive)
            want = std::int32_t(std::min<std::int64_t>(want, std::max<std::int64_t>(0, isqrt(dist2(fx_, fy_, n.ux(), n.uy())) - reach_of(n) - 2 * champ_reach())));
    return want;
}

// the spirit's base move speed: the rule's, else the slowest champion's of the match (its base move speed)
std::int32_t World::spirit_speed() const {
    if (const std::int64_t v = rule_plain(RuleKey::GuardianSpeed); v > 0) return std::int32_t(v);
    std::int32_t slow = 0;
    for (const Unit& u : units)
        if (u.kind == UnitKind::Champion && (!slow || u.stats.move_speed.base < slow)) slow = u.stats.move_speed.base;
    return std::max(50, (slow > 0 ? slow : 33'500) / 100);
}

// its hit area: as wide as guardian_hit_width champions standing in a line, outer edge to outer edge (round the main target)
std::int32_t World::spirit_hit_radius() { return std::int32_t(std::int64_t(champ_reach()) * rule_value(RuleKey::GuardianHitWidth) / 100); }

// what a fountain acts on: an enemy unit of team t (champions, minions, summons, monsters of other teams; not buildings, map objects, wards)
bool World::fountain_foe(const Unit& o, Team t) const {
    return o.alive && o.team != t && o.team != Team::Neutral && !o.is_structure() && o.kind != UnitKind::Inhibitor && !o.still && !o.ward;
}

// the nearest enemy of team t a fountain sees within range of its middle (to the body's edge; untargetable ones it does not see)
Unit* World::fountain_nearest(Team t, std::int64_t range) {
    const auto [fx_, fy_] = fountain(t);
    Unit* best = nullptr;
    std::int64_t bd = 0;
    for (Unit& o : units)
        if (fountain_foe(o, t) && targetable(o))
            if (const std::int64_t d = isqrt(dist2(o.ux(), o.uy(), fx_, fy_)) - reach_of(o); d <= range && (!best || d < bd)) best = &o, bd = d;
    return best;
}

// a fountain's hit: its kind for the death recap, its flag for the client's picture, true (1) / absolute (2) damage when asked
void World::fountain_hit(Unit* src, Unit& dst, std::int32_t points, SubElement sub, bool physical, std::uint8_t dtype, bool is_auto) {
    const DmgTag keep = dmg_tag_;
    dmg_tag_ = {DmgFrom::Fountain};
    dmg_type_ = dtype, hit_flags_ = kHitFountain;
    deal_damage(src, dst, points, sub, physical, is_auto);
    dmg_type_ = 0, hit_flags_ = 0, dmg_tag_ = keep;
}

// (x, y) is within an enemy fountain's reach (+ margin): where it wakes, shoots or burns. The bots never go there (ai/bots.cpp)
bool World::in_enemy_fountain(Team mine, std::int64_t x, std::int64_t y, std::int64_t margin) const {
    for (int i = 0; i < modes.teams; ++i) {
        const Team t = team_of_index(i);
        const std::int64_t r = fountain_danger_[team_slot(t)];
        if (t == mine || r <= 0) continue;
        const auto [fx_, fy_] = fountain(t);
        if (dist2(x, y, fx_, fy_) <= (r + margin) * (r + margin)) return true;
    }
    return false;
}

// every tick (World::step): the spirits, or the section's own fountain
void World::step_fountains() {
    const FountainKind kind = fountain_kind();
    for (int i = 0; i < modes.teams; ++i) {  // (each one's reach, for the bots)
        const Team t = team_of_index(i);
        const std::int64_t want = kind == FountainKind::Spirit ? rule_plain(RuleKey::GuardianArea) : kind == FountainKind::League ? rule_plain(RuleKey::LolFountainRange)
                                : kind == FountainKind::Dota ? dota_rule(RuleKey::DotaFountainRange) : kind == FountainKind::Smite ? kFountainRadius : 0;
        fountain_danger_[team_slot(t)] = want > 0 ? fountain_reach(t, std::int32_t(want)) : 0;
    }
    switch (kind) {
        case FountainKind::Spirit:
            if (spirits.empty())
                for (int i = 0; i < modes.teams; ++i) {  // (one a team; a mode with more teams: one at each team's spawn)
                    FountainSpirit s;
                    s.team = team_of_index(i);
                    const auto [fx_, fy_] = fountain(s.team);
                    s.x = fx_ * kSub, s.y = fy_ * kSub, s.last_ms = now_ms;
                    spirits.push_back(std::move(s));
                }
            for (FountainSpirit& s : spirits) step_spirit(s);
            break;
        case FountainKind::League: lol_fountain(); break;
        case FountainKind::Dota: dota_fountain(); break;
        case FountainKind::Smite: smite_fountain(); break;
        case FountainKind::None: break;
    }
}

void World::step_spirit(FountainSpirit& s) {
    const std::int64_t dt = now_ms - s.last_ms;
    s.last_ms = now_ms;
    const auto [hx, hy] = fountain(s.team);
    // ---- who stepped into the circle (in that order); the dead are forgotten
    const std::int64_t area = fountain_reach(s.team, std::int32_t(rule_plain(RuleKey::GuardianArea)));
    const auto inside = [&](const Unit& o) { return dist2(o.ux(), o.uy(), hx, hy) <= area * area; };
    std::erase_if(s.came, [&](std::uint32_t id) {
        const Unit* o = find(id);
        return !o || !o->alive;
    });
    for (const Unit& o : units)
        if (fountain_foe(o, s.team) && inside(o) && std::ranges::find(s.came, o.id) == s.came.end()) s.came.push_back(o.id);
    // ---- the first of them it can target (it is blind to untargetable ones); asleep, it forgets those no longer in the circle
    std::uint32_t tid = 0;
    for (const std::uint32_t id : s.came)
        if (const Unit* o = find(id); o && targetable(*o)) {
            tid = id;
            break;
        }
    if (!tid && s.size == 0) {
        std::erase_if(s.came, [&](std::uint32_t id) { return !inside(*find(id)); });
        s.element = 0;       // (a new wake starts with fire)
        if (!s.body) return;  // (never woke: no body, nothing changes)
    }
    if (!s.body) {  // its first wake: its body (no hitbox, nothing targets it)
        Unit m;
        m.kind = UnitKind::Minion, m.team = s.team, m.still = kStillSpirit, m.name = "Fountain Spirit";
        m.x = m.home_x = s.x, m.y = m.home_y = s.y;
        m.body = &kMinionBody, m.stats.health.base = 100'000;
        m.hp = m.stats.health.total();
        m.untargetable_until = kForever, m.collide = 0;
        m.attack_range = std::int32_t(rule_plain(RuleKey::GuardianRange)), m.as100 = rule_value(RuleKey::GuardianAttacks);
        m.sight = 0, m.bounty = 0, m.auto_attack = false, m.respawn_ms = kForever;
        m.face = dir_of(kGridSize / 2 * kCellUnits - hx, kGridSize / 2 * kCellUnits - hy);
        s.body = spawn_unit(std::move(m)).id;
    }
    Unit* body = find(s.body);
    Unit* t = tid ? find(tid) : nullptr;
    if (!body) return;
    // ---- its size: it grows (where it is) while it has someone to chase; at home with nobody, it shrinks asleep
    const std::int64_t wake = rule_plain(RuleKey::GuardianWakeMs), sleep = rule_plain(RuleKey::GuardianSleepMs);
    const std::int64_t home_d = isqrt(dist2(s.x, s.y, std::int64_t(hx) * kSub, std::int64_t(hy) * kSub));
    if (t) s.size = std::int32_t(wake > 0 ? std::min<std::int64_t>(kSpiritFull, s.size + kSpiritFull * dt / wake) : kSpiritFull);
    else if (home_d == 0) s.size = std::int32_t(sleep > 0 ? std::max<std::int64_t>(0, s.size - kSpiritFull * dt / sleep) : 0);
    // ---- where it goes: to its target once fully awake (faster each second of the charge), else home at its base speed
    std::int64_t speed = 0, tx = 0, ty = 0, stop = 0;
    if (t && s.size == kSpiritFull) {
        if (s.target != t->id) s.target = t->id, s.charge_ms = now_ms;  // a new charge: from the base speed again
        speed = spirit_speed() + rule_value(RuleKey::GuardianSpeedRamp) * (now_ms - s.charge_ms) / 100'000;
        tx = std::int64_t(t->ux()) * kSub, ty = std::int64_t(t->uy()) * kSub;
        stop = std::max<std::int64_t>(0, rule_plain(RuleKey::GuardianRange) + reach_of(*t) - 8) * kSub;  // (just inside its reach)
    } else {
        s.target = 0, s.charge_ms = -1;
        if (!t) speed = spirit_speed(), tx = std::int64_t(hx) * kSub, ty = std::int64_t(hy) * kSub;
    }
    std::int64_t moved = 0;
    if (speed > 0) {
        const std::int64_t dx = tx - s.x, dy = ty - s.y, d = isqrt(dx * dx + dy * dy);
        moved = std::min(std::max<std::int64_t>(0, d - stop), speed * kSub * dt / 1'000);
        if (moved > 0) {
            s.x += std::int32_t(dx * moved / d), s.y += std::int32_t(dy * moved / d);
            body->face = dir_of(dx, dy);
        } else if (t) {
            body->face = dir_of(dx, dy);
        }
    }
    // ---- its autoattack: fully awake, the target within its reach
    if (t && s.size == kSpiritFull && now_ms >= s.next_hit_ms &&
        isqrt(dist2(s.x / kSub, s.y / kSub, t->ux(), t->uy())) <= rule_plain(RuleKey::GuardianRange) + reach_of(*t)) {
        s.next_hit_ms = now_ms + 100'000 / std::max<std::int64_t>(10, rule_value(RuleKey::GuardianAttacks));
        spirit_strike(s, *body, *t);
        body = find(s.body);  // (a kill may have changed the units)
        if (!body) return;
    }
    // ---- its body follows it: the place, the steps (one cycle per 90 units, as everyone's), its size ([U-728] asleep tiny: 15 % of it, awake whole)
    body->x = body->home_x = s.x, body->y = body->home_y = s.y;
    body->moving = moved > 0;
    body->walk_phase += std::int32_t(moved * 1'024 / (90 * kSub));
    body->stats.model_size = -8'500 + std::int32_t(std::int64_t(8'500) * s.size / kSpiritFull);
    body->order = s.target ? Order{OrderKind::Attack, s.target} : Order{};
    body->st.clear();  // (nothing holds it)
    body->hp = body->stats.health.total();
}

// one autoattack: 10 % of the max health as true damage + 50 % as damage of its element (fire → air → water → earth, one per hit) on the
// target, 2/3 of it on every other enemy in the area round the target (rule values guardian_*)
void World::spirit_strike(FountainSpirit& s, Unit& body, Unit& target) {
    const SubElement sub = kSpiritElements[s.element % std::size(kSpiritElements)];
    s.element = std::uint8_t((s.element + 1) % std::size(kSpiritElements));
    std::vector<std::uint32_t> hit{target.id};
    Shape area;
    area.add({target.ux(), target.uy(), spirit_hit_radius()});
    for (const Unit& o : units)
        if (o.id != target.id && fountain_foe(o, s.team) && targetable(o) && touches(area, hitbox(o))) hit.push_back(o.id);
    const std::int64_t tp = rule_value(RuleKey::GuardianTruePct), ep = rule_value(RuleKey::GuardianElemPct), sp = rule_value(RuleKey::GuardianSplashPct);
    const std::uint32_t bid = body.id;
    for (std::size_t i = 0; i < hit.size(); ++i) {
        Unit* o = find(hit[i]);
        Unit* src = find(bid);
        if (!o || !o->alive || !src) continue;
        const std::int64_t mx = o->stats.health.total(), part = i == 0 ? 10'000 : sp;  // (hundredths of HP; ×/10 000)
        fountain_hit(src, *o, std::int32_t(mx * tp / 10'000 * part / 10'000 / 100), sub, false, 1, i == 0);
        if ((o = find(hit[i])) && o->alive && (src = find(bid))) fountain_hit(src, *o, std::int32_t(mx * ep / 10'000 * part / 10'000 / 100), sub, false, 0, i == 0);
    }
}

// the heal of the own fountain a second (hundredths): a section's, else the core one [X-12] (12.5 % health in its circle); none where the
// mode says so ([sec-modes] shop.fountain_regen)
void World::fountain_regen(const Unit& u, std::int64_t& hp, std::int64_t& res) const {
    hp = res = 0;
    if (!mode_fountain_heals()) return;
    bool own = false;
    switch (fountain_kind()) {
        case FountainKind::League: own = lol_fountain_regen(u, hp, res); break;
        case FountainKind::Dota: own = dota_fountain_regen(u, hp, res); break;
        case FountainKind::Smite: own = smite_fountain_regen(u, hp, res); break;
        default: break;
    }
    const auto [fx_, fy_] = fountain(u.team);
    const bool home = dist2(u.ux(), u.uy(), fx_, fy_) < std::int64_t(kFountainRadius) * kFountainRadius;
    if (!own && home) hp = u.stats.health.total() / 8;
    // [U-742] the homeguard part's restore: homeguard.restore_pct of the missing health and mana a second (not while locked out)
    if (const std::int64_t pct = rule_plain(RuleKey::HomeguardRestorePct); pct > 0 && home && now_ms >= u.hg_lock_until &&
                                                                           now_ms >= rule_plain(RuleKey::HomeguardFromS) * 1'000) {
        hp += std::max<std::int64_t>(0, u.stats.health.total() - u.hp) * pct / 100;
        res += std::max<std::int64_t>(0, u.res_max - u.res) * pct / 100;
    }
}

// ---------------------------------------------------------------- [U-742] the homeguard part (homeguard.*, setup_parts.hpp)
// In its own fountain a champion has the homeguard (from homeguard.from_s, unless locked out); leaving it, the bonus move speed goes from
// its start to its end value over homeguard.ms. The start: homeguard.pct, from homeguard.late_s homeguard.late_pct growing to
// homeguard.max_pct at homeguard.max_s; the end: homeguard.end_pct / homeguard.late_end_pct. A hit dealt or taken ends it (and the
// Deathguard) and locks it out for homeguard.lock_ms. The Deathguard: homeguard.respawn_pct falling to nothing over homeguard.respawn_ms
// after a respawn before the homeguard's late time.
namespace {
std::pair<std::int64_t, std::int64_t> homeguard_speed(std::int64_t at_ms) {  // (hundredths of %: at the start, at the end)
    const std::int64_t s = at_ms / 1'000, late = rule_plain(RuleKey::HomeguardLateS);
    if (late <= 0 || s < late) return {rule_value(RuleKey::HomeguardPct), rule_value(RuleKey::HomeguardEndPct)};
    std::int64_t pct = rule_value(RuleKey::HomeguardLatePct);
    if (const std::int64_t max_s = rule_plain(RuleKey::HomeguardMaxS), mx = rule_value(RuleKey::HomeguardMaxPct); max_s > late && mx > 0)
        pct += (mx - pct) * std::min(s - late, max_s - late) / (max_s - late);
    return {pct, rule_value(RuleKey::HomeguardLateEndPct)};
}
}  // namespace

std::int32_t World::homeguard_pct(const Unit& u) const {
    if (u.hg_left_ms < 0 && u.deathguard_ms < 0) return 0;
    std::int64_t pct = 0;
    if (const std::int64_t ms = rule_plain(RuleKey::HomeguardMs); u.hg_left_ms >= 0 && ms > 0 && now_ms - u.hg_left_ms < ms) {
        const auto [a, b] = homeguard_speed(u.hg_left_ms);
        pct = a + (b - a) * (now_ms - u.hg_left_ms) / ms;
    }
    if (const std::int64_t ms = rule_plain(RuleKey::HomeguardRespawnMs); u.deathguard_ms >= 0 && ms > 0 && now_ms - u.deathguard_ms < ms)
        pct = std::max(pct, rule_value(RuleKey::HomeguardRespawnPct) * (ms - (now_ms - u.deathguard_ms)) / ms);
    return std::int32_t(std::max<std::int64_t>(0, pct));
}

void World::homeguard_step(Unit& u) {
    if (u.kind != UnitKind::Champion || !u.alive || rule_value(RuleKey::HomeguardMs) <= 0) return;
    if (now_ms < u.hg_lock_until || now_ms < rule_plain(RuleKey::HomeguardFromS) * 1'000) return;
    const auto [a, b] = homeguard_speed(now_ms);
    if (a <= 0 && b <= 0) return;  // (none at this time of the match)
    const auto [fx_, fy_] = fountain(u.team);
    if (dist2(u.ux(), u.uy(), fx_, fy_) < std::int64_t(kFountainRadius) * kFountainRadius) u.hg_left_ms = now_ms;
}

void World::homeguard_hit(Unit& a, Unit& b) {
    if (rule_value(RuleKey::HomeguardMs) <= 0 && rule_value(RuleKey::HomeguardRespawnMs) <= 0) return;
    const std::int64_t lock = rule_plain(RuleKey::HomeguardLockMs);
    for (Unit* c : {&a, &b})
        if (c->kind == UnitKind::Champion) c->hg_left_ms = -1, c->deathguard_ms = -1, c->hg_lock_until = std::max(c->hg_lock_until, now_ms + lock);
}

void World::homeguard_respawn(Unit& u) {
    const std::int64_t until = std::max(rule_plain(RuleKey::HomeguardFromS), rule_plain(RuleKey::HomeguardLateS));
    if (u.kind == UnitKind::Champion && rule_value(RuleKey::HomeguardRespawnMs) > 0 && now_ms < until * 1'000) u.deathguard_ms = now_ms;
}

}  // namespace em
