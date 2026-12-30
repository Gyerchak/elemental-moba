// [U-691][U-693] [sec-modes] LEAGUE MODES AS SYSTEMS — the simulation of the mode blocks (their numbers: match/modes.hpp,
// mode_rules(); the research behind them: work/…/research/lol-modes.md). Every block acts only where its Mech is allowed
// (allow.<name>) AND its numbers / objects are set (a preset sets them), so nothing here changes a normal match. One place per
// block; the Arena blocks (bouts, the Circle of Flame, battle objects, charms, forges, the Avatar Scroll) are in lol_arena.cpp.
// Shown names are elemental; the League originals only in these comments.
#include <algorithm>
#include <charconv>
#include <format>
#include <limits>

#include "game/content.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/loadout/aspects.hpp"  // [U-699] bot_classic_loadout
#include "game/mobs/monsters.hpp"
#include "game/mobs/rules.hpp"
#include "game/skills/summoners.hpp"
#include "game/world.hpp"
#include "game/loadout/classic_hooks.hpp"

namespace em {

namespace {
constexpr std::int32_t kCapFull = 1'000'000;  // a capture's progress when done

constexpr void reset_capture(ModeObj& point) {
    point.progress = 0;
    point.fraction = 0;
    point.period_ms = 0;
    point.toward = Team::Neutral;
}

// Carry sub-point progress across changes in team size and contested ticks.
// A negative rate unwinds exactly the progress a positive rate contributed.
constexpr void advance_capture(ModeObj& point, int hz, int period_ms, int speed_pct) {
    if (speed_pct == 0 || period_ms <= 0) return;
    if (point.period_ms && point.period_ms != period_ms)
        point.fraction = point.fraction * period_ms / point.period_ms;
    point.period_ms = period_ms;
    const auto denominator = 100LL * hz * period_ms;
    const auto scaled = point.fraction + 1'000LL * kCapFull * speed_pct;
    const auto whole = scaled / denominator - (scaled % denominator < 0);
    point.fraction = scaled - whole * denominator;
    point.progress += std::int32_t(whole);
    if (point.progress <= 0 && speed_pct < 0) reset_capture(point);
}

constexpr void sync_capture(const ModeObj& point, Unit& body) {
    body.res = point.progress / 100;
    body.level = std::uint16_t(team_index(point.toward) + 1);
}

static_assert([] {
    for (int hz : {16, 60, 128, 256}) {
        for (int rate : {100, 150, 190}) {
            ModeObj point;
            const int ticks = (900 * hz + rate - 1) / rate;
            for (int i = 1; i < ticks; ++i) advance_capture(point, hz, 9000, rate);
            if (point.progress >= kCapFull) return false;
            advance_capture(point, hz, 9000, rate);
            if (point.progress < kCapFull) return false;
        }
    }
    ModeObj point;
    point.toward = Team::FireNation;
    for (int i = 0; i < 10; ++i) advance_capture(point, 128, 9000, 150);
    const auto before = point.fraction;
    advance_capture(point, 128, 9000, 0);
    if (point.fraction != before) return false;
    for (int i = 0; i < 15; ++i) advance_capture(point, 128, 9000, -100);
    return !point.progress && !point.fraction && point.toward == Team::Neutral;
}());

constexpr std::int64_t kForever = std::numeric_limits<std::int64_t>::max() / 4;
std::int32_t cell_mid_units(int c) { return c * kCellUnits + kCellUnits / 2; }
bool champ_alive(const Unit& u) { return u.kind == UnitKind::Champion && u.alive && !u.master && !u.clone; }
std::int64_t d2(const Unit& a, std::int32_t x, std::int32_t y) { return dist2(a.ux(), a.uy(), x, y); }
// Compare sub-unit positions before rounding. A half-unit outside the
// eastern edge must be rejected just as it is on the western edge.
constexpr std::int64_t objective_distance(std::int32_t x, std::int32_t y, int cx, int cy) {
    return dist2(x, y, std::int64_t(cx) * kSub, std::int64_t(cy) * kSub);
}
static_assert(objective_distance(1400 * kSub + 1, 0, 1000, 0) == objective_distance(600 * kSub - 1, 0, 1000, 0));
MB obj_block(ModeObjKind k) {
    switch (k) {
        case ModeObjKind::Point: case ModeObjKind::Altar: return MB::Capture;
        case ModeObjKind::Heal: case ModeObjKind::Speed: case ModeObjKind::Wisp: case ModeObjKind::Core: return MB::Pads;
        case ModeObjKind::Lotus: case ModeObjKind::Cone: case ModeObjKind::Pillar: case ModeObjKind::Gate: case ModeObjKind::Cannon: return MB::Battle;
        case ModeObjKind::Forge: return MB::Augments;
        case ModeObjKind::Pup: return MB::Pups;
        case ModeObjKind::Pit: return MB::Rounds;
        case ModeObjKind::Spawn: return MB::Match;
        case ModeObjKind::Claim: return MB::Ascension;
        case ModeObjKind::Well: return MB::Star;
        case ModeObjKind::MistGate: return MB::Economy;
        case ModeObjKind::Count: break;
    }
    return MB::Match;
}
}  // namespace

bool mode_item_allowed(const ItemDef& d) {  // [sec-modes] shop.deny / shop.allow: item names, comma separated
    if (league_combat() && d.section != kItemSecLeague) return false;
    if (!mode_on(MB::Economy) && !(league_combat() && !mode_rules().shop_allow.empty())) return !d.mode_only;  // ([U-699] a mode's own item: only where its mode lists it)
    const ModeRules& m = mode_rules();
    if (d.mode_only && !name_listed(m.shop_extra, d.name)) return false;
    if (m[MK::NoWards] && !d.mode_only && (d.ward || d.active == ItemActive::Ward || d.active == ItemActive::SentryWard || d.active == ItemActive::Sweep ||
                                           d.active == ItemActive::Reveal))
        return false;  // [U-699] Twisted Treeline: "no wards or ward items available"
    if (!m.shop_deny.empty() && name_listed(m.shop_deny, d.name)) return false;
    return m.shop_allow.empty() || name_listed(m.shop_allow, d.name) || d.mode_only;
}

// [leftovers] the parts this match uses are the game key loadout.parts (pick.loadout is its alias): match_loadout clears the others; a bot
// that is left with none of them gets the old pages of its class (where those parts are on)
Loadout mode_loadout(Loadout l, int champ, bool bot) {
    if (const auto era = rune_era(); era && (bot || l.league.era != era) && champ >= 0 && champ < int(champions().size()))
        l.league = rune_page::preset(era, champions()[std::size_t(champ)].role);
    l = match_loadout(l);
    if (l.league.era) return l;
    using LP = LoadoutPart;
    const bool all_on = std::ranges::all_of(std::array{LP::Keystone, LP::Tree, LP::Shards, LP::Runes, LP::Quints, LP::Masteries}, loadout_part_on);
    if (all_on) return l;
    if (bot && l.keystone < 0 && l.tree < 0 && l.runes == std::array<std::int8_t, 3>{-1, -1, -1} && l.classic == Loadout{}.classic && l.masteries == Loadout{}.masteries) {
        const Loadout old = bot_classic_loadout(champ);
        if (loadout_part_on(LP::Runes)) l.classic = old.classic;
        if (loadout_part_on(LP::Quints)) l.quints = old.quints;
        if (loadout_part_on(LP::Masteries)) l.masteries = old.masteries;
    }
    return validated(l);
}

// ================================================================ setup
std::uint32_t World::mode_unit(ModeObj& o, Team team) {
    const char* name = kObjUnitNames[std::size_t(o.kind)];
    if (!name) return 0;
    Unit m;
    m.kind = UnitKind::Minion, m.team = team, m.still = kStillMode, m.name = name;
    m.x = o.x * kSub, m.y = o.y * kSub;
    m.body = &kMinionBody, m.stats.health.base = 100'000;
    m.hp = m.stats.health.total();
    const bool hit = o.kind == ModeObjKind::Lotus || o.kind == ModeObjKind::Cone || o.kind == ModeObjKind::Pillar;  // champions hit these
    m.untargetable_until = hit ? 0 : kForever;
    m.attack_range = 0, m.as100 = 0, m.sight = 0, m.bounty = 0, m.auto_attack = false;
    m.collide = o.kind == ModeObjKind::Pillar || o.kind == ModeObjKind::Point || o.kind == ModeObjKind::Forge || o.kind == ModeObjKind::Cannon ? kCollDefault : 0;
    m.respawn_ms = kForever;  // (a hidden one is not alive: never removed)
    // Walkable pads and floor objectives have no blocking body. Their painted
    // centre must not follow a temporary occupant or a neighbouring wall.
    if (m.collide || (o.kind != ModeObjKind::Altar && o.kind != ModeObjKind::Wisp) ||
        !Grid::in_bounds(o.x / kCellUnits, o.y / kCellUnits) ||
        grid.at(o.x / kCellUnits, o.y / kCellUnits).walk() != Walk::Walk)
        place_on_walkable(m);
    m.home_x = m.x, m.home_y = m.y;
    o.x = m.ux(), o.y = m.uy();
    return o.unit = spawn_unit(std::move(m)).id;
}

void World::mode_setup() {
    modes.made = true;
    const ModeRules& m = mode_rules();
    // (modes.teams: set when the World is made, [U-695])
    for (TeamMode& t : modes.team) {
        t.score = mode_on(MB::Score) && !m[MK::ScoreRace] ? m[MK::ScoreStart] : 0;
        t.health = m[MK::RoundHealth];
    }
    modes.gold_next_ms = m[MK::PassiveGoldFromMs];
    modes.xp_next_ms = m[MK::PassiveXpMs];
    modes.shell_next_ms = m[MK::ShellMs];
    modes.quest_next_ms = m[MK::QuestFirstMs];
    modes.event_next_ms = m[MK::EventFirstMs];
    modes.wave_next_ms = m[MK::WaveEveryMs];
    // the nearest team spawn (its fountain) of a place: a mirrored object's side
    const auto nearest_team = [&](std::int32_t x, std::int32_t y) {
        Team best = Team::FireNation;
        std::int64_t bd = INT64_MAX;
        for (int i = 0; i < modes.teams; ++i) {
            const auto [fx_, fy_] = fountain(team_of_index(i));
            if (const std::int64_t d = dist2(fx_, fy_, x, y); d < bd) bd = d, best = team_of_index(i);
        }
        return best;
    };
    for (const ModeObject& o : mode_objects()) {
        if (!mode_on(obj_block(o.kind)) && o.kind != ModeObjKind::Pit && o.kind != ModeObjKind::Spawn) continue;
        if (o.kind == ModeObjKind::MistGate && m[MK::BaseGatesMs] <= 0) continue;
        for (int side = 0; side < (o.mirrored ? 2 : 1); ++side) {
            ModeObj x;
            x.kind = o.kind, x.name = o.name;
            const CellPt c = side ? mirror(o.cell) : o.cell;
            x.x = cell_mid_units(c.first), x.y = cell_mid_units(c.second);
            x.first2 = o.name == "2";
            switch (o.kind) {
                case ModeObjKind::Heal: x.ready_at = x.first2 ? m[MK::HealFirst2Ms] : m[MK::HealFirstMs]; break;
                case ModeObjKind::Wisp: x.ready_at = m[MK::WispFirstMs]; break;
                case ModeObjKind::Lotus: x.ready_at = m[MK::LotusFirstMs]; break;
                case ModeObjKind::Cone: x.ready_at = m[MK::ConeFirstMs]; break;
                case ModeObjKind::Point: case ModeObjKind::Altar: x.sealed_until = m[MK::CapUnlockMs], x.next_wave_ms = m[MK::CapMinionMs]; break;
                default: break;
            }
            modes.objs.push_back(std::move(x));
        }
    }
    for (std::size_t i = 0; i < modes.objs.size(); ++i) {  // Wind Gates: each with the next one
        if (modes.objs[i].kind != ModeObjKind::Gate || modes.objs[i].pair >= 0) continue;
        for (std::size_t k = i + 1; k < modes.objs.size(); ++k)
            if (modes.objs[k].kind == ModeObjKind::Gate && modes.objs[k].pair < 0) {
                modes.objs[i].pair = int(k), modes.objs[k].pair = int(i);
                break;
            }
    }
    for (ModeObj& o : modes.objs) {
        const bool owned = o.kind == ModeObjKind::Core || o.kind == ModeObjKind::Cannon || o.kind == ModeObjKind::MistGate;
        const std::uint32_t id = mode_unit(o, owned ? nearest_team(o.x, o.y) : Team::Neutral);
        Unit* u = find(id);
        if (!u) continue;
        if (o.kind == ModeObjKind::Heal || o.kind == ModeObjKind::Wisp || o.kind == ModeObjKind::Lotus || o.kind == ModeObjKind::Cone)
            u->alive = o.ready_at <= 0;
        if (o.kind == ModeObjKind::Lotus) u->hp = m[MK::LotusHp] * 100, u->stats.health.base = m[MK::LotusHp] * 100;
        if (o.kind == ModeObjKind::Pillar) u->hp = 300, u->stats.health.base = 300;
        if (o.kind == ModeObjKind::Point || o.kind == ModeObjKind::Altar) u->res_max = kCapFull / 100, u->res = 0;
    }
    if (mode_on(MB::Aura) && m[MK::AuraBalance]) {  // the per-champion balance rows (aura.balance)
        modes.balance.assign(champions().size(), {100, 100, 100, 100, 0, 0});
        for (std::size_t c = 0; c < champions().size(); ++c) {
            std::string_view row = mode_balance_line(champions()[c].name);
            for (std::size_t k = 0; k < 6 && !row.empty(); ++k) {
                const std::size_t comma = row.find(',');
                const std::string_view part = row.substr(0, comma);
                int v = 0;
                std::from_chars(part.data(), part.data() + part.size(), v);
                modes.balance[c][k] = std::int16_t(std::clamp(v, -1'000, 1'000));
                row = comma == std::string_view::npos ? std::string_view{} : row.substr(comma + 1);
            }
        }
    }
    if (mode_on(MB::Boss) && !m.boss.empty())  // the boss' own first time (Vilemaw-like: 10:00)
        for (Unit& b : units)
            if (b.mob >= 0 && kMonsters[std::size_t(b.mob)].name == m.boss && m[MK::BossFirstMs] > 0) b.alive = false, b.respawn_ms = m[MK::BossFirstMs];
    for (Unit& u : units)  // the champions added before the first tick
        if (u.kind == UnitKind::Champion) recompute_stats(u);
    if (mode_on(MB::Rounds) && mode_on(MB::Match) && m[MK::Win] == 2) round_start_shop();
    if (mode_on(MB::Book) && m[MK::BookOffers] > 0)
        for (Unit& u : units)
            if (champ_alive(u)) offer_book(u);
}

bool World::mode_start_items(Unit& u) {  // [U-699] shop.start: these instead of the era's trinket (the old 3v3 mode's sweeper)
    if (!mode_on(MB::Economy)) return false;
    if (mode_rules().shop_start.empty()) return mode_rules()[MK::NoWards] != 0;
    for (std::size_t i = 0; i < kItems.size(); ++i)
        if (const ItemDef& d = kItems[i]; name_listed(mode_rules().shop_start, d.name) && league_inventory_item(d) &&
            (d.group != ItemGroup::Special || u.innate() != Innate::Effigy))
            if (const int slot = bag_slot(u.items, d); slot >= 0) put_in_bag(u, slot, std::int16_t(i), d.charges);
    return true;
}

void World::mode_new_champion(Unit& u) {
    const ModeRules& m = mode_rules();
    if (mode_on(MB::Economy)) {
        u.gold = m[MK::StartGold];
        if (const int lvl = m[MK::StartLevel]; lvl > 1) {
            u.xp = total_xp_to(std::uint32_t(lvl));
            u.skill_points += lvl - u.level;
            u.level = lvl;
        }
    }
    if (mode_on(MB::Pups)) u.pup_treats = std::uint8_t(m[MK::PupSnax]);
    if (mode_on(MB::Augments)) u.rerolls = std::uint8_t(std::min(255, m[MK::AugRerolls]));
    if (mode_on(MB::Snowball) && m[MK::SnowForce])  // [S-ARAM-3] everyone's H key: the Ice Seeker
        if (const int sp = summoner_special(std::uint8_t(Summoner::IceSeeker)); sp >= 0 && u.f_pick != sp) {
            u.g_pick = PickId(sp);
            u.skill[std::size_t(Slot::G)] = &specials()[std::size_t(sp)];
        }
    recompute_stats(u);
    u.hp = u.stats.health.total();
}

// ================================================================ the step
void World::step_modes() {
    if (!modes.made) mode_setup();
    if (mode_on(MB::Capture)) step_capture();
    if (mode_on(MB::Score)) step_score();
    if (mode_on(MB::Quest)) step_quests();
    if (mode_on(MB::Pads)) step_pads();
    if (mode_on(MB::Pups)) step_pups();
    if (mode_on(MB::Boss) && tick % (cfg.tick_hz / 4) == 0) step_crest();  // [tune-3v3]
    if (mode_on(MB::Rounds) && modes.phase) step_rounds();
    if (mode_on(MB::Ring)) step_rings();
    if (mode_on(MB::Battle)) step_battle_objects();
    if (mode_on(MB::Events)) step_events();
    if (mode_on(MB::Sudden)) step_sudden();
    if (mode_on(MB::Ascension)) step_ascension();
    if (mode_on(MB::Star)) step_star_well();
    if (mode_on(MB::Waves)) step_waves();
    // the travels: an Ice Dash, a Surge Cannon's flight, a Wind Gate's way
    for (std::size_t i = 0; i < modes.travels.size();) {
        auto& t = modes.travels[i];
        Unit* u = find(t.unit);
        bool done = !u || !u->alive;
        if (!done && t.kind == 0) {  // Ice Dash: after the marked enemy (wherever it goes), then the hit
            Unit* tg = find(t.target);
            if (!tg || !tg->alive) done = true, u->pulled = false;
            else if (edge_gap(*u, *tg) <= 30) {
                u->pulled = false;
                snowball_hit(*u, *tg);
                if (const SkillDef* g = u->skill[std::size_t(Slot::G)]; g && g->summoner == std::uint8_t(Summoner::IceSeeker))
                    refund_cooldown(*u, std::size_t(Slot::G), mode_rules()[MK::SnowRefundPct], 0);
                done = true;
            } else {
                start_pull(*u, tg->x, tg->y, mode_rules()[MK::SnowDashSpeed]);
            }
        } else if (!done && t.kind == 1) {  // Surge Cannon: lands where it was aimed
            if (!u->pulled) {
                const ModeRules& m = mode_rules();
                const std::int32_t lvl = u->level - 1;
                u->st.add(StatusKind::Shield, now_ms + 5'000, lol_given_shield(u, (m[MK::CannonShield] + m[MK::CannonShieldLevel] * lvl) * 100 +
                                                                                       u->stats.health.total() * 5 / 100), u->id);
                for (Unit& o : units)
                    if (o.alive && o.team != u->team && o.team != Team::Neutral && !o.still && !o.is_structure() && d2(o, u->ux(), u->uy()) < 300LL * 300) {
                        dmg_tag_ = {DmgFrom::Other};
                        deal_damage(u, o, m[MK::CannonDmg] + m[MK::CannonDmgLevel] * lvl, SubElement::Water, false, false);
                        apply_cc(u->stats, u->id, o, StatusKind::Airborne, m[MK::CannonKnockMs], 0);
                    }
                done = true;
            }
        } else if (!done && t.kind == 2 && now_ms >= t.at_ms) {  // Wind Gate: out at the other end
            u->x = t.x * kSub, u->y = t.y * kSub, u->order = {}, u->path.clear();
            place_on_walkable(*u);
            done = true;
        }
        if (done) modes.travels.erase(modes.travels.begin() + std::ptrdiff_t(i));
        else ++i;
    }
    if (mode_on(MB::Augments) || mode_on(MB::Book))
        for (Unit& u : units)
            if (u.kind == UnitKind::Champion) step_charms(u);
    mode_check_win();
}

