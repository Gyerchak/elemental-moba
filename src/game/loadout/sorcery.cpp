#include "game/loadout/sorcery.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/mechanics/pathfind.hpp"
#include "game/world.hpp"
#include <algorithm>
#include <utility>

namespace em::sorcery {
namespace {
bool has(const Unit& u, int id) {
    const auto& p = u.loadout.league;
    return u.kind == UnitKind::Champion && (p.primary == 2 || p.secondary == 2) && rune_page::has(p, id);
}
bool old(const Unit& u) { return u.loadout.league.era == 2; }
constexpr int level(int n, int lo, int hi) { return lo + (hi - lo) * (std::clamp(n, 1, 18) - 1) / 17; }
constexpr int pct(int x, int bp) { return int(std::int64_t(x) * bp / 10000); }
struct Transcendence { int extra_haste, adaptive; };
constexpr Transcendence legacy_haste(int haste, bool insight) {
    const int cdr = 1000 + int((std::int64_t(10000) * haste + (10000 + haste) / 2) / (10000 + haste));
    const int cap = insight ? 4500 : 4000;
    const int active = std::min(cdr, cap);
    return {active * 10000 / (10000 - active) - haste, 2 * std::max(0, cdr - cap)};
}
int power(const Unit& u, int ap, int ad) {
    return pct(u.stats.ability_power, ap) + pct(u.stats.attack.bonus, ad);
}
bool focus(const Unit& u) { return std::int64_t(u.hp) * 10 > std::int64_t(u.stats.health.total()) * 7; }
bool water(const World& w, const Unit& u) {
    const int x = u.ux() / kCellUnits, y = u.uy() / kCellUnits;
    return Grid::in_bounds(x, y) && is_water(w.grid.at(x, y).surface());
}
int distance(const Unit& a, const Unit& b) { return int(isqrt(dist2(a.ux(), a.uy(), b.ux(), b.uy()))); }
bool aery(World& w, Unit& u, const Unit& dst) {
    if (!has(u, 8214) || w.now_ms < u.sorcery_state.key_ready) return false;
    u.sorcery_state.key_ready = w.now_ms + 2000 + distance(u, dst);
    return true;
}
void rush(World& w, Unit& u, const Unit& dst, int amount, int slot) {
    auto& r = u.sorcery_state;
    const auto now = w.now_ms;
    if (now < r.key_ready || !has(u, 8230) || !u.alive) return;
    std::erase_if(r.strikes, [now](auto h) { return h.at + 3000 < now; });
    const auto cast = slot < 0 ? now : u.ab[slot].last_cast_ms;
    if (old(u) && slot >= 0)
        for (auto h : r.strikes)
            if (h.slot == slot && h.cast == cast) return;
    r.strikes.push_back({dst.id, now, cast, slot, amount});
    if (old(u)) {
        if (r.strikes.size() < 3) return;
    } else {
        std::int64_t total = 0;
        for (auto h : r.strikes) if (h.id == dst.id) total += h.damage;
        if (total * 4 < dst.stats.health.total()) return;
    }
    r.strikes.clear();
    r.key_ready = now + (old(u) ? 15000 : level(u.level, 20000, 10000));
    r.rush_end = now + (old(u) ? 3000 : 4000);
    const int speed = old(u) ? level(u.level, 25, 40) : u.stats.range == Range::Ranged ? 36 : 48;
    u.st.add(StatusKind::Haste, r.rush_end, speed, u.id);
    w.recompute_stats(u);
}
int attack_bonus(World& w, Unit& u, Unit& dst, int amount, bool attack) {
    auto& r = u.sorcery_state;
    const auto now = w.now_ms;
    const bool legacy = old(u);
    const auto tag = w.dmg_tag_;
    const bool dot = tag.from == DmgFrom::Burn || (w.hit_flags_ & kHitDot);
    const bool spell = tag.from == DmgFrom::Skill || tag.from == DmgFrom::Combo || dot;
    const int slot = spell && tag.slot < u.skill.size() ? tag.slot : -1;
    const SkillDef* d = slot >= 0 ? u.skill[slot] : nullptr;
    const bool area = d && (d->pierce || d->radius > 0 || d->kind == SkillKind::Cone || d->kind == SkillKind::Wave);
    if (!legacy && d && d->ultimate && has(u, 8224)) amount += pct(amount, area ? 800 : 1200);
    if (dst.kind != UnitKind::Champion) return amount;
    if (!legacy || attack || spell) rush(w, u, dst, amount, slot);
    if ((attack || spell) && aery(w, u, dst)) {
        const int raw = level(u.level, 1000, legacy ? 4000 : 5000) + (legacy ? power(u, 1000, 1500) : power(u, 500, 1000));
        const auto def = u.stats.attack.bonus >= u.stats.ability_power ? w.smite_pierce(u.stats, dst.stats.defence.total()) : dst.stats.elemental_defence.total();
        amount += int(mitigate(raw, def));
    }
    if (!spell) return amount;
    if (has(u, 8226) && r.mana < 25000 && now >= r.mana_ready && u.stats.resource == ResourceKind::Mana) {
        r.mana += 2500;
        r.mana_ready = now + 15000;
        r.mana_at = now + 5000;
        if (u.alive) w.recompute_stats(u);
    }
    if (has(u, 8237) && now >= r.scorch_ready) {
        r.scorch_target = dst.id;
        r.scorch_ready = now + 10000;
        r.scorch_at = now + 1000;
        r.scorch = level(u.level, legacy ? 15 : 20, legacy ? 35 : 40);
    }
    if (has(u, 8229)) {
        if (now >= r.key_ready) {
            r.key_ready = now + level(u.level, 20000, 8000);
            r.comet_at = now + 825;
            r.x = dst.ux();
            r.y = dst.uy();
            r.comet = level(u.level, legacy ? 3000 : 1500, 10000) + (legacy ? power(u, 2000, 3500) : power(u, 500, 1000));
            if (!legacy) r.comet += r.comet * std::min(distance(u, dst), 750) / 750;
        } else if (legacy) r.key_ready -= (r.key_ready - now) * (dot ? 5 : area ? 10 : 20) / 100;
    }
    if (!legacy && has(u, 8992)) {
        const auto end = now + (dot ? 1000 : area ? 2000 : 4000);
        const int damage = level(u.level, 300, 1200) + power(u, 250, 700);
        auto it = std::ranges::find(r.burns, dst.id, &State::Fire::id);
        if (it == r.burns.end()) r.burns.push_back({dst.id, now, now + 1000, end, damage});
        else it->end = std::max(it->end, end), it->damage = damage;
    }
    return amount;
}
}

void refresh(const World& w, const Unit& u, Stats& s) {
    const auto& r = u.sorcery_state;
    int adaptive = 0;
    if (has(u, 8226)) s.mana += r.mana;
    if (has(u, 8210)) {
        if (!old(u)) add_stat(s, StatKey::Haste, u.level >= 8 ? 1000 : u.level >= 5 ? 500 : 0);
        else if (u.level >= 10) {
            const auto bonus = legacy_haste(std::max(0, s.non_elemental_haste), has(u, 8347));
            adaptive += bonus.adaptive;
            add_stat(s, StatKey::Haste, bonus.extra_haste);
        }
    }
    if (has(u, 8233) && focus(u)) adaptive += level(u.level, 300, 3000);
    if (has(u, 8232) && water(w, u)) {
        s.move_speed.bonus += old(u) ? 2500 : 1000;
        adaptive += level(u.level, old(u) ? 300 : 1300, 3000);
    }
    if (has(u, 8236)) {
        const auto n = w.now_ms / 600000;
        adaptive += int(400 * n * (n + 1));
    }
    if (adaptive && (s.ability_power > s.attack.bonus || (s.ability_power == s.attack.bonus && u.champ >= 0 &&
        u.champ < int(champions().size()) && champions()[u.champ].mage))) s.ability_power += adaptive;
    else s.attack.bonus += pct(adaptive, 6000);
    if (has(u, 8230) && r.rush_end > w.now_ms) {
        s.slow_resist += old(u) ? 7500 : 5000;
        s.slow_resist_ice += old(u) ? 7500 : 5000;
    }
}

std::int64_t speed(const World& w, const Unit& u, std::int64_t ms) {
    const auto left = u.sorcery_state.cloak_end - w.now_ms;
    if (left > 0 && old(u) && has(u, 8275)) ms += 10000 * left / 2500;
    if (has(u, 8234)) ms += ms / 100 + std::max<std::int64_t>(0, ms - u.stats.move_speed.base) * 7 / 100;
    return ms;
}

void cast(World& w, Unit& u, const SkillDef& d) {
    auto& r = u.sorcery_state;
    if (!has(u, 8275) || w.now_ms < r.cloak_ready) return;
    if (old(u) && d.ultimate) {
        r.cloak_ready = w.now_ms + 600000000 / (10000 + std::max(0, u.stats.non_elemental_haste));
        r.cloak_end = w.now_ms + 2500;
    } else if (!old(u) && d.summoner) {
        r.cloak_end = w.now_ms + 2000;
        u.st.add(StatusKind::Haste, r.cloak_end, 15 + std::clamp(d.cd_ms / 10000, 0, 30), u.id);
    } else return;
    u.ghost_until = std::max(u.ghost_until, r.cloak_end);
}

int support(World& w, Unit& u, Unit& ally, const SkillDef& d, int amount) {
    if (&u != &ally && ally.team == u.team && ally.kind == UnitKind::Champion && aery(w, u, ally)) {
        const int raw = old(u) ? level(u.level, 3500, 8000) + power(u, 2500, 4000) : level(u.level, 2000, 10000) + power(u, 500, 1000);
        const int value = w.lol_given_shield(&u, raw, &ally);
        ally.st.add(StatusKind::Shield, w.now_ms + 2000, value, u.id);
        u.stat_shielding += value / 100;
    }
    return !old(u) && d.ultimate && has(u, 8224) ? amount + pct(amount, 1200) : amount;
}

int hit(World& w, Unit* u, Unit& dst, int amount, bool physical, bool attack) {
    if (amount <= 0 || (u && u->team == dst.team)) return amount;
    if (u && w.dmg_tag_.from != DmgFrom::Keystone && u->loadout.league.era >= 2 &&
        (u->loadout.league.primary == 2 || u->loadout.league.secondary == 2))
        amount = attack_bonus(w, *u, dst, amount, attack);
    if (!physical && !w.dmg_type_ && old(dst) && has(dst, 8224)) {
        auto& r = dst.sorcery_state;
        if (w.now_ms >= r.orb_ready && dst.hp - amount < pct(dst.stats.health.total(), 3000)) {
            r.orb_ready = w.now_ms + 60000;
            r.orb_end = w.now_ms + 4000;
            r.orb = w.lol_given_shield(&dst, level(dst.level, 4000, 12000) + power(dst, 1000, 1500));
        }
        if (w.now_ms < r.orb_end) {
            const int absorbed = std::min(amount, r.orb);
            amount -= absorbed;
            r.orb -= absorbed;
        }
    }
    return amount;
}

void takedown(World& w, Unit& u) {
    if (old(u)) return;
    const bool axiom = has(u, 8224), transcend = has(u, 8210) && u.level >= 11;
    if (!axiom && !transcend) return;
    for (std::size_t i = 1; i < u.skill.size(); ++i)
        if (const auto* d = u.skill[i]; d && !d->summoner && (d->ultimate ? axiom : transcend))
            w.refund_cooldown(u, i, d->ultimate ? 7 : 20, 0, 0);
}

void tick(World& w, Unit& u) {
    if (u.loadout.league.primary != 2 && u.loadout.league.secondary != 2) return;
    auto& r = u.sorcery_state;
    const auto now = w.now_ms;
    if (u.alive) {
        bool changed = false;
        if (has(u, 8233) && r.focused != focus(u)) r.focused = !r.focused, changed = true;
        if (has(u, 8232) && r.river != water(w, u)) r.river = !r.river, changed = true;
        if (has(u, 8236) && r.storm != now / 600000) r.storm = int(now / 600000), changed = true;
        if (r.rush_end && now >= r.rush_end) r.rush_end = 0, changed = true;
        if (changed) w.recompute_stats(u);
        if (r.mana == 25000 && now >= r.mana_at && has(u, 8226)) {
            r.mana_at = now + 5000;
            u.res += std::max(0, u.res_max - u.res) / 100;
        }
    } else {
        r.orb = 0;
        r.strikes.clear();
        r.rush_end = r.cloak_end = 0;
    }
    if (!r.scorch_at && !r.comet_at && r.burns.empty()) return;
    // Snapshot IDs before damage, since a kill can add new units and invalidate references.
    struct Pending { std::uint32_t id; int points; bool physical; };
    std::vector<Pending> pending;
    if (r.scorch_at && now >= r.scorch_at) {
        r.scorch_at = 0;
        if (has(u, 8237)) pending.push_back({r.scorch_target, r.scorch, false});
    }
    if (r.comet_at && now >= r.comet_at) {
        r.comet_at = 0;
        if (has(u, 8229))
            for (const auto& t : w.units)
                if (t.alive && t.team != u.team && !t.is_structure() && t.kind != UnitKind::Inhibitor &&
                    dist2(r.x, r.y, t.ux(), t.uy()) <= 140 * 140 && w.targetable(t))
                    pending.push_back({t.id, (r.comet + 50) / 100, u.stats.attack.bonus >= u.stats.ability_power});
    }
    for (auto& burn : r.burns)
        while (now >= burn.next && burn.next <= burn.end) {
            const int damage = burn.next - burn.start > 3000 ? pct(burn.damage, 17500) : burn.damage;
            if (has(u, 8992)) pending.push_back({burn.id, (damage + 50) / 100, false});
            burn.next += 1000;
        }
    std::erase_if(r.burns, [&](auto b) {
        const auto* t = w.find(b.id);
        return b.end <= now || !t || !t->alive;
    });
    if (pending.empty()) return;
    const auto owner = u.id;
    const auto previous = std::exchange(w.dmg_tag_, DmgTag{DmgFrom::Keystone});
    for (auto p : pending)
        if (auto* t = w.find(p.id); t && t->alive) w.deal_damage(w.find(owner), *t, p.points, SubElement::Physical, p.physical, false);
    w.dmg_tag_ = previous;
}
}  // namespace em::sorcery
