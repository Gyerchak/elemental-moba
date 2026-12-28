#include "game/loadout/domination.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/world.hpp"
#include <algorithm>

namespace em::domination {
namespace {
bool has(const Unit& u, int id) {
    const auto& p = u.loadout.league;
    return u.kind == UnitKind::Champion && (p.primary == 1 || p.secondary == 1) && rune_page::has(p, id);
}
bool old(const Unit& u) { return u.loadout.league.era == 2; }
constexpr int level(int n, int lo, int hi) { return lo + (hi - lo) * (std::clamp(n, 1, 18) - 1) / 17; }
constexpr int power(const Stats& s, int ad, int ap) {
    return int((std::int64_t(std::max(0, s.attack.bonus)) * ad + std::int64_t(std::max(0, s.ability_power)) * ap) / 100);
}
constexpr int electrocute(bool legacy, int n, const Stats& s) {
    return legacy ? level(n, 3000, 18000) + power(s, 40, 25) : level(n, 7000, 24000) + power(s, 10, 5);
}
constexpr int harvest(bool legacy, int n, const Stats& s, int souls) {
    return legacy ? level(n, 2000, 6000) + souls * 500 + power(s, 25, 15) : 3000 + souls * 1100 + power(s, 10, 5);
}
int adaptive(World& w, const Unit& u, const Unit& dst, int raw) {
    const auto& s = u.stats;
    std::int64_t def = dst.stats.elemental_defence.total();
    if (s.attack.bonus >= s.ability_power) def = w.smite_pierce(s, dst.stats.defence.total());
    else if (def > 0) def = std::max<std::int64_t>(0, def * std::clamp(10000 - s.magic_pen_pct, 0, 10000) / 10000 - s.magic_pen);
    return int(mitigate(raw, def));
}
bool impaired(const Unit& dst) {
    for (int i = 0; i < dst.st.size(); ++i)
        if (is_cc(dst.st[i].kind) && dst.st[i].source != dst.id) return true;
    return false;
}
constexpr bool third(std::vector<State::Contact>& hits, State::Contact current) {
    std::erase_if(hits, [&](auto h) { return current.when - h.when > 3000; });
    int count = 0;
    for (auto h : hits) {
        if (h.id != current.id) continue;
        if (current.slot >= 0 && current.slot == h.slot && current.cast == h.cast) return false;
        ++count;
    }
    if (count < 2) {
        hits.push_back(current);
        return false;
    }
    hits.clear();
    return true;
}
void quiet(World& w, Unit& u) {
    auto& r = u.domination_state;
    if (old(u) && r.key_ready && has(u, 9923)) r.key_ready = w.now_ms + 4000;
}
}

void mobility(World& w, Unit& u) {
    if (has(u, 8143)) u.domination_state.mobile_until = w.now_ms + 4000;
}

void tick(World& w, Unit& u) {
    auto& r = u.domination_state;
    if (!u.alive) {
        r.mobile_until = r.hail_until = r.remaining = 0;
        r.charges.clear();
        r.blades.clear();
        r.hidden = false;
        return;
    }
    if (has(u, 8143)) {
        const bool hidden = w.stealthed(u);
        if (!hidden && r.hidden) mobility(w, u);
        r.hidden = hidden;
    }
    if (r.remaining && w.now_ms > r.hail_until) {
        r.remaining = 0;
        if (!old(u)) r.key_ready = r.hail_until + 10000;
    }
    std::erase_if(r.blades, [&](auto h) { return w.now_ms - h.when > 3000; });
}

void windup(World& w, Unit& u, const Unit& target) {
    if (target.kind != UnitKind::Champion || target.team == u.team || !has(u, 9923)) return;
    auto& r = u.domination_state;
    if (!r.remaining && w.now_ms >= r.key_ready) {
        r.remaining = 3;
        r.hail_until = w.now_ms + (old(u) ? 2000 : 3000);
        r.key_ready = w.now_ms + (old(u) ? 4000 : 10000);
    }
}

int speed(const World& w, const Unit& u) {
    const auto& r = u.domination_state;
    if (!r.remaining || w.now_ms > r.hail_until || !has(u, 9923)) return 0;
    return old(u) ? 11000 : u.stats.range == Range::Ranged ? 6000 : 9000;
}

void fired(World& w, Unit& u, const Unit& target) {
    if (!speed(w, u)) return;
    auto& r = u.domination_state;
    if (!old(u) && target.kind == UnitKind::Champion)
        r.blades.push_back({target.id, w.now_ms, 0, -1});
    r.hail_until = w.now_ms + (old(u) ? 2000 : 3000);
    if (!--r.remaining) r.key_ready = w.now_ms + (old(u) ? 4000 : 10000);
}

void reset(World& w, Unit& u) {
    if (speed(w, u)) ++u.domination_state.remaining;
}

// Fold independently mitigated adaptive damage and unmitigated true damage into
// the triggering hit before shields. The bonus cannot trigger another keystone.
int hit(World& w, Unit* from, Unit& dst, int amount, bool attack) {
    if (!from || amount <= 0 || from->team == dst.team) return amount;
    quiet(w, *from);
    quiet(w, dst);
    if (dst.kind != UnitKind::Champion || from->kind != UnitKind::Champion || w.dmg_tag_.from == DmgFrom::Keystone) return amount;
    Unit& u = *from;
    auto& r = u.domination_state;
    const auto now = w.now_ms;
    const auto tag = w.dmg_tag_;
    const bool legacy = old(u);
    const bool basic = attack && (tag.from == DmgFrom::Auto || tag.from == DmgFrom::Other);
    const bool spell = tag.from == DmgFrom::Skill || tag.from == DmgFrom::Combo;
    if (now >= r.key_ready && has(u, 8112) && (basic || spell)) {
        const int slot = spell && tag.slot < u.ab.size() ? tag.slot : -1;
        const auto cast = slot < 0 ? now : u.ab[slot].last_cast_ms;
        if (third(r.charges, {dst.id, now, cast, slot})) {
            r.key_ready = now + (legacy ? level(u.level, 25000, 20000) : 20000);
            amount += adaptive(w, u, dst, electrocute(legacy, u.level, u.stats));
        }
    }
    if (now >= r.key_ready && has(u, 8128) && std::int64_t(dst.hp) * 2 < dst.stats.health.total()) {
        r.key_ready = now + (legacy ? 45000 : 35000);
        amount += adaptive(w, u, dst, harvest(legacy, u.level, u.stats, r.souls++));
    }
    if (!legacy && basic && has(u, 9923)) {
        auto it = std::ranges::find(r.blades, dst.id, &State::Contact::id);
        if (it != r.blades.end()) {
            amount += level(u.level, 200, 2000) + power(u.stats, 12, 10);
            r.blades.erase(it);
        }
    }
    if (now >= r.cheap_ready && has(u, 8126) && impaired(dst)) {
        r.cheap_ready = now + 4000;
        amount += level(u.level, 1000, 4500);
    }
    if (u.alive && now >= r.taste_ready && has(u, 8139)) {
        r.taste_ready = now + 20000;
        const int hp = legacy ? level(u.level, 1800, 3500) + power(u.stats, 20, 10)
                              : level(u.level, 1600, 4000) + power(u.stats, 10, 5);
        w.heal(u, hp, &u);
    }
    if (now < r.mobile_until && now >= r.impact_ready && (legacy || basic || spell) && has(u, 8143)) {
        r.impact_ready = now + (legacy ? 4000 : 10000);
        r.mobile_until = 0;
        if (legacy) {
            w.add_timed_stat(u, StatKey::PhysicalLethality, 700, false, 5000, 1, u.id);
            w.add_timed_stat(u, StatKey::MagicPen, 600, false, 5000, 1, u.id);
        } else amount += level(u.level, 2000, 8000);
    }
    return amount;
}

void takedown(World& w, Unit& u) {
    if (has(u, 8128)) {
        auto& ready = u.domination_state.key_ready;
        ready = std::min(ready, w.now_ms + (old(u) ? 1500 : 1000));
    }
}
}  // namespace em::domination
