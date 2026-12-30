// [U-690][U-693] (sec-smite) THE SMITE SECTION'S JUNGLE AND OBJECTIVES — every part behind its Mech (game_rules.hpp), every number in
// the data (game/mobs/smite_data.hpp, the Smite block of MonsterDef in monsters.hpp) and the rule values (timers: rule.<key>):
//   bosses   (Mech::SmiteObjectives) the gold boss (Gold Fury; its S6 war / dread kinds), the fire giant (its effigy, its awakened form),
//            the ox-spirit king (Bull Demon King), team gold / XP by the match minute, team buffs, the curse stacks on its fighter, the
//            aggressive charge, Smite 2's vengeful gaze; the moon phases (Mech::MoonPhases): ritual sites, the moon queen, the elder cinder
//   camps    (Mech::SmiteCamps) buff camps (damage, mana, purple, speed, support, two scorpions, void), harpies, the bandit brute; a camp
//            comes back when all of it died; a camp buff falls on the ground when its carrier dies
//   solo     (Mech::SoloObjective) the flame seer (Pyromancer: replaces the giant-side mid harpies, leaves the Rune-Fire Charge) and the
//            totem of the four winds (Totem of Ku: each team fills its own damage meter)
//   props    (Mech::BreakableProps) pots and vases: walked into or touched by a skill, they break and give gold
// [U-693] older eras: the rule legacy_era (with Mech::SmiteLegacy) picks the rows (era_from / era_to) of the same name.
// The map says where (MapDef::smite_spots, props, smite_sites); while these Mechs are on they replace the map's own jungle.
#include <algorithm>
#include <format>

#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
#include "game/mobs/monsters.hpp"
#include "game/mobs/smite_data.hpp"
#include "game/world.hpp"