// ================================================================ economy and shop (S-ARAM-1, S-DOM-4, S-TT-3)
void World::step_mode_economy() {
    const ModeRules& m = mode_rules();
    const bool eco = mode_on(MB::Economy);
    // passive gold: the normal game's "+2 a second from 1:50" is the default of these numbers
    const std::int64_t gold_ms = eco ? m[MK::PassiveGoldMs] : 1'000, gold = eco ? m[MK::PassiveGold] : 2;
    if (modes.gold_next_ms <= 0) modes.gold_next_ms = eco ? m[MK::PassiveGoldFromMs] : 110'000;
    if (now_ms >= modes.gold_next_ms) {
        modes.gold_next_ms += gold_ms;
        // ([merge] not with sec-dota's gold per minute: match.cpp step_match calls dota_passive_gold then)
        if (gold > 0 && !(mode_on(MB::Rounds) && modes.phase) && !allows(Mech::DotaEconomy))
            for (Unit& u : units)
                if (u.kind == UnitKind::Champion) earn_gold(u, std::int32_t(gold));
    }
    if (!eco) return;
    if (m[MK::PassiveXp] > 0 && now_ms >= modes.xp_next_ms) {
        modes.xp_next_ms += m[MK::PassiveXpMs];
        for (Unit& u : units)
            if (u.kind == UnitKind::Champion && u.alive) give_xp(u, m[MK::PassiveXp]);
    }
    const bool gates = m[MK::BaseGatesMs] > now_ms;
    for (Unit& u : units) {
        if (!champ_alive(u)) continue;
        // [S-ARAM-1] buying only at spawn: leaving the shop ring closes the shop until the next death
        if (m[MK::Buy] == 1 && u.shop_open && !in_shop(u) && !in_base(u)) u.shop_open = false;
        // the base gates: nobody leaves the base before they open
        if (gates) {
            const auto [fx_, fy_] = fountain(u.team);
            const std::int64_t r = kShopRange, d = isqrt(d2(u, fx_, fy_));
            if (d > r) {
                u.x = std::int32_t((fx_ + (std::int64_t(u.ux()) - fx_) * r / d) * kSub);
                u.y = std::int32_t((fy_ + (std::int64_t(u.uy()) - fy_) * r / d) * kSub);
                u.path.clear();
            }
        }
    }
    if (!gates)  // the Mist Gates vanish when they open
        for (ModeObj& o : modes.objs)
            if (o.kind == ModeObjKind::MistGate)
                if (Unit* g = find(o.unit); g && g->alive) g->alive = false;
    // the aura's speed out of combat: counted again when it starts / ends
    if (mode_on(MB::Aura) && m[MK::AuraOocMoveSpeed] && tick % (cfg.tick_hz / 4 + 1) == 0)
        for (Unit& u : units)
            if (champ_alive(u))
                if (const bool ooc = now_ms - u.last_hurt_ms > 5'000 && now_ms - u.hit_by_champ_ms > 5'000 && now_ms - u.last_victim_ms > 5'000;
                    ooc != u.ooc)
                    u.ooc = ooc, recompute_stats(u);
    // Tide Shells (Black Market Brawlers): one a minute to everyone
    if (mode_on(MB::Brawlers) && m[MK::ShellMs] > 0 && now_ms >= modes.shell_next_ms) {
        modes.shell_next_ms += m[MK::ShellMs];
        for (Unit& u : units)
            if (u.kind == UnitKind::Champion) ++u.shells;
    }
}

std::string_view World::mode_buy_refused(const Unit& u) const {
    if (!mode_on(MB::Economy)) return {};
    switch (mode_rules()[MK::Buy]) {
        case 1: return u.alive && !u.shop_open ? "you can buy only while dead (or before leaving the shop after a respawn)" : "";
        case 2: return modes.phase == 1 || !mode_on(MB::Rounds) ? "" : "you can buy only in the shop phase";
        default: return {};
    }
}
bool World::mode_buy_anywhere() const {
    if (!mode_on(MB::Economy)) return false;
    const int b = mode_rules()[MK::Buy];
    return b == 3 || (b == 2 && modes.phase == 1);
}
bool World::mode_fountain_heals() const { return !mode_on(MB::Economy) || mode_rules()[MK::FountainRegen]; }
bool World::mode_recall_off() const { return mode_on(MB::Economy) && mode_rules()[MK::Recall] == 0; }
std::int64_t World::mode_recall_ms() const { return mode_on(MB::Economy) ? mode_rules()[MK::RecallMs] : 0; }

