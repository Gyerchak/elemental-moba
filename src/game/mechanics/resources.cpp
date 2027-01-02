// Health / resource regeneration [U-26][U-60..U-64][U-81][U-138][U-139][X-89].
#include <algorithm>
#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
#include "game/world.hpp"
#include "game/mechanics/cc_canister.hpp"
#include "game/loadout/classic_hooks.hpp"
#include "game/mobs/monsters.hpp"
#include "game/mechanics/element_rules.hpp"

namespace em {


void World::regen(Unit& u) {
    if (u.kind != UnitKind::Champion) return;
    const std::int32_t max_hp = u.stats.health.total();
    std::int64_t hp_rate = u.stats.hp_regen;  // hundredths / s: base [X-11] + Strength, items … [U-476][U-613] (recompute_stats)
    if (canister::equipped(u.skill[0]) && !u.st.has(StatusKind::Break))
        hp_rate += std::int64_t(max_hp) * canister::regen_bp(u.level) / 50'000;
    std::int64_t fount_hp = 0, fount_res = 0;
    std::int64_t mastery_mana = 0;
    if (u.loadout.league.era == 1) classic510::regen_rates(u, hp_rate, mastery_mana);
    fountain_regen(u, fount_hp, fount_res);  // fountain [X-12] ([sec-modes] shop.fountain_regen; [U-710] a section's own: fountains.cpp)
    hp_rate += fount_hp;
    if (u.flask_until > now_ms) {  // [U-81] intense flat heal; [U-209] counted on the flask
        hp_rate += 3'000;
        for (std::size_t sl = 0; sl < u.items.size(); ++sl)
            if (u.items[sl] >= 0 && kItems[std::size_t(u.items[sl])].active == ItemActive::SpiritFlask && tick % cfg.tick_hz == 0)
                u.item_impact[sl] += 30;  // 30 HP per second
    }
    if (!u.st.has(StatusKind::Frozen) || u.untargetable_until <= now_ms) u.hp = std::min<std::int64_t>(max_hp, u.hp + lol_healing(u, per_tick(hp_rate, tick, cfg.tick_hz), true));  // [U-481] regen is healing too ([U-612] its own cut)
    // [U-81] revive: 5 × 5 % max HP, one per second
    if (u.flask_revive > 0 && now_ms >= u.flask_next_ms) {
        heal(u, max_hp * 5 / 100, &u);  // (the flask's revive: my item heals me)
        --u.flask_revive;
        u.flask_next_ms = now_ms + 1'000;
    }
    if (u.kind == UnitKind::Champion) passive_proc(u, nullptr, 3);
    step_dota_items(u);  // [U-657] Dota-like item regeneration, passives, auras (dota.cpp)  // [U-416] passives on a timer (e.g. a heal every N s)
    // [U-339] the Avatar's small water pool: refills slowly, fast next to water, full on pole ice
    if (u.water_max > 0) {
        const int big = big_water_near(u);
        const Surface under = grid.at(u.ux() / kCellUnits, u.uy() / kCellUnits).surface();
        const std::int64_t wr = under == Surface::Glacier ? u.water_max : elements::kAvatarWaterRegen * (big ? 6 : 1);
        u.water = std::int32_t(std::min<std::int64_t>(u.water_max, u.water + per_tick(wr, tick, cfg.tick_hz)));
    }
    // resources
    if (const ChampionDef::OwnResource& o = champions()[std::size_t(u.champ)].own; o.on()) {  // [U-614] its own rules: no regeneration, a decay
        if (o.decay > 0 && now_ms - u.own_gain_ms >= o.decay_ms) u.res = std::int32_t(std::max<std::int64_t>(0, u.res - per_tick(o.decay, tick, cfg.tick_hz)));
        return;
    }
    std::int64_t r = u.res_regen + mastery_mana + (u.stats.resource == ResourceKind::Mana ? fount_res : 0);  // ([U-710] a section fountain's mana)
    if (u.jbuff == std::uint8_t(JungleBuff::Wisdom) && u.jbuff_until > now_ms) r = r * (100 + lol_buff(&u, kWisdomRegenPct - 100)) / 100;  // [U-366][U-484]
    if (!u.sbuffs.empty()) r = r * smite_regen_pct(u) / 100;  // [U-690] (sec-smite) Smite buffs
    switch (u.stats.resource) {
        case ResourceKind::Fuel:
            if (unlimited_fuel(sky_for(u))) {  // [U-138] ([avl-b4] [U-719] E9 my own comet too)
                u.res = u.res_max;
                return;
            }
            r = r * fuel_regen_pct(sky) / 100;  // [U-139] sun height
            break;
        case ResourceKind::Rage:  // [U-268] drains after 5 s without dealing or taking damage; the comet keeps it full
            if (u.duelist_era()) return; // health costs and stack decay own this bar
            if (unlimited_fuel(sky_for(u))) {
                u.res = u.res_max;
                return;
            }
            r = (now_ms - u.last_hurt_ms > kRageCombatMs && now_ms - u.last_victim_ms > kRageCombatMs) ? -u.res_regen : 0;
            if (r < 0) {
                u.res = std::int32_t(std::max<std::int64_t>(0, u.res + per_tick(r, tick, cfg.tick_hz)));
                return;
            }
            break;
        case ResourceKind::Water: {
            // [U-26][U-60] environment: on ice = unlimited, near water = very fast
            const int cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits;
            const Surface under = grid.at(cx, cy).surface();
            if (under == Surface::Glacier) {
                u.res = u.res_max;
                return;
            }
            const int reach = (200 + u.stats.water_collect_range / 100) / kCellUnits;
            int water = 0;
            for (int y = cy - reach; y <= cy + reach; y += 2)
                for (int x = cx - reach; x <= cx + reach; x += 2)
                    if (Grid::in_bounds(x, y)) {
                        const Surface s = grid.at(x, y).surface();
                        water += s == Surface::Water || s == Surface::DeepWater;
                    }
            r = r * (100 + std::min(water, 20) * 25) / 100;  // up to 6× [X-89]
            if (in_rain(u.ux(), u.uy())) r = r * (100 + elements::kRainRegenPct) / 100;  // [U-759] the rain refills it a little faster
            break;
        }
        default: break;
    }
    if (u.res_max > 0) u.res = std::int32_t(std::min<std::int64_t>(u.res_max, u.res + per_tick(r, tick, cfg.tick_hz)));
}

}  // namespace em