namespace em {

namespace {
constexpr std::uint32_t kBuffSource = 0x5B00'0000u;  // timed stats of a Smite buff: this + its BuffId (a new one refreshes it)
constexpr std::int64_t kSiteCaptureMs = 25'000, kSiteOpenMs = 90'000;
std::size_t ti(Team t) { return std::size_t(t) & 1; }
Team other(Team t) { return t == Team::FireNation ? Team::EarthNation : Team::FireNation; }
const char* team_name(Team t) { return t == Team::FireNation ? "Fire Nation" : "Earth Nation"; }
std::int32_t minutes_of(std::int64_t ms) { return std::int32_t(ms / 60'000); }
// the Mech a Smite monster belongs to
Mech role_mech(smite::Role r) {
    switch (r) {
        case smite::Role::SoloObj: case smite::Role::Totem: return Mech::SoloObjective;
        case smite::Role::BuffCamp: case smite::Role::Harpy: case smite::Role::MidHarpy: case smite::Role::Rogue: return Mech::SmiteCamps;
        case smite::Role::MoonQueen: case smite::Role::AncientFury: case smite::Role::Imp: return Mech::MoonPhases;
        case smite::Role::Juggernaut: return Mech::SmiteModes;
        default: return Mech::SmiteObjectives;
    }
}
const smite::CampDef* camp_of(std::string_view id) {
    for (const smite::CampDef& c : smite::kCamps)
        if (c.id == id) return &c;
    return nullptr;
}
}  // namespace

// ---------------------------------------------------------------- eras and rows
std::uint8_t World::smite_era() {
    const int v = allows(Mech::SmiteLegacy) ? rule_value(RuleKey::LegacyEra) / 100 : 0;
    return v <= 0 || v >= smite::kNow ? std::uint8_t(smite::kNow) : std::uint8_t(v);
}

// [U-693] A legacy objective relic. A direct target must qualify on its own.
// For a ground click, pick the closest eligible boss at the cursor.
bool World::smite_boss_strike(Unit& u, const ItemDef& d, std::uint32_t target, std::int32_t x, std::int32_t y) {
    if (!allows(Mech::Relics) || !allows(Mech::SmiteLegacy)) return false;
    Unit* picked = nullptr;
    std::int64_t best = 251LL * 251;
    for (Unit& m : units) {
        if (target && target != m.id) continue;
        if (m.kind != UnitKind::Boss || m.team != Team::Neutral || !targetable(m) || !visible_to(u.team, m)) continue;
        if (edge_gap(u, m) > d.prange || m.hp * 100LL > m.stats.health.total() * std::clamp<std::int64_t>(d.pv, 0, 100)) continue;
        if (blocks_effect(m, Block::Death) || m.bailout_until > now_ms) continue;
        const auto dist = dist2(x, y, m.ux(), m.uy());
        if (target || dist < best) picked = &m, best = dist;
    }
    if (!picked) return false;
    lol_execute(&u, *picked);
    return true;
}

int World::smite_mob(std::string_view name) const {
    const std::uint8_t era = smite_era();
    for (std::size_t i = 0; i < kMonsters.size(); ++i)
        if (kMonsters[i].name == name && smite::era_in(era, kMonsters[i].era_from, kMonsters[i].era_to)) return int(i);
    return -1;
}

std::int64_t World::smite_timer(RuleKey k, std::int64_t table_ms) const {
    const std::int32_t v = rule_value(k);
    return v > 0 ? std::int64_t(v) * 10 : table_ms;  // (written in s, kept × 100: × 10 = ms)
}

// ---------------------------------------------------------------- spawning
bool World::smite_jungle() const {
    return !cur_map().smite_spots.empty() && (allows(Mech::SmiteCamps) || allows(Mech::SmiteObjectives) || allows(Mech::SoloObjective));
}

void World::smite_spawn_jungle() {
    const MapDef& m = cur_map();
    auto mid = [](CellPt c) { return std::pair{c.first * kCellUnits + kCellUnits / 2, c.second * kCellUnits + kCellUnits / 2}; };
    smite_spots_.clear();
    if (smite_jungle())
        for (const MonsterSpot& s : m.smite_spots)
            for (int k = 0; k < (s.mirrored ? 2 : 1); ++k) {
                const auto [x, y] = mid(k ? mirror(s.cell) : s.cell);
                smite_spots_.push_back({x, y, s.monster, 0});
            }
    for (std::size_t i = 0; i < smite_spots_.size(); ++i) smite_spawn_at(smite_spots_[i], std::uint16_t(i + 1));
    props_.clear();  // [U-690] pots and vases (they appear at pot_first_s: smite_props_step) ([U-695] only those of the era, where allowed)
    for (const auto& [c, kind] : allows(Mech::BreakableProps) ? m.props : decltype(m.props){})
        for (const CellPt p : {c, mirror(c)}) {
            if (const smite::PropDef& pd = smite::kProps[std::size_t(std::min<int>(kind, smite::kPropKinds - 1))]; !smite::era_in(smite_era(), pd.era_from, pd.era_to)) continue;
            const auto [x, y] = mid(p);
            props_.push_back({x, y, std::uint8_t(std::min<int>(kind, smite::kPropKinds - 1)), smite_timer(RuleKey::PotFirstS, 15'000)});
        }
    sites_.clear();  // ritual / capture sites (opened by the moon phases, or always with capture_sites) ([U-695] only where one of them is on)
    const bool sites = allows(Mech::MoonPhases) || (allows(Mech::SmiteModes) && rule_value(RuleKey::CaptureSites) > 0);
    for (const CellPt c : sites ? m.smite_sites : std::vector<CellPt>{}) {
        const auto [x, y] = mid(c);
        sites_.push_back({x, y, 0, Team::Neutral, false});
    }
    teles_.clear();
    for (const CellPt c : allows(Mech::SmiteTeleporters) ? m.teleporters : std::vector<CellPt>{})  // ([U-695] only where they are on)
        for (int k = 0; k < 2; ++k) {
            const auto [x, y] = mid(k ? mirror(c) : c);
            teles_.push_back({x, y, k ? Team::EarthNation : Team::FireNation});
        }
}

// one spot: a camp (its monsters round it) or a single monster; only what this era has and what its Mech allows
void World::smite_spawn_at(const SmiteSpot& s, std::uint16_t spot) {
    std::array<std::string_view, 3> names{s.what};
    if (const smite::CampDef* c = camp_of(s.what)) names = c->mobs;
    const bool mid_harpy = s.what.starts_with("Mid Harpies");
    for (std::size_t k = 0; k < names.size(); ++k) {
        if (names[k].empty()) continue;
        std::string_view name = names[k];
        int row = smite_mob(name);
        if (row >= 0 && kMonsters[std::size_t(row)].role == smite::Role::Fury) {  // the gold boss's kind (fury_variant, else by era)
            int v = rule_value(RuleKey::FuryVariant) / 100;
            const std::uint8_t era = smite_era();
            if (v == 0) v = era >= smite::kS5 && era <= smite::kS7 ? 4 : 1;
            if (v == 4) v = 1 + int(random() % 3);
            static constexpr std::string_view kFury[] = {"Ember Sovereign", "Ashen Oni", "Primal Cinder Beast"};
            name = kFury[std::size_t(std::clamp(v, 1, 3) - 1)];
            row = smite_mob(name);
            if (row < 0) row = monster_index(name);  // (a kind the era did not have, asked for by the rule)
        }
        if (row < 0) continue;  // not in this era
        const MonsterDef& d = kMonsters[std::size_t(row)];
        if (!allows(role_mech(d.role)) || (d.role == smite::Role::Juggernaut && rule_value(RuleKey::SiegePoints) <= 0)) continue;
        if (d.role == smite::Role::MoonQueen || d.role == smite::Role::AncientFury) continue;  // (they come with their moon phase)
        const std::int32_t off = names.size() > 1 && !names[1].empty() ? 70 : 0;  // camp members side by side
        Unit u = make_monster(name, (s.x + (std::int32_t(k) - 1) * off) * kSub, (s.y + (k == 1 ? off / 2 : 0)) * kSub);
        u.mob = std::int8_t(row);  // (this era's row: make_monster asked smite_mob too, the variant may differ)
        u.smite_camp = spot;
        if (mid_harpy) u.tier = s.what.ends_with("(giant side)") ? 1 : 2;  // (a mid camp; 1: the one the flame seer replaces)
        std::int64_t first = d.first_spawn_ms;
        switch (d.role) {
            case smite::Role::Fury: first = smite_timer(RuleKey::FuryFirstS, first); break;
            case smite::Role::Giant: case smite::Role::OxKing: first = smite_timer(RuleKey::GiantFirstS, first); break;
            case smite::Role::SoloObj: first = smite_timer(RuleKey::SoloObjFirstS, first); break;
            case smite::Role::Totem: first = smite_timer(RuleKey::TotemFirstS, first); break;
            default: break;
        }
        if (d.role == smite::Role::OxKing) first = d.first_spawn_ms;  // (its own window: 2:00 → 15:00)
        place_on_walkable(u);
        u.home_x = u.x, u.home_y = u.y;
        Unit& m = spawn_unit(std::move(u));
        if (first > 0) m.alive = false, m.respawn_ms = first, m.hp = 0;
    }
}

// [U-690] Smite monsters grow with the match minute (hp / attack / defences per minute), not per respawn
void World::smite_monster_stats(Unit& m) {
    if (m.mob < 0) return;
    const MonsterDef& d = kMonsters[std::size_t(m.mob)];
    if (d.role == smite::Role::None) return;
    const std::int32_t mins = minutes_of(now_ms);
    m.stats.health.base += d.hp_per_min * mins;
    m.stats.attack.base += d.attack_per_min * mins;
    m.stats.defence.base = d.defence + d.def_per_min * mins;
    m.stats.elemental_defence.base = d.elemental_defence + d.def_per_min * 2 / 3 * mins;
    m.effigy_up = false, m.vuln_until = 0, m.meter = {}, m.smite_next_ms = 0;
}

// ---------------------------------------------------------------- a Smite monster's own rules (step_monster)
bool World::smite_step_monster(Unit& m) {
    if (m.mob < 0) return false;
    const MonsterDef& d = kMonsters[std::size_t(m.mob)];
    if (d.role == smite::Role::None) return false;
    if (d.meter || d.role == smite::Role::Effigy) {  // the totem / the effigy stand and never fight (nor heal)
        m.aggro = 0, m.order = {};
        return true;
    }
    Unit* t = find(m.aggro);
    // the aggressive charge: a champion in its patience → it leaps at them (Smite 11.48 bosses, the flame seer at body-blockers)
    if (d.charges && now_ms >= m.smite_next_ms) {
        m.smite_next_ms = now_ms + 250;
        if (!t || !t->alive) {
            std::int64_t best = std::int64_t(d.patience / 2) * (d.patience / 2);
            for (const Unit& o : units)
                if (o.alive && o.kind == UnitKind::Champion && !o.master && targetable(o) &&
                    dist2(o.ux(), o.uy(), m.home_x / kSub, m.home_y / kSub) < best)
                    best = dist2(o.ux(), o.uy(), m.home_x / kSub, m.home_y / kSub), m.aggro = o.id;
            t = find(m.aggro);
            if (t && !m.pulled) {
                const Dir to = dir_of(std::int64_t(t->x) - m.x, std::int64_t(t->y) - m.y);
                const std::int64_t gap = isqrt(dist2(t->ux(), t->uy(), m.ux(), m.uy()));
                const std::int64_t go = std::max<std::int64_t>(0, gap - 90);
                if (go > 150) {  // (the pull movement: a boss is never displaced by others, so it is set here)
                    m.pulled = true, m.pull_over = 0, m.pend_wall = false;
                    m.pull_x = m.x + std::int32_t(to.x * go / kOne) * kSub, m.pull_y = m.y + std::int32_t(to.y * go / kOne) * kSub;
                    m.pull_step = 1'400 * kSub / std::int32_t(cfg.tick_hz);
                    m.pend_cc = StatusKind::Slow, m.pend_ms = 1'500, m.pend_val = 30, m.pend_src = m.id, m.pend_sub = 0;
                    m.pend_dmg = m.stats.attack.total() / 100;
                    m.smite_next_ms = now_ms + 12'000;
                }
            }
        }
    }
    // the effigy rises at 85 % (the fire giant): destroyed, the giant takes 15 % more damage for 15 s
    if (d.effigy_pct && !m.effigy_up && m.alive && std::int64_t(m.hp) * 100 < std::int64_t(m.stats.health.total()) * d.effigy_pct) {
        m.effigy_up = true;
        Unit e = make_monster("Ash Effigy", m.home_x + 260 * kSub, m.home_y);
        e.smite_camp = m.smite_camp;
        place_on_walkable(e);
        e.home_x = e.x, e.home_y = e.y;
        units_pending_.push_back(std::move(e));
        add_feed(std::format("The {} raises an Ash Effigy", d.name));
    }
    // the gold boss's curse: a stack every 6 s on the champion it fights (riches: slower, a bounty; war: more damage taken; dread: less dealt)
    if (d.burden != smite::Burden::None && t && t->alive && t->kind == UnitKind::Champion && m.order.kind == OrderKind::Attack) {
        if (m.burden_until == 0 || m.burden_until > now_ms + smite::kBurdenEveryMs) m.burden_until = now_ms + smite::kBurdenEveryMs;  // (the boss's own rhythm)
        if (now_ms >= m.burden_until) {
            m.burden_until = now_ms + smite::kBurdenEveryMs;
            for (Unit& o : units)  // (its channel hits the champions round its target)
                if (o.alive && o.kind == UnitKind::Champion && !o.master && dist2(o.ux(), o.uy(), t->ux(), t->uy()) <= 300LL * 300) {
                    o.burden = std::uint8_t(std::min<int>(smite::kBurdenMax, (o.burden_until > now_ms ? o.burden : 0) + 1));
                    o.burden_kind = std::uint8_t(d.burden), o.burden_until = now_ms + smite::kBurdenMs;
                    if (d.burden == smite::Burden::Riches)
                        add_timed_stat(o, StatKey::MoveSpeedPct, -smite::kBurdenPct * 100, false, std::int32_t(smite::kBurdenMs), smite::kBurdenMax, m.id);
                }
        }
    }
    return false;
}

// ---------------------------------------------------------------- buffs
bool World::smite_has_buff(const Unit& u, std::uint8_t buff) const {
    return std::ranges::any_of(u.sbuffs, [&](const auto& b) { return b.first == buff && b.second > now_ms; });
}

const smite::BuffDef* World::smite_buff_with(const Unit& u, std::int32_t smite::BuffDef::* field) const {
    const smite::BuffDef* best = nullptr;
    for (const auto& [id, until] : u.sbuffs)
        if (until > now_ms && id < smite::kBuffCount && smite::kBuffs[id].*field > 0 && (!best || smite::kBuffs[id].*field > best->*field)) best = &smite::kBuffs[id];
    return best;
}

std::int32_t World::smite_regen_pct(const Unit& u) const {
    std::int32_t pct = 100;
    for (const auto& [id, until] : u.sbuffs)
        if (until > now_ms && id < smite::kBuffCount && (!smite::kBuffs[id].near_towers || std::ranges::any_of(units, [&](const Unit& s) {
                return s.alive && s.kind == UnitKind::Turret && s.team == u.team && dist2(s.ux(), s.uy(), u.ux(), u.uy()) <= 1'200LL * 1'200;
            })))
            pct += smite::kBuffs[id].regen_pct;
    return pct;
}

// a Smite buff on a champion: its timed stats (a new one refreshes), shield, sight, the higher of attack / elemental power
void World::smite_give_buff(Unit& c, std::uint8_t buff, const Unit* from) {
    if (buff == smite::kBuffNone || buff >= smite::kBuffCount || !c.alive || c.kind != UnitKind::Champion) return;
    const smite::BuffDef& b = smite::kBuffs[buff];
    ++uses.smite_buffs;  // [U-695]
    const bool camp = !b.team;
    const std::int32_t ms = camp && rule_value(RuleKey::BuffMs) > 0 ? rule_value(RuleKey::BuffMs) / 100 : b.ms;
    const std::uint32_t src = kBuffSource + buff;
    for (const smite::BuffStat& s : b.stats)  // (a buff that works near own towers only: step_smite gives its stats there, 10 s at a time)
        if (s.key != StatKey::Count && !b.near_towers) add_timed_stat(c, s.key, s.value, s.pct, ms, 1, src);
    if (b.higher_of > 0) {  // Smite 2's strength / intelligence: the higher of the two
        const bool atk = c.stats.attack.total() >= c.stats.elemental_power.total();
        add_timed_stat(c, atk ? StatKey::Attack : StatKey::ElementalPower, b.higher_of, true, ms, 1, src);
    }
    if (b.shield > 0) c.st.add(StatusKind::Shield, now_ms + ms, b.shield + b.shield_lvl * (c.level - 1), c.id);
    if (b.sight) c.tsight = std::max(c.tsight, 1'000), c.tsight_until = std::max(c.tsight_until, now_ms + ms);
    if (b.star_strike) star_strike[ti(c.team)] = true;
    const auto it = std::ranges::find(c.sbuffs, buff, &std::pair<std::uint8_t, std::int64_t>::first);
    if (it != c.sbuffs.end()) it->second = now_ms + ms;
    else c.sbuffs.push_back({buff, now_ms + ms});
    if (buff == smite::kSpeed) c.speed_stacks = 0;
    (void)from;
}

// ---------------------------------------------------------------- deaths
void World::smite_monster_died(Unit& dead, Unit* killer, const std::vector<Unit*>& near, Team kt) {
    if (dead.mob < 0) return;
    const MonsterDef& d = kMonsters[std::size_t(dead.mob)];
    if (d.role == smite::Role::None) return;
    switch (d.role) {  // [U-695] (uses: the bosses)
        case smite::Role::Fury: case smite::Role::Giant: case smite::Role::GiantAwake: case smite::Role::SoloObj: case smite::Role::OxKing:
        case smite::Role::MoonQueen: case smite::Role::AncientFury: ++uses.smite_bosses; break;
        default: break;
    }
    Unit* kc = killer && killer->kind == UnitKind::Champion ? killer : !near.empty() ? near.front() : nullptr;
    const std::int32_t mins = minutes_of(now_ms);
    // the respawn by its rule value (0: the row's own), a camp only when all of it died, a despawn time ends it
    std::int64_t back = d.respawn_ms;
    switch (d.role) {
        case smite::Role::Fury: back = smite_timer(RuleKey::FuryRespawnS, back); break;
        case smite::Role::Giant: case smite::Role::GiantAwake: back = smite_timer(RuleKey::GiantRespawnS, back); break;
        case smite::Role::SoloObj: back = smite_timer(RuleKey::SoloObjRespawnS, back); break;
        case smite::Role::Totem: back = smite_timer(RuleKey::TotemRespawnS, back); break;
        case smite::Role::BuffCamp: {  // [V STEAM] Seasons 1-2: the damage / speed camps 4 min, the mana / purple ones 3 min
            const bool old = smite_era() == smite::kS1;
            back = smite_timer(RuleKey::BuffCampRespawnS, old ? (d.smite_buff == smite::kDamage || d.smite_buff == smite::kSpeed ? 240'000 : 180'000) : back);
            break;
        }
        case smite::Role::Harpy:  // the mid camps 150 s, the back camp 60 s [V FIRE12]; [V STEAM] older: 180 s / 80 s
            back = dead.tier >= 1 ? (smite_era() <= smite::kS4 ? 180'000 : 150'000) : smite_era() <= smite::kS4 ? 80'000 : back;
            break;
        default: break;
    }
    const std::int64_t despawn = d.role == smite::Role::Totem ? smite_timer(RuleKey::TotemUntilS, d.despawn_ms) : d.despawn_ms;
    const bool gone = back <= 0 || (despawn > 0 && now_ms + back >= despawn) || d.role == smite::Role::Effigy || d.role == smite::Role::MoonQueen ||
                      d.role == smite::Role::AncientFury || d.role == smite::Role::Juggernaut;
    if (gone) {
        dead.kind = UnitKind::Minion, dead.respawn_ms = now_ms;  // (gone for good: the cleanup takes it away)
    } else {
        dead.respawn_ms = now_ms + back;
        if (dead.smite_camp) {  // a camp comes back only when all of it died, together
            bool all = true;
            for (const Unit& o : units)
                if (&o != &dead && o.smite_camp == dead.smite_camp && o.mob >= 0 && o.alive && kMonsters[std::size_t(o.mob)].role != smite::Role::Effigy) all = false;
            if (!all) dead.respawn_ms = INT64_MAX / 2;
            else
                for (Unit& o : units)
                    if (o.smite_camp == dead.smite_camp && !o.alive && o.mob >= 0 && o.respawn_ms == INT64_MAX / 2) o.respawn_ms = dead.respawn_ms;
        }
        // the giant wakes: its next life is the awakened colossus (giant_enhanced_s; Smite 2: the 4th moon phase)
        if (d.role == smite::Role::Giant) {
            const std::int64_t moon = rule_value(RuleKey::MoonEveryS) * 10;
            const std::int64_t wake = smite_timer(RuleKey::GiantEnhancedS, smite_era() == smite::kNow && moon > 0 && allows(Mech::MoonPhases) ? moon * 4
                                                                         : smite_era() >= smite::kY9 ? 1'800'000 : 1'500'000);
            if (const int awake = smite_mob("Awakened Colossus"); awake >= 0 && dead.respawn_ms >= wake) {
                dead.mob = std::int8_t(awake), dead.name = "Awakened Colossus";
            }
        }
        if (d.role == smite::Role::Fury && rule_value(RuleKey::FuryVariant) / 100 != 1) {  // a random kind every time (S6, or the rule)
            const int v = rule_value(RuleKey::FuryVariant) / 100;
            const std::uint8_t era = smite_era();
            if (v == 4 || (v == 0 && era >= smite::kS5 && era <= smite::kS7)) {
                static constexpr std::string_view kFury[] = {"Ember Sovereign", "Ashen Oni", "Primal Cinder Beast"};
                const std::string_view n = kFury[random() % 3];
                const int r = smite_mob(n) >= 0 ? smite_mob(n) : monster_index(n);
                if (r >= 0) dead.mob = std::int8_t(r), dead.name = std::string(n);
            }
        }
    }
    if (kt == Team::Neutral) return;
    const Team foe = other(kt);
    // team gold / XP (every champion of the team, alive or dead), growing by the minute up to its max
    const std::int32_t gold = std::min(d.team_gold_max > 0 ? d.team_gold_max : INT32_MAX, d.team_gold + d.team_gold_per_min * mins);
    std::int64_t xp = std::min(d.team_xp_max > 0 ? d.team_xp_max : INT32_MAX, d.team_xp + d.team_xp_per_min * mins);
    if (d.meter && smite_era() == smite::kNow) {  // [V S2MAP] Smite 2's totem: up to 100 XP to each team, split by its damage
        const std::int64_t sum = std::max<std::int64_t>(1, std::int64_t(dead.meter[0]) + dead.meter[1]);
        for (Unit& c : units)
            if (c.kind == UnitKind::Champion && !c.master && c.team != Team::Neutral) reward(c, dead, 0, 100 * dead.meter[ti(c.team)] / sum);
        xp = 0;
    }
    if (gold > 0 || xp > 0)
        for (Unit& c : units)
            if (c.kind == UnitKind::Champion && !c.master && c.team == kt) reward(c, dead, gold, xp);
    // the buff: the team's (alive) or the killer's
    if (d.smite_buff) {
        const smite::BuffDef& b = smite::kBuffs[d.smite_buff];
        if (b.team) {
            for (Unit& c : units)
                if (c.kind == UnitKind::Champion && !c.master && c.team == kt && c.alive) smite_give_buff(c, d.smite_buff, &dead);
            add_feed(std::format("The {} receive {} ({} s)", team_name(kt), b.name, b.ms / 1'000));
        } else if (kc) {
            smite_give_buff(*kc, d.smite_buff, &dead);
        }
        if (d.smite_buff == smite::kFuryStructures) fury_ward_until[ti(kt)] = now_ms + b.ms;
    }
    // the speed buff grows with jungle kills / assists
    for (Unit* c : near)
        if (c && smite_has_buff(*c, smite::kSpeed) && c->speed_stacks < smite::kBuffs[smite::kSpeed].speed_stacks) {
            ++c->speed_stacks;
            const auto it = std::ranges::find(c->sbuffs, std::uint8_t(smite::kSpeed), &std::pair<std::uint8_t, std::int64_t>::first);
            add_timed_stat(*c, StatKey::MoveSpeedPct, smite::kBuffs[smite::kSpeed].speed_kill, false, std::int32_t(it->second - now_ms),
                           std::uint8_t(smite::kBuffs[smite::kSpeed].speed_stacks), kBuffSource + 100);
        }
    switch (d.role) {
        case smite::Role::Fury:
            if (d.burden == smite::Burden::War) {  // [V DIG6] the next wave of every lane: +75 % damage, +30 % HP, +50 / +60 defences
                oni_wave[ti(kt)] = true;
                add_feed(std::format("The Ashen Oni's war cry: the next {} minions are empowered", team_name(kt)));
            } else if (d.burden == smite::Burden::Dread) {  // [V DIG6] +7 % damage to jungle monsters a stack (3), 7 % less from them
                primal_stacks[ti(kt)] = std::uint8_t(std::min(3, primal_stacks[ti(kt)] + 1));
                add_feed(std::format("The {} carry the Primal Cinder Beast's dread ({} / 3)", team_name(kt), int(primal_stacks[ti(kt)])));
            }
            if (smite_era() == smite::kNow) vengeant[ti(kt)] = std::uint8_t(std::min(3, vengeant[ti(kt)] + 1));  // [V S2MAP] Vengeant Gaze
            break;
        case smite::Role::OxKing:
            if (lane_count() == 1) towers_off_until[ti(foe)] = now_ms + 30'000;  // [V DIGMODE] Joust: the enemy tower and phoenix stop shooting
            break;
        case smite::Role::AncientFury:  // [V S2MAP] the enemy's front-most structures: weaker and hurt (since June 2026)
            struct_weak_until[ti(foe)] = now_ms + 90'000;
            for (int lane = 0; lane < lane_count(); ++lane) {
                Unit* front = nullptr;
                for (Unit& s : units)
                    if (s.alive && s.team == foe && s.kind == UnitKind::Turret && s.lane == lane && s.tier >= 1 && s.tier <= 3 && (!front || s.tier < front->tier)) front = &s;
                if (front) front->hp = std::max(1, front->hp - front->stats.health.total() / 10);
            }
            add_feed(std::format("The Elder Cinder's fury weakens the {}'s front structures", team_name(foe)));
            break;
        case smite::Role::Effigy:  // the giant takes 15 % more damage for 15 s
            for (Unit& g : units)
                if (g.alive && g.smite_camp == dead.smite_camp && g.kind == UnitKind::Boss) g.vuln_until = now_ms + 15'000;
            break;
        case smite::Role::Imp:  // [V S2MAP] a fire imp: +1 of the higher of strength / intelligence for good
            if (kc) ++kc->imp_stacks, recompute_stats(*kc);
            break;
        case smite::Role::Juggernaut:  // [U-693] Siege: a golem of the killers joins their next wave
            golems[ti(kt)] = std::uint8_t(golems[ti(kt)] + 1);
            add_feed(std::format("The {} claim the Siege Golem: it marches with their next wave", team_name(kt)));
            break;
        case smite::Role::SoloObj:  // [V CA2] the Rune-Fire Charge falls where it died
            if (d.drops_bomb)
                if (const int bomb = item_index("Rune-Fire Charge"); bomb >= 0) drop_pickup(0, std::int16_t(bomb), 1, dead.ux(), dead.uy());
            break;
        default: break;
    }
    if (rule_value(RuleKey::SiegePoints) > 0 && allows(Mech::SmiteModes))  // [U-693] Siege: camps give points toward a golem
        siege_points[ti(kt)] += d.boss ? 25 : 5;
    if (d.boss) add_feed(std::format("The {} slew the {}", team_name(kt), d.name));
}

void World::smite_champion_died(Unit& dead, Unit* killer, Team kt) {
    // the curse of riches: its bounty to the killer (20 gold a stack)
    if (dead.burden && dead.burden_until > now_ms && dead.burden_kind == std::uint8_t(smite::Burden::Riches) && killer && killer->kind == UnitKind::Champion)
        reward(*killer, dead, smite::kBurdenGold * dead.burden, 0);
    dead.burden = 0, dead.burden_until = 0, dead.speed_stacks = 0;
    // a carried camp buff falls on the ground (anyone may take it: rule buff_drop_ms)
    for (const auto& [id, until] : dead.sbuffs)
        if (until > now_ms && id < smite::kBuffCount && smite::kBuffs[id].drops && rule_value(RuleKey::BuffDropMs) > 0) {
            drop_pickup(6, std::int16_t(id), 0, dead.ux() + std::int32_t(pickups.size() % 3) * 30 - 30, dead.uy());
        }
    dead.sbuffs.clear();
    dead.shop_open = true;  // (fountain_shop: after a death you may shop again)
    if (!allows(Mech::SmiteModes) || kt == Team::Neutral) return;
    if (rule_value(RuleKey::Tickets) > 0) {  // Arena-like: a champion kill takes tickets; every N kills a siege beast
        tickets[ti(dead.team)] -= rule_value(RuleKey::TicketPerGod) / 100;
        if (const int every = rule_value(RuleKey::SiegeMinionEvery) / 100; every > 0 && ++siege_kills[ti(kt)] % every == 0) siege_beasts[ti(kt)] = std::uint8_t(siege_beasts[ti(kt)] + 1);
    }
    if (rule_value(RuleKey::CaptureSites) > 0) capture_points[ti(dead.team)] -= 10;  // Domination-like: a kill costs 10 points
    if (rule_value(RuleKey::SiegePoints) > 0) siege_points[ti(kt)] += 10;
}

void World::smite_minion_died(Unit& dead, Team kt) {
    if (!allows(Mech::SmiteModes) || kt == Team::Neutral || dead.team == kt) return;
    if (rule_value(RuleKey::Tickets) > 0) tickets[ti(dead.team)] -= rule_value(RuleKey::TicketPerMinion) / 100;
    if (rule_value(RuleKey::SiegePoints) > 0) siege_points[ti(kt)] += 1;
}

// ---------------------------------------------------------------- the totem's meters (apply_hit): each team fills its own
bool World::smite_meter_hit(Unit* src, Unit& dst, std::int32_t hund) {
    if (dst.mob < 0 || !kMonsters[std::size_t(dst.mob)].meter || !src || src->team == Team::Neutral || !dst.alive) return false;
    const Team t = src->master ? (find(src->master) ? find(src->master)->team : src->team) : src->team;
    std::int32_t& m = dst.meter[ti(t)];
    m += hund;
    const std::int32_t max = dst.stats.health.total();
    dst.hp = std::max(1, max - std::max(dst.meter[0], dst.meter[1]));
    dst.last_hurt_ms = now_ms;
    if (m >= max) on_kill(src, dst);
    return true;
}

// ---------------------------------------------------------------- Star Strike (the moon queen): skill hits strike again
void World::smite_skill_hit(Unit& owner, Unit& o, std::int32_t dealt) {
    if (owner.team == Team::Neutral || !star_strike[ti(owner.team)] || dealt <= 0 || o.team == owner.team || !allows(Mech::MoonPhases)) return;
    strikes_.push_back({owner.id, o.id, now_ms + 600, std::max(1, dealt * 25 / 100), SubElement::Physical, false});
}

// ---------------------------------------------------------------- every tick
void World::step_smite() {
    if (!smite_started_) {  // the start: rule values for gold / level, tickets, capture points
        smite_started_ = true;
        const std::int32_t gold = rule_value(RuleKey::StartGold) / 100, level = rule_value(RuleKey::StartLevel) / 100;
        for (Unit& c : units)
            if (c.kind == UnitKind::Champion) {
                if (gold > 0) c.gold = gold;
                while (level > 1 && c.level < level) give_xp(c, 100);
            }
        if (allows(Mech::SmiteModes)) {
            tickets.fill(rule_value(RuleKey::Tickets) / 100);
            capture_points.fill(rule_value(RuleKey::CaptureSites) / 100);
            if (capture_points[0] > 0)
                for (SmiteSite& s : sites_) s.open = true;
        }
    }
    const bool second = tick % cfg.tick_hz == 0;
    for (Unit& c : units) {
        if (c.kind != UnitKind::Champion || !c.alive) continue;
        if (!c.sbuffs.empty()) {
            std::erase_if(c.sbuffs, [&](const auto& b) { return b.second <= now_ms; });
            if (second)
                if (const smite::BuffDef* b = smite_buff_with(c, &smite::BuffDef::heal_pm))  // regeneration buffs (‰ of max health a second)
                    heal(c, std::int32_t(std::int64_t(c.stats.health.total()) * b->heal_pm / 1'000), nullptr);
        }
        if (c.burden && c.burden_until <= now_ms) c.burden = 0;
        if (second)  // [V FIRE12] the totem's gust: near an own tower (it stays 10 s after leaving)
            for (const auto& [id, until] : c.sbuffs)
                if (until > now_ms && smite::kBuffs[id].near_towers &&
                    std::ranges::any_of(units, [&](const Unit& s) { return s.alive && s.kind == UnitKind::Turret && s.team == c.team && dist2(s.ux(), s.uy(), c.ux(), c.uy()) <= 1'200LL * 1'200; }))
                    for (const smite::BuffStat& s : smite::kBuffs[id].stats)
                        if (s.key != StatKey::Count) add_timed_stat(c, s.key, s.value, s.pct, 10'000, 1, kBuffSource + id);
        if (c.aim_until && c.aim_until <= now_ms) c.aim_until = 0;
        // fountain_shop: leaving the base closes the shop until the next death
        if (c.shop_open && rule_value(RuleKey::FountainShop) > 0 && now_ms > 5'000 && !in_base(c)) c.shop_open = false;
    }
    // a phoenix that came back regenerates to 70 %; the titan regenerates out of a fight (by its standing phoenixes) [V FIRE12]
    // ([U-742] the titan by the nexus part too, unless the part gives the nexus its own regeneration: match.cpp)
    const bool titan_heals = titan_rules() && !rule_value(RuleKey::NexusRegen);
    if (second && (allows(Mech::SmiteStructures) || titan_heals))
        for (Unit& s : units) {
            if (!s.alive) continue;
            if (s.kind == UnitKind::Inhibitor && s.phoenix_back && allows(Mech::SmiteStructures)) {
                const std::int32_t to = s.stats.health.total() * smite::kPhoenixRegenToPct / 100;
                s.hp = std::min(to, s.hp + s.stats.health.total() / 50);
                if (s.hp >= to) s.phoenix_back = false;
            }
            if (s.kind == UnitKind::Nexus && titan_heals && now_ms - s.last_hurt_ms > 8'000 && s.hp < s.stats.health.total()) {
                int phoenixes = 0;
                for (const Unit& p : units) phoenixes += p.alive && p.team == s.team && p.kind == UnitKind::Inhibitor;
                s.hp = std::min(s.stats.health.total(), s.hp + smite::kTitanRegenPerPhoenix * std::max(1, phoenixes));
            }
        }
    // Star Strike's second hits
    for (std::size_t i = 0; i < strikes_.size();)
        if (strikes_[i].at <= now_ms) {
            const Strike s = strikes_[i];
            strikes_.erase(strikes_.begin() + std::ptrdiff_t(i));
            Unit* src = find(s.src);
            if (Unit* dst = find(s.dst); dst && dst->alive) {
                dmg_tag_ = {DmgFrom::Skill};
                dmg_type_ = 1;  // (true damage: the first hit was already mitigated)
                deal_damage(src, *dst, s.dmg, s.sub, s.physical, false);
                dmg_type_ = 0, dmg_tag_ = {};
            }
        } else {
            ++i;
        }
    // dropped camp buffs: walked over = taken; they fade after buff_drop_ms
    const std::int64_t drop_ms = rule_value(RuleKey::BuffDropMs) / 100;
    for (std::size_t i = 0; i < pickups.size();) {
        Pickup& p = pickups[i];
        if (p.kind != 6) { ++i; continue; }
        bool taken = now_ms - p.ms > drop_ms;
        for (Unit& c : units)
            if (!taken && c.alive && c.kind == UnitKind::Champion && !c.master && dist2(c.ux(), c.uy(), p.x, p.y) <= std::int64_t(kPickupReach) * kPickupReach) {
                smite_give_buff(c, std::uint8_t(p.what), nullptr);
                add_feed(std::format("{} takes the fallen {}", c.name, smite::kBuffs[std::size_t(std::clamp<int>(p.what, 0, smite::kBuffCount - 1))].name));
                taken = true;
            }
        if (taken) pickups.erase(pickups.begin() + std::ptrdiff_t(i));
        else ++i;
    }
    // the flame seer takes the giant-side mid harpies' place for good; the ox-spirit king / the totem leave at their time
    if (second)
        for (Unit& m : units) {
            if (m.mob < 0 || m.kind == UnitKind::Champion) continue;
            const MonsterDef& d = kMonsters[std::size_t(m.mob)];
            if (d.role == smite::Role::None) continue;
            const bool seer_time = m.tier == 1 && d.role == smite::Role::Harpy && allows(Mech::SoloObjective) && smite_mob("Flame Seer") >= 0 &&
                                   now_ms >= smite_timer(RuleKey::SoloObjFirstS, kMonsters[std::size_t(smite_mob("Flame Seer"))].first_spawn_ms);
            const std::int64_t despawn = d.role == smite::Role::Totem ? smite_timer(RuleKey::TotemUntilS, d.despawn_ms) : d.despawn_ms;
            const bool late = despawn > 0 && now_ms >= despawn && (!m.alive || now_ms - m.last_hurt_ms > 5'000);
            if ((seer_time || late) && (m.alive || m.respawn_ms > now_ms)) {
                m.alive = false, m.hp = 0, m.kind = UnitKind::Minion, m.respawn_ms = now_ms;  // (gone for good)
                if (late && d.boss) add_feed(std::format("The {} leaves the field", d.name));
            }
        }
    smite_props_step();
    smite_sites_step();
    smite_moon_step();
    // modes: tickets (Arena-like), Domination-like points, siege points → golems; minions at the enemy portal cost tickets
    if (allows(Mech::SmiteModes)) {
        if (rule_value(RuleKey::Tickets) > 0)
            for (Unit& m : units) {
                if (!m.alive || m.kind != UnitKind::Minion || m.still || m.master || m.team == Team::Neutral) continue;
                const CellPt nx = m.team == Team::FireNation ? cur_map().away.core(cur_map().nexus) : cur_map().nexus;  // (the enemy's portal: its titan)
                if (dist2(m.ux(), m.uy(), nx.first * kCellUnits, nx.second * kCellUnits) <= 1'200LL * 1'200) {
                    tickets[ti(other(m.team))] -= m.name == "Stone Ox" ? 10 : 1;  // [V DIGMODE] a minion through the portal: 1, the siege beast 10
                    m.alive = false, m.hp = 0, m.respawn_ms = now_ms;
                }
            }
        if (const std::int32_t need = rule_value(RuleKey::SiegePoints) / 100; need > 0)
            for (std::size_t t = 0; t < 2; ++t)
                while (siege_points[t] >= need) siege_points[t] -= need, golems[t] = std::uint8_t(golems[t] + 1);
        if (second && capture_points[0] > 0)  // Domination-like: each held site costs the other side a point a second
            for (const SmiteSite& s : sites_)
                if (s.owner != Team::Neutral) --capture_points[ti(other(s.owner))];
        const bool by_tickets = rule_value(RuleKey::Tickets) > 0, by_points = rule_value(RuleKey::CaptureSites) > 0;
        for (std::size_t t = 0; t < 2 && !over; ++t)
            if ((by_tickets && tickets[t] <= 0) || (by_points && capture_points[t] <= 0)) {
                over = true;
                winner = t == 0 ? Team::EarthNation : Team::FireNation;
                add_feed(winner == Team::FireNation ? "FIRE NATION WINS" : "EARTH NATION WINS");
            }
    }
}

// ---------------------------------------------------------------- pots and vases
void World::smite_props_step() {
    const bool on = allows(Mech::BreakableProps);
    if (!on) {
        std::erase_if(pickups, [](const Pickup& p) { return p.kind == 5; });
        return;
    }
    // (re)appear
    for (std::size_t i = 0; i < props_.size() && i < 255; ++i) {
        SmiteProp& p = props_[i];
        if (p.back_ms > 0 && now_ms >= p.back_ms) {
            p.back_ms = 0;
            drop_pickup(5, p.kind, 0, p.x, p.y);
            pickups.back().spot = std::uint8_t(i);
        }
    }
    // broken by walking into it or by a skill touching it: gold to the breaker
    for (std::size_t i = 0; i < pickups.size();) {
        const Pickup& p = pickups[i];
        if (p.kind != 5) { ++i; continue; }
        const smite::PropDef& pd = smite::kProps[std::size_t(std::clamp<int>(p.what, 0, smite::kPropKinds - 1))];
        const Circle body{p.x, p.y, pd.radius};
        Unit* by = nullptr;
        for (Unit& c : units)
            if (c.alive && c.kind == UnitKind::Champion && !c.master && touches(hitbox(c), body)) by = &c;
        if (!by)
            for (const Effect& e : fx)
                if (!e.dead && e.arm_ms <= now_ms && e.kind != FxKind::TowerShot && e.kind != FxKind::Dropped && e.team != Team::Neutral)
                    if (Unit* o = find(e.owner); o && o->kind == UnitKind::Champion && touches(shape_of(e), body)) by = o;
        if (!by) { ++i; continue; }
        smite_break_pot(i, *by);
    }
}

// [U-695] a pot breaks (walked into, a skill, an autoattack): gold to the breaker, its shards fall, it comes back later
void World::smite_break_pot(std::size_t i, Unit& by) {
    const Pickup p = pickups[i];
    const smite::PropDef& pd = smite::kProps[std::size_t(std::clamp<int>(p.what, 0, smite::kPropKinds - 1))];
    pickups.erase(pickups.begin() + std::ptrdiff_t(i));
    ++uses.pots;
    Unit at;  // (where the gold shows)
    at.x = p.x * kSub, at.y = p.y * kSub;
    reward(by, at, std::max(1, rule_value(RuleKey::PotGold) / 100 * pd.gold_pct / 100), 0);
    wall_breaks.push_back({std::int16_t(p.x / kCellUnits), std::int16_t(p.y / kCellUnits), 0, 0, std::uint8_t(Wall::Stone), now_ms});  // (its shards fall)
    if (p.spot < props_.size()) {
        const std::int32_t again = rule_value(RuleKey::PotRespawnS);
        props_[p.spot].back_ms = again > 0 ? now_ms + std::int64_t(again) * 10 : INT64_MAX / 2;
    }
}

// [U-695] a melee swing at the air (the aimed autoattack, smite_free_shot): every pot it reaches in front of the champion breaks
void World::smite_swing_pots(Unit& u) {
    if (!allows(Mech::BreakableProps)) return;
    const std::int64_t ax = std::int64_t(u.aim_x) - u.ux(), ay = std::int64_t(u.aim_y) - u.uy();
    for (std::size_t i = 0; i < pickups.size();) {
        const Pickup& p = pickups[i];
        const std::int64_t px = p.x - u.ux(), py = p.y - u.uy(), r = u.attack_range + smite::kProps[std::size_t(std::clamp<int>(p.what, 0, smite::kPropKinds - 1))].radius + 40;
        if (p.kind == 5 && px * px + py * py <= r * r && px * ax + py * ay >= 0) smite_break_pot(i, u);
        else ++i;
    }
}

// ---------------------------------------------------------------- ritual / capture sites
void World::smite_sites_step() {
    if (sites_.empty() || tick % 4 != 0) return;
    const std::int64_t step_ms = 4'000 / std::int64_t(cfg.tick_hz);
    for (SmiteSite& s : sites_) {
        if (!s.open) continue;
        int n[2] = {};
        for (const Unit& c : units)
            if (c.alive && c.kind == UnitKind::Champion && !c.master && c.team != Team::Neutral && dist2(c.ux(), c.uy(), s.x, s.y) <= std::int64_t(smite::kSiteRadius) * smite::kSiteRadius)
                ++n[ti(c.team)];
        if ((n[0] > 0) == (n[1] > 0)) continue;  // nobody, or both: it holds
        const int side = n[0] > 0 ? 0 : 1, count = n[side];
        // [V S2MAP] ~12 – 25 s, faster with more teammates
        const std::int32_t gain = std::int32_t(1'000 * step_ms * (100 + 25 * (count - 1)) / 100 / kSiteCaptureMs);
        s.prog = std::clamp(s.prog + (side == 0 ? -gain : gain), -1'000, 1'000);
        const Team t = side == 0 ? Team::FireNation : Team::EarthNation;
        if (std::abs(s.prog) < 1'000 || s.owner == t) continue;
        s.owner = t;
        if (capture_points[0] > 0) {  // Domination-like: it stays theirs until pushed back
            add_feed(std::format("The {} capture a site", team_name(t)));
            continue;
        }
        // a moon phase's ritual site: shards (+20, the team at most 75) and team gold (+20 a phase, at most 150), then it closes
        s.open = false, s.prog = 0, s.owner = Team::Neutral;
        shards[ti(t)] = std::min(75, shards[ti(t)] + 20);
        const std::int32_t gold = std::min(150, 20 * std::max<int>(1, moon_phase));
        for (Unit& c : units)
            if (c.kind == UnitKind::Champion && !c.master && c.team == t) {
                Unit at;
                at.x = s.x * kSub, at.y = s.y * kSub;
                reward(c, at, gold, 0);
                recompute_stats(c);  // (the shards' power: section_stats)
            }
        add_feed(std::format("The {} complete a Moon Shrine ritual (+20 moon shards, {} / 75)", team_name(t), shards[ti(t)]));
    }
}

// ---------------------------------------------------------------- Smite 2 moon phases (every moon_every_s): sites, queen, elder cinder, rage
void World::smite_moon_step() {
    const std::int64_t every = std::int64_t(rule_value(RuleKey::MoonEveryS)) * 10;
    if (every <= 0 || !allows(Mech::MoonPhases) || smite_era() != smite::kNow || tick % cfg.tick_hz != 0) return;
    const std::uint8_t phase = std::uint8_t(std::min<std::int64_t>(60, now_ms / every));
    if (phase == moon_phase) {
        for (SmiteSite& s : sites_)  // a ritual site closes again after 90 s
            if (s.open && capture_points[0] <= 0 && now_ms - std::int64_t(moon_phase) * every > kSiteOpenMs) s.open = false, s.prog = 0;
        return;
    }
    moon_phase = phase;
    if (capture_points[0] <= 0)
        for (SmiteSite& s : sites_) s.open = true, s.prog = 0, s.owner = Team::Neutral;
    add_feed(std::format("Moon-Spirit Phase {}: the Moon Shrines open", int(phase)));
    const std::string_view boss = phase == 2 ? "Moon-Spirit Queen" : phase == 3 ? "Elder Cinder" : "";
    for (const SmiteSpot& s : smite_spots_) {  // phase 2: the queen in the giant pit, phase 3: the elder cinder in the fury pit
        const int row = smite_mob(s.what);
        if (row < 0) continue;
        const smite::Role r = kMonsters[std::size_t(row)].role;
        if (!boss.empty() && ((boss == "Moon-Spirit Queen" && r == smite::Role::Giant) || (boss == "Elder Cinder" && r == smite::Role::Fury))) {
            Unit q = make_monster(boss, (s.x + 220) * kSub, s.y * kSub);
            place_on_walkable(q);
            q.home_x = q.x, q.home_y = q.y;
            smite_monster_stats(q);
            q.hp = q.stats.health.total();
            units_pending_.push_back(std::move(q));
            add_feed(std::format("The {} appears", boss));
        }
    }
    if (phase == 4)  // the 4th phase: the giant wakes now if it stands idle (else at its respawn)
        for (Unit& g : units)
            if (g.alive && g.mob >= 0 && kMonsters[std::size_t(g.mob)].role == smite::Role::Giant && !g.aggro)
                if (const int awake = smite_mob("Awakened Colossus"); awake >= 0) {
                    g.mob = std::int8_t(awake), g.name = "Awakened Colossus";
                    apply_monster_growth(g);
                    g.hp = g.stats.health.total();
                    add_feed("The Magma Colossus awakens");
                }
}

}  // namespace em