std::int64_t World::mode_xp(const Unit& u, std::int64_t xp) const {
    if (mode_on(MB::Rounds) && modes.phase) return 0;  // a bout sets the level, XP is not earned
    if (mode_on(MB::Waves) && u.bot && team_index(u.team) == mode_rules()[MK::WaveTeam]) xp = xp * mode_rules()[MK::DoomXpPct] / 100;
    if (!mode_on(MB::Economy)) return xp;
    const ModeRules& m = mode_rules();
    xp = xp * m[MK::XpPct] / 100;
    if (m[MK::LevelCap] > 0 && u.level >= m[MK::LevelCap]) return 0;
    return xp;
}
std::int32_t World::mode_bounty(std::int32_t gold) const {
    if (!mode_on(MB::Economy)) return gold;
    const ModeRules& m = mode_rules();
    if (m[MK::KillBounty] > 0) gold += m[MK::KillBounty] - rules::kBaseBounty;
    return std::max(0, gold * m[MK::KillGoldPct] / 100);
}
std::int32_t World::mode_unit_gold(std::int32_t gold) const {
    if (!mode_on(MB::Economy) || gold <= 0) return gold;
    const ModeRules& m = mode_rules();
    const auto base = std::int64_t(gold) + m[MK::MinionGoldFlat];
    return std::int32_t(std::clamp<std::int64_t>(base * m[MK::MinionGoldPct] / 100, 0, 2'000'000'000));
}

std::int64_t World::mode_respawn_ms(const Unit& dead, std::int64_t normal) const {
    const ModeRules& m = mode_rules();
    if (mode_on(MB::Rounds) && modes.phase) return kForever;  // a bout: back at the next shop phase
    if (mode_on(MB::Sudden) && modes.sudden) return m[MK::SuddenRespawnMs];
    if (!mode_on(MB::Economy)) return normal;
    if (const auto& t = m.list(ML::RespawnS); !t.empty())
        return std::int64_t(t[std::size_t(std::clamp(dead.deaths - 1, 0, int(t.size()) - 1))]) * 1'000;
    if (m[MK::RespawnBaseMs] > 0) normal = m[MK::RespawnBaseMs] + std::int64_t(m[MK::RespawnLevelMs]) * std::max(0, dead.level - 1);  // [tune-3v3] a line by level
    return normal * m[MK::RespawnPct] / 100;
}

void World::mode_respawned(Unit& u) {
    u.shop_open = true;
    u.cap_point = 0, u.cap_block_until = 0, u.claim_since = 0;
    if (u.mark_until < 0) u.mark_until = 0;  // Mark of Resolve: until death
}
std::pair<std::int32_t, std::int32_t> World::mode_spawn(Team t) const {
    const int ti = team_index(t);
    if (ti < 0 || !modes.made) return {-1, -1};
    for (const ModeObj& o : modes.objs)
        if (o.kind == ModeObjKind::Spawn && o.name == std::to_string(ti + 1)) return {o.x, o.y};
    return {-1, -1};
}

// ================================================================ capture points (S-DOM-1, S-TT-1; Ascension's relics)
void World::step_capture() {
    const ModeRules& m = mode_rules();
    const std::int64_t r = std::int64_t(m[MK::CapRadius]) * kSub, r2 = r * r;
    const std::int32_t hz = std::int32_t(cfg.tick_hz);
    const int revert_ms = m[MK::CapRevertMs];
    bool changed = false;
    for (ModeObj& o : modes.objs) {
        if (o.kind != ModeObjKind::Point && o.kind != ModeObjKind::Altar) continue;
        Unit* p = find(o.unit);
        if (!p) continue;
        const Team owner = p->team;
        // who captures: champions in the circle (style 1: standing still, the channel unbroken), minions that help
        int n[kMaxTeams] = {};
        bool interrupted[kMaxTeams] = {};
        for (Unit& u : units) {
            if (!u.alive || u.team == Team::Neutral || u.still || objective_distance(u.x, u.y, o.x, o.y) > r2) {
                if (u.cap_point == o.unit && u.kind == UnitKind::Champion) u.cap_point = 0;
                continue;
            }
            const int ti = team_index(u.team);
            if (ti < 0) continue;
            if (u.kind == UnitKind::Minion) {
                if (m[MK::CapMinionsCount] && !u.master) ++n[ti];
                continue;
            }
            if (!champ_alive(u)) continue;
            // A defender standing in the circle contests even the first tick of an enemy capture.
            if (now_ms < o.sealed_until || (m[MK::CapStyle] == 1 && owner == u.team && o.progress == 0) ||
                (m[MK::CapNoStealth] && (u.vanish_until > now_ms || stealthed(u)))) {
                if (u.cap_point == o.unit) u.cap_point = 0;
                continue;
            }
            if (!m[MK::CapStyle] && m[MK::CapDamageInterrupt] && u.cap_block_until > now_ms) {
                interrupted[ti] = true;  // still contests, but cannot contribute capture speed
                continue;
            }
            if (m[MK::CapStyle] == 1) {  // a channel: moving, casting, attacking or being hit breaks it (then a short wait)
                const bool still = !u.moving && !u.casting && u.order.kind == OrderKind::None && !u.channel_end_ms;
                if (u.cap_point == o.unit && (!still || now_ms - u.last_hurt_ms < 60)) {
                    u.cap_point = 0, u.cap_block_until = now_ms + m[MK::CapInterruptMs];
                    u.st.remove(StatusKind::Channel);
                    continue;
                }
                if (!still || u.cap_block_until > now_ms) continue;
                u.cap_point = o.unit;
                u.st.add(StatusKind::Channel, now_ms + 120, 0, u.id);  // (the channel's look)
            }
            ++n[ti];
        }
        int who = -1, teams_in = 0;
        for (int t = 0; t < modes.teams; ++t)
            if (n[t] > 0 || interrupted[t]) ++teams_in, who = t;
        if (teams_in == 1 && n[who] > 0 && now_ms >= o.sealed_until) {
            const Team T = team_of_index(who);
            const int spd = std::clamp(m.at(ML::CapSpeed, n[who], 100), 0, 10'000);
            if (T == owner || (o.progress > 0 && o.toward != T)) {
                const bool fixed = m[MK::CapFixedRevert] && revert_ms > 0;
                advance_capture(o, hz, fixed ? revert_ms : m[MK::CapMs], fixed ? -100 : -spd);
            } else if (spd > 0) {
                o.toward = T;
                advance_capture(o, hz, m[MK::CapMs], spd);
                if (o.progress >= kCapFull) {
                    reset_capture(o);
                    const bool neutralise = owner != Team::Neutral && m[MK::CapTwoStep];
                    const std::string what = o.name.empty() ? std::string(p->name) : o.name;
                    if (neutralise) {
                        p->team = Team::Neutral, p->sight = 0, p->stats.true_sight = 0;
                        add_feed(std::format("{} neutralised {}", T == Team::FireNation ? "The Fire Nation" : T == Team::EarthNation ? "The Earth Nation" : "A team", what));
                    } else {
                        p->team = T;
                        p->sight = m[MK::CapVision] ? m[MK::CapVisionRadius] : 0;
                        p->stats.true_sight = std::min(p->sight, m[MK::CapTrueSight]);
                        add_feed(std::format("{} took {}", T == Team::FireNation ? "The Fire Nation" : T == Team::EarthNation ? "The Earth Nation" : "A team", what));
                        announce(AnnounceKind::TurretDestroyed, p->id, 0, T);
                        o.sealed_until = m[MK::CapSealMs] > 0 ? now_ms + m[MK::CapSealMs] : 0;
                        o.next_wave_ms = now_ms + m[MK::CapMinionMs];
                        for (Unit& c : units)
                            if (c.kind == UnitKind::Champion && !c.clone && !c.master && c.team == T) {
                                earn_gold(c, m[MK::CapRewardGold]);
                                if (m[MK::CapRewardGold] > 0) rewards.push_back({c.id, p->ux(), p->uy(), m[MK::CapRewardGold], 0, now_ms});
                            }
                        if (mode_on(MB::Score) && m[MK::ScoreRace]) modes.team[std::size_t(who)].score += m[MK::CapScore];
                    }
                    changed = true;
                }
            }
        } else if (teams_in <= 1 && o.progress > 0) {  // empty, or every participant interrupted
            advance_capture(o, hz, revert_ms, -100);
        }
        sync_capture(o, *p);
        // an owned point shoots the nearest enemy champion it sees
        if (p->team != Team::Neutral && m[MK::CapShoot] && now_ms >= o.next_shot_ms) {
            Unit* best = nullptr;
            std::int64_t bd = std::int64_t(m[MK::CapShootRange]) * m[MK::CapShootRange];
            for (Unit& u : units)
                if (champ_alive(u) && u.team != p->team && targetable(u) && visible_to(p->team, u) && d2(u, o.x, o.y) < bd) bd = d2(u, o.x, o.y), best = &u;
            if (best) {
                o.next_shot_ms = now_ms + m[MK::CapShootMs];
                p->stats.range = Range::Ranged, p->attack_range = m[MK::CapShootRange];
                dmg_tag_ = {DmgFrom::Turret};
                release_auto(*p, *best, m[MK::CapShootDamage], SubElement::Physical, false);
            }
        }
        // point minions: an owned point sends a wave to each neighbour (the two nearest points) it does not own
        if (p->team != Team::Neutral && m[MK::CapMinions] && now_ms >= o.next_wave_ms) {
            o.next_wave_ms = now_ms + m[MK::CapMinionMs];
            std::vector<std::pair<std::int64_t, const ModeObj*>> near;
            for (const ModeObj& q : modes.objs)
                if (&q != &o && (q.kind == ModeObjKind::Point || q.kind == ModeObjKind::Altar)) near.push_back({dist2(q.x, q.y, o.x, o.y), &q});
            std::ranges::sort(near, {}, &std::pair<std::int64_t, const ModeObj*>::first);
            const Team side = p->team;  // (p and q move when a minion is added to the units: keep what is needed)
            std::vector<std::uint32_t> to;
            for (std::size_t k = 0; k < near.size() && k < 2; ++k)
                if (const Unit* q = find(near[k].second->unit); q && q->team != side) to.push_back(q->id);
            p = nullptr;
            for (const std::uint32_t qid : to) {
                const int total = m[MK::CapMinionMelee] + m[MK::CapMinionSuper];
                for (int i = 0; i < total; ++i) {
                    Unit mn;
                    mn.kind = UnitKind::Minion, mn.team = side, mn.mtype = i < m[MK::CapMinionMelee] ? MinionType::Melee : MinionType::Super;
                    mn.body = &kMinionBody, mn.name = "Minion";
                    static constexpr std::int32_t kHp[] = {47'700, 29'600, 90'000, 150'000}, kAtk[] = {1'200, 2'300, 4'000, 9'000};
                    mn.stats.health.base = kHp[std::size_t(mn.mtype)], mn.stats.attack.base = kAtk[std::size_t(mn.mtype)];
                    mn.stats.move_speed.base = 32'500, mn.stats.turn_rate.base = 600, mn.stats.range = Range::Melee;
                    mn.hp = mn.stats.health.total(), mn.attack_range = 40, mn.as100 = 125, mn.sight = rules::kSightMinion;
                    mn.cap_point = qid, mn.lane_wp = -1;
                    mn.x = (o.x + (i % 3 - 1) * 40) * kSub, mn.y = (o.y + (i / 3) * 40 + 60) * kSub;
                    mode_minion_spawned(mn);
                    place_on_walkable(spawn_unit(std::move(mn)));
                }
            }
        }
    }
    if (changed)  // the team buffs by points held (S-TT-1)
        for (Unit& u : units)
            if (u.kind == UnitKind::Champion) recompute_stats(u);
}

// a point minion: to its point; there it stays (and helps capture) until its team owns it, then it is gone
void World::mode_minion(Unit& u) {
    const Unit* q = find(u.cap_point);
    if (!q || q->team == u.team) {
        u.alive = false, u.respawn_ms = now_ms;  // (quietly: no gold, no XP)
        return;
    }
    if (d2(u, q->ux(), q->uy()) < std::int64_t(mode_rules()[MK::CapRadius]) * mode_rules()[MK::CapRadius] / 3) return;
    if (u.path_i >= u.path.size() || now_ms - u.repath_ms > 2'000) path_to(u, q->ux(), q->uy());
    follow_path(u);
}

// the points a team holds
namespace {
int points_held(const World& w, Team t) {
    int n = 0;
    for (const ModeObj& o : w.modes.objs)
        if (o.kind == ModeObjKind::Point || o.kind == ModeObjKind::Altar)
            if (const Unit* p = w.find(o.unit); p && p->team == t) ++n;
    return n;
}
}  // namespace

// ================================================================ the score (S-DOM-2): the Nation Flames burn by the points held fewer
void World::step_score() {
    const ModeRules& m = mode_rules();
    if (m[MK::ScoreRace] || m[MK::ScoreDrain] <= 0 || tick % cfg.tick_hz != 0 || now_ms == 0) return;
    int most = 0, held[kMaxTeams] = {};
    for (int t = 0; t < modes.teams; ++t) most = std::max(most, held[t] = points_held(*this, team_of_index(t)));
    for (int t = 0; t < modes.teams; ++t)
        if (held[t] < most) modes.team[std::size_t(t)].score = std::max(0, modes.team[std::size_t(t)].score - (most - held[t]) * m[MK::ScoreDrain]);
}

// ================================================================ Spirit Pledges (S-DOM-2: capture quests)
void World::step_quests() {
    const ModeRules& m = mode_rules();
    // a pledge running: taken (the attackers own it) or held long enough (the defenders still own it)
    for (int t = 0; t < modes.teams; ++t) {
        TeamMode& tm = modes.team[std::size_t(t)];
        const auto done = [&](int winner, int loser) {
            modes.team[std::size_t(loser)].score = std::max(0, modes.team[std::size_t(loser)].score - m[MK::QuestDamage]);
            for (Unit& u : units)
                if (champ_alive(u) && team_index(u.team) == winner) {
                    u.mark_until = m[MK::QuestMarkMs] > 0 ? now_ms + classic510::extend(m[MK::QuestMarkMs], u.classic_state.extras.buff_pct) : -1;
                    recompute_stats(u);
                }
            add_feed(std::format("{} kept their Spirit Pledge: Mark of Resolve (+{} % damage)", winner == 0 ? "The Fire Nation" : "The Earth Nation", m[MK::QuestMarkPct]));
            for (TeamMode& x : modes.team) x.quest_take = x.quest_hold = -1;
            modes.quest_next_ms = now_ms + m[MK::QuestRepeatMs];
        };
        if (tm.quest_take >= 0 && tm.quest_take < int(modes.objs.size())) {
            const Unit* p = find(modes.objs[std::size_t(tm.quest_take)].unit);
            if (p && p->team == team_of_index(t)) {
                for (int e = 0; e < modes.teams; ++e)
                    if (e != t && modes.team[std::size_t(e)].quest_hold == tm.quest_take) return done(t, e);
                return done(t, t == 0 ? 1 : 0);
            }
        }
        if (tm.quest_hold >= 0 && tm.quest_hold < int(modes.objs.size()) && now_ms - tm.quest_hold_since >= m[MK::QuestRepeatMs] / 2) {
            const Unit* p = find(modes.objs[std::size_t(tm.quest_hold)].unit);
            if (p && p->team == team_of_index(t))
                for (int e = 0; e < modes.teams; ++e)
                    if (e != t && modes.team[std::size_t(e)].quest_take == tm.quest_hold) return done(t, e);
        }
    }
    if (now_ms < modes.quest_next_ms || modes.quest_next_ms <= 0) return;
    bool running = false;
    for (const TeamMode& t : modes.team) running |= t.quest_take >= 0 || t.quest_hold >= 0;
    if (running || modes.teams != 2) return;
    // a new pledge: a point of the team that holds more; the other team must take it, the owners must hold it
    const int a = points_held(*this, Team::FireNation), b = points_held(*this, Team::EarthNation);
    if (a == 0 && b == 0) {
        modes.quest_next_ms = now_ms + 10'000;
        return;
    }
    const int owner = a >= b ? 0 : 1;
    std::vector<int> pick;
    for (std::size_t i = 0; i < modes.objs.size(); ++i)
        if (const Unit* p = find(modes.objs[i].unit); p && (modes.objs[i].kind == ModeObjKind::Point || modes.objs[i].kind == ModeObjKind::Altar) &&
                                                     p->team == team_of_index(owner))
            pick.push_back(int(i));
    if (pick.empty()) return;
    const int x = pick[random() % pick.size()];
    modes.team[std::size_t(1 - owner)].quest_take = x;
    modes.team[std::size_t(owner)].quest_hold = x, modes.team[std::size_t(owner)].quest_hold_since = now_ms;
    modes.quest_next_ms = kForever;
    add_feed(std::format("Spirit Pledge: {} must take {}, {} must hold it", owner == 0 ? "the Earth Nation" : "the Fire Nation",
                         modes.objs[std::size_t(x)].name, owner == 0 ? "the Fire Nation" : "the Earth Nation"));
}

// ================================================================ pads (S-ARAM-2, S-DOM-3, S-TT-3)
void World::step_pads() {
    const ModeRules& m = mode_rules();
    const auto heal_missing = [&](Unit& c, std::int64_t pct_missing, std::int64_t pct_max, std::int64_t flat, const Unit* from) {
        const std::int64_t mx = c.stats.health.total(), miss = std::max<std::int64_t>(0, mx - c.hp);
        heal(c, std::int32_t(miss * pct_missing / 100 + mx * pct_max / 100 + flat * 100), from);
        if (c.res_max > 0 && c.stats.resource == ResourceKind::Mana)
            c.res = std::int32_t(std::min<std::int64_t>(c.res_max, c.res + (c.res_max - c.res) * pct_missing / 100 + c.res_max * pct_max / 100));
    };
    for (ModeObj& o : modes.objs) {
        Unit* p = find(o.unit);
        if (!p) continue;
        switch (o.kind) {
            case ModeObjKind::Heal: case ModeObjKind::Wisp: {
                const bool wisp = o.kind == ModeObjKind::Wisp;
                if (o.beam_at && now_ms >= o.beam_at) {  // the Life Bloom's beam: everyone in the circle, either team
                    o.beam_at = 0;
                    for (Unit& c : units)
                        if (champ_alive(c) && d2(c, o.x, o.y) <= std::int64_t(m[MK::HealBeamRadius]) * m[MK::HealBeamRadius])
                            heal_missing(c, m[MK::HealBeamPct], 0, 0, &c);
                    add_glow(o.x, o.y, m[MK::HealBeamRadius], 120, 1'200);
                }
                if (!p->alive) {
                    if (now_ms < o.ready_at || o.beam_at) break;
                    p->alive = true, p->hp = p->stats.health.total();
                    o.by = 0;
                    if (!wisp) break;
                }
                // A shared pickup has one winner. A simultaneous touch goes
                // to the nearest centre, with a stable ID tie-break. Ordinary
                // heal pads keep their original first-touch rule.
                Unit* taker = nullptr;
                constexpr std::int64_t radius = kPickupReach + 60;
                auto nearest = radius * radius * (wisp ? kSub * kSub : 1);
                for (Unit& c : units) {
                    if (!champ_alive(c)) continue;
                    const auto distance = wisp ? objective_distance(c.x, c.y, o.x, o.y) : d2(c, o.x, o.y);
                    if (distance > nearest || (distance == nearest && taker && c.id >= taker->id)) continue;
                    taker = &c;
                    nearest = distance;
                    if (!wisp) break;
                }
                if (taker) {
                    Unit& c = *taker;
                    if (wisp) {
                        const int levels = std::clamp(c.level - 1, 0, 17);
                        heal_missing(c, m[MK::WispMissingPct], 0, m[MK::WispFlat] + m[MK::WispFlatLevel] * levels, &c);
                        int restore = 0;
                        if (c.stats.resource == ResourceKind::Mana) restore = m[MK::WispMana] + m[MK::WispManaLevel] * levels;
                        else if (c.stats.resource == ResourceKind::Energy) restore = m[MK::WispEnergy];
                        else if (c.stats.resource == ResourceKind::Rage && c.champ >= 0 &&
                                 (m.wisp_fury_users.empty() || name_listed(m.wisp_fury_users, champions()[std::size_t(c.champ)].name)))
                            restore = m[MK::WispFury];
                        if (restore > 0 && c.res_max > 0)
                            c.res = std::int32_t(std::min<std::int64_t>(c.res_max, c.res + std::int64_t(restore) * 100));
                        if (m[MK::WispSpeedMs] > 0 && m[MK::WispSpeedPct] > 0) {
                            const int duration = classic510::extend(m[MK::WispSpeedMs], c.classic_state.extras.buff_pct);
                            if (m[MK::WispSpeedFade]) c.st.fading_haste(o.unit, now_ms, duration, m[MK::WispSpeedPct]);
                            else c.st.add(StatusKind::Haste, now_ms + duration, m[MK::WispSpeedPct], o.unit);
                        }
                        o.ready_at = now_ms + m[MK::WispRespawnMs];
                    } else {
                        heal_missing(c, m[MK::HealMissingPct], m[MK::HealMaxPct], m[MK::HealFlat] + m[MK::HealFlatLevel] * (c.level - 1), &c);
                        o.beam_at = m[MK::HealBeamMs] > 0 ? now_ms + m[MK::HealBeamMs] : 0;
                        o.ready_at = (o.beam_at ? o.beam_at : now_ms) + m[MK::HealRespawnMs];
                    }
                    o.by = c.id;
                    p->alive = false;
                    add_feed(std::format("{} took a {}", c.name, wisp ? "Wisp Bloom" : "Life Bloom"));
                }
                break;
            }
            case ModeObjKind::Speed:  // the Wind Ring: never used up, walking in again refreshes it
                for (Unit& c : units)
                    if (champ_alive(c) && d2(c, o.x, o.y) <= 260LL * 260)
                        c.st.add(StatusKind::Haste, now_ms + classic510::extend(m[MK::SpeedMs], c.classic_state.extras.buff_pct), std::int16_t(m[MK::SpeedPct]), c.id);
                break;
            case ModeObjKind::Core: {  // the Great Spirit Core: a short channel by its own team; a shield and a strike on hits
                if (!p->alive) {
                    if (now_ms >= o.ready_at) p->alive = true;
                    break;
                }
                for (Unit& c : units) {
                    if (!champ_alive(c) || c.team != p->team || d2(c, o.x, o.y) > 220LL * 220 || c.moving || c.casting) {
                        if (c.claim_since && d2(c, o.x, o.y) <= 400LL * 400) c.claim_since = 0;
                        continue;
                    }
                    if (!c.claim_since) c.claim_since = now_ms;
                    if (now_ms - c.claim_since < m[MK::CoreChannelMs]) continue;
                    c.claim_since = 0;
                    c.st.add(StatusKind::Shield, now_ms + classic510::extend(m[MK::CoreMs], c.classic_state.extras.buff_pct),
                             lol_given_shield(&c, (m[MK::CoreShield] + m[MK::CoreShieldLevel] * (c.level - 1)) * 100), c.id);
                    c.core_until = now_ms + classic510::extend(m[MK::CoreMs], c.classic_state.extras.buff_pct);
                    p->alive = false, o.ready_at = now_ms + m[MK::CoreRespawnMs];
                    add_feed(std::format("{} took the Great Spirit Core: Tempest Ward", c.name));
                    break;
                }
                break;
            }
            default: break;
        }
    }
}

// ================================================================ frost pups (S-ARAM-4: poros and Pup Treats)
void World::step_pups() {
    if (tick % (cfg.tick_hz / 8 + 1) != 0) return;
    for (ModeObj& o : modes.objs) {
        if (o.kind != ModeObjKind::Pup) continue;
        Unit* p = find(o.unit);
        if (!p || !p->alive) continue;
        // it wanders round its home; it runs from champions who have no treats
        std::int32_t gx = o.x + std::int32_t(random() % 241) - 120, gy = o.y + std::int32_t(random() % 241) - 120;
        for (const Unit& c : units)
            if (champ_alive(c) && c.pup_treats == 0 && d2(c, p->home_x / kSub, p->home_y / kSub) < 300LL * 300) {
                const Dir away = dir_of(std::int64_t(p->home_x / kSub) - c.ux(), std::int64_t(p->home_y / kSub) - c.uy());
                gx = p->home_x / kSub + away.x * 160 / kOne, gy = p->home_y / kSub + away.y * 160 / kOne;
            }
        if (dist2(gx, gy, o.x, o.y) > 400LL * 400) gx = o.x, gy = o.y;  // (never far from its brush)
        const Dir step = dir_of(std::int64_t(gx) - p->home_x / kSub, std::int64_t(gy) - p->home_y / kSub);
        const std::int32_t nx = p->home_x + std::int32_t(std::int64_t(step.x) * 18 / kOne * kSub), ny = p->home_y + std::int32_t(std::int64_t(step.y) * 18 / kOne * kSub);
        if (grid.at(nx / kSub / kCellUnits, ny / kSub / kCellUnits).walk() != Walk::Blocked) p->home_x = nx, p->home_y = ny, p->face = step, p->moving = true;
        if (p->emote != 255 && now_ms > p->emote_until) p->emote = 255;
    }
}

// ================================================================ the aura, charms and buffs on the numbers
void World::mode_stats(const Unit& u, Stats& s, StatPcts& pcts) const {
    if (u.kind != UnitKind::Champion) return;
    const ModeRules& m = mode_rules();
    if (mode_on(MB::Aura)) {
        add_stat(s, StatKey::Haste, m[MK::AuraHaste] * 100);
        add_stat(s, StatKey::Tenacity, m[MK::AuraTenacity] * 100);
        add_stat(s, StatKey::MoveSpeed, (m[MK::AuraMoveSpeed] + (u.ooc ? m[MK::AuraOocMoveSpeed] : 0)) * 100);
        add_stat(s, StatKey::AttackSpeed, m[MK::AuraAttackSpeed] * 100);
        if (s.range == Range::Melee) add_stat(s, StatKey::ElementalDefence, m[MK::AuraMeleeMr] * 100);
        pcts[std::size_t(StatKey::Health)] += m[MK::AuraBonusHpPct] * 100;
        if (std::size_t(u.champ) < modes.balance.size()) {
            add_stat(s, StatKey::Tenacity, modes.balance[std::size_t(u.champ)][4] * 100);
            add_stat(s, StatKey::Haste, modes.balance[std::size_t(u.champ)][5] * 100);
        }
    }
    if (mode_on(MB::Waves) && !u.bot && team_index(u.team) != m[MK::WaveTeam]) add_stat(s, StatKey::Haste, m[MK::DoomHaste] * 100);
    if (mode_on(MB::Capture) && m[MK::CapBuffStyle] == 1 && points_held(*this, u.team) >= 1)  // [S-TT-1] 5.11: one altar = speed
        pcts[std::size_t(StatKey::MoveSpeed)] += m[MK::CapBuffSpeedPct] * 100;
    if (mode_on(MB::Capture) && m[MK::CapBuffStyle] == 2 && m[MK::CapBuffStats] && points_held(*this, u.team) >= 2) {
        pcts[std::size_t(StatKey::Attack)] += m[MK::CapBuffDamagePct] * 100;
        pcts[std::size_t(league_combat() ? StatKey::AbilityPower : StatKey::ElementalPower)] += m[MK::CapBuffDamagePct] * 100;
    }
    if (u.mantle && mode_on(MB::Ascension)) {  // [a2] the Mantle of the Avatar
        const std::int32_t lv = u.level - 1;
        add_stat(s, StatKey::Health, (m[MK::AscHpBase] + m[MK::AscHpLevel] * lv) * 100);
        add_stat(s, StatKey::Attack, (m[MK::AscPowerBase] + m[MK::AscPowerLevel] * lv) * 100);
        add_stat(s, StatKey::ElementalPower, (m[MK::AscPowerBase] + m[MK::AscPowerLevel] * lv) * 100);
        add_stat(s, StatKey::Haste, m[MK::AscHaste] * 100);
        add_stat(s, StatKey::ElementalPenetration, m[MK::AscPenPct] * 100);
        pcts[std::size_t(StatKey::ModelSize)] += 2'000;
    }
    if (mode_on(MB::Book)) add_stat(s, StatKey::Defence, std::min<int>(u.book_swaps, m[MK::BookSwapBonus]) * 2'000),
                           add_stat(s, StatKey::ElementalDefence, std::min<int>(u.book_swaps, m[MK::BookSwapBonus]) * 2'000);
    if (mode_on(MB::Augments)) {
        for (const std::uint8_t c : u.charms) {
            if (c >= augments().size()) continue;
            const AugmentDef& a = augments()[c];
            if (a.fx != AugEffect::Stat) continue;
            for (const auto [k, v] : {std::pair{a.stat, a.value}, std::pair{a.stat2, a.value2}}) {
                if (v == 0 || k >= std::uint8_t(StatKey::Count)) continue;
                if (a.pct) pcts[k] += v;
                else add_stat(s, StatKey(k), v);
            }
        }
        add_stat(s, StatKey::Attack, u.charm_power), add_stat(s, StatKey::ElementalPower, u.charm_power);
        if (u.charm_armor_until > now_ms)
            for (const std::uint8_t c : u.charms)
                if (c < augments().size() && augments()[c].fx == AugEffect::ImmobileArmor)
                    add_stat(s, StatKey::Defence, augments()[c].value * u.charm_armor_n), add_stat(s, StatKey::ElementalDefence, augments()[c].value * u.charm_armor_n);
        if (u.charm_crit_until > now_ms)
            for (const std::uint8_t c : u.charms)
                if (c < augments().size() && augments()[c].fx == AugEffect::CritSpeed) add_stat(s, StatKey::AttackSpeed, augments()[c].value * u.charm_crit_n);
        for (const std::uint8_t f : u.forged)
            if (f < forge_stats().size()) add_stat(s, StatKey(forge_stats()[f].stat), forge_stats()[f].value);
    }
}

void World::mode_ability(const Unit& u, const SkillDef& d, ResolvedAbility& r) const {
    const ModeRules& m = mode_rules();
    if (d.summoner == std::uint8_t(Summoner::IceSeeker) && mode_on(MB::Snowball))
        r.range = m[MK::SnowRange], r.width = m[MK::SnowWidth], r.cooldown_ms = m[MK::SnowCdMs];
    if (mode_on(MB::Aura)) {
        r.cost = r.cost * m[MK::AuraCostPct] / 100;
        if (d.summoner) r.cooldown_ms = r.cooldown_ms * 100 / (100 + m[MK::AuraSummonerHaste]);
        else r.cooldown_ms = r.cooldown_ms * m[MK::AuraCdPct] / 100;
    }
    if (u.mantle && mode_on(MB::Ascension)) r.cost = 0;
    if (u.ablaze && mode_on(MB::OnFire)) r.cooldown_ms = r.cooldown_ms * 100 / std::max(100, m[MK::FireCdPct]);
    if (mode_on(MB::Book) && u.book_champ >= 0 && &d == u.skill[std::size_t(Slot::G)]) r.cooldown_ms = m[MK::BookCdMs], r.cost = 0;
}

std::int32_t World::mode_damage(const Unit* src, const Unit& dst, std::int32_t points) const {
    if (!src || src == &dst) return points;
    const ModeRules& m = mode_rules();
    std::int64_t p = points;
    if (mode_on(MB::Aura)) {
        if (src->kind == UnitKind::Champion && dst.kind == UnitKind::Champion && src->team != dst.team &&
            dist2(src->ux(), src->uy(), dst.ux(), dst.uy()) > std::int64_t(m[MK::AuraFarRange]) * m[MK::AuraFarRange] && dmg_tag_.from != DmgFrom::Burn)
            p = p * m[MK::AuraFarDamagePct] / 100;
        if (dst.is_structure() || dst.kind == UnitKind::Inhibitor) p = p * (100 + std::min<std::int64_t>(m[MK::AuraStructurePct], now_ms / 60'000)) / 100;
        if (dst.kind == UnitKind::Minion && dmg_tag_.from == DmgFrom::Skill) p = p * m[MK::AuraMinionAoePct] / 100;
        if (src->kind == UnitKind::Champion && std::size_t(src->champ) < modes.balance.size()) p = p * modes.balance[std::size_t(src->champ)][0] / 100;
        if (dst.kind == UnitKind::Champion && std::size_t(dst.champ) < modes.balance.size()) p = p * modes.balance[std::size_t(dst.champ)][1] / 100;
    }
    if (mode_on(MB::Quest) && (src->mark_until < 0 || src->mark_until > now_ms)) p = p * (100 + m[MK::QuestMarkPct]) / 100;
    if (mode_on(MB::OnFire) && dst.ablaze)
        p = p * (100 + (dst.stats.range == Range::Melee ? m[MK::FireTakenMelee] : m[MK::FireTakenRanged])) / 100;
    if (mode_on(MB::Capture) && m[MK::CapBuffStyle] == 2 && !m[MK::CapBuffStats] && src->kind == UnitKind::Champion && points_held(*this, src->team) >= 2)
        p = p * (100 + m[MK::CapBuffDamagePct]) / 100;
    if (mode_on(MB::Waves) && src->bot && team_index(src->team) == m[MK::WaveTeam]) p = p * m[MK::DoomDmgPct] / 100;
    if (mode_on(MB::Augments) && dst.hp * 2 < dst.stats.health.total())
        for (const std::uint8_t c : src->charms)
            if (c < augments().size() && augments()[c].fx == AugEffect::Executioner) p = p * (100 + augments()[c].value) / 100;
    if (mode_on(MB::Augments))
        for (const std::uint8_t c : src->charms)  // Mountain Body-like: less damage dealt
            if (c < augments().size() && augments()[c].stat2 == std::uint8_t(StatKey::DamageDealt)) p = p * (10'000 + augments()[c].value2) / 10'000;
    return std::int32_t(std::clamp<std::int64_t>(p, 0, 2'000'000'000));
}

void World::mode_damage_dealt(Unit* src, Unit& dst, std::int32_t hund) {
    if (hund <= 0) return;
    const ModeRules& m = mode_rules();
    // Only HP damage on an open, capturable circle interrupts this participant.
    // Entering from combat elsewhere, attacking and recalling leave capture intact.
    if (mode_on(MB::Capture) && !m[MK::CapStyle] && m[MK::CapDamageInterrupt] && champ_alive(dst)) {
        const std::int64_t radius = std::int64_t(m[MK::CapRadius]) * kSub;
        for (const ModeObj& o : modes.objs) {
            if ((o.kind != ModeObjKind::Point && o.kind != ModeObjKind::Altar) ||
                now_ms < o.sealed_until || objective_distance(dst.x, dst.y, o.x, o.y) > radius * radius) continue;
            if (const Unit* p = find(o.unit); p && p->team != dst.team) {
                dst.cap_block_until = now_ms + m[MK::CapInterruptMs];
                break;
            }
        }
    }
    if (!src || src == &dst) return;
    if (dst.kind == UnitKind::Champion && src->team != dst.team && dst.team != Team::Neutral) {
        // the Great Spirit Core's strike (Tempest Ward)
        if (src->core_until > now_ms && now_ms >= src->core_next_ms && mode_on(MB::Pads)) {
            src->core_next_ms = now_ms + m[MK::CoreProcMs];
            dmg_tag_ = {DmgFrom::Other};
            deal_damage(src, dst, m[MK::CoreProc], SubElement::Lightning, false, false);
        }
        if (mode_on(MB::Augments) && src->kind == UnitKind::Champion)
            for (const std::uint8_t c : std::vector<std::uint8_t>(src->charms)) {
                if (c >= augments().size()) continue;
                const AugmentDef& a = augments()[c];
                if (a.fx == AugEffect::ChainHit && dmg_tag_.from != DmgFrom::Chain) {  // the nearest other enemy champion within 800
                    Unit* best = nullptr;
                    std::int64_t bd = 800LL * 800;
                    for (Unit& o : units)
                        if (champ_alive(o) && &o != &dst && o.team != src->team && hostile(*src, o) && dist2(o.ux(), o.uy(), dst.ux(), dst.uy()) < bd)
                            bd = dist2(o.ux(), o.uy(), dst.ux(), dst.uy()), best = &o;
                    if (best) {
                        const DmgTag keep = dmg_tag_;
                        dmg_tag_ = {DmgFrom::Chain};
                        deal_damage(src, *best, hund / 100 * a.value / 100, SubElement::Lightning, false, false);
                        dmg_tag_ = keep;
                    }
                }
                if (a.fx == AugEffect::ImmobileArmor && (dst.st.has(StatusKind::Stun) || dst.st.has(StatusKind::Root))) {
                    src->charm_armor_n = std::uint8_t(std::min(10, src->charm_armor_n + (src->charm_armor_until > now_ms ? 1 : 0) + (src->charm_armor_n == 0)));
                    src->charm_armor_until = now_ms + 10'000;
                    recompute_stats(*src);
                }
                if (a.fx == AugEffect::CritSpeed && (hit_flags_ & kHitCrit)) {
                    src->charm_crit_n = std::uint8_t(std::min(5, src->charm_crit_n + 1));
                    src->charm_crit_until = now_ms + 4'000;
                    recompute_stats(*src);
                }
            }
    }
    if (mode_on(MB::Events) && modes.event == 4 && dst.id == modes.event_unit)  // the training dummy: damage per team
        if (const int ti = team_index(src->team); ti >= 0) modes.event_score[std::size_t(ti)] += hund;
}

std::int64_t World::mode_heal(const Unit* from, const Unit& to, std::int64_t h) const {
    if (h <= 0) return h;
    const ModeRules& m = mode_rules();
    if (mode_on(MB::Aura)) {
        if (from && from != &to) h = h * m[MK::AuraHealOthersPct] / 100;
        if (m[MK::AuraHealEmbargo]) h = h * (50 + std::min<std::int64_t>(50, now_ms * 50 / (25 * 60'000))) / 100;
        if (from && from->kind == UnitKind::Champion && std::size_t(from->champ) < modes.balance.size()) h = h * modes.balance[std::size_t(from->champ)][2] / 100;
    }
    if (to.mantle && mode_on(MB::Ascension)) h = h * (100 - m[MK::AscHealCut]) / 100;
    return h;
}
std::int32_t World::mode_shield(std::int32_t h) const {
    return mode_on(MB::Aura) ? std::int32_t(std::int64_t(h) * mode_rules()[MK::AuraShieldPct] / 100) : h;
}
void World::mode_healed(Unit& u, const Unit* from, std::int64_t h) {
    if (!mode_on(MB::Augments) || from != &u || h <= 0) return;
    for (const std::uint8_t c : u.charms)  // Circle of Ash: my heals on me burn the enemies near
        if (c < augments().size() && augments()[c].fx == AugEffect::HealToDamage)
            for (Unit& o : units)
                if (champ_alive(o) && hostile(u, o) && dist2(o.ux(), o.uy(), u.ux(), u.uy()) < 1'000LL * 1'000) {
                    dmg_tag_ = {DmgFrom::Item};
                    deal_damage(&u, o, std::int32_t(h / 100 * augments()[c].value / 100), SubElement::Fire, false, false);
                }
}

void World::mode_cast(Unit& u, const SkillDef& d, Slot) {
    if (!d.ultimate || !mode_on(MB::Augments)) return;
    for (const std::uint8_t c : u.charms)  // Untouchable Avatar
        if (c < augments().size() && augments()[c].fx == AugEffect::UltShield && now_ms >= u.charm_ult_ready) {
            u.untargetable_until = std::max(u.untargetable_until, now_ms + augments()[c].value);
            u.charm_ult_ready = now_ms + augments()[c].value2;
        }
}

// ================================================================ deaths
bool World::mode_spares(Unit& dead, Unit*) {
    // [a7 Dark Star] champions die only in the Star Well ([merge] only where one stands: the League section alone switches the block
    // on, and star.no_death is 1 by default — no champion died in a normal League match)
    if (dead.kind == UnitKind::Champion && mode_on(MB::Star) && mode_rules()[MK::StarNoDeath] && !star_kill_ &&
        std::ranges::any_of(modes.objs, [](const ModeObj& o) { return o.kind == ModeObjKind::Well; })) {
        dead.hp = 100;
        return true;
    }
    return false;
}

void World::mode_on_kill(Unit* killer, Unit& dead, Team kt) {
    const ModeRules& m = mode_rules();
    const int kti = team_index(kt), dti = team_index(dead.team);
    if (dead.kind == UnitKind::Champion) {
        // the score: a kill takes from the dead's Nation Flame (not below the floor); a race: points to the killers
        if (mode_on(MB::Score) && dti >= 0 && kti >= 0) {
            TeamMode& d = modes.team[std::size_t(dti)];
            if (!m[MK::ScoreRace]) {
                if (d.score > m[MK::ScoreKillFloor]) d.score = std::max(m[MK::ScoreKillFloor], d.score - m[MK::ScoreKill]);
            } else {
                modes.team[std::size_t(kti)].score += star_kill_ ? m[MK::StarPoints] : m[MK::ScoreRaceKill] + (dead.mantle ? m[MK::ScoreRaceKillBuffed] : 0);
            }
        }
        if (kti >= 0) ++modes.team[std::size_t(kti)].kills;
        // Ablaze (Blitz's On Fire!): kills in a row; its killer gets the bounty
        if (mode_on(MB::OnFire) && m[MK::FireKills] > 0) {
            if (dead.ablaze && killer && killer->kind == UnitKind::Champion) {
                earn_gold(*killer, m[MK::FireBounty]);
                for (Unit& c : units)
                    if (c.kind == UnitKind::Champion && c.team == killer->team && &c != killer) earn_gold(c, m[MK::FireBountyTeam]);
                add_feed(std::format("{} put out {}'s fire", killer->name, dead.name));
            }
            // ([merge] the kills in a row are Unit::spree: on_kill already ended the victim's and counted the killer's)
            if (dead.ablaze) dead.ablaze = false, recompute_stats(dead);
            if (killer && killer->kind == UnitKind::Champion && killer->spree >= m[MK::FireKills] && !killer->ablaze) {
                killer->ablaze = true;
                add_feed(std::format("{} is ABLAZE!", killer->name));
            }
        }
        if (mode_on(MB::Brawlers) && m[MK::ShellMs] > 0) {
            if (killer && killer->kind == UnitKind::Champion) killer->shells = std::int16_t(killer->shells + m[MK::ShellKill]);
            for (const auto& [id, ms] : dead.assist_by)
                if (Unit* h = find(id); h && h != killer && h->team != dead.team && now_ms - ms <= 10'000) h->shells = std::int16_t(h->shells + m[MK::ShellAssist]);
        }
        if (mode_on(MB::Augments))  // takedowns: Spirit Harvest-like stacks
            for (Unit& c : units)
                if (c.kind == UnitKind::Champion && c.team != dead.team &&
                    (&c == killer || std::ranges::any_of(dead.assist_by, [&](const auto& a) { return a.first == c.id && now_ms - a.second <= 10'000; })))
                    for (const std::uint8_t ch : c.charms)
                        if (ch < augments().size() && augments()[ch].fx == AugEffect::TakedownPower) c.charm_power += augments()[ch].value, recompute_stats(c);
        if (dead.mantle) {  // the Mantle is lost on death; the ascendant returns when nobody wears it
            dead.mantle = false;
            add_feed(std::format("{} lost the Mantle of the Avatar", dead.name));
            if (std::ranges::none_of(units, [](const Unit& u) { return u.mantle; })) modes.boss_back_ms = now_ms + m[MK::AscReturnMs];
        }
        if (dead.mark_until < 0) dead.mark_until = 0;
        dead.cap_point = 0, dead.cap_block_until = 0;
    } else if (dead.kind == UnitKind::Minion && !dead.still) {
        if (kti >= 0 && killer && killer->kind == UnitKind::Champion) ++modes.team[std::size_t(kti)].cs;
        if (mode_on(MB::Economy) && m[MK::NearMinionGold] > 0)  // [S-ARAM-1] gold for every enemy minion that dies near you
            for (Unit& c : units)
                if (champ_alive(c) && c.team != dead.team && c.team != Team::Neutral &&
                    dist2(c.ux(), c.uy(), dead.ux(), dead.uy()) <= std::int64_t(m[MK::NearMinionRadius]) * m[MK::NearMinionRadius])
                    earn_gold(c, m[MK::NearMinionGold]);
    } else if ((dead.is_structure() || dead.kind == UnitKind::Inhibitor) && kti >= 0) {
        if (dead.kind == UnitKind::Turret && mode_on(MB::Pups) && !modes.team[std::size_t(kti)].first_turret) {  // the first turret: Pup Treats
            modes.team[std::size_t(kti)].first_turret = true;
            for (Unit& c : units)
                if (c.kind == UnitKind::Champion && c.team == kt) c.pup_treats = std::uint8_t(std::min(m[MK::PupSnaxMax], c.pup_treats + m[MK::PupTurretSnax]));
        }
        if (dead.kind == UnitKind::Turret && mode_on(MB::Match) && m[MK::Win] == 4 && m[MK::ShowdownTurret]) mode_end(kt);
    }
    // the team buffs of the altars by unit kills (S-TT-1): two altars heal, one (old) gives gold
    if (mode_on(MB::Capture) && killer && killer->kind == UnitKind::Champion && !dead.still &&
        (dead.kind == UnitKind::Minion || dead.kind == UnitKind::Monster || dead.kind == UnitKind::Boss)) {
        const int held = points_held(*this, killer->team);
        if (m[MK::CapBuffStyle] == 1 && held >= 2)
            heal(*killer, std::int32_t(std::int64_t(killer->stats.health.total()) * m[MK::CapBuffHealPct] / 100), killer);
        if (m[MK::CapBuffStyle] == 2 && held >= 1) earn_gold(*killer, m[MK::CapBuffGold]);
    }
    // the team share of minion / monster gold (Blitz)
    if (mode_on(MB::Economy) && m[MK::TeamSharePct] > 0 && killer && killer->kind == UnitKind::Champion &&
        (dead.kind == UnitKind::Minion || dead.kind == UnitKind::Monster) && !dead.still) {
        const std::int32_t share = std::int32_t(dead.bounty > 0 ? dead.bounty : 20) * m[MK::TeamSharePct] / 100;
        for (Unit& c : units)
            if (c.kind == UnitKind::Champion && c.team == killer->team && &c != killer) earn_gold(c, share);
    }
    // bosses: the Crest of Wrath (S-TT-2), the ascendant (a2), the last wave's boss
    if (dead.kind == UnitKind::Monster || dead.kind == UnitKind::Boss) {
        if (mode_on(MB::Boss) && dead.mob >= 0 && kMonsters[std::size_t(dead.mob)].name == m.boss && kti >= 0) {
            modes.crest_until[std::size_t(kti)] = now_ms + m[MK::BossBuffMs];
            for (Unit& u : units) {
                if (u.team != kt) continue;
                if (u.kind == UnitKind::Minion && u.alive && !u.still && !u.master) mode_minion_spawned(u);
                if (champ_alive(u)) {
                    u.crest_until = now_ms + classic510::extend(m[MK::BossBuffMs], u.classic_state.extras.buff_pct);
                    u.crest_ghost_until = now_ms + classic510::extend(m[MK::BossGhostMs], u.classic_state.extras.buff_pct);
                }
            }
            if (m[MK::BossRespawnMs] > 0) dead.respawn_ms = now_ms + m[MK::BossRespawnMs];
            add_feed(std::format("{} won the Crest of Wrath: their minions grow stronger", kt == Team::FireNation ? "The Fire Nation" : "The Earth Nation"));
        }
        if (dead.id == modes.boss_unit && mode_on(MB::Ascension)) {
            modes.claim_open_until = kForever, modes.claim_x = dead.ux(), modes.claim_y = dead.uy();
            dead.respawn_ms = kForever;
            if (kti >= 0 && mode_on(MB::Score)) modes.team[std::size_t(kti)].score += m[MK::ScoreRaceBoss];
            add_feed("The Elder Colossus fell: stand in its circle to claim the Mantle of the Avatar");
        }
        if (dead.id == modes.boss_unit && mode_on(MB::Waves) && m[MK::Win] == 5) mode_end(team_of_index(m[MK::WaveTeam] == 0 ? 1 : 0));
    }
    if (dead.id == modes.boss_unit && dead.kind == UnitKind::Minion && mode_on(MB::Waves) && m[MK::Win] == 5)
        mode_end(team_of_index(m[MK::WaveTeam] == 0 ? 1 : 0));
}

// the Crest of Wrath on a minion (S-TT-2's table; × boss.minion_pct) and the brawlers that join the waves
void World::mode_minion_spawned(Unit& mn) {
    const ModeRules& m = mode_rules();
    const int ti = team_index(mn.team);
    if (ti < 0) return;
    if (mode_on(MB::Boss) && modes.crest_until[std::size_t(ti)] > now_ms && m[MK::BossMinionRadius] == 0) {
        if (mn.crest_until == 0) crest_table(mn, 1);
        mn.crest_until = modes.crest_until[std::size_t(ti)];
    }
}

void World::crest_table(Unit& mn, int sign) {
    // armour / MR, attack speed %, attack, range by type: melee, caster, siege, super
    static constexpr std::int32_t kDef[] = {20, 10, 30, 10}, kAs[] = {20, 10, 10, 10}, kAd[] = {15, 20, 50, 10}, kRange[] = {75, 100, 750, 0};
    const std::size_t t = std::min<std::size_t>(std::size_t(mn.mtype), 3);
    const std::int32_t pct = mode_rules()[MK::BossMinionPct] * sign;
    mn.stats.defence.bonus += kDef[t] * pct, mn.stats.elemental_defence.bonus += kDef[t] * pct;
    mn.stats.attack_speed.bonus += kAs[t] * pct, mn.stats.attack.bonus += kAd[t] * pct;
    mn.attack_range += kRange[t] * pct / 100;
}

// [tune-3v3] The Crest expires for all presets. With a radius, nearby living allies sustain it and first contact can fear enemy minions.
void World::step_crest() {
    const ModeRules& m = mode_rules();
    if (m.boss.empty()) return;
    const std::int64_t r = m[MK::BossMinionRadius];
    for (Unit& mn : units) {
        const int ti = team_index(mn.team);
        if (mn.kind != UnitKind::Minion || mn.master || mn.still || ti < 0) continue;
        std::int64_t until = modes.crest_until[std::size_t(ti)];
        bool want = mn.alive && until > now_ms;
        if (mn.alive && r > 0 && until > 0) {
            want = false;
            for (const Unit& c : units)
                if (champ_alive(c) && c.team == mn.team && c.crest_until >= until && c.crest_until > now_ms && dist2(c.ux(), c.uy(), mn.ux(), mn.uy()) <= r * r) {
                    until = c.crest_until;
                    want = true;
                    break;
                }
        }
        if (want != (mn.crest_until > 0)) crest_table(mn, want ? 1 : -1);
        mn.crest_until = want ? until : 0;
        if (!want || r <= 0 || mn.crest_feared || m[MK::BossFearMs] <= 0) continue;
        const Unit* first = nullptr;  // the first enemy minion it touches (within its reach)
        for (const Unit& e : units)
            if (e.alive && e.kind == UnitKind::Minion && !e.still && !e.master && e.team != mn.team && e.team != Team::Neutral &&
                edge_gap(mn, e) <= mn.attack_range + 60) {
                first = &e;
                break;
            }
        if (!first) continue;
        mn.crest_feared = true;
        const std::int32_t fx = first->ux(), fy = first->uy();
        for (Unit& e : units)
            if (e.alive && e.kind == UnitKind::Minion && !e.still && !e.master && e.team != mn.team && e.team != Team::Neutral &&
                dist2(e.ux(), e.uy(), fx, fy) <= 400LL * 400)
                apply_cc(mn.stats, mn.id, e, StatusKind::Fear, std::int32_t(m[MK::BossFearMs]), 25);
    }
}

// Black Market Brawlers: a team's hired brawlers take the first melee places of every wave, with the team's upgrades
void World::mode_brawler(Unit& mn, int& nth) {
    const ModeRules& m = mode_rules();
    const int ti = team_index(mn.team);
    if (!mode_on(MB::Brawlers) || m[MK::ShellMs] <= 0 || ti < 0 || nth >= modes.team[std::size_t(ti)].brawler[2]) return;
    ++nth;
    const TeamMode& t = modes.team[std::size_t(ti)];
    mn.mtype = MinionType::Super, mn.name = "Minion";
    mn.stats.health.base += 30'000 + (t.brawler[1] ? m.at(ML::BrawlerHp, t.brawler[1]) * 100 : 0);
    mn.stats.attack.base += 1'500 + (t.brawler[0] ? m.at(ML::BrawlerAd, t.brawler[0]) * 100 : 0);
    mn.hp = mn.stats.health.total();
}

// ================================================================ commands
void World::mode_cmd(Unit& u, const Cmd& c) {
    const ModeRules& m = mode_rules();
    switch (ModeAct(c.slot)) {
        case ModeAct::Pick: pick_offer(u, c.item); break;
        case ModeAct::Redraw: redraw_offer(u, c.item); break;
        case ModeAct::Feed: {
            Unit* p = find(c.target);
            if (!mode_on(MB::Pups) || !p || p->name != "Frost Pup" || !u.alive) return;
            if (u.pup_treats == 0) return refuse(u, "no Pup Treats left");
            if (dist2(u.ux(), u.uy(), p->ux(), p->uy()) > 500LL * 500) return refuse(u, "too far from the pup");
            --u.pup_treats;
            for (ModeObj& o : modes.objs)
                if (o.unit == p->id) {
                    ++o.hits;
                    p->tmp_size = std::min(80, o.hits * 8), p->tmp_size_until = kForever;
                    p->emote = std::uint8_t(EmoteId::Cheer), p->emote_until = now_ms + 2'000;
                    if (o.hits >= m[MK::PupSplitAt]) {  // fed enough: it splits into a family of small pups
                        o.hits = 0, p->tmp_size = 0;
                        const ModeObj mother = o;  // (the objects and units grow below: no references kept)
                        for (int k = 0; k < 3; ++k) {
                            ModeObj kid = mother;
                            kid.x += (k - 1) * 90, kid.y += 60, kid.hits = 0;
                            mode_unit(kid, Team::Neutral);
                            modes.objs.push_back(kid);
                        }
                        add_feed("The frost pup split into a family of pups!");
                    }
                    return;
                }
            break;
        }
        case ModeAct::Hire: {
            if (!mode_on(MB::Brawlers) || m[MK::ShellMs] <= 0) return;
            const int ti = team_index(u.team);
            if (ti < 0) return;
            TeamMode& t = modes.team[std::size_t(ti)];
            const int area = std::clamp<int>(c.item, 0, 2);
            const int cost = area == 0 ? m[MK::BrawlerCost] : m.at(ML::BrawlerUp, t.brawler[std::size_t(area - 1)] + 1, 999);
            if (area == 0 && t.brawler[2] >= 5) return refuse(u, "every brawler of the team is hired");
            if (area > 0 && (t.brawler[std::size_t(area - 1)] >= 3 || t.brawler[2] == 0)) return refuse(u, t.brawler[2] == 0 ? "hire a brawler first" : "fully upgraded");
            if (u.shells < cost) return refuse(u, std::format("needs {} Tide Shells", cost));
            u.shells = std::int16_t(u.shells - cost);
            if (area == 0) ++t.brawler[2];
            else ++t.brawler[std::size_t(area - 1)];
            add_feed(std::format("{} {} (brawlers: {}, attack {}, health {})", u.name, area == 0 ? "hired a brawler" : "upgraded the brawlers",
                                 t.brawler[2], t.brawler[0], t.brawler[1]));
            break;
        }
        case ModeAct::Capture: {
            const Unit* p = find(c.target);
            if (!mode_on(MB::Capture) || !p || !u.alive) return;
            u.order = {OrderKind::Move, 0, p->ux(), p->uy()};
            path_to(u, p->ux(), p->uy());
            break;
        }
        case ModeAct::Use: {
            Unit* p = find(c.target);
            if (!mode_on(MB::Battle) || !p || !u.alive || p->still != kStillMode) return;
            if (u.use_ready > now_ms) return refuse(u, "not ready yet");
            if (dist2(u.ux(), u.uy(), p->ux(), p->uy()) > 300LL * 300) return refuse(u, "stand next to it");
            for (std::size_t i = 0; i < modes.objs.size(); ++i) {
                ModeObj& o = modes.objs[i];
                if (o.unit != p->id) continue;
                if (o.kind == ModeObjKind::Gate && o.pair >= 0 && now_ms >= o.gate_ready) {  // a Wind Gate: out at its pair
                    const ModeObj& to = modes.objs[std::size_t(o.pair)];
                    modes.travels.push_back({u.id, 0, to.x, to.y, now_ms + m[MK::GateTravelMs], 2});
                    u.untargetable_until = now_ms + m[MK::GateTravelMs];
                    o.gate_ready = modes.objs[std::size_t(o.pair)].gate_ready = now_ms + m[MK::GateCdMs];
                } else if (o.kind == ModeObjKind::Cannon && p->team == u.team) {  // a Surge Cannon: a long throw toward the point
                    bool late = false;
                    for (const Unit& t : units) late |= t.kind == UnitKind::Turret && t.team == u.team && t.tier == 1 && !t.alive;
                    const std::int64_t range = late ? m[MK::CannonRangeLate] : m[MK::CannonRange];
                    std::int64_t dx = c.x - u.ux(), dy = c.y - u.uy();
                    if (const std::int64_t l = isqrt(dx * dx + dy * dy); l > range) dx = dx * range / l, dy = dy * range / l;
                    start_pull(u, std::int32_t((u.ux() + dx) * kSub), std::int32_t((u.uy() + dy) * kSub), 1'800);
                    u.untargetable_until = now_ms + 1'000 * isqrt(dx * dx + dy * dy) / 1'800;
                    modes.travels.push_back({u.id, 0, std::int32_t(u.ux() + dx), std::int32_t(u.uy() + dy), 0, 1});
                    u.use_ready = now_ms + m[MK::CannonCdMs];
                }
                break;
            }
            break;
        }
        case ModeAct::Ready: u.ready = true; break;
    }
}

// ================================================================ the Ice Seeker (S-ARAM-3: the snowball's Mark / Dash)
void World::snowball_cast(Unit& u, const SkillDef&, std::int32_t, std::int32_t) {
    // the second cast: the Ice Dash toward the marked enemy (the first cast is a plain bolt: effects.cpp calls snowball_hit)
    Unit* t = find(u.snow_target);
    if (!t || !t->alive || u.snow_until < now_ms) return;
    u.snow_until = 0;
    u.order = {}, u.path.clear();
    start_pull(u, t->x, t->y, mode_rules()[MK::SnowDashSpeed]);
    modes.travels.push_back({u.id, t->id, 0, 0, 0, 0});
}
void World::snowball_hit(Unit& u, Unit& target) {
    const ModeRules& m = mode_rules();
    const std::int32_t dmg = m[MK::SnowDmgBase] + m[MK::SnowDmgLevel] * (u.level - 1);
    dmg_type_ = 1;  // true damage
    dmg_tag_ = {DmgFrom::Skill, std::uint8_t(Slot::G)};
    deal_damage(&u, target, dmg, SubElement::Ice, false, false);
    dmg_type_ = 0;
    if (target.kind == UnitKind::Champion && u.snow_until <= now_ms) {  // the first hit marks (and reveals) it
        u.snow_target = target.id, u.snow_until = now_ms + m[MK::SnowRecastMs];
        if (u.team != Team::Neutral) target.shown_until[team_slot(u.team)] = now_ms + m[MK::SnowRevealMs];
    }
}

// ================================================================ [U-695] Dominion's summoner spells (D12: Garrison = Bastion Vow, Promote = Raise the Guard)
bool World::mode_summoner(Unit& u, const SkillDef& d, const data::SummonerRow& row, std::int32_t tx, std::int32_t ty) {
    const auto give_back = [&](std::string_view why) {  // (nothing to use it on: not used)
        for (Slot s : {Slot::F, Slot::G})
            if (u.skill[std::size_t(s)] == &d) u.ab[std::size_t(s)].cd_end_ms = now_ms;
        refuse(u, std::format("{}: {}", d.name, why));
        return true;
    };
    if (d.summoner == std::uint8_t(Summoner::Garrison)) {  // base = ms own points stay, per_level = % of a capture given on an enemy one
        ModeObj* best = nullptr;
        for (ModeObj& o : modes.objs)
            if ((o.kind == ModeObjKind::Point || o.kind == ModeObjKind::Altar) && dist2(o.x, o.y, u.ux(), u.uy()) <= std::int64_t(d.range) * d.range &&
                (!best || dist2(o.x, o.y, tx, ty) < dist2(best->x, best->y, tx, ty)))
                best = &o;
        Unit* p = best ? find(best->unit) : nullptr;
        if (!p || !mode_on(MB::Capture)) return give_back("no Spirit Seal near");
        if (p->team == u.team) {
            best->sealed_until = std::max(best->sealed_until, now_ms + row.base);
            reset_capture(*best);
        } else {
            if (best->toward != u.team) reset_capture(*best);
            best->toward = u.team;
            best->progress = std::min(kCapFull - 1, best->progress + kCapFull / 100 * row.per_level);
        }
        sync_capture(*best, *p);
        add_glow(best->x, best->y, 400, 140, 1'000);
        return true;
    }
    Unit* best = nullptr;  // Promote: the own lane minion nearest the cursor
    for (Unit& o : units)
        if (o.alive && o.kind == UnitKind::Minion && o.team == u.team && !o.still && !o.master && o.mtype != MinionType::Super &&
            dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= std::int64_t(d.range) * d.range && (!best || dist2(o.ux(), o.uy(), tx, ty) < dist2(best->ux(), best->uy(), tx, ty)))
            best = &o;
    if (!best) return give_back("no own minion near");
    best->mtype = MinionType::Super;
    best->stats.health.base = best->stats.health.base * (100 + row.base) / 100, best->stats.attack.base = best->stats.attack.base * (100 + row.per_level) / 100;
    best->hp = best->stats.health.total(), best->tmp_size = 30, best->tmp_size_until = kForever;
    add_feed(std::format("{} raised a great guard", u.name));
    return true;
}

// ================================================================ the end of a match
void World::mode_end(Team w) {
    if (over) return;
    over = true;
    winner = w;
    add_feed(w == Team::FireNation ? "FIRE NATION WINS" : w == Team::EarthNation ? "EARTH NATION WINS" : std::format("TEAM {} WINS", team_index(w) + 1));
}

void World::mode_check_win() {
    if (over || !mode_on(MB::Match)) return;
    const ModeRules& m = mode_rules();
    const int win = m[MK::Win];
    if (win == 1 && mode_on(MB::Score)) {  // the score: a Nation Flame burnt out, or a race won
        int best = 0;
        for (int t = 1; t < modes.teams; ++t)
            if (modes.team[std::size_t(t)].score > modes.team[std::size_t(best)].score) best = t;
        if (m[MK::ScoreRace] ? modes.team[std::size_t(best)].score >= m[MK::ScoreTarget]
                             : std::ranges::any_of(modes.team.begin(), modes.team.begin() + modes.teams, [](const TeamMode& t) { return t.score <= 0; }))
            return mode_end(team_of_index(best));
    }
    if (win == 4) {  // the duel goals (Showdown): kills, minion kills (the first turret: on_kill)
        for (int t = 0; t < modes.teams; ++t)
            if ((m[MK::ShowdownKills] > 0 && modes.team[std::size_t(t)].kills >= m[MK::ShowdownKills]) ||
                (m[MK::ShowdownCs] > 0 && modes.team[std::size_t(t)].cs >= m[MK::ShowdownCs]))
                return mode_end(team_of_index(t));
    }
    if (m[MK::TimeLimitMs] > 0 && now_ms >= m[MK::TimeLimitMs]) {
        if (win == 3) return mode_end(team_of_index(m[MK::SurviveTeam]));
        int best = 0;  // the time is up: the higher score, else more kills
        for (int t = 1; t < modes.teams; ++t)
            if (std::pair(modes.team[std::size_t(t)].score, modes.team[std::size_t(t)].kills) >
                std::pair(modes.team[std::size_t(best)].score, modes.team[std::size_t(best)].kills))
                best = t;
        return mode_end(team_of_index(best));
    }
}

// ================================================================ [U-693] omens (Nexus Blitz's random events)
void World::step_events() {
    const ModeRules& m = mode_rules();
    if (m[MK::EventEveryMs] <= 0) return;
    static constexpr const char* kOmen[] = {"", "Closing Flame", "Hill of Spirits", "Escort the Boat", "Training Dummy"};
    if (!modes.event && !modes.event_next) {  // the next omen: one of the allowed kinds (events.mask bits)
        std::vector<std::uint8_t> kinds;
        for (std::uint8_t k = 1; k <= 4; ++k)
            if (m[MK::EventMask] >> (k - 1) & 1) kinds.push_back(k);
        if (kinds.empty()) return;
        modes.event_next = kinds[random() % kinds.size()];
        if (modes.event_next_ms <= now_ms) modes.event_next_ms = now_ms + m[MK::EventEveryMs] + (m[MK::EventJitterMs] > 0 ? random() % std::uint32_t(m[MK::EventJitterMs]) : 0);
    }
    const std::int64_t tick_ms = 1'000 / std::int64_t(cfg.tick_hz);
    if (modes.event_next && now_ms >= modes.event_next_ms - m[MK::EventWarnMs] && now_ms - tick_ms < modes.event_next_ms - m[MK::EventWarnMs])
        add_feed(std::format("An omen comes in {} s: {}", m[MK::EventWarnMs] / 1'000, kOmen[modes.event_next]));
    const std::int32_t cx = kMapUnits / 2, cy = kMapUnits / 2;
    if (modes.event_next && now_ms >= modes.event_next_ms) {  // it starts
        modes.event = std::exchange(modes.event_next, std::uint8_t(0));
        modes.event_end_ms = now_ms + m[MK::EventLengthMs];
        modes.event_score = {};
        add_feed(std::format("Omen: {}!", kOmen[modes.event]));
        ModeObj o;
        o.x = cx, o.y = cy;
        if (modes.event == 1) modes.rings.push_back({cx, cy, kMapUnits / 2, kMapUnits / 2, now_ms});
        if (modes.event == 2) {  // a capture point somewhere along a lane (the team behind is closer: the middle of the lane)
            const auto& lane = lane_path(int(random() % std::uint32_t(lane_count())));
            const CellPt c = lane[lane.size() / 2];
            o.kind = ModeObjKind::Point, o.name = "Hill of Spirits", o.x = cell_mid_units(c.first), o.y = cell_mid_units(c.second);
            mode_unit(o, Team::Neutral);
            if (Unit* p = find(o.unit)) p->res_max = kCapFull / 100;
            modes.event_unit = o.unit;
            modes.objs.push_back(o);
        }
        if (modes.event == 3 || modes.event == 4) {  // the boat to escort / the dummy to hit, in the middle
            Unit b;
            b.kind = UnitKind::Minion, b.team = Team::Neutral, b.still = kStillMode, b.name = modes.event == 3 ? "Escort Boat" : "Training Dummy";
            b.x = b.home_x = cx * kSub, b.y = b.home_y = cy * kSub, b.body = &kMinionBody, b.auto_attack = false, b.respawn_ms = kForever;
            b.stats.health.base = 1'000'000, b.hp = b.stats.health.total();
            b.untargetable_until = modes.event == 3 ? kForever : 0;
            place_on_walkable(b);
            b.home_x = b.x, b.home_y = b.y;
            modes.event_unit = spawn_unit(std::move(b)).id;
        }
    }
    if (!modes.event) return;
    int winner = -1;
    Unit* eu = find(modes.event_unit);
    if (modes.event == 2 && eu && eu->team != Team::Neutral) winner = team_index(eu->team);  // the first to take the hill
    if (modes.event == 3 && eu && tick % (cfg.tick_hz / 8 + 1) == 0) {  // the boat moves toward the base of the team with more champions by it
        int n[kMaxTeams] = {};
        for (const Unit& c : units)
            if (champ_alive(c) && team_index(c.team) >= 0 && d2(c, eu->ux(), eu->uy()) < 600LL * 600) ++n[team_index(c.team)];
        if (n[0] != n[1]) {
            const auto [tx, ty] = fountain(n[0] > n[1] ? Team::EarthNation : Team::FireNation);  // (pushed toward the enemy's base)
            const Dir d = dir_of(std::int64_t(tx) - eu->ux(), std::int64_t(ty) - eu->uy());
            eu->home_x += std::int32_t(std::int64_t(d.x) * 14 / kOne * kSub), eu->home_y += std::int32_t(std::int64_t(d.y) * 14 / kOne * kSub);
            eu->face = d, eu->moving = true;
        }
        if (dist2(eu->home_x / kSub, eu->home_y / kSub, cx, cy) > 3'000LL * 3'000) {
            const auto [fx0, fy0] = fountain(Team::FireNation);
            winner = dist2(eu->home_x / kSub, eu->home_y / kSub, fx0, fy0) < dist2(cx, cy, fx0, fy0) ? 1 : 0;
        }
    }
    if (winner < 0 && now_ms < modes.event_end_ms) return;
    if (winner < 0) {  // the time is up: who did best
        if (modes.event == 1) {  // more champions still standing
            int n[kMaxTeams] = {};
            for (const Unit& c : units) if (champ_alive(c) && team_index(c.team) >= 0) ++n[team_index(c.team)];
            winner = n[0] == n[1] ? -1 : n[0] > n[1] ? 0 : 1;
        } else if (modes.event == 4) {
            winner = modes.event_score[0] == modes.event_score[1] ? -1 : modes.event_score[0] > modes.event_score[1] ? 0 : 1;
        } else if (modes.event == 3 && eu) {
            const auto [fx0, fy0] = fountain(Team::FireNation);
            const std::int64_t dd = dist2(eu->home_x / kSub, eu->home_y / kSub, fx0, fy0) - dist2(cx, cy, fx0, fy0);
            winner = dd == 0 ? -1 : dd < 0 ? 1 : 0;
        }
    }
    if (winner >= 0) {
        for (Unit& c : units)
            if (c.kind == UnitKind::Champion && team_index(c.team) == winner) earn_gold(c, m[MK::EventGold]);
        add_feed(std::format("{} won the omen ({} gold each)", winner == 0 ? "The Fire Nation" : "The Earth Nation", m[MK::EventGold]));
    } else {
        add_feed("The omen ended in a draw");
    }
    if (modes.event == 1 && !modes.rings.empty()) modes.rings.pop_back();
    if (eu) eu->alive = false;
    std::erase_if(modes.objs, [&](const ModeObj& o) { return o.unit == modes.event_unit && modes.event == 2; });
    modes.event = 0, modes.event_unit = 0;
}

// ================================================================ [U-693] sudden death (Nexus Blitz): the shrines march as golems
void World::step_sudden() {
    const ModeRules& m = mode_rules();
    if (m[MK::SuddenAtMs] <= 0) return;
    if (!modes.sudden && now_ms >= m[MK::SuddenAtMs]) {
        modes.sudden = true;
        add_feed("Sudden death: the Nation Shrines rise and march as golems!");
        std::vector<Unit> golems;
        for (const Unit& n : units) {
            if (n.kind != UnitKind::Nexus || !n.alive) continue;
            const auto& lane = lane_path(lane_count() / 2);
            Unit g;
            g.kind = UnitKind::Minion, g.team = n.team, g.mtype = MinionType::Super, g.lane = std::uint8_t(lane_count() / 2), g.name = "Minion";
            g.body = &kMinionBody, g.stats.health.base = m[MK::SuddenGolemHp] * 100, g.stats.attack.base = m[MK::SuddenGolemAd] * 100;
            g.stats.defence.base = 20'000, g.stats.elemental_defence.base = 15'000, g.stats.move_speed.base = 30'000, g.stats.turn_rate.base = 600;
            g.stats.range = Range::Melee, g.hp = g.stats.health.total(), g.attack_range = 90, g.as100 = 70, g.sight = rules::kSightMinion;
            g.tmp_size = 150, g.tmp_size_until = kForever;
            g.x = n.x, g.y = n.y, g.lane_wp = n.team == Team::FireNation ? 1 : int(lane.size()) - 2;
            golems.push_back(std::move(g));
        }
        for (Unit& g : golems) place_on_walkable(spawn_unit(std::move(g)));
        for (Unit& u : units)  // everyone home; the lane minions stop
            if (champ_alive(u)) {
                const auto [fx_, fy_] = fountain(u.team);
                u.x = fx_ * kSub, u.y = fy_ * kSub, u.order = {}, u.path.clear();
                place_on_walkable(u);
            } else if (u.kind == UnitKind::Minion && u.alive && !u.still && u.tmp_size != 150) {
                u.alive = false, u.respawn_ms = now_ms;
            }
    }
    if (modes.sudden && m[MK::SuddenEndMs] > 0 && now_ms >= m[MK::SuddenEndMs] && !over) {  // the end: the healthier Nation Shrine wins
        std::int64_t best = -1;
        Team w = Team::FireNation;
        for (const Unit& n : units)
            if (n.kind == UnitKind::Nexus && n.alive && std::int64_t(n.hp) * 1'000 / std::max(1, n.stats.health.total()) > best)
                best = std::int64_t(n.hp) * 1'000 / std::max(1, n.stats.health.total()), w = n.team;
        mode_end(w);
    }
}

// ================================================================ [U-693] Ascent (Ascension): the Elder Colossus and the Mantle of the Avatar
void World::step_ascension() {
    const ModeRules& m = mode_rules();
    const ModeObj* claim = nullptr;
    for (const ModeObj& o : modes.objs)
        if (o.kind == ModeObjKind::Claim) claim = &o;
    if (!claim) return;
    if (!modes.boss_unit) {  // the ascendant stands at the claim (a monster of the map's list: no new one)
        Unit b = make_monster(claim->name.empty() ? "Lion Turtle" : claim->name, claim->x * kSub, claim->y * kSub);
        b.respawn_ms = 0;
        modes.boss_unit = spawn_unit(std::move(b)).id;
    }
    Unit* boss = find(modes.boss_unit);
    if (boss && !boss->alive && modes.boss_back_ms && now_ms >= modes.boss_back_ms && std::ranges::none_of(units, [](const Unit& u) { return u.mantle; })) {
        boss->respawn_ms = now_ms, modes.boss_back_ms = 0, modes.claim_open_until = 0;  // (step_match brings it back)
        add_feed("The Elder Colossus rises again");
    }
    for (Unit& u : units)  // the bearer is always seen
        if (u.mantle && u.alive) u.shown_until.fill(now_ms + 300);
    if (modes.claim_open_until <= now_ms) return;
    int teams_in = 0, who = -1;
    for (int t = 0; t < modes.teams; ++t)
        for (const Unit& u : units)
            if (champ_alive(u) && team_index(u.team) == t && d2(u, modes.claim_x, modes.claim_y) < 300LL * 300) {
                ++teams_in, who = t;
                break;
            }
    for (Unit& u : units) {
        if (!champ_alive(u)) continue;
        if (teams_in != 1 || team_index(u.team) != who || d2(u, modes.claim_x, modes.claim_y) >= 300LL * 300) {
            if (d2(u, modes.claim_x, modes.claim_y) < 600LL * 600) u.claim_since = 0;
            continue;
        }
        if (!u.claim_since) u.claim_since = now_ms;
        if (now_ms - u.claim_since < m[MK::AscClaimMs]) continue;
        u.claim_since = 0, u.mantle = true;  // ascended: bigger, stronger; the shockwave throws the enemies near
        modes.claim_open_until = 0;
        recompute_stats(u);
        u.hp = u.stats.health.total();
        for (Unit& o : units)
            if (champ_alive(o) && o.team != u.team && d2(o, u.ux(), u.uy()) < std::int64_t(m[MK::AscKnock]) * m[MK::AscKnock]) {
                knock(o, u.ux(), u.uy(), m[MK::AscKnock], u.id);
                apply_cc(u.stats, u.id, o, StatusKind::Stun, 1'000, 0);
            }
        add_feed(std::format("{} ascended: the Mantle of the Avatar", u.name));
        break;
    }
}

// ================================================================ [U-693] the Star Well (Dark Star): it pulls everyone in; only it kills
void World::step_star_well() {
    const ModeRules& m = mode_rules();
    for (const ModeObj& o : modes.objs) {
        if (o.kind != ModeObjKind::Well) continue;
        for (Unit& u : units) {
            if (!champ_alive(u)) continue;
            const std::int64_t dd = d2(u, o.x, o.y);
            if (dd <= std::int64_t(m[MK::StarRadius]) * m[MK::StarRadius]) {  // in the core: gone (the last enemy who hit it scores)
                Unit* k = nullptr;
                std::int64_t best = -1;
                for (const auto& [id, ms] : u.assist_by)
                    if (id && now_ms - ms <= 10'000 && ms > best)
                        if (Unit* c = find(id); c && c->kind == UnitKind::Champion && c->team != u.team) best = ms, k = c;
                star_kill_ = true;
                on_kill(k, u);
                star_kill_ = false;
                continue;
            }
            if (u.pulled || u.vanish_until > now_ms) continue;
            const std::int64_t missing = 100 - std::int64_t(u.hp) * 100 / std::max(1, u.stats.health.total());
            const std::int64_t speed = m[MK::StarPull] + m[MK::StarPullMissing] * missing;  // units a second
            const Dir d = dir_of(std::int64_t(o.x) - u.ux(), std::int64_t(o.y) - u.uy());
            u.x += std::int32_t(std::int64_t(d.x) * speed * kSub / kOne / cfg.tick_hz);
            u.y += std::int32_t(std::int64_t(d.y) * speed * kSub / kOne / cfg.tick_hz);
        }
    }
}

// ================================================================ [U-693] waves (Odyssey's monster waves; Doom Bots: the boosted bot team)
void World::step_waves() {
    const ModeRules& m = mode_rules();
    if (m[MK::WaveEveryMs] <= 0 || now_ms < modes.wave_next_ms || modes.wave_next_ms <= 0) return;
    modes.wave_next_ms += m[MK::WaveEveryMs];
    ++modes.wave;
    const Team t = team_of_index(m[MK::WaveTeam]);
    static constexpr const char* kKinds[] = {"Spirit Wolf", "Angry Beast", "Bandit", "Cursed Spirit", "Wandering Spirit"};
    const int count = m[MK::WaveCount] + m[MK::WaveGrow] * (modes.wave - 1);
    const bool boss = m[MK::WaveBossAt] > 0 && modes.wave == m[MK::WaveBossAt];
    for (int lane = 0; lane < lane_count(); ++lane) {
        const auto& path = lane_path(lane);
        const CellPt start = t == Team::FireNation ? path.front() : path.back();
        for (int k = 0; k < count + (boss && lane == 0); ++k) {
            const bool big = boss && lane == 0 && k == count;
            Unit w;
            w.kind = UnitKind::Minion, w.team = t, w.mtype = big ? MinionType::Super : MinionType::Melee, w.lane = std::uint8_t(lane);
            w.name = big ? "Face Stealer" : kKinds[std::size_t(k + modes.wave) % std::size(kKinds)];
            w.body = &kMinionBody;
            w.stats.health.base = big ? 2'000'000 : 50'000 + 8'000 * modes.wave;
            w.stats.attack.base = big ? 25'000 : 1'500 + 250 * modes.wave;
            w.stats.move_speed.base = 30'000, w.stats.turn_rate.base = 600, w.stats.range = Range::Melee;
            w.hp = w.stats.health.total(), w.attack_range = big ? 120 : 50, w.as100 = 100, w.sight = rules::kSightMinion;
            if (big) w.tmp_size = 120, w.tmp_size_until = kForever;
            w.x = cell_mid_units(start.first) * kSub + (k % 3 - 1) * 40 * kSub, w.y = cell_mid_units(start.second) * kSub + (k / 3) * 40 * kSub;
            w.lane_wp = t == Team::FireNation ? 1 : int(path.size()) - 2;
            Unit& s = spawn_unit(std::move(w));
            place_on_walkable(s);
            if (big) modes.boss_unit = s.id;
        }
    }
    add_feed(boss ? std::format("Wave {}: the boss comes!", modes.wave) : std::format("Wave {} of monsters", modes.wave));
}

}  // namespace em
