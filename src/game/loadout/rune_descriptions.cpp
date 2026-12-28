#include "game/loadout/rune_page.hpp"

namespace em::rune_page {
// Keep patch-specific IDs separate. Even the same name can have a different trigger.
std::string_view effect(int era, int id) {
    if (!reforged(era)) return {};
    switch (id) {
        case 9104: return "Start with 3% attack speed. Kills and takedowns build up to 10 Legend stacks worth 1.5% each.";
        case 8014: return "Deal 8% extra damage to enemy champions below 40% health.";
        case 8299: return "Below 60% health, deal 5–11% extra damage to champions. The bonus peaks at 30% health.";
        case 8126: return "Hit a champion already under crowd control for 10–45 extra true damage. Cooldown 4s.";
        case 8226: return "Spell hits on champions grant 25 max mana every 15s. At +250, recover 1% of missing mana every 5s.";
        case 8234: return "Move 1% faster. Other movement speed bonuses are 7% stronger.";
        case 8233: return "Stay above 70% health for 3–30 adaptive force as you level up.";
        case 8236: return "Gain increasing adaptive force every 10 minutes. Your total reaches 8, 24 and 48 at minutes 10, 20 and 30.";
        case 8451: return "Gain 3 max health per 8 nearby monster or enemy minion deaths. At 120 deaths, gain another 3.5% max health.";
        case 8306: return "While Flash recharges, channel for 2s to blink. Cooldown 20s. Entering champion combat locks it for 10s.";
        case 8304: return "Boots arrive free at 12 minutes with +10 move speed. Each takedown saves 45s. You cannot buy boots earlier.";
    }
    if (era == 2) {
        switch (id) {
            // Precision
            case 8005: return "Attack one champion 3 times in a row for 40–180 adaptive damage. They take 8–12% more damage from everyone for 6s.";
            case 8008: return "Damage a champion to gain 40–110% attack speed after 1.5s. It lasts 3s, extended to 6s by attacking champions.";
            case 8021: return "Move and attack to build 100 energy. Your next attack heals 3–60 plus scaling and grants 20% move speed for 1s.";
            case 8010: return "Champion hits grant 2–6 adaptive force per stack. At 5 stacks, convert 8% of damage to true damage and heal for that amount.";
            case 9101: return "Turn 20–100% of excess healing into a shield worth up to 10 plus 10% of your max health.";
            case 9111: return "Champion takedowns grant 20 gold and heal 12% of your missing health.";
            case 8009: return "Champion takedowns refill 20% of max mana and refund 10% of your ultimate cooldown.";
            case 9105: return "Start with 5% tenacity. Kills and takedowns add 2.5% per Legend stack, up to 10 stacks.";
            case 9103: return "Kills and takedowns build up to 20 Legend stacks. Each adds 0.6% life steal.";
            case 8017: return "Deal 5–15% extra damage to champions with 10–100% more max health than you.";
            // Domination
            case 8112: return "Land 3 separate hits on a champion in 3s for 30–180 adaptive damage plus 40% bonus AD and 25% AP. Cooldown 25–20s.";
            case 8124: return "Click your boots out of combat and channel for 1.5s. Gain 45% move speed for 15s or until a hit deals 60–180 bonus damage plus scaling.";
            case 8128: return "Hit a champion below half health for 20–60 adaptive damage plus scaling. Each soul adds 5 damage. Takedowns cut the 45s cooldown to 1.5s.";
            case 9923: return "Attack a champion for 110% attack speed over 3 attacks. Keep gaps under 2s. Recharge after 4s out of combat.";
            case 8139: return "Damage a champion to heal 18–35 plus 20% bonus AD and 10% AP. Cooldown 20s.";
            case 8143: return "Hit a champion after moving with a dash, blink or teleport, or leaving stealth. Gain 7 lethality and 6 magic penetration for 5s.";
            case 8136: return "Ward takedowns leave a visible ward for 120s outside your limit. Gain 2 adaptive force per spawn, plus 10 at 10 spawns.";
            case 8120: return "Expired wards leave a scout for 60s. Each spawn and enemy champion spotted grants 2 adaptive force, plus 10 at 10 stacks.";
            case 8138: return "Each of your first 10 champion takedowns grants 2 adaptive force. The tenth also grants 10 more.";
            case 8135: return "Heal for 1.5% of ability damage plus 2.5% per unique champion takedown. Area damage heals one third as much.";
            case 8134: return "Active items and trinkets recharge 15% faster, with another 5% cooldown reduction per unique champion takedown.";
            case 8105: return "Gain 10 move speed outside combat and 9 more for each different champion you help take down.";
            case 8106: return "Reduce your ultimate cooldown by 5% and another 4% for each different champion you help take down.";
            // Sorcery
            case 8214: return "Send Aery to damage an enemy champion for 10–40 or shield an ally for 35–80, plus scaling. Wait for Aery to return.";
            case 8229: return "Spell hits launch a comet for 30–100 adaptive damage plus scaling. Further hits shorten its 20–8s cooldown.";
            case 8230: return "Land 3 separate hits on a champion in 3s to gain 25–40% move speed and 75% slow resistance for 3s. Cooldown 15s.";
            case 8224: return "Magic damage that drops you below 30% health grants a 4s magic shield worth 40–120 plus scaling. Cooldown 60s.";
            case 8275: return "After your ultimate, pass through units and gain 100 move speed that fades over 2.5s. Base cooldown 60s.";
            case 8210: return "At level 10 gain 10% cooldown reduction. Each percentage point beyond the cap grants 2 adaptive force.";
            case 8237: return "Damaging a champion with a spell adds 15–35 magic damage after 1s. Cooldown 10s.";
            case 8232: return "In the river, gain 25 move speed and up to 30 adaptive force.";
            // Resolve
            case 8437: return "Every 4s in combat, hit a champion for 4% of your max health as magic damage, heal 2% and gain 5 max health. Ranged effects are 60% as strong.";
            case 8439: return "Immobilize a champion for 2.5s of bonus defenses equal to 70 plus 50% of bonus resists. Then burst for 10–120 plus 4% max health.";
            case 8465: return "Guard allies within 175 units or targeted by your spells. Damage to either grants both a 70–150 shield plus scaling and 20% move speed for 1.5s.";
            case 8446: return "Stay within 600 units of a tower for 3s. Your next hit adds 100 plus 35% of max health as physical damage. Cooldown 45s.";
            case 8463: return "Restrict a champion's movement to mark them for 4s. Allies who attack them heal 5 plus 1% of your max health over 2s.";
            case 8401: return "Shields grant 1–10 armor and magic resist. Your next champion attack adds 5–30 damage plus 1.5% bonus health and 8.5% of the shield.";
            case 8429: return "At 10 minutes, add 9 armor and magic resist, then increase both by 5%.";
            case 8444: return "After a champion damages you, recover 6 plus 4% of your missing health over 10s.";
            case 8473: return "After a champion hits you, their next 3 hits within 1.5s each deal 30–60 less damage. Cooldown 45s.";
            case 8453: return "Heals and shields you give or receive gain 5% strength. Targets below 40% health get another 10%.";
            case 8242: return "Casting a summoner spell adds 15% tenacity and slow resistance for 10s. Each summoner spell on cooldown adds 10% to both.";
            // Inspiration
            case 8351: return "Attacks slow champions for 2s, reaching 45–55% in melee or 30–40% at range. Item slows create a 60% slow zone for 5s.";
            case 8359: return "Cast an ability, then hit champions with your next 2 attacks. Each can earn 5 gold or a bonus reward.";
            case 8360: return "After 6 minutes, swap a summoner spell out of combat for one use. Each new choice cuts 20s from the 240s swap cooldown.";
            case 8313: return "At 10 minutes, use your stopwatch once for 2.5s of stasis. Selected defensive items have 15% shorter cooldowns.";
            case 8321: return "Borrow gold at the shop for a 50 gold fee. Your credit limit grows over time.";
            case 8316: return "After 3 minutes, absorb up to 3 lane minions. Gain 6% damage against each type absorbed and 3% more for repeats.";
            case 8345: return "Biscuits arrive at 2, 4 and 6 minutes. Recover 10% of missing health and mana, or 12% health without mana. Use or sell for +50 max mana.";
            case 8347: return "Gain 5% cooldown reduction for abilities, summoner spells and items. Raise the ability cooldown reduction cap by 5 points.";
            case 8410: return "Move 15% faster within 1000 units toward movement-impaired allies or enemies whose movement you hindered.";
            case 8352: return "Potions and biscuits restore half their health and mana immediately. Gain 5% move speed while they last and wait until they end to reuse.";
            default: return {};
        }
    }
    switch (id) {
        // Precision
        case 8005: return "Attack one champion 3 times in a row for 40–160 adaptive damage. Deal 8% extra damage until champion combat ends.";
        case 8008: return "Each champion attack adds 6% attack speed for 6s, or 4% at range. At 6 stacks, attacks deal extra damage that scales with attack speed.";
        case 8021: return "At 100 energy from moving and attacking, attack to heal 15–160 plus scaling and move 20% faster for 1s. Ranged attacks and minions reduce healing.";
        case 8010: return "Champion hits grant 2 stacks for 5s, or 1 on ranged attacks. Each grants 1.8–4 adaptive force. At 12, heal for 8% of champion damage, 5% at range.";
        case 9101: return "Land the killing blow on a unit to recover health.";
        case 9111: return "Champion takedowns grant 20 gold and heal 5% of missing health plus 2.5% of max health.";
        case 8009: return "Champion hits restore 6–50 mana or 6 energy every 8s. Takedowns restore 15% of max mana or energy.";
        case 9105: return "Kills and takedowns build up to 10 Legend stacks. Each grants 1.5 haste for basic abilities.";
        case 9103: return "Kills and takedowns grant 0.45% life steal per Legend stack. At 15 stacks, gain 85 max health.";
        case 8017: return "Deal 8% extra damage to champions above 60% health.";
        // Domination
        case 8112: return "Land 3 separate hits on a champion in 3s for 70–240 adaptive damage plus 10% bonus AD and 5% AP. Cooldown 20s.";
        case 8128: return "Hit a champion below half health for 30 adaptive damage plus scaling. Each soul adds 11 damage. Takedowns cut the 35s cooldown to 1s.";
        case 9923: return "Attack a champion to gain 90% attack speed, or 60% at range, and 2–20 true damage plus scaling for 3 attacks. Cooldown 10s.";
        case 8139: return "Damage a champion to heal 16–40 plus 10% bonus AD and 5% AP. Cooldown 20s.";
        case 8143: return "Hit a champion within 4s of a dash, leap, blink, teleport or leaving stealth for 20–80 extra true damage. Cooldown 10s.";
        case 8137: return "Track a nearby hidden ward for your team. From level 11, also reveal it for 10s. Cooldown 250s.";
        case 8140: return "Each of your first 18 champion takedowns adds 6 trinket haste. In modes without vision trinkets, gain 3 summoner haste instead.";
        case 8141: return "Enemy jungle wards gain 1 health and 30–45s of life, or 45–150s for stealth trinkets. River wards qualify from level 9.";
        case 8135: return "Earn 50 gold for your first unique champion takedown. Each new champion adds 20 to the reward, up to 130 gold.";
        case 8105: return "Each different champion you help take down grants 8 move speed outside combat.";
        case 8106: return "Gain 6 ultimate haste and 5 more for each different champion you help take down.";
        // Sorcery
        case 8214: return "Aery hits enemy champions for 10–50 or shields allies you aid for 20–100, plus scaling. Wait for Aery to return.";
        case 8229: return "Spell hits on champions launch a comet for 15–100 adaptive damage plus scaling. Damage doubles at 750 range. Cooldown 20–8s.";
        case 8230: return "Deal 25% of a champion's max health in 3s. Gain 50% slow resistance and 48% move speed for 4s, or 36% speed at range.";
        case 8992: return "Spell hits burn champions for 3–12 magic damage plus scaling each second. Burns last 1–4s and deal 75% more after 3s.";
        case 8224: return "Your ultimate deals 12% more damage, healing and shielding, or 8% more area damage. Takedowns cut its remaining cooldown by 7%.";
        case 8275: return "Cast a summoner spell to pass through units and move 15–45% faster for 2s. Longer cooldowns grant more speed.";
        case 8210: return "Gain 5 ability haste at levels 5 and 8. From level 11, champion takedowns cut remaining basic ability cooldowns by 20%.";
        case 8237: return "Damaging a champion with a spell adds 20–40 magic damage after 1s. Cooldown 10s.";
        case 8232: return "In the river, gain 10 move speed and 13–30 adaptive force.";
        // Resolve
        case 8437: return "Every 4s in combat, hit a champion for 3.5% of your max health as magic damage, heal 1.3% and gain 5 max health. Ranged effects are 40% as strong.";
        case 8439: return "Immobilize a champion for 2.5s of bonus defenses equal to 45 plus 75% of bonus resists. Then burst for 25–120 plus 8% bonus health.";
        case 8465: return "Guard allies within 350 units or targeted by your spells. Taking 50–165 damage while guarding shields both for 40–150 plus scaling for 1.5s.";
        case 8446: return "Every third tower attack adds 85 plus 28% of max health as physical damage, or 50 plus 20% at range. Cooldown 30s.";
        case 8463: return "Hinder a champion's movement to heal yourself and the weakest nearby ally for 10–50. Ranged users heal 70% as much. Cooldown 20s.";
        case 8401: return "A new shield adds 5–30 damage plus 2.5% bonus health and 15% of the shield to your next champion attack. Use within 2s of expiry.";
        case 8429: return "At 12 minutes, add 8 armor and magic resist, then increase both by 3%.";
        case 8444: return "After a champion damages you, recover 4% of your missing health over 10s.";
        case 8473: return "After a champion hits you, their next 3 hits within 1.5s each deal 30–60 less damage. Cooldown 55s.";
        case 8453: return "Gain 5% heal and shield power. Heals and shields given or received are 10% stronger below 40% target health.";
        case 8242: return "Gain 10 armor and magic resist during crowd control and for 2s afterward.";
        // Inspiration
        case 8351: return "Immobilize a champion to create 3 frozen zones. Enemies inside are slowed by 20% plus scaling and deal 15% less damage to your allies.";
        case 8360: return "After 6 minutes, swap a summoner spell out of combat for one use. Each new choice cuts 25s off the cooldown. Two swaps improve Smite.";
        case 8369: return "Hit within 0.25s of entering champion combat for 10 gold and 7% extra damage for 3s. Earn 50% of bonus damage as gold, or 35% at range.";
        case 8321: return "Recover 7.5% of the price of each Legendary item you buy.";
        case 8313: return "Receive a tonic at levels 3, 6 and 9. They grant minion damage and gold, temporary adaptive force, then a skill point.";
        case 8352: return "Drinking a potion delivers 40% of its healing immediately.";
        case 8345: return "Biscuits arrive at 2, 4 and 6 minutes. Heal 20 plus 2% max health, up to double at low health. Use or sell for +30 max health.";
        case 8347: return "Gain 18 haste for summoner spells and 10 haste for items.";
        case 8410: return "Move 7.5% faster toward enemies hindered by allies within 1000 units. Gain 15% instead toward enemies you hinder.";
        case 8316: return "Gain 1 ability haste per distinct item stat. At 5 different stats gain 8 adaptive force, rising to 20 at 10 stats.";
        default: return {};
    }
}
}  // namespace em::rune_page
