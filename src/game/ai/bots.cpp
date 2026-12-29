// [X-21] Bots for practice mode [U-100] and empty slots. Simple rules, same Cmds as players,
// and they only see what their team sees (fair fog of war).
// [U-573] Better bots. Two speeds of thinking, spread over the ticks (each bot on its own ticks):
//   the quick look (8× a second): step out of telegraphs, fight / trade / retreat, last hits timed to the minion's
//   health and the hits already on their way, no tower dives;
//   the plan (once a second): shopping, the team and the map — defend a structure, join a fight, take an epic monster
//   or push after a won fight, answer the team's pings, go home to spend gold.
#include <algorithm>

#include "game/ai/bot_goal.hpp"
#include "game/fx_script.hpp"
#include "game/match/layout.hpp"
#include "game/mobs/monsters.hpp"  // [sec-roles]
#include "game/mobs/rules.hpp"
#include "game/mobs/turrets.hpp"
#include "game/world.hpp"
#include "game/mechanics/world_innates.hpp"
#include "game/match/maps.hpp"

namespace em {

namespace {
// [U-261] bots build towards finished items like players: buy the whole item when the gold is there, else the
// next missing part (and its parts). Claude idea lists.
constexpr std::string_view kMageBuild[] = {"Mercury Treads", "Staff of the Moon Spirit", "Comet Shard Crown", "Fire Lord's Mantle",
                                           "Lens of the Four Nations", "Spiritual Water Flask"};
constexpr std::string_view kFighterBuild[] = {"Mercury Treads", "Dragon Bone Halberd", "Earth King's Bulwark", "Mountain Warden Plate",
                                              "Tidal Bracers"};
constexpr std::string_view kTreelineMage[] = {"Spellseeker Shoes", "Wisp-Witch Hood", "Moonpetal Spellblade", "Hollow Staff", "Frostfang Scepter", "Wailing Veil"};
constexpr std::string_view kTreelineFighter[] = {"Mercury Treads", "Hollow Reaver", "Cleaving Maul", "Ruinous Blade", "Visage of Spirits", "Hex Plate"};
constexpr std::string_view kTreelineMarksman[] = {"Whirlwind Treads", "Ruinous Blade", "Phantom Reel", "Hollow Reaver", "Voltaic Shiv", "Mercury Sabre"};
constexpr std::string_view kTreelineTank[] = {"Ironclad Treads", "Sunforged Aegis", "Visage of Spirits", "Wallbreaker Idol", "Frostbound Heart", "Hollow Reaver"};
constexpr std::string_view kTreelineSupport[] = {"Lucid Sandals", "Solar Locket", "Censer of Dawn", "Moonpetal Spellblade", "Frostbound Heart", "Wailing Veil"};

std::span<const std::string_view> treeline_build(const ChampionDef& c) {
    switch (c.role) {
        case Role::Mage: return kTreelineMage;
        case Role::Marksman: return kTreelineMarksman;
        case Role::Tank: return kTreelineTank;
        case Role::Support: return kTreelineSupport;
        default: return c.mage ? std::span(kTreelineMage) : std::span(kTreelineFighter);
    }
}

bool shop_recipe_available(const World& w, int item, int depth = 0) {
    // Versions can override recipes. Reject a missing part or a cyclic chain before planning a purchase.
    if (item < 0 || depth == 8) return false;
    const ItemDef& d = kItems[std::size_t(item)];
    if (d.masterwork || !item_available(d, w.cfg.features, w.cfg.ruleset)) return false;
    return std::ranges::all_of(d.from, [&](std::string_view part) {
        return part.empty() || shop_recipe_available(w, item_index(part), depth + 1);
    });
}

// ([U-745] next_buy, the next item on the way to a target: core/items.hpp, shared with the auto-buy and the shop)
// [U-752] a level that counters builds by the champion's data and the enemy team: its damage items by what its skills scale with
// (elemental power or attack), the rest by its class, one defence against what the enemy team deals most (attack or elemental),
// a healing cut against a team that heals
constexpr std::string_view kCarryEp[] = {"Staff of the Moon Spirit", "Comet Shard Crown", "Fire Lord's Mantle", "Lens of the Four Nations"};
constexpr std::string_view kCarryAd[] = {"Dragon Bone Halberd", "Executioner Greatblade", "Skull Mace", "Hunter's Sight"};
constexpr std::string_view kTankItems[] = {"Earth King's Bulwark", "Mountain Warden Plate", "Tidal Bracers", "Spiritual Water Flask"};
constexpr std::string_view kSupportItems[] = {"Nomad Glider", "Moonstone Charm", "Banner of Command"};

bool offensive(SkillKind k) {
    switch (k) {
        case SkillKind::Bolt: case SkillKind::Wave: case SkillKind::Burst: case SkillKind::Field:
        case SkillKind::Cone: case SkillKind::Tornado: case SkillKind::Pillar: case SkillKind::Bloodbend:
        case SkillKind::Boulder: case SkillKind::Dash:
            return true;
        default: return false;
    }
}

// ---- [U-573]
// ([U-752] the beats of thinking and planning are the level's: bot_level.hpp)

// [U-752] a bot's own dice, 0 … 99: the same for the same bot, thing and salt — no shared random state (replays and the server's
// re-made bots play the same)
int bot_roll(std::uint32_t bot, std::uint32_t thing, std::uint32_t salt) { return int(mix_hash(mix_hash(bot, salt), thing) % 100); }
constexpr int kBotPathCells = 6'000;  // explored cells of one bot path search in its think (World::kPathCellsPerTick = all)

// a skill that holds the target in place (or throws it): the start of a combo
bool holds(const SkillDef& d) {
    switch (d.cc) {
        case StatusKind::Stun: case StatusKind::Root: case StatusKind::Frozen: case StatusKind::Airborne: case StatusKind::Sleep:
        case StatusKind::PlantRoot: case StatusKind::IceRoot: case StatusKind::EarthRoot: case StatusKind::MetalRoot:  // [fin-bending] [U-59]
        case StatusKind::Charm: case StatusKind::Taunt: case StatusKind::Fear: case StatusKind::Bloodbound: case StatusKind::Terrify:
            return true;
        default: return d.knock > 0 || d.kind == SkillKind::Pillar || d.kind == SkillKind::Bloodbend;
    }
}
// a way out: dashes, blinks and grapples that pull me ([U-524])
bool escape(const SkillDef& d) { return d.kind == SkillKind::Dash || d.kind == SkillKind::Blink || d.grapple == 1; }

int hp_pct(const Unit& u) { return int(std::int64_t(u.hp) * 100 / std::max(1, u.stats.health.total())); }

// where the unit goes: units per second, from its last step (dashes and blinks count as standing)
std::pair<std::int64_t, std::int64_t> velocity(const World& w, const Unit& t) {
    if (!t.moving || !t.st.can_move()) return {0, 0};
    const std::int64_t vx = std::int64_t(t.x - t.prev_x) * w.cfg.tick_hz / kSub, vy = std::int64_t(t.y - t.prev_y) * w.cfg.tick_hz / kSub;
    const std::int64_t sp = std::max(1, t.stats.move_speed.total() / 100);
    if (vx * vx + vy * vy > sp * sp * 9 / 4) return {0, 0};  // (a dash: it will not go on like that)
    return {vx, vy};
}

bool shoots(const Unit& a) {  // its autoattacks fly (a projectile) — like World::fire_auto
    if (a.kind == UnitKind::Turret || a.kind == UnitKind::Nexus) return true;
    if (a.kind == UnitKind::Minion) return a.mtype != MinionType::Melee && a.mtype != MinionType::Super;
    return a.kind == UnitKind::Champion && a.stats.range == Range::Ranged && champions()[std::size_t(a.champ)].auto_projectile;
}

// what one bot sees around it this think: ONE pass over the units
struct Look {
    Unit* enemy = nullptr;  // closest visible enemy champion (within 1 300)
    std::int64_t ed = 1'300LL * 1'300;
    int enemies_near = 0, allies_near = 0;
    std::array<Unit*, 24> foes{};     // enemy minions within 1 000 (seen)
    int nfoes = 0;
    std::array<Unit*, 40> hitters{};  // my team's units near that are attacking: they decide when a minion dies
    int nhitters = 0;
    int ally_minions = 0;             // allied minions within 1 000
    Unit* turret = nullptr;           // closest enemy turret / nexus within 1 400
    Unit* structure = nullptr;        // vulnerable enemy inhibitor / nexus within 900
    Unit* epic = nullptr;             // an epic monster within 1 400
    struct Shot { std::uint32_t target; std::int64_t at; std::int64_t hund; };
    std::array<Shot, 32> shots{};     // my team's autoattacks on their way to enemy minions
    int nshots = 0;
    // [U-752] the champions near (seen): enemies within 1 300, allies within 1 200 (the power estimate, the target choice)
    std::array<Unit*, 12> champs{}, mates{};
    int nchamps = 0, nmates = 0;
};

Look look_around(World& w, Unit& u, int react_ms) {
    auto& contacts = u.botm.contacts;
    Look L;
    for (Unit& o : w.units) {
        if (!o.alive) continue;
        const std::int64_t d = dist2(o.ux(), o.uy(), u.ux(), u.uy());
        if (d > 1'400LL * 1'400) continue;
        if (o.team == u.team) {
            if (o.id == u.id) continue;
            if (o.kind == UnitKind::Champion) L.allies_near += d < 1'200LL * 1'200;
            if (o.kind == UnitKind::Champion && !o.master && d < 1'200LL * 1'200 && L.nmates < int(L.mates.size())) L.mates[std::size_t(L.nmates++)] = &o;  // [U-752]
            if (o.kind == UnitKind::Minion && !o.still && !o.master) L.ally_minions += d < 1'000LL * 1'000;  // ([final-sim] lane minions)
            if (o.order.kind == OrderKind::Attack && L.nhitters < int(L.hitters.size())) L.hitters[std::size_t(L.nhitters++)] = &o;
            continue;
        }
        switch (o.kind) {
            case UnitKind::Champion:
                if (!w.targetable(o) || !w.visible_to(u.team, o)) break;
                if (d >= 1'300LL * 1'300) break;
                // [U-752] A second target must also be seen for the reaction time. Crossing
                // paths with another champion should not reset a familiar target's timer.
                if (auto it = std::ranges::find(contacts, o.id, &BotMem::Contact::id); it != contacts.end()) {
                    it->last_ms = w.now_ms;
                    if (w.now_ms - it->first_ms < react_ms) break;
                } else {
                    contacts.push_back({o.id, w.now_ms, w.now_ms});
                    break;
                }
                L.enemies_near += d < 1'200LL * 1'200;
                if (w.in_enemy_fountain(u.team, o.ux(), o.uy(), 150)) break;
                if (!o.master && L.nchamps < int(L.champs.size())) L.champs[std::size_t(L.nchamps++)] = &o;  // [U-752]
                if (d < L.ed) L.ed = d, L.enemy = &o;  // ([U-710] none in their fountain: no diving)
                break;
            case UnitKind::Minion:
                if (o.world_object == Innate::SunDisc && w.visible_to(u.team, o) &&
                    (!L.turret || d < dist2(L.turret->ux(), L.turret->uy(), u.ux(), u.uy()))) L.turret = &o;
                if (d < 1'000LL * 1'000 && L.nfoes < int(L.foes.size()) && w.targetable(o) && w.visible_to(u.team, o) && !w.in_enemy_fountain(u.team, o.ux(), o.uy(), 150))
                    L.foes[std::size_t(L.nfoes++)] = &o;
                break;
            case UnitKind::Turret:
            case UnitKind::Nexus:
                if (!L.turret || d < dist2(L.turret->ux(), L.turret->uy(), u.ux(), u.uy())) L.turret = &o;
                if (o.kind == UnitKind::Nexus && d < 900LL * 900 && w.vulnerable(o)) L.structure = &o;
                break;
            case UnitKind::Inhibitor:
                if (d < 900LL * 900 && w.vulnerable(o) && !L.structure) L.structure = &o;
                break;
            case UnitKind::Boss:
                if (w.visible_to(u.team, o)) L.epic = &o;
                break;
            default: break;
        }
    }
    std::erase_if(contacts, [&](const BotMem::Contact& c) { return c.last_ms != w.now_ms; });
    // autoattacks of my team flying at the enemy minions near me
    if (L.nfoes > 0)
        for (const Effect& e : w.fx) {
            if (e.dead || e.team != u.team || (e.kind != FxKind::Auto && e.kind != FxKind::TowerShot) || L.nshots >= int(L.shots.size())) continue;
            for (int i = 0; i < L.nfoes; ++i)
                if (L.foes[std::size_t(i)]->id == e.target) {
                    const Unit& t = *L.foes[std::size_t(i)];
                    const std::int64_t far = isqrt(dist2(e.ux(), e.uy(), t.ux(), t.uy()));
                    std::int64_t hund = std::int64_t(e.damage) * 100;
                    if (e.physical) hund = hund * 10'000 / (10'000 + std::max<std::int64_t>(0, t.stats.defence.total()));
                    if (const std::int32_t pct = turrets::minion_hit_pct(std::size_t(t.mtype)); e.kind == FxKind::TowerShot && pct > 0)  // [U-742]
                        hund = std::int64_t(t.stats.health.total()) * pct / 100;
                    L.shots[std::size_t(L.nshots++)] = {e.target, w.now_ms + far * 1'000 / std::max(1, e.length), hund};
                    break;
                }
        }
    return L;
}

// damage (hundredths) that lands on the minion m before `at`: shots in the air + the swings of my team's units
std::int64_t incoming(const World& w, const Look& L, const Unit& me, const Unit& m, std::int64_t at) {
    std::int64_t sum = 0;
    for (int i = 0; i < L.nshots; ++i)
        if (L.shots[std::size_t(i)].target == m.id && L.shots[std::size_t(i)].at <= at) sum += L.shots[std::size_t(i)].hund;
    for (int i = 0; i < L.nhitters; ++i) {
        const Unit& h = *L.hitters[std::size_t(i)];
        if (h.order.target != m.id || &h == &me) continue;
        const std::int64_t period = std::max(100, w.attack_period_ms(h));
        std::int64_t hit = h.windup_end_ms && h.windup_target == m.id ? h.windup_end_ms : std::max(w.now_ms, h.attack_ready_ms) + w.attack_windup_ms(h);  // ([U-765])
        const std::int64_t fly = shoots(h) ? isqrt(dist2(h.ux(), h.uy(), m.ux(), m.uy())) * 1'000 / (h.kind == UnitKind::Turret || h.kind == UnitKind::Nexus ? 1'400 : 1'800) : 0;
        const std::int64_t per = w.auto_damage_preview(h, m);  // ([U-765] the World's, as the last-hit marker's)
        for (int k = 0; k < 4 && hit + fly <= at; ++k, hit += period) sum += per;
    }
    return sum;
}

// [U-573] the turret is safe to stand under: it is shooting one of my minions and more of them are there to tank it
bool tanked(const World& w, const Unit& turret, int my_minions_near_turret) {
    const Unit* t = w.find(turret.order.target);
    return turret.order.kind == OrderKind::Attack && t && t->kind == UnitKind::Minion && my_minions_near_turret >= 2;
}
// a point (units) is inside the turret's reach (with a margin for my body)
// ([U-573] its range is edge to edge: + its body (×2 with the [U-629] sizes; it was a fixed 75, so the bots stood ~60 inside
// the reach they thought safe) + a little of mine)
bool in_turret_reach(const World& w, const Unit& turret, std::int64_t x, std::int64_t y, std::int64_t margin) {
    const std::int64_t r = turret.attack_range + body_reach(*turret.body, w.size_pct(turret)) + 15 + margin;
    return dist2(x, y, turret.ux(), turret.uy()) < r * r;
}

// [U-752] A rough preview in hundredths of health for comparing trades and finishing blows.
std::int64_t skill_damage_estimate(const SkillDef& skill, const ResolvedAbility& r, const Unit& target) {
    const auto defence = skill.sub == SubElement::Physical ? target.stats.defence.total() : target.stats.elemental_defence.total();
    return std::int64_t(r.damage) * 100 * 10'000 / (10'000 + std::max<std::int64_t>(0, defence));
}

// ---- [U-752] the power estimate. Damage a second (hundredths of health) of a against b: its autoattacks and its learned damage
// skills spread over their cooldowns; my own ready skills count as a burst over a 4 s fight (I know my cooldowns; a player does not
// know the enemy's: theirs count by their cooldowns only)
std::int64_t dps_of(const World& w, const Unit& a, const Unit& b, bool mine) {
    std::int64_t d = w.auto_damage_preview(a, b) * 1'000 / std::max(100, w.attack_period_ms(a));
    for (Slot s : {Slot::Q, Slot::W, Slot::E, Slot::R, Slot::T, Slot::Y}) {
        const SkillDef* k = a.skill[std::size_t(s)];
        if (!k || !offensive(k->kind) || a.ab[std::size_t(s)].rank == 0) continue;
        const ResolvedAbility r = w.resolved(a, s);
        const auto hund = skill_damage_estimate(*k, r, b) * std::max<std::int32_t>(1, k->casts);
        d += mine && w.can_cast_now(a, s) ? hund / 4 : hund * 1'000 / std::max<std::int64_t>(3'000, r.cooldown_ms);
    }
    return d;
}
// how strong my side is against theirs where `at` fights (×100; 100 = even): Lanchester's square law — Σ health × Σ damage a second
// on each side (two of the same count four times one); a turret that reaches the fight shoots for its team; the sky's power, items and
// levels are in the numbers already. Only what my team sees counts.
std::int64_t power_ratio(const World& w, const Unit& me, const Look& L, const Unit& at, const Unit* turret, bool turret_unsafe) {
    std::int64_t mh = me.hp, md = 0, th = 0, td = 0;
    for (int i = 0; i < L.nchamps; ++i) md += dps_of(w, me, *L.champs[std::size_t(i)], true) / std::max(1, L.nchamps);
    for (int i = 0; i < L.nmates; ++i) {
        const Unit& a = *L.mates[std::size_t(i)];
        if (!a.alive || dist2(a.ux(), a.uy(), at.ux(), at.uy()) > 1'300LL * 1'300) continue;
        mh += a.hp, md += dps_of(w, a, at, false);
    }
    for (int i = 0; i < L.nchamps; ++i) {
        const Unit& e = *L.champs[std::size_t(i)];
        if (dist2(e.ux(), e.uy(), at.ux(), at.uy()) > 1'300LL * 1'300) continue;
        th += e.hp, td += dps_of(w, e, me, false);
    }
    if (turret && turret_unsafe && in_turret_reach(w, *turret, at.ux(), at.uy(), 100)) td += w.auto_damage_preview(*turret, me) * 1'000 / std::max(100, w.attack_period_ms(*turret));
    return std::clamp<std::int64_t>(mh / 100 * (md / 100) * 100 / std::max<std::int64_t>(1, th / 100 * (td / 100)), 0, 100'000);
}

// [U-752] what a champion's skills scale with: true = elemental power (else attack), from its data
bool scales_ep(const ChampionDef& c) {
    std::int64_t ep = 0, ad = c.role == Role::Marksman ? 150 : 0;  // (a marksman's autoattacks count as attack)
    for (const SkillDef* k : {&c.q_own, &c.w, &c.e, &c.r, &c.t, &c.y}) ep += k->ep + k->ap, ad += k->ad + k->bonus_ad;
    return ep >= ad;
}
// the build of a level that counters (an ordered list of finished items; the shop logic buys toward each in turn)
std::array<std::string_view, 6> counter_build(const World& w, const Unit& u, const ChampionDef& c) {
    int ep_foes = 0, ad_foes = 0, healers = 0;
    for (const Unit& o : w.units)
        if (o.kind == UnitKind::Champion && !o.master && o.team != u.team && o.champ >= 0) {  // (who plays is known from the loading screen)
            const ChampionDef& e = champions()[std::size_t(o.champ)];
            ++(scales_ep(e) ? ep_foes : ad_foes);
            for (const SkillDef* k : {&e.q_own, &e.w, &e.e, &e.r, &e.t, &e.y}) healers += k->kind == SkillKind::Heal;
        }
    const auto carry = scales_ep(c) ? std::span<const std::string_view>(kCarryEp) : std::span<const std::string_view>(kCarryAd);
    const bool tanky = c.role == Role::Tank || c.role == Role::Fighter || c.role == Role::Support;
    std::string_view counter = ad_foes > ep_foes ? (tanky ? "Mountain Warden Plate" : "Platinum Mail") : (tanky ? "Earth King's Bulwark" : "Glacier Mantle");
    if (healers >= 2)
        for (std::string_view cut : {scales_ep(c) ? "Withering Charm" : "Thorned Chain"})
            if (const int i = item_index(cut); i >= 0 && item_available(kItems[std::size_t(i)], w.cfg.features, w.cfg.ruleset)) counter = cut;
    // A counter already present in the core build must not consume two of six slots.
    if (tanky && counter == kTankItems[0]) counter = kTankItems[3];
    if ((c.role == Role::Tank || c.role == Role::Fighter) && counter == kTankItems[1]) counter = "Platinum Mail";
    switch (c.role) {
        case Role::Tank: return {"Mercury Treads", kTankItems[0], counter, kTankItems[1], kTankItems[2], carry[0]};
        case Role::Support: return {"Mercury Treads", kSupportItems[0], kTankItems[0], counter, kSupportItems[1], kSupportItems[2]};
        case Role::Fighter: return {"Mercury Treads", carry[0], kTankItems[0], counter, carry[1], kTankItems[1]};
        default: return {"Mercury Treads", carry[0], carry[1], counter, carry[2], carry[3]};
    }
}

// [final-sim] Choose specials for the role. Prefer reliable casts over situational ones
// that need a particular source, sky, projectile, wall or steering.
int special_score(const SkillDef& s, Role role) {
    const bool off = offensive(s.kind) && !s.full_moon_only, esc = escape(s), keep = s.kind == SkillKind::Shield || s.kind == SkillKind::Heal;
    if (!off && !esc && !keep) return s.kind == SkillKind::Lantern ? 8 : 0;
    // weights per class (Mage, Marksman, Fighter, Tank, Assassin, Support): damage, crowd control, a way out, a shield / heal
    static constexpr int kW[6][4] = {{3, 2, 1, 1}, {2, 1, 3, 1}, {2, 3, 2, 1}, {1, 3, 1, 3}, {3, 1, 3, 0}, {1, 3, 1, 3}};
    const int* w = kW[std::min<std::size_t>(std::size_t(role), 5)];
    const bool hard = holds(s) || s.cc == StatusKind::Mute || s.cc == StatusKind::Silence;
    const bool soft = !hard && (s.cc != StatusKind::Count || s.knock > 0);
    int sc = 20;
    if (off) sc += w[0] * std::min(300, (s.dmg + s.dmg_rank * 2 + s.ep + s.ad) * std::max<int>(1, s.casts)) / 10 + w[1] * (hard ? 15 : soft ? 6 : 0);  // (recasts hit again)
    if (esc) sc += w[2] * 15;
    if (keep) sc += w[3] * 15;
    sc += std::clamp((30'000 - s.cd_ms) / 2'000, -10, 10);  // (cast more often)
    if (s.needs || s.snow_bend) sc -= 25;
    if (s.control) sc -= 10;
    if (s.pin_range > 0) sc -= 10;
    return sc;
}
}  // namespace

// [final-sim] two element specials that fit the class: the best pair; marksmen and assassins want a way out in it, tanks and supports a
// shield or a heal.
// Deterministic (champion data only): replays and the server's re-made bots get the same.
std::pair<int, int> World::bot_special_picks(const ChampionDef& c) const {
    const auto sp = specials();
    std::vector<std::pair<int, int>> ok;  // (index, score)
    for (int i = 0; i < int(sp.size()); ++i)
        if (!is_summoner_special(i) && special_allowed(i, c)) ok.push_back({i, special_score(sp[std::size_t(i)], c.role)});
    // what the class wants beside its fighting skill: marksmen and assassins a way out, tanks and supports a shield or a heal
    const bool want_out = c.role == Role::Marksman || c.role == Role::Assassin, want_keep = c.role == Role::Tank || c.role == Role::Support;
    const auto keeps = [](const SkillDef& d) { return d.kind == SkillKind::Shield || d.kind == SkillKind::Heal; };
    std::pair<int, int> best{-1, -1};
    int top = -1'000'000;
    for (const auto& [a, sa] : ok)
        for (const auto& [b, sb] : ok) {
            if (a == b || !special_after_ok(a, -1, c) || !special_after_ok(b, a, c)) continue;
            const SkillDef &x = sp[std::size_t(a)], &y = sp[std::size_t(b)];
            const bool wanted = (want_out && (escape(x) || escape(y))) || (want_keep && (keeps(x) || keeps(y)));
            const int s = sa + sb + (wanted ? 50 : 0) - (x.kind == y.kind ? 5 : 0);  // (two kinds of help beat two of the same)
            if (s > top || (s == top && std::pair{a, b} < best)) top = s, best = {a, b};
        }
    return best;
}

// [U-752] Skip empty keys and learn an available ultimate on any key. Simple bots
// favour the lowest rank in key order. Expert bots weigh damage and control.
void World::bot_level_up(Unit& u) {
    const bool by_gain = bot_level(u.botm.level).can & kBotSkillData;
    while (u.skill_points > 0) {
        Slot pick = Slot::Count;
        std::int64_t best = -1;
        for (Slot s : {Slot::Q, Slot::W, Slot::E, Slot::R, Slot::T, Slot::Y}) {
            const SkillDef* d = u.skill[std::size_t(s)];
            const int rank = u.ab[std::size_t(s)].rank;
            if (!d || !skill_rankable(*d) || rank >= skill_max_rank(*d, u.level)) continue;
            if (!by_gain) {
                const int score = d->ultimate ? 256 : 255 - rank;
                if (score > best) best = score, pick = s;
                continue;
            }
            const std::int64_t gain = std::int64_t(d->dmg_rank + (d->cc != StatusKind::Count ? d->cc_ms_rank / 20 + 10 : 0) + 5) * 100'000 /
                                      std::max<std::int64_t>(1'000, d->cd_ms + std::int64_t(d->cd_rank) * rank);
            const std::int64_t score = d->ultimate ? 1'000'000'000 : rank == 0 ? 100'000'000 - std::int64_t(s) : gain * 8 / (8 + rank);
            if (score > best) best = score, pick = s;
        }
        const std::int32_t before = u.skill_points;
        if (pick != Slot::Count) level_up(u, pick);
        if (u.skill_points == before) break;  // (nothing more can be learned now)
    }
}

void World::step_bot(Unit& u) {
    if (u.controlled_until > now_ms) return;
    if (now_ms < u.botm.next_think_ms) return;
    // [U-752] how well it plays: its level's numbers (one table, bot_level.hpp)
    const BotLevelDef& lv = bot_level(u.botm.level);
    const auto can = [&](std::uint32_t what) { return (lv.can & what) != 0; };
    // [U-573] a steady beat per bot, each on its own ticks (not all bots in the same tick)
    if (u.botm.next_think_ms == 0) {
        u.botm.next_think_ms = now_ms + std::int64_t(u.id * 37 % std::uint32_t(lv.think_ms));
        u.botm.next_plan_ms = now_ms + std::int64_t(u.id * 173 % std::uint32_t(lv.plan_ms));
        return;
    }
    u.botm.next_think_ms = now_ms + lv.think_ms;
    const ChampionDef& def = champions()[std::size_t(u.champ)];
    auto send = [&](Cmd c) { command(u.id, c); };
    // a Move / AttackMove is a path search: [U-573] not again to the same place, not too often, and at most one
    // search by the bots per tick (the others wait a tick); never the rebuild of the collision maps (World::step does it
    // every 8 ticks). Urgent (dodges, a turret shooting me): not "not too often" and not "one per tick" (short steps).
    auto walk = [&](CmdKind kind, std::int64_t x, std::int64_t y, std::int64_t every_ms, bool urgent = false) {
        x = std::clamp<std::int64_t>(x, 0, kMapUnits - 1), y = std::clamp<std::int64_t>(y, 0, kMapUnits - 1);
        for (int i = 0; i < modes.teams; ++i)  // [U-710] never into an enemy fountain's reach: to its edge instead
            if (const Team t = team_of_index(i); t != u.team && fountain_danger_[team_slot(t)] > 0) {
                const auto [ex, ey] = fountain(t);
                const std::int64_t r = fountain_danger_[team_slot(t)] + 200, d = isqrt(dist2(x, y, ex, ey));
                if (d >= r) continue;
                const Dir o = d > 0 ? dir_of(x - ex, y - ey) : dir_of(kMapUnits / 2 - ex, kMapUnits / 2 - ey);
                x = std::clamp<std::int64_t>(ex + std::int64_t(o.x) * r / kOne, 0, kMapUnits - 1), y = std::clamp<std::int64_t>(ey + std::int64_t(o.y) * r / kOne, 0, kMapUnits - 1);
            }
        // [U-752] a level that orbwalks never cancels its own swing by walking (only a dodge or a turret may): after the windup
        if (can(kBotOrbWalk) && !urgent && u.windup_end_ms > now_ms) {
            u.botm.next_think_ms = u.windup_end_ms;
            return;
        }
        const OrderKind ok = kind == CmdKind::Move ? OrderKind::Move : OrderKind::AttackMove;
        const std::int64_t near = std::max<std::int64_t>(90, isqrt(dist2(u.ux(), u.uy(), x, y)) / 4);  // (far away: roughly there is fine)
        if (u.order.kind == ok && dist2(u.order.x, u.order.y, x, y) < near * near && (u.path_i < u.path.size() || u.path_pending)) return;
        if (now_ms < u.botm.next_path_ms && u.order.kind == ok && !urgent) return;
        if (clearance_dirty || (path_budget_ < kPathCellsPerTick && !urgent)) {
            u.botm.next_think_ms = now_ms + 1;  // (the next tick)
            return;
        }
        u.botm.next_path_ms = now_ms + every_ms;
        // a long way is searched in parts: the first part now (a small share of the tick's search budget), the rest
        // when the unit walks on (World::follow_path asks again)
        const int budget = path_budget_, share = std::min(budget, kBotPathCells);
        path_budget_ = share;
        send({.kind = kind, .slot = std::uint8_t(kind == CmdKind::AttackMove ? 1 : 0), .x = std::int32_t(x), .y = std::int32_t(y)});
        path_budget_ = budget - (share - path_budget_);
    };
    auto move_to = [&](std::int64_t x, std::int64_t y, std::int64_t every_ms) { walk(CmdKind::Move, x, y, every_ms); };
    auto attack = [&](const Unit& t) {
        if (u.order.kind != OrderKind::Attack || u.order.target != t.id) send({.kind = CmdKind::Attack, .target = t.id});
    };
    if (!u.botm.autos_off && u.auto_attack) {  // [U-573] the bot chooses every autoattack itself
        u.botm.autos_off = true;
        send({.kind = CmdKind::SetAutoAttack, .slot = 0});
    }
    const int hp = hp_pct(u);
    const auto [fx_, fy_] = fountain(u.team);
    // [U-710] within an enemy fountain's reach, or hunted by an enemy fountain spirit: home at once
    if (u.alive && (in_enemy_fountain(u.team, u.ux(), u.uy()) || std::ranges::any_of(spirits, [&](const FountainSpirit& s) { return s.team != u.team && s.target == u.id; }))) {
        walk(CmdKind::Move, fx_, fy_, 300, true);
        return;
    }
    // [tune-3v3] the bots' "late game" from this time on: the team pushes together, no lane support, the siege tanks turrets
    const std::int64_t group_ms = mode_on(MB::Match) ? mode_rules()[MK::GroupMs] : 20 * 60'000;
    // [U-752] Delay optional actions until the swing lands. Keep the emergency checks below active.
    const bool swinging = can(kBotOrbWalk) && u.windup_end_ms > now_ms && u.windup_target;
    if (!swinging && can(kBotSummoners) && bot_summoners(u)) return;  // [fin-sections] [U-575] the summoner spells the logic below does not use (world.cpp)
    if (!swinging && can(kBotVision) && bot_vision(u)) return;        // [sec-vision] [U-688] wards, trinkets, sweepers, enemy wards, ally casts (lol_vision.cpp)
    if (!swinging && dota_bot(u)) return;       // [U-695] buyback, courier, glyph, runes, map objects, stacking (dota_world.cpp; [U-732] talents: give_xp)

    // ---- the plan, once a second: shopping, the team, the map
    if (now_ms >= u.botm.next_plan_ms) {
        u.botm.next_plan_ms = now_ms + lv.plan_ms;
        int count[5] = {}, enemies_alive = 0, allies_alive = 0;
        std::int64_t gx = 0, gy = 0;  // [U-573] where my team is (the middle of the living)
        for (const Unit& o : units) {
            if (o.kind != UnitKind::Champion || o.master || o.champ < 0) continue;
            if (o.team != u.team) ++count[std::size_t(champions()[std::size_t(o.champ)].element)], enemies_alive += o.alive;
            else if (o.alive) ++allies_alive, gx += o.ux(), gy += o.uy();
        }
        if ((in_shop(u) || !u.alive) && u.position == std::uint8_t(lol::Position::Jungle) && positions_on() && !jungler(u) && can(kBotJungle))  // [sec-roles] [U-687]
            for (std::size_t i = 0; i < kItems.size(); ++i)  // the Spirit Hunter's jungle item first (a hatchling by its id, or its era's starter)
                if (const ItemDef& d = kItems[i]; (d.pet == 1 + u.id % 3 || (d.jungle && !d.pet && !d.enchant && !has_parts(d))) && item_available(d, cfg.features, cfg.ruleset)) {
                    send({.kind = CmdKind::Buy, .item = std::int16_t(i)});
                    break;
                }
        // ([U-695] Dota-like: with the courier on, a bot with gold to spend buys from the field: into the stash, the courier brings it
        // (dota_bot); one courier load at a time)
        const bool by_courier = feature(kFeatCourier) && u.alive && u.gold >= 1'500 && std::ranges::all_of(u.stash, [](std::int16_t i) { return i < 0; });
        const bool at_shop = in_shop(u);
        const bool can_shop = at_shop || !u.alive || mode_buy_anywhere() || by_courier;
        const bool restricted_shop = mode_on(MB::Economy) && !mode_rules().shop_allow.empty();
        const bool wants_to_shop = u.gold >= 1'400 || (u.gold >= 900 && hp < 55);
        const auto standard_build = def.mage ? std::span<const std::string_view>(kMageBuild)
                                            : std::span<const std::string_view>(kFighterBuild);
        bool shopping_recall = false;
        if (restricted_shop && (can_shop || wants_to_shop)) {
            const auto own_build = can(kBotCounter) ? counter_build(*this, u, def) : std::array<std::string_view, 6>{};
            // Hollow's exclusive item identifies its catalog in both the game and headless simulation.
            const int reaver = item_index("Hollow Reaver");
            const auto build = reaver >= 0 && mode_item_allowed(kItems[std::size_t(reaver)]) ? treeline_build(def)
                               : can(kBotCounter) ? std::span<const std::string_view>(own_build) : standard_build;
            const auto choose = [&](std::uint8_t places) {
                if (places & kShopAtClosed) return -1;
                const auto can_carry = [&](int item) {
                    if (item < 0) return false;
                    const ItemDef& d = kItems[std::size_t(item)];
                    const int place = buy_place(d, places);
                    if (place < 0 || u.level < d.level_req || lol_buy_refuses(u, d)) return false;
                    const BuyPlan plan = plan_buy(u.items, item);
                    return (place == 1 || buy_slot(u.items, d, plan.used) >= 0) && carry_limit(u, item, plan.used).empty();
                };
                const auto owned = [&](int item) {
                    const ItemDef& d = kItems[std::size_t(item)];
                    return std::ranges::any_of(u.items, [&](std::int16_t i) {
                        if (i < 0) return false;
                        const std::string_view name = kItems[std::size_t(i)].name;
                        return i == item || name == d.quest_up || name == d.upgrade;
                    });
                };
                for (std::string_view target : build) {
                    const int item = item_index(target);
                    if (item < 0 || owned(item) || !shop_recipe_available(*this, item) || !can_carry(item)) continue;
                    const int next = next_buy(u.items, u.gold, item);
                    return can_carry(next) ? next : -1;
                }
                // Fill gaps in other curated shops with permanent equipment suited to the role.
                int fallback = -1, best = -1;
                for (int item = 0; item < int(kItems.size()); ++item) {
                    const ItemDef& d = kItems[std::size_t(item)];
                    if (d.cost <= 0 || d.group == ItemGroup::Special || d.consumed || d.charges ||
                        d.jungle || d.role || owned(item) || !shop_recipe_available(*this, item) || !can_carry(item)) continue;
                    const int next = next_buy(u.items, u.gold, item);
                    if (!can_carry(next)) continue;
                    const bool tanky = def.role == Role::Tank || def.role == Role::Support;
                    const bool mage_item = league_combat()
                        ? std::ranges::any_of(d.more, [](const ItemDef::More& grant) { return grant.key == StatKey::AbilityPower && grant.value > 0; })
                        : d.elemental_power > 0;
                    const bool fits = tanky ? d.health > 0 || d.defence > 0 || d.elemental_defence > 0
                                            : def.mage ? mage_item : d.attack > 0 || d.attack_speed > 0;
                    const int score = d.cost + (fits ? d.cost / 2 : 0);
                    if (score > best) fallback = next, best = score;
                }
                return fallback;
            };
            const std::uint8_t places = shop_places(u);
            if (can_shop) {
                for (int round = 0; round < 3; ++round) {
                    const int want = choose(places);
                    if (want < 0) break;
                    const auto before = u.items;
                    const int gold = u.gold;
                    send({.kind = CmdKind::Buy, .item = std::int16_t(want)});
                    if (u.gold == gold && u.items == before) break;
                }
            }
            if (!at_shop && wants_to_shop && !(places & kShopAtClosed) && !mode_buy_anywhere())
                shopping_recall = choose(kShopAtMain) >= 0;
        } else if (can_shop) {  // ([U-617] the shop range; [sec-modes] a mode's shop phase)
            // [U-136] one element-defensive item against the strongest enemy element
            const int top = int(std::max_element(count, count + 4) - count);
            static constexpr std::int16_t kVs[] = {14, 16, 13, 15};  // vs water, earth, fire, air
            const std::array<std::string_view, 6> own_build = can(kBotCounter) ? counter_build(*this, u, def) : std::array<std::string_view, 6>{};  // [U-752]
            const auto build = can(kBotCounter) ? std::span<const std::string_view>(own_build) : standard_build;
            // [final-sim] what the build lists do not know: the scepter where it is sold (Dota-like: the ultimate changes), after two
            // finished items; one deployable to place in fights (Smite-like) while a bag place is free
            int scepter = -1, deploy = -1;
            for (int i = 0; i < int(kItems.size()); ++i) {
                const ItemDef& it = kItems[std::size_t(i)];
                if (!item_available(it, cfg.features, cfg.ruleset)) continue;
                if (it.scepter && allows(Mech::Scepter) && (scepter < 0 || (kItems[std::size_t(scepter)].from[0].empty() && !it.from[0].empty())))
                    scepter = i;  // (one built from parts first: bots shop with ~1 400 gold, a 4 000 one in a piece never comes)
                // (a slow for those who fight, a heal for those who hold the line)
                if (it.active == ItemActive::Deploy && deploy < 0 && it.pv2 == (def.role == Role::Tank || def.role == Role::Support ? 1 : 2)) deploy = i;
            }
            const auto carries = [&](auto pred) { return std::ranges::any_of(u.items, [&](std::int16_t i) { return i >= 0 && pred(kItems[std::size_t(i)]); }); };
            for (int round = 0; round < 3; ++round) {  // (a few buys at once: a bot visits the shop only briefly)
                std::int16_t want = -1;
                int done = 0;
                if (deploy >= 0 && !carries([](const ItemDef& d) { return d.active == ItemActive::Deploy; }) &&
                    std::ranges::count(u.items, std::int16_t(-1)) >= 2 && u.gold >= kItems[std::size_t(deploy)].cost + 300)
                    want = std::int16_t(deploy);
                for (std::string_view t : build) {
                    if (want >= 0) break;
                    const int ti = item_index(t);
                    if (ti < 0 || !item_available(kItems[std::size_t(ti)], cfg.features, cfg.ruleset)) continue;
                    // ([tune-3v3] or what it grew into: a Heart Bender's finished trial turns the boots into their quest_up — the bot wanted
                    // the old boots again and never bought anything more: a second pair is refused)
                    const std::string_view up = kItems[std::size_t(ti)].quest_up;
                    if (std::ranges::any_of(u.items, [&](std::int16_t i) { return i == ti || (i >= 0 && !up.empty() && kItems[std::size_t(i)].name == up); })) {
                        ++done;
                        if (done == 2 && count[top] >= 2 && !can(kBotCounter) && item_available(kItems[std::size_t(kVs[top])], cfg.features, cfg.ruleset) && std::ranges::find(u.items, kVs[top]) == u.items.end() && u.gold >= kItems[std::size_t(kVs[top])].cost) {
                            want = kVs[top];
                            break;
                        }
                        if (done == 2 && scepter >= 0 && !carries([](const ItemDef& d) { return d.scepter; }))  // [final-sim]
                            if (const int b = next_buy(u.items, u.gold, scepter); b >= 0) {
                                want = std::int16_t(b);
                                break;
                            }
                        continue;
                    }
                    want = std::int16_t(next_buy(u.items, u.gold, ti));
                    break;
                }
                if (want < 0 || !item_available(kItems[std::size_t(want)], cfg.features, cfg.ruleset)) break;
                const std::int32_t before = u.gold;
                send({.kind = CmdKind::Buy, .item = want});
                if (u.gold == before) break;
            }
            u.botm.recall_to_shop = false;
        }
        // the goal on the map
        u.botm.goal = kGoalLane, u.botm.goal_unit = 0;
        // ([tune-3v3] the team is on the Web Mother: it stays there, lol_objectives.cpp)
        // ([U-752] only a level that plays with its team)
        if (can(kBotTeam) && !obj_bot_commit(u) && u.alive && hp >= 45) {
            std::int64_t best = 4'000LL * 4'000;
            // 1. defend: my structure is being hit and enemies are at it
            for (const Unit& s : units) {
                if (!s.alive || s.team != u.team || !(s.is_structure() || s.kind == UnitKind::Inhibitor) || now_ms - s.last_hurt_ms > 3'000) continue;
                const std::int64_t d = dist2(s.ux(), s.uy(), u.ux(), u.uy());
                if (d >= best) continue;
                // [U-752] A wave can take an unattended structure by itself. Send only the nearest defender.
                if (can(kBotCover) && std::ranges::none_of(units, [&](const Unit& a) {
                        if (!a.alive || a.team != u.team || a.kind != UnitKind::Champion || a.master || a.id == u.id) return false;
                        const auto ad = dist2(a.ux(), a.uy(), s.ux(), s.uy());
                        return ad < d || (ad == d && a.id < u.id);
                    }) && std::ranges::any_of(units, [&](const Unit& m) {
                        return m.alive && m.team != u.team && m.kind == UnitKind::Minion && m.order.kind == OrderKind::Attack &&
                               m.order.target == s.id && visible_to(u.team, m);
                    })) {
                    best = d, u.botm.goal = kGoalDefend, u.botm.goal_unit = s.id, u.botm.goal_x = s.ux(), u.botm.goal_y = s.uy();
                    continue;
                }
                for (const Unit& e : units)  // (minions alone hit turrets all game: only when an enemy champion is there)
                    if (e.alive && e.kind == UnitKind::Champion && e.team != u.team && visible_to(u.team, e) &&
                        dist2(e.ux(), e.uy(), s.ux(), s.uy()) < 1'000LL * 1'000) {
                        best = d, u.botm.goal = kGoalDefend, u.botm.goal_unit = s.id, u.botm.goal_x = s.ux(), u.botm.goal_y = s.uy();
                        break;
                    }
            }
            // 2. answer the team: "assist me" / "on my way" pings, an ally fighting an enemy champion near
            if (u.botm.goal == kGoalLane) {
                best = 3'500LL * 3'500;
                for (const PingEvent& p : pings)
                    if (p.team == u.team && p.from != u.id && (p.kind == PingKind::AssistMe || p.kind == PingKind::OnMyWay) &&
                        dist2(p.x, p.y, u.ux(), u.uy()) < best)
                        best = dist2(p.x, p.y, u.ux(), u.uy()), u.botm.goal = kGoalJoin, u.botm.goal_x = p.x, u.botm.goal_y = p.y;
            }
            if (u.botm.goal == kGoalLane) {
                // [U-752] Roam farther only with an advanced wave and a neighbouring fight worth joining.
                const bool roam = can(kBotRoam) && hp >= 65 && !u.botm.recall_to_shop &&
                                  std::ranges::any_of(units, [&](const Unit& m) {
                                      return m.alive && m.kind == UnitKind::Minion && !m.master && !m.still &&
                                             m.team == u.team && m.lane == u.botm.lane &&
                                             dist2(m.ux(), m.uy(), fx_, fy_) > dist2(u.ux(), u.uy(), fx_, fy_) + 500LL * 500;
                                  });
                best = roam ? 3'800LL * 3'800 : 2'500LL * 2'500;
                for (const Unit& a : units) {
                    if (!a.alive || a.team != u.team || a.kind != UnitKind::Champion || a.id == u.id || now_ms - a.last_hurt_ms > 2'000) continue;
                    const std::int64_t d = dist2(a.ux(), a.uy(), u.ux(), u.uy());
                    if (d >= best || (d > 2'500LL * 2'500 && a.botm.lane == u.botm.lane)) continue;
                    for (const Unit& e : units)
                        if (e.alive && e.kind == UnitKind::Champion && e.team != u.team && visible_to(u.team, e) &&
                            dist2(e.ux(), e.uy(), a.ux(), a.uy()) < 900LL * 900 &&
                            (d <= 2'500LL * 2'500 || hp_pct(e) < 45 || hp_pct(a) < 45)) {
                            best = d, u.botm.goal = kGoalJoin, u.botm.goal_unit = a.id, u.botm.goal_x = a.ux(), u.botm.goal_y = a.uy();
                            break;
                        }
                }
            }
            // 3. [U-573] the team plays together: after a won fight / an enemy death (more of us alive), or from 20 min on
            // (not fewer of us): an epic monster near, else all push the same structure (the one nearest to my team)
            const bool finish = can(kBotObjectives) && std::ranges::any_of(units, [&](const Unit& o) {
                return o.alive && o.kind == UnitKind::Nexus && o.team != u.team && vulnerable(o);
            });
            if (u.botm.goal == kGoalLane && !finish) (void)obj_bot(u);  // [U-689] [sec-epic] the League-like objectives' timers first (lol_objectives.cpp)
            // ([tune-3v3] a mode's time (match.group_ms: the old 3v3 mode from 12:00), and at once with the Web Mother's Crest)
            // [U-752] A single pick on the other side of a full map is no reason to abandon every lane.
            const bool edge = allies_alive >= enemies_alive + (allies_alive >= 4 ? 2 : 1),
                       late = now_ms >= group_ms && (allies_alive >= enemies_alive || now_ms >= group_ms * 3 / 2),
                       crest = team_index(u.team) >= 0 && modes.crest_until[std::size_t(team_index(u.team))] > now_ms;
            if (allies_alive > 0 && u.botm.goal == kGoalLane && ((allies_alive >= 3 && (edge || late || crest)) || finish)) {
                best = 6'000LL * 6'000;
                for (const Unit& m : units) {
                    // ([tune-3v3] the Web Mother only when obj_bot says so)
                    if (finish || !m.alive || m.kind != UnitKind::Boss || !visible_to(u.team, m) || m.obj == 1 + int(ObjKind::Vilemaw) || dist2(m.ux(), m.uy(), u.ux(), u.uy()) >= best) continue;
                    // [U-573] only with 2+ allies on the way there too (a bot alone waited at the monster for its team for minutes)
                    int with = 0;
                    for (const Unit& a : units)
                        with += a.alive && a.kind == UnitKind::Champion && a.team == u.team && a.id != u.id && dist2(a.ux(), a.uy(), m.ux(), m.uy()) < 3'000LL * 3'000;
                    if (with >= 2)
                        best = dist2(m.ux(), m.uy(), u.ux(), u.uy()), u.botm.goal = kGoalEpic, u.botm.goal_unit = m.id, u.botm.goal_x = m.ux(), u.botm.goal_y = m.uy();
                }
                if (u.botm.goal == kGoalLane) {
                    best = INT64_MAX;
                    gx /= allies_alive, gy /= allies_alive;
                    // ([tune-3v3] match.lane_push: before the group time a won fight pushes each one's own lane — all three in one lane left
                    // the other lane's waves to die alone)
                    const bool own_lane = !finish && mode_on(MB::Match) && mode_rules()[MK::LanePush] && !late && !crest;
                    // (… and the Spirit Hunter stays on its camps: it joined a lane's push for 30 % of its first ten minutes)
                    const bool hunter = own_lane && u.position == std::uint8_t(lol::Position::Jungle) && positions_on();
                    for (const Unit& s : units) {
                        if (hunter) break;
                        if (!s.alive || s.team == u.team || !(s.is_structure() || s.kind == UnitKind::Inhibitor) || !vulnerable(s)) continue;
                        if (own_lane && s.lane != u.botm.lane) continue;
                        if (finish && s.kind != UnitKind::Nexus) continue;
                        // near my team, and where my minions are coming (they tank the turret)
                        std::int64_t score = isqrt(dist2(s.ux(), s.uy(), gx, gy));
                        for (const Unit& m : units)
                            if (m.alive && m.kind == UnitKind::Minion && !m.still && !m.master && m.team == u.team && dist2(m.ux(), m.uy(), s.ux(), s.uy()) < 1'500LL * 1'500)
                                score -= 600;  // ([final-sim] lane minions)
                        if (score < best)
                            best = score, u.botm.goal = kGoalPush, u.botm.goal_unit = s.id, u.botm.goal_x = s.ux(), u.botm.goal_y = s.uy();
                    }
                }
            }
        }
        // [sec-roles] [U-687] League: the Spirit Hunter clears camps when the plan has nothing else (great monsters and its own side first)
        if (u.alive && hp >= 35 && u.botm.goal == kGoalLane && u.position == std::uint8_t(lol::Position::Jungle) && positions_on() && can(kBotJungle)) {
            const auto [ex, ey] = fountain(u.team == Team::FireNation ? Team::EarthNation : Team::FireNation);
            std::int64_t best = INT64_MAX;
            for (const Unit& m : units) {
                if (!m.alive || m.kind != UnitKind::Monster || m.mob < 0 || !targetable(m) || !visible_to(u.team, m)) continue;
                if (grove_protects(&u, m)) {
                    if (m.grove_owner && (m.grove_owner != u.id || m.grove_ready_ms > now_ms)) continue;
                    if (!m.grove_owner && !world_innates::can_plant(u.level, u.hp, u.res)) continue;
                }
                const MonsterDef& md = kMonsters[std::size_t(m.mob)];
                std::int64_t score = isqrt(dist2(m.ux(), m.uy(), u.ux(), u.uy())) + (md.size == MonsterSize::Great ? 0 : 1'500);
                if (dist2(m.ux(), m.uy(), fx_, fy_) > dist2(m.ux(), m.uy(), ex, ey)) score += 3'000;  // (the enemy jungle later)
                if (score < best) best = score, u.botm.goal = kGoalJungle, u.botm.goal_unit = m.id, u.botm.goal_x = m.ux(), u.botm.goal_y = m.uy();
            }
            // [U-752] Scout the map's fixed camp sites on a circuit. Do not query hidden spawns or respawn times.
            if (u.botm.goal == kGoalLane && !smite_jungle() && now_ms < group_ms) {
                const auto& map = cur_map();
                const auto n = map.buff_camps.size() + map.aggro_camps.size() + map.camps.size();
                if (n) {
                    const auto i = std::size_t(now_ms / 20'000) % n;
                    const auto buffs = map.buff_camps.size(), aggressive = buffs + map.aggro_camps.size();
                    const auto pt = i < buffs ? map.buff_camps[i] : i < aggressive ? map.aggro_camps[i - buffs] : map.camps[i - aggressive];
                    const auto [cx, cy] = u.team == Team::FireNation ? pt : opposite_camp(pt);
                    if (!vis(u.team).cell(cx, cy)) {
                        u.botm.goal = kGoalJungle;
                        u.botm.goal_x = cx * kCellUnits + kCellUnits / 2;
                        u.botm.goal_y = cy * kCellUnits + kCellUnits / 2;
                    }
                }
            }
        }
        bot_mode_plan(u);  // [U-691] [sec-modes] offers, ready, brawlers, pups, a mode goal (lol modes: bot_modes.cpp)
        if (!u.alive || u.botm.goal != kGoalEpic || !u.botm.goal_unit) u.botm.web_wait_until = 0;
        // spend the gold: home when there is much of it (or some and I am hurt)
        if (recall_refusal()) u.botm.recall_to_shop = false;
        else if (restricted_shop) u.botm.recall_to_shop = shopping_recall;
        else if (!at_shop && wants_to_shop) u.botm.recall_to_shop = true;
    }

    if (!u.alive || u.channel_end_ms) {
        u.botm.contacts.clear();
        return;
    }
    if (u.skill_points > 0) bot_level_up(u);

    const bool at_fountain = dist2(u.ux(), u.uy(), fx_, fy_) < 600LL * 600;
    if (at_fountain && hp < 95 && mode_fountain_heals()) {  // heal up ([sec-modes] a fountain that heals)
        if (u.order.kind != OrderKind::None) send({.kind = CmdKind::Stop});
        u.botm.mode = 0;
        return;
    }

    if (bot_mode_urgent(u)) return;  // [U-691] [sec-modes] out of the Circle of Flame, away from the Star Well, a lotus
    // [tune-3v3] a move that does not move for 1.5 s: the body is in a narrow pocket (trees, a ridge) and every way the planner finds for
    // it is cut short (the Crescent Hollow's groves held a laner for 12 % of its first ten minutes) — first to the most open ground
    // within 10 cells it can walk to
    // (match.unstick: a mode's switch — the 5 v 5 bots get stuck too, but their game stays as it is until it is checked there)
    if (mode_on(MB::Match) && mode_rules()[MK::Unstick] && !u.moving && u.stuck_ms > 1'500 && (u.order.kind == OrderKind::Move || u.order.kind == OrderKind::AttackMove) &&
        !u.flying()) {
        constexpr int kR = 10, kW = 2 * kR + 1;
        const int cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits;
        std::array<std::uint8_t, kW * kW> seen{};
        std::array<std::pair<int, int>, kW * kW> queue{};
        int head = 0, tail = 0, bx = cx, by = cy, best = -1;
        queue[std::size_t(tail++)] = {cx, cy}, seen[std::size_t(kR * kW + kR)] = 1;
        while (head < tail) {
            const auto [x, y] = queue[std::size_t(head++)];
            const int c = clearance[std::size_t(y) * kGridSize + std::size_t(x)];
            if (c > best) best = c, bx = x, by = y;  // (the first found of the most open: the nearest)
            static constexpr int kStep[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (const auto& d : kStep) {
                const int nx = x + d[0], ny = y + d[1];
                if (std::abs(nx - cx) > kR || std::abs(ny - cy) > kR || !Grid::in_bounds(nx, ny) || seen[std::size_t((ny - cy + kR) * kW + nx - cx + kR)] ||
                    clearance[std::size_t(ny) * kGridSize + std::size_t(nx)] == 0)
                    continue;
                seen[std::size_t((ny - cy + kR) * kW + nx - cx + kR)] = 1;
                queue[std::size_t(tail++)] = {nx, ny};
            }
        }
        if (bx != cx || by != cy) {
            walk(CmdKind::Move, bx * kCellUnits + kCellUnits / 2, by * kCellUnits + kCellUnits / 2, 300, true);
            return;
        }
    }
    Look L = look_around(*this, u, lv.react_ms);
    if (!u.casting && !swinging && !u.channel_end_ms && u.ab[0].cd_end_ms <= now_ms && !u.st.has(StatusKind::Break)) {
        if (u.innate() == Innate::SunDisc && can(kBotWorld)) {
            for (const Unit& r : units)
                if (sun_disc_site(u, r) && dist2(r.ux(), r.uy(), u.ux(), u.uy()) <= std::int64_t(u.skill[0]->range) * u.skill[0]->range) {
                    send({.kind = CmdKind::Cast, .slot = std::uint8_t(Slot::P), .x = r.ux(), .y = r.uy()});
                    break;
                }
        } else if (u.innate() == Innate::Effigy && can(kBotVision) && !in_base(u) && u.order.kind == OrderKind::Move) {
            const int x = u.order.x, y = u.order.y;
            if (dist2(x, y, u.ux(), u.uy()) > 600LL * 600)
                send({.kind = CmdKind::UseItem, .slot = kSpecialSlot, .x = x, .y = y});
        }
    }
    Unit* enemy = L.enemy;
    // [U-752] Swim out even when no enemy is present. Ride above melee attacks on shallow water,
    // or draw heat from nearby lava / steam when fuel is low. can_cast_now checks the surface.
    if (can(kBotWorld) && !u.casting && !swinging && !u.flying()) {
        const bool swimming = u.st.has(StatusKind::Swimming);
        for (Slot s : {Slot::W, Slot::E, Slot::R, Slot::T, Slot::Y, Slot::Q, Slot::F, Slot::G}) {
            const SkillDef* d = u.skill[std::size_t(s)];
            if (!d || d->targeted || (d->kind != SkillKind::WaterSpout && d->kind != SkillKind::IcePath)) continue;
            if (d->kind == SkillKind::WaterSpout) {
                if (u.st.has(StatusKind::WaterRide) || (!swimming && (!enemy || L.ed > 700LL * 700))) continue;
            } else if (fire_family(d->sub) ? u.res >= u.res_max / 2 : !swimming && !(d->surf && enemy && on_any_water(u))) continue;
            if (can_cast_now(u, s)) {
                send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .x = u.ux(), .y = u.uy()});
                return;
            }
        }
    }
    // [U-752] Keep a held skill on a visible target with the same cursor command as a player.
    // Releasing the key (no refresh for 200 ms) lets a charge fire if the target disappears.
    if (enemy && can(kBotSkillData)) {
        const auto steer = [&](std::uint8_t slot, std::int64_t lead_ms) {
            const auto [vx, vy] = velocity(*this, *enemy);
            const auto aim = [&](int pos, std::int64_t v) {
                return std::int32_t(std::clamp<std::int64_t>(pos + v * lead_ms * lv.lead_pct / 100'000, 0, kMapUnits - 1));
            };
            send({.kind = CmdKind::Steer, .slot = slot, .x = aim(enemy->ux(), vx), .y = aim(enemy->uy(), vy)});
        };
        if (u.casting && u.charge_from_ms > 0) {
            steer(u.cast.slot, std::clamp<std::int64_t>(u.cast_end_ms - now_ms, 0, 400));
        } else {
            for (const Effect& e : fx) {
                if (e.dead || e.owner != u.id || !e.def || e.def->control != 1) continue;
                if (e.kind == FxKind::Burst && e.arm_ms <= now_ms) continue;
                const auto it = std::ranges::find(u.skill, e.def);
                if (it == u.skill.end() && e.def != u.combo_cast) continue;
                const auto slot = it != u.skill.end() ? std::uint8_t(it - u.skill.begin()) : u.combo_slot;
                const auto distance = isqrt(dist2(e.ux(), e.uy(), enemy->ux(), enemy->uy()));
                const auto lead = e.kind == FxKind::Burst ? e.arm_ms - now_ms : e.def->speed > 0 ? distance * 1000 / e.def->speed : 0;
                steer(slot, std::min<std::int64_t>(400, lead));
                break;
            }
        }
    }
    std::int64_t ed = L.ed;
    // enemy turret: how safe it is (allied minions under it, what it shoots)
    Unit* turret = L.turret;
    int my_minions_at_turret = 0;
    if (turret)
        for (int i = 0; i < L.nhitters; ++i)
            my_minions_at_turret += L.hitters[std::size_t(i)]->kind == UnitKind::Minion &&
                                    in_turret_reach(*this, *turret, L.hitters[std::size_t(i)]->ux(), L.hitters[std::size_t(i)]->uy(), 0);
    bool turret_unsafe = turret && !tanked(*this, *turret, my_minions_at_turret);
    // [U-573] the late siege (30 min on, pushing with 3+ of us): a healthy ally the turret shoots
    // tanks it for the others. [U-592] also when it shoots nobody yet, or me while I am healthy: waiting for minions that the
    // base turrets kill at once kept won games going for 10+ minutes (the inhibitors came back meanwhile)
    // (also with 3 more of us than of them: defenders at their last turrets or the Nation Shrine held won games for 7+ minutes)
    if (turret_unsafe && now_ms >= group_ms * 3 / 2 && u.botm.goal == kGoalPush && L.allies_near >= 2 && (L.enemies_near == 0 || L.allies_near + 1 >= L.enemies_near + 3) && hp >= 60 &&
        vulnerable(*turret)) {
        const Unit* t = turret->order.kind == OrderKind::Attack ? find(turret->order.target) : nullptr;
        if (!t || t->kind != UnitKind::Champion || (t->team == u.team && hp_pct(*t) > 50)) turret_unsafe = false;
    }
    const bool in_unsafe_reach = turret_unsafe && in_turret_reach(*this, *turret, u.ux(), u.uy(), 40);
    auto away_from = [&](std::int64_t ox, std::int64_t oy, std::int64_t far) -> std::pair<std::int64_t, std::int64_t> {
        Dir a = dir_of(std::int64_t(u.ux()) - ox, std::int64_t(u.uy()) - oy);
        if (a.x == 0 && a.y == 0) a = dir_of(std::int64_t(fx_) - u.ux(), std::int64_t(fy_) - u.uy());
        return {u.ux() + std::int64_t(a.x) * far / kOne, u.uy() + std::int64_t(a.y) * far / kOne};
    };

    // ---- [U-573] dodge: step out of telegraphs I can see (bursts not landed yet, natural lightning, twisting ground,
    // skillshots flying at me) — [U-658] my own and my allies' lava too: it burns me as well
    // ([U-752] a level that dodges: a threat once it saw it for its reaction time, by its dodge chance)
    const bool mobile = u.st.can_move() && !u.casting;
    // [U-752] A free redirect can also answer lightning during another cast or while rooted.
    const bool redirect = can(kBotSkillData) && std::ranges::any_of(u.skill, [&](const SkillDef* d) {
        return d && d->kind == SkillKind::Redirect && (!u.casting || d->free_cast);
    });
    if (can(kBotDodge) && (mobile || redirect)) {
        const std::int64_t body = body_reach(*u.body, size_pct(u));
        // the worst threat: from where (a circle's middle, or a point on the projectile's line), which way out, how far
        std::int64_t need = 0, ox = 0, oy = 0, far = 0;
        Dir out{};
        bool line = false;
        for (const Effect& e : fx) {
            if (e.dead || (e.team == u.team && !lava_hurts_own(e, u)) || e.kind == FxKind::Auto || e.kind == FxKind::TowerShot || e.kind == FxKind::Heal ||
                e.kind == FxKind::Lantern)
                continue;
            const std::int64_t dx = std::int64_t(u.ux()) - e.ux(), dy = std::int64_t(u.uy()) - e.uy();
            if (std::abs(dx) > 1'500 || std::abs(dy) > 1'500) continue;
            const bool lightning = redirect && e.sub == SubElement::Lightning && (e.kind == FxKind::Bolt || e.kind == FxKind::Wave);
            if ((!mobile && !lightning) || now_ms - e.born_ms < lv.react_ms || bot_roll(u.id, e.id, 1) >= lv.dodge_pct) continue;  // [U-752]
            if ((e.kind == FxKind::Burst && now_ms < e.arm_ms) || (e.kind == FxKind::Field && e.def && (e.def->twist || e.damage > 0 || e.cc != StatusKind::Count))) {
                // [U-752] A scripted field may have a hollow middle or several lobes. Evade the deepest overlap.
                if (can(kBotShapes)) {
                    if (!visible_to(u.team, e)) continue;
                    const Shape shape = shape_of(e);
                    for (int i = 0; i < shape.n; ++i) {
                        const Circle& c = shape.c[std::size_t(i)];
                        const auto d = isqrt(dist2(u.ux(), u.uy(), c.x, c.y));
                        const auto r = c.r + body + 50;
                        if (r - d <= need) continue;
                        need = r - d, ox = c.x, oy = c.y, far = r + 40, line = false;
                        out = d ? dir_of(u.ux() - ox, u.uy() - oy) : dir_of(fx_ - ox, fy_ - oy);
                    }
                    continue;
                }
                const std::int64_t r = e.radius + body + 50, d = isqrt(dx * dx + dy * dy);
                if (d >= r || r - d <= need || !visible_to(u.team, e)) continue;
                need = r - d, ox = e.ux(), oy = e.uy(), far = r + 40, line = false;
                out = d > 0 ? dir_of(dx, dy) : dir_of(std::int64_t(fx_) - u.ux(), std::int64_t(fy_) - u.uy());
            } else if ((e.kind == FxKind::Bolt || e.kind == FxKind::Wave || e.kind == FxKind::Tornado || e.kind == FxKind::Boulder) && (e.vx || e.vy)) {
                // closest pass: time along its flight, then how far to the side of me it goes
                const std::int64_t vx = e.vx, vy = e.vy, v2 = vx * vx + vy * vy;  // sub per tick
                const std::int64_t t = (dx * kSub * vx + dy * kSub * vy) / v2;  // ticks
                if (t <= 0 || t > std::int64_t(cfg.tick_hz) * 3 / 4) continue;
                const std::int64_t l = std::max<std::int64_t>(1, isqrt(v2));
                const std::int64_t side = (dx * vy - dy * vx) / l;  // signed distance to its line (units)
                const std::int64_t r = std::max(e.radius, e.width / 2) + body + 40;
                if (std::abs(side) >= r || !visible_to(u.team, e)) continue;
                // [U-752] Send an incoming lightning bolt back along its visible path.
                if (lightning)
                    for (Slot s : {Slot::Q, Slot::W, Slot::E, Slot::R, Slot::T, Slot::Y, Slot::F, Slot::G})
                        if (const SkillDef* d = u.skill[std::size_t(s)]; d && d->kind == SkillKind::Redirect && (!u.casting || d->free_cast) && can_cast_now(u, s)) {
                            send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .x = e.ux(), .y = e.uy()});
                            return;
                        }
                if (!mobile || r - std::abs(side) <= need) continue;
                need = r - std::abs(side), far = r + 40, line = true;
                const std::int64_t sgn = side >= 0 ? 1 : -1;  // my side of its line first
                out = dir_of(sgn * vy, -sgn * vx);
                ox = u.ux() - std::int64_t(out.x) * std::abs(side) / kOne, oy = u.uy() - std::int64_t(out.y) * std::abs(side) / kOne;
            }
        }
        // [U-658] standing in lava a skill left that burns me (anyone's, mine too; it cools soon — the map's own lava the paths
        // go round): off to the nearest ground without lava
        if (const int cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits; mobile && need == 0 && !u.flying())
            if (const LavaCell l = lava_cell(u, cx, cy); l.left && l.pct > 0) {
                constexpr int kR = 6;  // cells
                int best = -1, bx = 0, by = 0;
                for (int y = cy - kR; y <= cy + kR; ++y)
                    for (int x = cx - kR; x <= cx + kR; ++x)
                        if (const int d = (x - cx) * (x - cx) + (y - cy) * (y - cy); Grid::in_bounds(x, y) && (best < 0 || d < best) &&
                                                                                      grid.at(x, y).surface() != Surface::Magma &&
                                                                                      walkable_at(u, (x * kCellUnits + kCellUnits / 2) * kSub, (y * kCellUnits + kCellUnits / 2) * kSub))
                            best = d, bx = x, by = y;
                if (best >= 0) {
                    const std::int64_t tx = bx * kCellUnits + kCellUnits / 2, ty = by * kCellUnits + kCellUnits / 2;
                    need = 1, ox = u.ux(), oy = u.uy(), line = false;
                    out = dir_of(tx - u.ux(), ty - u.uy());
                    far = isqrt(dist2(u.ux(), u.uy(), tx, ty)) + body;
                }
            }
        if (need > 0) {
            // [U-573] the straight way out may be a wall or the map edge: turn until a walkable way is found
            static constexpr int kTurns[] = {0, 8, -8, 16, -16, 24, -24, 32};
            for (int k : kTurns) {
                if (line && k != 0 && k != 32) continue;  // (a line: only my side or the other side)
                const Dir t = kDirs[std::size_t((k + 64) % 64)];
                const Dir d{std::int32_t((std::int64_t(out.x) * t.x - std::int64_t(out.y) * t.y) / kOne),
                            std::int32_t((std::int64_t(out.x) * t.y + std::int64_t(out.y) * t.x) / kOne)};
                const std::int64_t tx = ox + std::int64_t(d.x) * far / kOne, ty = oy + std::int64_t(d.y) * far / kOne;
                if (tx < 0 || ty < 0 || tx >= kMapUnits || ty >= kMapUnits || !walkable_at(u, std::int32_t(tx * kSub), std::int32_t(ty * kSub)) ||
                    !walkable_at(u, std::int32_t((tx + u.ux()) / 2 * kSub), std::int32_t((ty + u.uy()) / 2 * kSub)))
                    continue;
                walk(CmdKind::Move, tx, ty, 150, true);
                return;
            }
        }
    }

    // [U-752] A multicast may change kind and reach on each press. Use the same stage as finish_cast.
    auto next_stage = [&](Slot s, const SkillDef& d, int offset = 0) {
        const auto& mc = u.ab[std::size_t(s)].mc;
        const int index = (mc.casts_used < d.casts && now_ms <= mc.window_end_ms ? mc.casts_used : 0) + offset;
        return index < d.casts ? cast_stage_of(d, std::size_t(index)) : nullptr;
    };
    auto cast_at = [&](Slot s, const Unit& t) -> bool {
        const SkillDef* d = u.skill[std::size_t(s)];
        if (!d) return false;
        int sx = -1, sy = -1;
        if (!can_cast_now(u, s)) {
            // [U-752] Try visible water along the aim line if carried water is insufficient.
            const auto& a = u.ab[std::size_t(s)];
            if (!can(kBotWorld) || d->targeted || !water_skill(*d) || !a.rank || a.cd_end_ms > now_ms || water_sourced(u, *d, -1, -1)) return false;
            const Dir dir = dir_of(std::int64_t(t.ux()) - u.ux(), std::int64_t(t.uy()) - u.uy());
            for (int r = kCellUnits; r <= std::min(900, std::max(300, d->range)); r += kCellUnits) {
                const int x = u.ux() + r * dir.x / kOne, y = u.uy() + r * dir.y / kOne;
                if (x >= 0 && y >= 0 && vis(u.team).at_units(x, y) && water_source_at(x, y) != WaterSource::None && can_cast_now(u, s, nullptr, x, y)) {
                    sx = x, sy = y;
                    break;
                }
            }
            if (sx < 0) return false;
        }
        if (d->targeted && (target_side_of(*d) == 1 || target_side_of(*d) == 3 || !can_target(u, *d, t) ||
                            (d->hits && !(d->hits & cat_bit(t.category()))))) return false;  // [sec-vision] an ally / self skill (bot_vision)
        ResolvedAbility r = resolved(u, s);
        SkillKind kind = d->kind;
        if (can(kBotSkillData))
            if (const auto* st = next_stage(s, *d)) {
                kind = st->kind;
                stage_sized(*d, *st, r.range, r.width, r.radius);
            }
        const std::int64_t gap = edge_gap(u, t);
        std::int64_t reach = r.range + r.radius;
        if (kind == SkillKind::Cone) reach = r.range;
        if (kind == SkillKind::Burst && r.range == 0) reach = r.radius;
        if (gap > reach) return false;
        // [U-573] lead the target by its velocity: the cast time, the delay, then the flight (two rounds: the flight
        // depends on where it will be)
        std::int64_t ax = t.ux(), ay = t.uy();
        if (!d->targeted) {
            const auto [vx, vy] = velocity(*this, t);
            if (vx || vy)
                for (int k = 0; k < 2; ++k) {
                    const std::int64_t far = isqrt(dist2(u.ux(), u.uy(), ax, ay));
                    const int arm_ms = can(kBotSkillData) && d->trap_ms ? d->trap_arm_ms : 0;
                    const std::int64_t lead_ms = std::min<std::int64_t>(1'200, r.cast_time_ms + (kind == SkillKind::Burst ? d->delay_ms : 0) + arm_ms +
                                                                                     (r.speed > 0 ? far * 1'000 / r.speed : 0));
                    ax = t.ux() + vx * lv.lead_pct / 100 * lead_ms / 1'000, ay = t.uy() + vy * lv.lead_pct / 100 * lead_ms / 1'000;  // ([U-752] the level's lead)
                }
            // [U-752] Put the rim of a ring or band across the predicted location, not its hollow centre.
            if (can(kBotSkillData) && (kind == SkillKind::Burst || kind == SkillKind::Field) && r.range && r.radius &&
                (d->sweet_zone == SweetZone::Edge || d->sweet_zone == SweetZone::Band) && (d->sweet_pct || d->cc_sweet_only)) {
                const int width = d->sweet_size ? d->sweet_size : 25;
                const int pct = d->sweet_zone == SweetZone::Edge ? 100 - width / 2 : d->sweet_from + width / 2;
                const auto offset = std::min(isqrt(dist2(u.ux(), u.uy(), ax, ay)), r.radius * std::clamp(pct, 0, 100) / 100);
                const Dir toward = dir_of(ax - u.ux(), ay - u.uy());
                ax -= offset * toward.x / kOne, ay -= offset * toward.y / kOne;
            }
            // [U-752] the level's aim error: to one side of the line, growing with the distance (a new error every quarter second)
            if (lv.aim_err > 0) {
                const std::int64_t far = isqrt(dist2(u.ux(), u.uy(), ax, ay));
                const std::int64_t off = std::int64_t(lv.aim_err) * far / 1'000 * (bot_roll(u.id, t.id ^ std::uint32_t(now_ms / 250), 2) - 50) / 50;
                const Dir a = dir_of(ax - u.ux(), ay - u.uy());
                ax -= std::int64_t(a.y) * off / kOne, ay += std::int64_t(a.x) * off / kOne;
            }
            if (isqrt(dist2(u.ux(), u.uy(), ax, ay)) > reach + body_reach(*u.body, size_pct(u)) + body_reach(*t.body, size_pct(t))) return false;
            // a dash never ends under a turret nobody tanks
            if (kind == SkillKind::Dash && turret_unsafe && in_turret_reach(*this, *turret, ax, ay, 0)) return false;
            if (kind == SkillKind::Dash && in_enemy_fountain(u.team, ax, ay, 100)) return false;  // [U-710] … nor in an enemy fountain
        }
        send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .target = t.id, .x = std::int32_t(ax), .y = std::int32_t(ay), .sx = sx, .sy = sy});
        return true;
    };
    auto escape_ready = [&](Slot not_this) {
        for (Slot s : {Slot::Q, Slot::W, Slot::E, Slot::R, Slot::T, Slot::Y, Slot::F, Slot::G})
            if (const SkillDef* d = u.skill[std::size_t(s)]; s != not_this && d && escape(*d) && can_cast_now(u, s)) return true;
        return false;
    };

    // [U-752] A shield is useful before a burst. Aim area heals and shields at the lowest ally in reach,
    // keeping self-only skills on the caster. A defender can cover someone under fire before the next combo.
    if (can(kBotSkillData) && !u.casting && u.windup_end_ms <= now_ms && (enemy || hp < 65 || L.nmates)) {
        for (Slot s : {Slot::W, Slot::T, Slot::E, Slot::Q, Slot::R, Slot::Y}) {
            const auto* d = u.skill[std::size_t(s)];
            if (!d || d->ward || d->summon || (d->kind != SkillKind::Heal && d->kind != SkillKind::Shield) || !can_cast_now(u, s)) continue;
            const bool shield = d->kind == SkillKind::Shield;
            const auto r = resolved(u, s);
            const Unit* save = nullptr;
            int best = d->ultimate ? 40 : shield ? 75 : 65;
            for (int i = -1; i < L.nmates; ++i) {
                const Unit& a = i < 0 ? u : *L.mates[std::size_t(i)];
                if (i >= 0 && ((shield && !d->ally) || edge_gap(u, a) > r.range + (d->targeted ? 0 : r.radius))) continue;
                if (d->targeted && (!(target_side_of(*d) == 1 || (target_side_of(*d) == 3 && i < 0)) ||
                                    !can_target(u, *d, a) || (d->hits && !(d->hits & cat_bit(a.category()))))) continue;
                if (shield && (a.st.has(StatusKind::Shield) || now_ms - a.last_hurt_ms > 1'500)) continue;
                const int score = hp_pct(a) - (i >= 0 && can(kBotCover) && now_ms - a.last_hurt_ms < 800 ? 15 : 0);
                if (score < best) best = score, save = &a;
            }
            if (save) {
                send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .target = save->id, .x = save->ux(), .y = save->uy()});
                return;
            }
        }
    }

    // ---- retreat: low health, or home to shop
    // [U-752] Estimate the next second of incoming attacks when deciding whether
    // to withdraw. Only count opponents the bot noticed and who can already hit it.
    std::int64_t focus_damage = 0;
    if (can(kBotCover) && enemy && hp < 60) {
        for (int i = 0; i < L.nchamps; ++i) {
            const Unit& e = *L.champs[std::size_t(i)];
            if (edge_gap(e, u) <= e.attack_range + 80 && e.order.kind == OrderKind::Attack && e.order.target == u.id)
                focus_damage += dps_of(*this, e, u, false);
        }
        for (int i = 0; i < L.nfoes; ++i) {
            const Unit& m = *L.foes[std::size_t(i)];
            if (m.order.kind == OrderKind::Attack && m.order.target == u.id && edge_gap(m, u) <= m.attack_range + 80)
                focus_damage += auto_damage_preview(m, u);
        }
    }
    const bool low = hp < 30 || (focus_damage > 0 && u.hp - focus_damage < u.stats.health.total() * 3LL / 10);
    if (can(kBotRetreat) && (low || u.botm.mode == 1)) {  // ([U-752] a level that retreats)
        u.botm.mode = hp > 80 ? 0 : 1;
        if (u.botm.mode == 1) {
            // [final-sim] a healing shrine of my team (Dota-like) awake or ready, closer than home: heal there first
            const Unit* shrine = nullptr;
            if (allows(Mech::Shrines)) {
                std::int64_t best = std::min<std::int64_t>(3'000LL * 3'000, dist2(u.ux(), u.uy(), fx_, fy_));
                for (const Unit& s : units)
                    if (s.still == 1 && s.alive && s.team == u.team && (s.still_until > now_ms || now_ms >= s.still_ready) && dist2(s.ux(), s.uy(), u.ux(), u.uy()) < best)
                        best = dist2(s.ux(), s.uy(), u.ux(), u.uy()), shrine = &s;
            }
            if (enemy) {
                // defensive kit: shields / freeze / heal / blink / dash / wall between us [U-24]
                for (Slot s : {Slot::W, Slot::E, Slot::R, Slot::Y, Slot::Q, Slot::T, Slot::F, Slot::G}) {
                    const SkillDef* d = u.skill[std::size_t(s)];
                    if (!d || !can_cast_now(u, s)) continue;
                    if ((can(kBotSkillData) && d->trail_ms && ed < 700LL * 700) ||
                        d->kind == SkillKind::Shield || d->kind == SkillKind::Heal || d->kind == SkillKind::Haste ||
                        d->kind == SkillKind::Transform || d->kind == SkillKind::Flight || (d->kind == SkillKind::SelfFreeze && hp < 18)) {
                        send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .x = u.ux(), .y = u.uy()});
                        break;
                    }
                    if (can(kBotSkillData) && d->kind == SkillKind::Blink && (d->team_radius > 0 || resolved(u, s).cast_time_ms > 1'000)) continue;
                    if ((d->kind == SkillKind::Blink || d->kind == SkillKind::Dash) && ed < 600LL * 600) {  // [U-573] the kept escape
                        const Dir home = dir_of(std::int64_t(fx_) - u.ux(), std::int64_t(fy_) - u.uy());
                        const Dir away = dir_of(std::int64_t(u.ux()) - enemy->ux(), std::int64_t(u.uy()) - enemy->uy());
                        const Dir go = dir_of(std::int64_t(home.x) + away.x, std::int64_t(home.y) + away.y);
                        const std::int64_t far = std::max<std::int64_t>(200, resolved(u, s).range);
                        send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .x = std::int32_t(u.ux() + go.x * far / kOne),
                              .y = std::int32_t(u.uy() + go.y * far / kOne)});
                        break;
                    }
                    if (d->kind == SkillKind::Wall && (d->radius == 0 || (can(kBotSkillData) && Geo(d->geo) == Geo::Custom))) {
                        send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .x = (u.ux() + enemy->ux()) / 2,
                              .y = (u.uy() + enemy->uy()) / 2});
                        break;
                    }
                    if (holds(*d) && ed < 500LL * 500 && cast_at(s, *enemy)) break;  // stop the chaser
                }
                if (shrine) move_to(shrine->ux(), shrine->uy(), 800);  // [final-sim]
                else move_to(fx_, fy_, 800);
            } else if (shrine) {  // [final-sim] into its circle, then wait there while it heals
                if (dist2(shrine->ux(), shrine->uy(), u.ux(), u.uy()) > 300LL * 300) move_to(shrine->ux(), shrine->uy(), 800);
                else if (u.order.kind != OrderKind::None) send({.kind = CmdKind::Stop});
            } else if (recall_refusal()) {
                // [U-573][U-752] A forbidden recall used to block every later decision, including walking to a Life Bloom.
                if (bot_mode_goal(u)) return;
                if (mode_fountain_heals()) move_to(fx_, fy_, 800);
                else u.botm.mode = 0;  // no healing at home either: resume the usual plan
            } else if (u.order.kind != OrderKind::Recall &&
                       std::ranges::none_of(companions, [&](const Companion& c) { return c.owner == u.id; })) {  // [U-383]
                // [U-508] the companion on its 3 min cooldown: walk home instead of standing in the lane
                if (now_ms >= u.companion_ready_ms) send({.kind = CmdKind::Recall});
                else move_to(fx_, fy_, 800);
            }
            if (u.botm.mode == 1) return;
        }
    }
    // [U-752] Push before leaving. Stay for a safe siege, but never wait indefinitely with a full purse.
    const bool clear_first = can(kBotWave) && hp >= 55 && u.gold < 2'500 &&
                             (L.nfoes || (turret && !turret_unsafe && vulnerable(*turret)));
    if (!swinging && u.botm.recall_to_shop && !enemy && !clear_first && now_ms >= u.companion_ready_ms) {  // [U-573] safe: go and spend
        if (mode_on(MB::Economy) && !mode_rules().shop_allow.empty() && in_base(u)) {
            const auto [sx, sy] = shop_point(u.team);
            move_to((u.ux() + sx) / 2, (u.uy() + sy) / 2, 800);
            return;
        }
        auto coming = [&] { return std::ranges::any_of(companions, [&](const Companion& c) { return c.owner == u.id; }); };
        if (u.order.kind != OrderKind::Recall && !coming()) {
            send({.kind = CmdKind::Recall});
            if (!coming() && !u.channel_end_ms) u.botm.recall_to_shop = false;  // (refused: keep playing)
        }
        return;
    }
    // [U-573] the turret shoots me and nobody tanks it: out at once
    if (can(kBotRetreat) && turret && turret_unsafe && turret->order.kind == OrderKind::Attack && turret->order.target == u.id) {
        const auto [ax, ay] = away_from(turret->ux(), turret->uy(), 500);
        walk(CmdKind::Move, ax, ay, 300, true);
        return;
    }

    // ---- fight
    // [U-752] Let a swing land before changing targets, casting, or clearing the next wave.
    if (swinging) {
        u.botm.next_think_ms = u.windup_end_ms;
        return;
    }
    // [U-752] Convert a won fight into a structure. A safe wave at the shrine matters more than a chase.
    if (can(kBotTeam) && turret && !turret_unsafe && vulnerable(*turret) && hp >= 40 &&
        (turret->kind == UnitKind::Nexus || (!enemy && my_minions_at_turret >= 2) ||
         (can(kBotObjectives) && L.allies_near >= L.enemies_near && hp_pct(*turret) < 30))) {
        attack(*turret);
        return;
    }
    // [U-752] Pick the shortest time to kill including travel, with a bias for continuing an attack.
    if (enemy && can(kBotPower) && L.nchamps > 1) {
        std::int64_t best = INT64_MAX;
        for (int i = 0; i < L.nchamps; ++i) {
            Unit& e = *L.champs[std::size_t(i)];
            const std::int64_t gap = std::max<std::int64_t>(0, edge_gap(u, e) - u.attack_range);
            const std::int64_t ms = std::int64_t(e.hp) * 1'000 / std::max<std::int64_t>(1, dps_of(*this, u, e, true)) + gap * 1'000 / std::max(1, u.stats.move_speed.total() / 100) -
                                    (u.order.kind == OrderKind::Attack && u.order.target == e.id ? 600 : 0);
            if (ms < best) best = ms, enemy = &e, ed = dist2(u.ux(), u.uy(), e.ux(), e.uy());
        }
    }
    if (enemy) {
        const int their = hp_pct(*enemy);
        // what I can do to them now: my ready skills + three autoattacks
        std::int64_t burst = auto_damage_preview(u, *enemy) * 3;
        for (Slot s : {Slot::Q, Slot::W, Slot::E, Slot::R, Slot::T, Slot::Y, Slot::F, Slot::G})
            if (const SkillDef* d = u.skill[std::size_t(s)]; d && offensive(d->kind) && can_cast_now(u, s)) {
                const ResolvedAbility r = resolved(u, s);
                if (can(kBotCover) && edge_gap(u, *enemy) > r.range + r.radius) continue;
                burst += can(kBotCover) ? skill_damage_estimate(*d, r, *enemy) : std::int64_t(r.damage) * 100;
            }
        const bool lethal = burst >= enemy->hp;
        const bool enemy_under_turret = turret && turret_unsafe && in_turret_reach(*this, *turret, enemy->ux(), enemy->uy(), 0);
        // (hitting a champion within the turret's call for help makes it shoot me)
        const bool turret_helps = turret && dist2(turret->ux(), turret->uy(), u.ux(), u.uy()) < std::int64_t(turrets::kCallForHelpRange + 60) * (turrets::kCallForHelpRange + 60);
        // [U-573] all in only with an edge (health, numbers, a kill), when attacked and not losing, or to finish a started
        // fight; no endless chases of a healthy enemy running away
        const int adv = hp - their + 15 * (L.allies_near - L.enemies_near);
        const bool attacked = enemy->order.kind == OrderKind::Attack && enemy->order.target == u.id;
        // [U-752] a level with the power estimate fights, chases and dives by it (×100: my side against theirs where the enemy stands)
        const std::int64_t power = can(kBotPower) ? power_ratio(*this, u, L, *enemy, turret, turret_unsafe) : -1;
        const bool want = power >= 0 ? power >= 115 || (lethal && power >= 60) || (attacked && power >= 80) || (their < 25 && power >= 70)
                                     : adv >= 0 || their < 35 || (lethal && L.enemies_near <= L.allies_near + 1) || (attacked && adv >= -15);
        const bool reach = edge_gap(u, *enemy) <= u.attack_range + 250 || their < 30 || lethal || power >= 180;
        const bool dive = power >= 0 && lethal && power >= 220 && hp >= 50;  // [U-752] a sure kill under their turret with a big edge
        const bool go = want && reach && !((enemy_under_turret || turret_helps) && !lethal && can(kBotRetreat));
        if (go) {
            u.botm.mode = 2;
            // [U-573] combo: hold them first (stun, root …), then the skillshots land; ultimates for a low or grouped
            // enemy; a dash / blink is kept for getting out unless it kills or there is a second way out
            const bool held = !enemy->st.can_move();
            int grouped = 0;
            for (const Unit& o : units)
                grouped += o.alive && o.kind == UnitKind::Champion && o.team == enemy->team && o.id != enemy->id &&
                           dist2(o.ux(), o.uy(), enemy->ux(), enemy->uy()) < 400LL * 400 && visible_to(u.team, o);
            // [U-752] Cast a ring centred on me before a dash or knockback puts either of us outside.
            if (can(kBotSkillData) && !u.casting && hp >= their && L.enemies_near <= L.allies_near + 1 && !enemy_under_turret)
                for (Slot s : {Slot::Y, Slot::T, Slot::R, Slot::E, Slot::W, Slot::Q, Slot::F, Slot::G}) {
                    const SkillDef* d = u.skill[std::size_t(s)];
                    if (!d || d->kind != SkillKind::Wall || d->range || !d->radius || Geo(d->geo) == Geo::Custom || d->control == 2 || d->path_use) continue;
                    const auto radius = resolved(u, s).radius;
                    if (ed < radius * radius * 9 / 16 && (!d->ultimate || lethal || their < 65) && cast_at(s, *enemy)) return;
                }
            // [U-752] Activate combat forms before spending the skills they enhance. Keep a
            // permanent form through the fight instead of switching it off when the key refreshes.
            if (can(kBotSkillData) && !u.casting && edge_gap(u, *enemy) <= u.attack_range + 250)
                for (Slot s : {Slot::Y, Slot::T, Slot::R, Slot::E, Slot::W, Slot::Q, Slot::F, Slot::G}) {
                    const SkillDef* d = u.skill[std::size_t(s)];
                    if (!d || d->targeted || d->summon || d->ward || (d->ultimate && !grouped && their < 20)) continue;
                    // A field that travels with me can catch a pursuer or the enemy I am closing on.
                    const bool moving_field = d->kind == SkillKind::Field && !d->range && (d->trail_ms || d->follow) &&
                                              edge_gap(u, *enemy) <= resolved(u, s).radius + (d->trail_ms ? 250 : 100);
                    const bool activate = moving_field || (d->kind == SkillKind::Transform && !u.form_on && u.transform_until <= now_ms) ||
                                          (d->kind == SkillKind::MagicStance && u.magic_until <= now_ms) ||
                                          (d->kind == SkillKind::AvatarState && u.avatar_until <= now_ms);
                    if (!activate) continue;
                    if (!can_cast_now(u, s)) continue;
                    send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .x = u.ux(), .y = u.uy()});
                    return;
                }
            // ([U-752] a level that casts; one without combos: one skill now and then, in key order, its escapes kept)
            const bool combos = can(kBotCombos);
            std::int64_t last_cast = -1;
            for (const AbilityRt& a : u.ab) last_cast = std::max(last_cast, a.last_cast_ms);
            static constexpr Slot kComboOrder[] = {Slot::Y, Slot::R, Slot::T, Slot::E, Slot::W, Slot::Q, Slot::F, Slot::G}, kSingleOrder[] = {Slot::Q, Slot::W, Slot::E, Slot::R};
            for (int pass = 0; pass < (!can(kBotCasts) ? 0 : combos ? 2 : now_ms - last_cast >= 1'500 ? 1 : 0); ++pass)
                for (Slot s : combos ? std::span<const Slot>(kComboOrder) : std::span<const Slot>(kSingleOrder)) {
                    const SkillDef* d = u.skill[std::size_t(s)];
                    if (!d) continue;
                    const auto* stage = can(kBotSkillData) ? next_stage(s, *d) : nullptr;
                    const SkillKind kind = stage ? stage->kind : d->kind;
                    // [U-752] A flight can open an attack. Judge it by the shot or dive it unlocks.
                    const auto* follow = stage && kind == SkillKind::Flight ? next_stage(s, *d, 1) : nullptr;
                    if (!offensive(kind) && !(follow && offensive(follow->kind)) &&
                        !(can(kBotSkillData) && kind == SkillKind::MoveWater && (d->dmg || holds(*d)))) continue;
                    if (!combos && (escape(*d) || d->pin_range > 0)) continue;
                    if (combos && (pass == 0) != (held ? !holds(*d) : holds(*d))) continue;  // pass 0: CC first (or damage first when held)
                    if (combos && d->ultimate && !(their < 45 || grouped >= 1 || hp < 30 || lethal || (stage && u.ab[std::size_t(s)].mc.casts_used))) continue;
                    if (combos && (escape(*d) || kind == SkillKind::Dash) && !((lethal && their < 40) || escape_ready(s)) &&
                        (hp < 70 || (can(kBotSkillData) && !held && L.enemies_near > L.allies_near + 1))) continue;
                    if (d->pin_range > 0) {  // [U-524] a pin without a wall behind the target does nothing: keep it
                        bool wall = false;
                        for (int a = 0; a < 64 && !wall; a += 8)
                            for (std::int32_t r = 32; r <= d->pin_range && !wall; r += 32) {
                                const int cx = (enemy->ux() + std::int32_t(std::int64_t(kDirs[std::size_t(a)].x) * r / kOne)) / kCellUnits;
                                const int cy = (enemy->uy() + std::int32_t(std::int64_t(kDirs[std::size_t(a)].y) * r / kOne)) / kCellUnits;
                                if (Grid::in_bounds(cx, cy) && grid.at(cx, cy).wall() != Wall::None && !grid.at(cx, cy).temp_walkable()) wall = true;
                            }
                        if (!wall) continue;
                    }
                    if (cast_at(s, *enemy)) return;
                }
            // [U-752] Non-damaging skills are worth a cast in a close fight, or to cut off a retreat.
            if (can(kBotSkillData) && !u.casting)
                for (Slot s : {Slot::Q, Slot::W, Slot::E, Slot::R, Slot::T, Slot::Y, Slot::F, Slot::G}) {
                    const SkillDef* d = u.skill[std::size_t(s)];
                    if (!d || d->ward || d->summon || d->summon_move || d->targeted || !can_cast_now(u, s)) continue;
                    switch (d->kind) {
                        case SkillKind::Haste: case SkillKind::Flight:
                            if (!enemy->moving || edge_gap(u, *enemy) <= u.attack_range || enemy_under_turret) continue;
                            break;
                        case SkillKind::WindSense: case SkillKind::Lantern:
                            if (vision_range_pct(sky) >= 70) continue;
                            break;
                        case SkillKind::StonePush: {
                            // [U-752] Pick a visible lifted rock within reach of both caster and target.
                            for (const Effect& rock : fx) {
                                if (rock.dead || rock.kind != FxKind::Boulder || rock.vx || rock.vy) continue;
                                const auto reach = resolved(u, s).range;
                                if (dist2(rock.ux(), rock.uy(), u.ux(), u.uy()) > std::int64_t(d->range) * d->range ||
                                    dist2(rock.ux(), rock.uy(), enemy->ux(), enemy->uy()) > reach * reach || !visible_to(u.team, rock)) continue;
                                send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .x = enemy->ux(), .y = enemy->uy(), .sx = rock.ux(), .sy = rock.uy()});
                                return;
                            }
                            continue;
                        }
                        case SkillKind::Wall: {
                            // [U-752] A walkable barrier blocks shots, so put it between me and a ranged attacker.
                            if (d->barrier) {
                                if (!(d->barrier_blocks & 2) || !shoots(*enemy) || !attacked || d->barrier_elems) continue;
                                send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .x = (enemy->ux() + u.ux()) / 2, .y = (enemy->uy() + u.uy()) / 2});
                                return;
                            }
                            // [U-752] A ring traps targets inside it. A line cuts across their path.
                            if (d->radius > 0 && Geo(d->geo) != Geo::Custom && d->control != 2 && !d->path_use) {
                                const auto r = resolved(u, s);
                                if (r.range == 0) continue;  // the centred ring was considered before the combo
                                if (ed > (r.range + r.radius / 2) * (r.range + r.radius / 2)) continue;
                                if (d->ultimate && !grouped && !lethal && their > 60) continue;
                                if (cast_at(s, *enemy)) return;
                                continue;
                            }
                            if (!enemy->moving || held || their >= 45 || edge_gap(u, *enemy) + 200 > resolved(u, s).range) continue;
                            const auto [vx, vy] = velocity(*this, *enemy);
                            if (vx * (enemy->ux() - u.ux()) + vy * (enemy->uy() - u.uy()) <= 0) continue;
                            const Dir away = dir_of(vx, vy);
                            const int x = enemy->ux() + 200 * away.x / kOne, y = enemy->uy() + 200 * away.y / kOne;
                            if (d->control == 2) {  // draw across the escape route
                                const auto half = resolved(u, s).width / 2;
                                for (int sign : {-1, 1})
                                    send({.kind = CmdKind::DrawPoint, .slot = std::uint8_t(s), .item = std::int16_t(sign < 0),
                                          .x = std::int32_t(x - sign * half * away.y / kOne), .y = std::int32_t(y + sign * half * away.x / kOne)});
                            }
                            send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .x = x, .y = y});
                            return;
                        }
                        default: continue;
                    }
                    send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .x = enemy->ux(), .y = enemy->uy()});
                    return;
                }
            // [final-sim] summons join the fight (spirits, soldiers, turrets, clones; not wards: they were cast only when fleeing, as
            // the Haste kind); a skill that sends my standing summons sends them at the enemy ([U-752] a level that uses them)
            for (Slot s : {Slot::Q, Slot::W, Slot::E, Slot::R, Slot::T, Slot::Y}) {
                if (!can(kBotSummoners)) break;
                const SkillDef* d = u.skill[std::size_t(s)];
                if (!d || d->ward || !(d->summon > 0 || d->summon_move) || !can_cast_now(u, s)) continue;
                if (d->summon_move &&
                    std::ranges::none_of(units, [&](const Unit& m) { return m.alive && m.master == u.id && m.summon_def && m.summon_def->summon_ai == 1; }))
                    continue;
                if (resolved(u, s).range == 0) {  // (beside me)
                    if (ed > 700LL * 700) continue;
                    send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .x = u.ux(), .y = u.uy()});
                    return;
                }
                if (cast_at(s, *enemy)) return;
            }
            // [final-sim] a deployable (Smite-like): the slowing stone under the enemy, a healing totem at my feet when hurt, a watching one
            for (int i = 0; i < kItemSlots && can(kBotSummoners); ++i) {
                const std::int16_t it = u.items[std::size_t(i)];
                if (it < 0 || kItems[std::size_t(it)].active != ItemActive::Deploy || u.item_cd_ms[std::size_t(i)] > now_ms) continue;
                const std::int32_t kind = kItems[std::size_t(it)].pv2;
                if (kind == 2 && ed < std::int64_t(kWardRange) * kWardRange)
                    send({.kind = CmdKind::UseItem, .slot = std::uint8_t(i), .x = enemy->ux(), .y = enemy->uy()});
                else if (kind != 2 && (kind == 3 || hp < 70))
                    send({.kind = CmdKind::UseItem, .slot = std::uint8_t(i), .x = u.ux(), .y = u.uy()});
            }
            if (hp < 55 && can(kBotRetreat))
                for (Slot s : {Slot::W, Slot::E, Slot::Y, Slot::F, Slot::G})
                    if (const SkillDef* d = u.skill[std::size_t(s)]; d && (d->kind == SkillKind::Shield || d->kind == SkillKind::Heal) && can_cast_now(u, s))
                        send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .x = u.ux(), .y = u.uy()});
            // light up the night fight [U-118]
            if (vision_range_pct(sky) < 50 && can(kBotSummoners))
                for (Slot s : {Slot::F, Slot::G})
                    if (const SkillDef* d = u.skill[std::size_t(s)]; d && (d->kind == SkillKind::Lantern || d->kind == SkillKind::WindSense) && can_cast_now(u, s))
                        send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .x = enemy->ux(), .y = enemy->uy()});
            // [U-573] no tower dive: autoattacks only from where the turret does not reach
            if (enemy_under_turret && can(kBotRetreat) && !dive) {
                const Dir back = dir_of(std::int64_t(u.ux()) - enemy->ux(), std::int64_t(u.uy()) - enemy->uy());
                const std::int64_t px = enemy->ux() + std::int64_t(back.x) * u.attack_range / kOne, py = enemy->uy() + std::int64_t(back.y) * u.attack_range / kOne;
                if (in_turret_reach(*this, *turret, px, py, 0)) {
                    if (in_unsafe_reach) {
                        const auto [ax, ay] = away_from(turret->ux(), turret->uy(), 400);
                        move_to(ax, ay, 300);
                    }
                    return;
                }
            }
            // [U-752] orbwalking: between my hits a ranged bot steps back out of a shorter reach (never in my swing's windup, never into
            // their turret); the next think comes when my next hit is ready
            if (can(kBotOrbWalk) && u.windup_end_ms <= now_ms && u.attack_ready_ms > now_ms + 60 && u.st.can_move() && shoots(u) &&
                enemy->attack_range + 80 < u.attack_range && edge_gap(u, *enemy) < u.attack_range - 40) {
                const auto [ax, ay] = away_from(enemy->ux(), enemy->uy(), std::clamp<std::int64_t>(u.attack_range - 40 - edge_gap(u, *enemy) + 60, 60, 250));
                if (!(turret && turret_unsafe && in_turret_reach(*this, *turret, ax, ay, 0))) {
                    walk(CmdKind::Move, ax, ay, 100, true);
                    u.botm.next_think_ms = std::min(u.botm.next_think_ms, std::max(now_ms + 1, u.attack_ready_ms));
                    return;
                }
            }
            attack(*enemy);
            return;
        }
        // too strong: back off a bit towards home ([U-752] by the power estimate where the level has it)
        if ((power >= 0 ? power < 75 : adv < -20) && ed < 700LL * 700) {
            const auto [ax, ay] = away_from(enemy->ux(), enemy->uy(), 500);
            move_to(ax, ay, 400);
            return;
        }
    }
    u.botm.mode = 0;
    // stay out of turret range without minions
    if (in_unsafe_reach && can(kBotRetreat)) {
        const auto [ax, ay] = away_from(turret->ux(), turret->uy(), 400);
        move_to(ax, ay, 400);
        return;
    }
    // [final-sim] my own pickups on the map (chimes, a package): one close by is taken when no enemy is near
    if (!enemy && allows(Mech::MapPickups))
        for (const Pickup& p : pickups)
            if (p.kind == 4 && p.owner == u.id && dist2(p.x, p.y, u.ux(), u.uy()) < 1'800LL * 1'800 &&
                !(turret_unsafe && in_turret_reach(*this, *turret, p.x, p.y, 0))) {
                move_to(p.x, p.y, 600);
                return;
            }

    if (smite_bot(u)) return;  // [U-690] (sec-smite) the bomb, fallen buffs, pots, camps (smite_rules.cpp)

    // ---- [U-573] the plan's goal: defend, join, an epic monster, a push
    if (bot_mode_goal(u)) return;  // [U-691] [sec-modes] a mode goal: a capture point, a bloom, the Mantle's circle, an omen, my pit
    bool at_goal = false;
    if (u.botm.goal != kGoalLane) {
        const Unit* g = u.botm.goal_unit ? find(u.botm.goal_unit) : nullptr;
        // [U-752] When vision ends, walk to the last known point instead of following a hidden monster.
        if (g && (u.botm.goal == kGoalEpic || u.botm.goal == kGoalJungle) && !visible_to(u.team, *g))
            g = nullptr, u.botm.goal_unit = 0;
        if (u.botm.goal_unit && (!g || !g->alive)) {
            u.botm.goal = kGoalLane;
        } else {
            std::int64_t gx = g ? g->ux() : u.botm.goal_x, gy = g ? g->uy() : u.botm.goal_y, arrive = 700;
            // [U-752] Join a hurt ally with a long teleport when it beats walking.
            // Avoid enemy structures and skip team teleports near human players.
            if (can(kBotRoam) && u.botm.goal == kGoalJoin && g && g->team == u.team && !enemy && !u.casting &&
                hp >= 65 && hp_pct(*g) >= 30 && now_ms - g->last_hurt_ms < 2'000 && !in_enemy_fountain(u.team, gx, gy, 300)) {
                const auto distance = isqrt(dist2(gx, gy, u.ux(), u.uy()));
                for (Slot s : {Slot::Y, Slot::T, Slot::R, Slot::E, Slot::W, Slot::Q, Slot::F, Slot::G}) {
                    const SkillDef* d = u.skill[std::size_t(s)];
                    if (!d || d->kind != SkillKind::Blink || !d->teleport || d->targeted || !can_cast_now(u, s)) continue;
                    const auto r = resolved(u, s);
                    if (distance > r.range || distance < 1'400 || distance * 100'000 <= (r.cast_time_ms + 500) * u.stats.move_speed.total()) continue;
                    bool unsafe = false;
                    int allies = 1, enemies = 0;
                    for (const Unit& o : units) {
                        if (!o.alive || o.team == Team::Neutral) continue;
                        if (o.team != u.team && (o.kind == UnitKind::Turret || o.kind == UnitKind::Nexus) &&
                            in_turret_reach(*this, o, gx, gy, 200)) unsafe = true;
                        if (o.kind != UnitKind::Champion || o.master) continue;
                        if (d->team_radius > 0 && !o.bot && o.team == u.team &&
                            dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= std::int64_t(d->team_radius) * d->team_radius) unsafe = true;
                        if (dist2(o.ux(), o.uy(), gx, gy) > 1'200LL * 1'200) continue;
                        if (o.team == u.team) ++allies;
                        else if (visible_to(u.team, o)) ++enemies;
                    }
                    if (unsafe || enemies == 0 || enemies > allies) continue;
                    send({.kind = CmdKind::Cast, .slot = std::uint8_t(s), .x = g->ux(), .y = g->uy()});
                    return;
                }
            }
            if (u.botm.goal == kGoalPickup) arrive = kPickupReach;  // [U-752] walk over the drop
            if (u.botm.goal == kGoalJungle && !g) arrive = 120;  // [U-752] scout inside brush
            if (u.botm.goal == kGoalJungle && g) {  // [sec-roles] a camp: walk there, then hit it (Spirit Strike finishes it: bot_summoners)
                if (grove_protects(&u, *g) && g->grove_owner && (g->grove_owner != u.id || g->grove_ready_ms > now_ms)) {
                    u.botm.next_plan_ms = now_ms;
                    return;
                }
                if (dist2(gx, gy, u.ux(), u.uy()) < 900LL * 900) attack(*g);
                else move_to(gx, gy, 800);
                return;
            }
            if (u.botm.goal == kGoalEpic && g && dist2(gx, gy, u.ux(), u.uy()) < 1'000LL * 1'000) {
                // together, or finish it ([sec-epic] a crab / grub alone; [tune-3v3] the Web Mother once the team started on her)
                const bool pit = g->obj == 1 + int(ObjKind::Vilemaw);
                const bool web = pit && g->hp < g->stats.health.total() * 97 / 100;
                bool ready = L.allies_near >= 2;
                if (pit) {
                    // obj_bot can call two survivors. Count real teammates, excluding the bot itself.
                    int living = 0, nearby = 0;
                    for (const Unit& a : units) {
                        if (a.id == u.id || a.team != u.team || !a.alive || a.kind != UnitKind::Champion || a.master || a.clone) continue;
                        ++living;
                        nearby += dist2(a.ux(), a.uy(), u.ux(), u.uy()) < 1'200LL * 1'200;
                    }
                    ready = living && (web || nearby >= std::min(2, living));
                    if (!ready) {
                        // The boss occupies its centre. Regroup close enough to see one another across the pit.
                        if (!u.botm.web_wait_until) u.botm.web_wait_until = now_ms + 8'000;
                        if (!living || now_ms >= u.botm.web_wait_until) {
                            u.botm.web_wait_until = 0;
                            u.botm.web_retry_ms = now_ms + 20'000;
                            u.botm.goal = kGoalLane, u.botm.goal_unit = 0;
                            u.botm.next_plan_ms = now_ms;
                        } else if (dist2(gx, gy, u.ux(), u.uy()) > 500LL * 500) {
                            move_to(gx, gy, 600);
                            return;
                        }
                        if (u.order.kind == OrderKind::Move || u.order.kind == OrderKind::AttackMove ||
                            (u.order.kind == OrderKind::Attack && u.order.target == g->id))
                            send({.kind = CmdKind::Stop});
                        return;
                    }
                }
                if (pit) u.botm.web_wait_until = 0;
                // ([tune-3v3] her damage skills too, with resource to spare: autoattacks alone took so long the team fell back at a quarter)
                if ((web || (can(kBotObjectives) && ready)) && (u.res_max == 0 || u.res > u.res_max * 3 / 10))
                    for (Slot s : {Slot::Q, Slot::W, Slot::E, Slot::T, Slot::Y})
                        if (const SkillDef* d = u.skill[std::size_t(s)]; d && !d->ultimate && !escape(*d) && offensive(d->kind) && cast_at(s, *g)) return;
                if (ready || g->hp < g->stats.health.total() / 4 || g->kind != UnitKind::Boss || web) attack(*g);
                else move_to(gx, gy, 600);
                return;
            }
            if (u.botm.goal == kGoalPush && g && (g->kind == UnitKind::Turret || g->kind == UnitKind::Nexus) && (g != turret || turret_unsafe)) {
                // wait outside its reach for my minions
                const Dir a = dir_of(std::int64_t(u.ux()) - gx, std::int64_t(u.uy()) - gy);
                gx += std::int64_t(a.x) * (g->attack_range + 300) / kOne, gy += std::int64_t(a.y) * (g->attack_range + 300) / kOne;
                arrive = 300;
            }
            if (dist2(gx, gy, u.ux(), u.uy()) > arrive * arrive) {
                if (L.nfoes == 0) {
                    walk(CmdKind::AttackMove, gx, gy, 1'000);
                    return;
                }
            } else {
                at_goal = true;
            }
        }
    }

    // ---- farm: last hits timed to the minion's health
    if (L.nfoes > 0) {
        const std::int64_t period = std::max(100, attack_period_ms(u));
        const std::int64_t speed = std::max(1, u.stats.move_speed.total() / 100);
        const bool fly = shoots(u);
        Unit* last_hit = nullptr;  // killable when my autoattack lands
        Unit* soon = nullptr;      // killable a bit later: wait for it
        Unit* fullest = nullptr;
        std::int64_t best = INT64_MAX;
        for (int i = 0; i < L.nfoes; ++i) {
            Unit& m = *L.foes[std::size_t(i)];
            if (turret_unsafe && in_turret_reach(*this, *turret, m.ux(), m.uy(), u.stats.range == Range::Melee ? 0 : -u.attack_range + 60)) continue;  // not under their turret
            const std::int64_t gap = edge_gap(u, m);
            const std::int64_t walk = gap > u.attack_range ? (gap - u.attack_range) * 1'000 / speed : 0;
            // (a swing already running lands on whatever I attack now: World::update_attack)
            const std::int64_t swing = u.windup_end_ms && walk == 0 ? u.windup_end_ms : std::max(now_ms + walk, u.attack_ready_ms) + attack_windup_ms(u);  // ([U-765])
            const std::int64_t land = swing + (fly ? isqrt(dist2(u.ux(), u.uy(), m.ux(), m.uy())) * 1'000 / 1'800 : 0);
            const std::int64_t mine = auto_damage_preview(u, m);
            const std::int64_t left = m.hp - incoming(*this, L, u, m, land);
            if (left <= 0) continue;  // gone before my hit
            const std::int64_t value = left - (m.mtype == MinionType::Siege ? mine : 0);  // (the siege minion first)
            // [U-752] a level without last-hit timing hits the nearest; with it, by its chance per minion (a miss: its moment comes too late)
            const bool timed = can(kBotLastHits) && bot_roll(u.id, m.id, 3) < lv.last_hit_pct;
            if (!can(kBotLastHits)) {
                if (!fullest || gap < edge_gap(u, *fullest)) fullest = &m;
                continue;
            }
            if (!timed) {
                if (!fullest || m.hp > fullest->hp) fullest = &m;
                continue;
            }
            if (left <= mine) {
                if (value < best) best = value, last_hit = &m;
            } else if (!soon && m.hp - incoming(*this, L, u, m, land + period) <= mine) {
                soon = &m;
            }
            if (!fullest || m.hp > fullest->hp) fullest = &m;
        }
        // [U-573] two of us in a lane: the one with fewer last hits supports — it leaves the wave to the carry (while
        // the carry is there) and harasses instead
        bool support = false;
        if (u.botm.goal == kGoalLane && now_ms < group_ms && can(kBotTeam))  // ([U-752] a level that plays with its team)
            for (const Unit& a : units)
                if (a.alive && a.kind == UnitKind::Champion && a.team == u.team && a.id != u.id && a.botm.lane == u.botm.lane &&
                    (a.cs > u.cs || (a.cs == u.cs && a.id < u.id)) && dist2(a.ux(), a.uy(), u.ux(), u.uy()) < 1'000LL * 1'000)
                    support = true;
        // [U-752] With a small enemy wave advantage and a stronger laner, hold the wave by taking only last hits.
        const bool freeze = can(kBotWave) && u.botm.goal == kGoalLane && !u.botm.recall_to_shop && now_ms < group_ms &&
                            enemy && hp > hp_pct(*enemy) + 15 && !turret && L.nfoes > L.ally_minions && L.nfoes <= L.ally_minions + 3;
        if (freeze) fullest = nullptr;
        if (support) last_hit = soon = fullest = nullptr;
        if (last_hit) {
            attack(*last_hit);
            return;
        }
        // [U-573] my minions tank their turret: hit it (pushing with the team, or nobody to fight)
        if (turret && !turret_unsafe && vulnerable(*turret) && !soon && (u.botm.goal == kGoalPush || !enemy) && !support) {
            attack(*turret);
            return;
        }
        // [U-573] poke: a damage skill on their champion in reach, with resource to spare (not next to their turret)
        const bool turret_near = turret && dist2(turret->ux(), turret->uy(), u.ux(), u.uy()) < std::int64_t(turrets::kCallForHelpRange + 60) * (turrets::kCallForHelpRange + 60);
        if (enemy && !soon && !turret_near && (u.res_max == 0 || u.res > u.res_max * 2 / 5) && can(kBotCombos))  // ([U-752] a level that pokes)
            for (Slot s : {Slot::Q, Slot::W, Slot::E})
                if (const SkillDef* d = u.skill[std::size_t(s)];
                    d && !d->ultimate && !escape(*d) && (d->kind == SkillKind::Bolt || d->kind == SkillKind::Burst || d->kind == SkillKind::Wave || d->kind == SkillKind::Cone) &&
                    cast_at(s, *enemy))
                    return;
        // trade: their champion walks up to last-hit (or is much lower than me) and my autoattack is ready
        if (enemy && hp >= 40 && now_ms >= u.attack_ready_ms && !soon) {
            int foes_near_me = 0;
            for (int i = 0; i < L.nfoes; ++i) foes_near_me += dist2(L.foes[std::size_t(i)]->ux(), L.foes[std::size_t(i)]->uy(), u.ux(), u.uy()) < 550LL * 550;
            const Unit* their_target = enemy->order.kind == OrderKind::Attack ? find(enemy->order.target) : nullptr;
            const bool farming = their_target && their_target->kind == UnitKind::Minion;
            const int their = hp_pct(*enemy);
            if (edge_gap(u, *enemy) <= u.attack_range + 40 && ((farming && hp + 15 >= their) || hp >= their + 10 || support) && (foes_near_me <= 2 || farming) &&
                !turret_near) {
                attack(*enemy);
                return;
            }
        }
        // clear groups with zone skills when there is resource to spare and nobody to fight
        if (!enemy && fullest) {
            int group = 0;
            for (int i = 0; i < L.nfoes; ++i) group += dist2(L.foes[std::size_t(i)]->ux(), L.foes[std::size_t(i)]->uy(), fullest->ux(), fullest->uy()) < 250LL * 250;
            if (group >= 3 && (u.res_max == 0 || u.res > u.res_max / 2) && can(kBotCombos))
                for (Slot s : {Slot::Q, Slot::W})
                    if (const SkillDef* d = u.skill[std::size_t(s)]; d && (d->kind == SkillKind::Field || d->kind == SkillKind::Cone || d->kind == SkillKind::Burst || d->kind == SkillKind::Wave))
                        if (cast_at(s, *fullest)) break;
        }
        // nothing to last-hit soon: hit the fullest (the low ones stay for last hits) — alone anywhere, with their
        // champion near only one already in my reach (no walking into their wave)
        if (!soon && fullest && (!enemy || edge_gap(u, *fullest) <= u.attack_range)) {
            attack(*fullest);
            return;
        }
        // wait behind my minions, out of their wave: at my reach from the minion I wait for (else their nearest one),
        // on my side of the lane
        const auto& lane = lane_path(u.botm.lane);
        const bool fire = u.team == Team::FireNation;
        const Unit* f = soon;
        if (!f)
            for (int i = 0; i < L.nfoes; ++i)
                if (!f || dist2(L.foes[std::size_t(i)]->ux(), L.foes[std::size_t(i)]->uy(), u.ux(), u.uy()) < dist2(f->ux(), f->uy(), u.ux(), u.uy()))
                    f = L.foes[std::size_t(i)];
        const std::int64_t cx = f->ux(), cy = f->uy();
        std::size_t wi = 0;
        for (std::size_t i = 1; i < lane.size(); ++i)
            if (dist2(cx, cy, lane[i].first * kCellUnits, lane[i].second * kCellUnits) < dist2(cx, cy, lane[wi].first * kCellUnits, lane[wi].second * kCellUnits)) wi = i;
        const std::size_t back_i = fire ? (wi >= 2 ? wi - 2 : 0) : std::min(lane.size() - 1, wi + 2);
        std::int64_t bx = lane[back_i].first * kCellUnits + kCellUnits / 2, by = lane[back_i].second * kCellUnits + kCellUnits / 2;
        if (dist2(cx, cy, bx, by) < 200LL * 200 || dist2(cx, cy, u.ux(), u.uy()) > 2'500LL * 2'500) bx = fx_, by = fy_;
        const Dir back = dir_of(bx - cx, by - cy);
        const std::int64_t keep = u.stats.range == Range::Melee ? 220 : u.attack_range + 30;  // ([U-762] [U-766] melee by the flag)
        const std::int64_t sx = cx + std::int64_t(back.x) * keep / kOne, sy = cy + std::int64_t(back.y) * keep / kOne;
        if (dist2(sx, sy, u.ux(), u.uy()) > 160LL * 160) move_to(sx, sy, 400);
        else if (u.order.kind == OrderKind::Attack) send({.kind = CmdKind::Stop});
        return;
    }
    // push: hit a vulnerable structure when minions are there
    if (turret && !turret_unsafe && vulnerable(*turret)) {
        attack(*turret);
        return;
    }
    if (L.structure && (!turret || !turret_unsafe || !in_turret_reach(*this, *turret, L.structure->ux(), L.structure->uy(), 0))) {
        attack(*L.structure);
        return;
    }
    if (at_goal) return;  // [U-573] hold there until the plan changes
    // walk to the front of my lane: the allied minion furthest along, else the next lane point
    if (now_ms < u.botm.next_path_ms && u.order.kind == OrderKind::Move) return;
    const auto& lane = lane_path(u.botm.lane);
    const bool fire = u.team == Team::FireNation;
    const Unit* front = nullptr;
    int front_wp = -1;
    for (const Unit& o : units)
        // ([final-sim] lane minions only: shrines, courier bodies, deployables, summons and wards are minions with lane 0 and
        // waypoint 0 — for the Earth team the farthest point of the top lane, so its top laners walked to their shrine or courier)
        if (o.alive && o.kind == UnitKind::Minion && !o.still && !o.master && o.team == u.team && o.lane == u.botm.lane) {
            const int prog = fire ? o.lane_wp : int(lane.size()) - 1 - o.lane_wp;
            if (prog > front_wp) {
                front_wp = prog;
                front = &o;
            }
        }
    std::int32_t tx, ty;
    if (front) {
        tx = front->ux() - (fire ? 150 : -150) / 2;
        ty = front->uy() + (fire ? 150 : -150) / 2;
        // [U-573] behind my minions, never ahead of them into an untanked turret
        if (turret && turret_unsafe && in_turret_reach(*this, *turret, tx, ty, 0)) {
            const Dir a = dir_of(std::int64_t(tx) - turret->ux(), std::int64_t(ty) - turret->uy());
            tx = turret->ux() + std::int32_t(std::int64_t(a.x) * (turret->attack_range + 250) / kOne);
            ty = turret->uy() + std::int32_t(std::int64_t(a.y) * (turret->attack_range + 250) / kOne);
        }
    } else {
        // wait at my outer turret
        for (const Unit& o : units)
            if (o.alive && o.kind == UnitKind::Turret && o.team == u.team && o.lane == u.botm.lane &&
                (o.tier == 1 || front_wp < 0)) {
                tx = o.ux() + (fire ? 120 : -120);
                ty = o.uy() - (fire ? 120 : -120);
                move_to(tx, ty, 1'500);
                return;
            }
        const CellPt c = lane[4];
        tx = c.first * kCellUnits;
        ty = c.second * kCellUnits;
    }
    move_to(tx, ty, 1'500);
}

}  // namespace em
