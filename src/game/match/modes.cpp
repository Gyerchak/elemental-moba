// [U-691][U-693] League modes as systems: the numbers of every block, their text form, the mode presets, the augment data
// (see modes.hpp; the research behind each number: work/…/research/lol-modes.md — "NOT DOCUMENTED" numbers are our proposals).
#include "game/match/modes.hpp"
#include "game/versions.hpp"  // [U-698] version_context_changed

#include <algorithm>
#include <charconv>
#include <format>

#include "core/stats.hpp"
#include "game/match/game_rules.hpp"
#include "game/match/maps.hpp"

namespace em {

// default = the game as it was (a block whose numbers are not set does nothing); the presets set the modes' numbers
const ModeKeyInfo kModeKeys[std::size_t(MK::Count)] = {
    // economy and shop (S-ARAM-1, S-DOM-4, S-TT-3)
    {"economy.start_gold", "Start gold", 500, 0, 100'000, MB::Economy},
    {"economy.start_level", "Start level", 1, 1, 30, MB::Economy},
    {"economy.passive_gold", "Passive gold each period", 2, 0, 10'000, MB::Economy},
    {"economy.passive_gold_ms", "Passive gold period (ms)", 1'000, 100, 600'000, MB::Economy},
    {"economy.passive_gold_from_ms", "Passive gold starts at (ms)", 110'000, 0, 3'600'000, MB::Economy},
    {"economy.passive_xp", "Passive XP each period", 0, 0, 10'000, MB::Economy},
    {"economy.passive_xp_ms", "Passive XP period (ms)", 1'000, 100, 600'000, MB::Economy},
    {"economy.xp_pct", "XP gained %", 100, 0, 1'000, MB::Economy},
    {"economy.minion_gold_pct", "Minion and monster gold %", 100, 0, 1'000, MB::Economy},
    {"economy.kill_gold_pct", "Champion kill gold %", 100, 0, 1'000, MB::Economy},
    {"economy.near_minion_gold", "Gold per enemy minion dying near you", 0, 0, 1'000, MB::Economy},
    {"economy.near_minion_radius", "… within (units)", 1'250, 0, 5'000, MB::Economy},
    {"economy.respawn_pct", "Death timers %", 100, 0, 1'000, MB::Economy},
    {"economy.level_cap", "Highest level (0 = none)", 0, 0, 100, MB::Economy},
    {"economy.team_share_pct", "Minion / monster gold shared with the team %", 0, 0, 100, MB::Economy},
    {"economy.kill_bounty", "Champion kill gold (0 = the game's)", 0, 0, 5'000, MB::Economy},
    {"shop.recall", "Recall: 0 off, 1 as the map, 2 a channel", 1, 0, 2, MB::Economy},
    {"shop.recall_ms", "Recall channel (ms, 0 = the game's)", 0, 0, 60'000, MB::Economy},
    {"shop.buy", "Buying: 0 in the shop, 1 only dead or at spawn, 2 only in the shop phase, 3 anywhere", 0, 0, 3, MB::Economy},
    {"shop.fountain_regen", "The fountain heals", 1, 0, 1, MB::Economy},
    {"shop.base_gates_ms", "Base gates closed for (ms)", 0, 0, 600'000, MB::Economy},
    {"shop.no_wards", "No wards or ward items sold (the mode's own trinket only)", 0, 0, 1, MB::Economy},  // [U-699]
    {"economy.respawn_base_ms", "Death timer at level 1 (ms, 0 = the game's)", 0, 0, 600'000, MB::Economy},  // [tune-3v3]
    {"economy.respawn_level_ms", "… + per level above 1 (ms)", 0, 0, 60'000, MB::Economy},
    // the match
    {"match.structures", "Turrets, inhibitors and the Nation Shrine", 1, 0, 1, MB::Match},
    {"match.minions", "Lane minions", 1, 0, 1, MB::Match},
    {"match.jungle", "Jungle camps", 1, 0, 1, MB::Match},
    {"match.win", "Win: 0 the Nation Shrine, 1 the score, 2 the last team, 3 survive, 4 duel goals, 5 the last wave", 0, 0, 5, MB::Match},
    {"match.time_limit_ms", "Time limit (ms, 0 = none)", 0, 0, 7'200'000, MB::Match},
    {"match.survive_team", "Team that wins when the time runs out (survive)", 0, 0, kMaxTeams - 1, MB::Match},
    {"match.teams", "Teams", 2, 2, kMaxTeams, MB::Match},
    {"match.team_size", "Players per team (0 = the map's)", 0, 0, 6, MB::Match},
    {"showdown.kills", "Duel: kills to win", 2, 0, 20, MB::Match},
    {"showdown.cs", "Duel: minion kills to win", 100, 0, 1'000, MB::Match},
    {"showdown.turret", "Duel: the first turret wins", 1, 0, 1, MB::Match},
    {"match.camps_first_ms", "Jungle camps first at (ms, 0 = the map's)", 0, 0, 3'600'000, MB::Match},  // [tune-3v3]
    {"match.group_ms", "Bots push together from (ms)", 1'200'000, 0, 7'200'000, MB::Match},
    {"match.lane_push", "Bots: before then a won fight pushes each one's own lane", 0, 0, 1, MB::Match},
    {"match.unstick", "Bots: a move that does not move steps to open ground first", 0, 0, 1, MB::Match},
    // champion select (S-ARAM-5, One for All)
    {"pick.mode", "Pick: 0 the lobby's, 1 random, 2 random + bench, 3 one soul (team vote), 4 mirror pond", 0, 0, 4, MB::Pick},
    {"pick.offers", "Random champions offered", 2, 1, 5, MB::Pick},
    {"pick.third_pct", "Chance of one more offer %", 0, 0, 100, MB::Pick},
    {"pick.rerolls", "Redraws", 0, 0, 10, MB::Pick},
    // capture points (S-DOM-1, S-TT-1)
    {"capture.ms", "Capture time, one champion (ms)", 10'000, 500, 120'000, MB::Capture},
    {"capture.style", "Capture: 0 stand in the circle, 1 channel standing still", 1, 0, 1, MB::Capture},
    {"capture.radius", "Capture circle (units)", 450, 100, 3'000, MB::Capture},
    {"capture.revert_ms", "Unheld progress fades in (ms, 0 = never)", 30'000, 0, 600'000, MB::Capture},
    {"capture.interrupt_ms", "Wait after capture interruption (ms)", 2'500, 0, 30'000, MB::Capture},
    {"capture.two_step", "An enemy point: neutralise, then capture", 1, 0, 1, MB::Capture},
    {"capture.minions_capture", "Minions help capture", 1, 0, 1, MB::Capture},
    {"capture.shoot", "Owned points shoot enemy champions", 1, 0, 1, MB::Capture},
    {"capture.shoot_damage", "… damage", 150, 0, 5'000, MB::Capture},
    {"capture.shoot_range", "… range", 800, 0, 3'000, MB::Capture},
    {"capture.shoot_ms", "… every (ms)", 1'000, 200, 10'000, MB::Capture},
    {"capture.unlock_ms", "Points open at (ms)", 0, 0, 3'600'000, MB::Capture},
    {"capture.seal_ms", "Sealed after a capture (ms)", 0, 0, 3'600'000, MB::Capture},
    {"capture.reward_gold", "Gold to each capturer's teammate", 0, 0, 10'000, MB::Capture},
    {"capture.vision", "Owned points see around them", 1, 0, 1, MB::Capture},
    {"capture.minions", "Points send minions to the next point", 1, 0, 1, MB::Capture},
    {"capture.minion_ms", "… every (ms)", 30'000, 5'000, 600'000, MB::Capture},
    {"capture.minion_melee", "… melee minions", 2, 0, 10, MB::Capture},
    {"capture.minion_super", "… super minions", 1, 0, 10, MB::Capture},
    {"capture.buff_style", "Team buff by points held: 0 none, 1 speed / heal on kills, 2 gold / damage (before 5.11)", 0, 0, 2, MB::Capture},
    {"capture.buff_speed_pct", "1 point: + move speed %", 10, 0, 100, MB::Capture},
    {"capture.buff_heal_pct", "2 points: heal % max health per minion or monster kill", 1, 0, 100, MB::Capture},
    {"capture.buff_gold", "1 point (old): + gold per kill", 3, 0, 100, MB::Capture},
    {"capture.buff_damage_pct", "2 points (old): + damage %", 10, 0, 100, MB::Capture},
    {"capture.score", "Score race: points per capture", 0, 0, 1'000, MB::Capture},
    {"capture.team_play", "Bots: the whole team plays the points (a map with lanes)", 0, 0, 1, MB::Capture},  // [tune-3v3]
    {"capture.fog_seen", "The points and their capture are seen through the fog", 0, 0, 1, MB::Capture},
    // the score (S-DOM-2; a race: Ascension, Dark Star)
    {"score.start", "Score: each Nation Flame starts at", 500, 1, 100'000, MB::Score},
    {"score.drain", "Drain per second per point held fewer", 0, 0, 100, MB::Score},  // ([U-695] 0 by default: only a preset drains)
    {"score.kill", "A kill takes", 2, 0, 1'000, MB::Score},
    {"score.kill_floor", "Kills stop taking below", 100, 0, 100'000, MB::Score},
    {"score.race", "A race up to a target instead", 0, 0, 1, MB::Score},
    {"score.target", "Race target", 200, 1, 100'000, MB::Score},
    {"score.race_kill", "Race: points per kill", 1, 0, 1'000, MB::Score},
    {"score.race_kill_buffed", "Race: killing the Mantle's bearer", 5, 0, 1'000, MB::Score},
    {"score.race_boss", "Race: killing the boss", 5, 0, 1'000, MB::Score},
    // quests (S-DOM-2)
    {"quest.first_ms", "Spirit pledges start at (ms, 0 = none)", 0, 0, 3'600'000, MB::Quest},  // ([U-695] none by default: only a preset sets them)
    {"quest.repeat_ms", "A new pledge after (ms)", 300'000, 10'000, 3'600'000, MB::Quest},
    {"quest.damage", "A kept pledge takes from the enemy score", 20, 0, 10'000, MB::Quest},
    {"quest.mark_pct", "Mark of Resolve: + damage %", 10, 0, 100, MB::Quest},
    {"quest.mark_ms", "Mark of Resolve lasts (ms, 0 = until death)", 0, 0, 3'600'000, MB::Quest},
    // pads (S-ARAM-2, S-DOM-3, S-TT-3)
    {"pad.heal_missing_pct", "Life Bloom: heal % of missing health and mana", 8, 0, 100, MB::Pads},
    {"pad.heal_max_pct", "Life Bloom: heal % of max health and mana", 0, 0, 100, MB::Pads},
    {"pad.heal_flat", "Life Bloom (old): flat heal", 0, 0, 10'000, MB::Pads},
    {"pad.heal_flat_level", "Life Bloom (old): + per level", 0, 0, 1'000, MB::Pads},
    {"pad.heal_beam_ms", "Life Bloom: the beam after (ms, 0 = none)", 2'500, 0, 30'000, MB::Pads},
    {"pad.heal_beam_radius", "… its circle (units)", 850, 0, 3'000, MB::Pads},
    {"pad.heal_beam_pct", "… heals % of missing health and mana", 16, 0, 100, MB::Pads},
    {"pad.heal_respawn_ms", "Life Bloom grows back (ms)", 90'000, 1'000, 3'600'000, MB::Pads},
    {"pad.heal_first_ms", "Life Bloom first (outer, ms)", 105'000, 0, 3'600'000, MB::Pads},
    {"pad.heal_first2_ms", "Life Bloom first (inner, ms)", 150'000, 0, 3'600'000, MB::Pads},
    {"pad.speed_pct", "Wind Ring: + move speed %", 40, 0, 300, MB::Pads},
    {"pad.speed_ms", "Wind Ring: for (ms)", 6'000, 0, 60'000, MB::Pads},
    {"pad.wisp_missing_pct", "Wisp Bloom: heal % of missing health and mana", 20, 0, 100, MB::Pads},
    {"pad.wisp_speed_pct", "Wisp Bloom: + move speed %", 40, 0, 300, MB::Pads},
    {"pad.wisp_speed_ms", "Wisp Bloom: for (ms)", 3'000, 0, 60'000, MB::Pads},
    {"pad.wisp_respawn_ms", "Wisp Bloom grows back (ms)", 90'000, 1'000, 3'600'000, MB::Pads},
    {"pad.wisp_first_ms", "Wisp Bloom first (ms)", 150'000, 0, 3'600'000, MB::Pads},
    {"pad.wisp_flat", "Wisp Bloom: flat heal", 0, 0, 10'000, MB::Pads},  // [tune-3v3]
    {"pad.wisp_flat_level", "… + per level above 1", 0, 0, 1'000, MB::Pads},
    {"pad.wisp_mana", "Wisp Bloom: flat mana", 0, 0, 10'000, MB::Pads},
    {"pad.wisp_mana_level", "… + per level above 1", 0, 0, 1'000, MB::Pads},
    {"pad.wisp_speed_fade", "Wisp Bloom: the speed fades over its time", 0, 0, 1, MB::Pads},
    {"pad.core_shield", "Great Spirit Core: shield", 300, 0, 10'000, MB::Pads},
    {"pad.core_shield_level", "… + per level", 20, 0, 1'000, MB::Pads},
    {"pad.core_ms", "… lasts (ms)", 20'000, 1'000, 600'000, MB::Pads},
    {"pad.core_proc", "… strike on hits (magic damage)", 60, 0, 5'000, MB::Pads},
    {"pad.core_proc_ms", "… at most every (ms)", 1'000, 100, 60'000, MB::Pads},
    {"pad.core_respawn_ms", "… comes back (ms)", 120'000, 1'000, 3'600'000, MB::Pads},
    {"pad.core_channel_ms", "… taking it (channel, ms)", 1'500, 0, 30'000, MB::Pads},
    // the mode aura (S-ARAM-1, URF, One for All, Spellbook)
    {"aura.haste", "Aura: + ability haste", 0, -300, 1'000, MB::Aura},
    {"aura.summoner_haste", "Aura: + summoner spell haste", 0, 0, 1'000, MB::Aura},
    {"aura.tenacity", "Aura: + tenacity %", 0, 0, 100, MB::Aura},
    {"aura.move_speed", "Aura: + move speed", 0, -500, 1'000, MB::Aura},
    {"aura.ooc_move_speed", "Aura: + move speed out of combat", 0, 0, 1'000, MB::Aura},
    {"aura.mana_regen", "Aura: mana per second (hundredths of % of max)", 0, 0, 1'000, MB::Aura},
    {"aura.cost_pct", "Aura: skill costs %", 100, 0, 1'000, MB::Aura},
    {"aura.health_cost_pct", "Aura: health costs %", 100, 0, 1'000, MB::Aura},
    {"aura.heal_others_pct", "Aura: heals on others %", 100, 0, 1'000, MB::Aura},
    {"aura.shield_pct", "Aura: shields %", 100, 0, 1'000, MB::Aura},
    {"aura.far_damage_pct", "Aura: damage from far enemy champions %", 100, 0, 100, MB::Aura},
    {"aura.far_range", "… farther than (units)", 1'000, 0, 5'000, MB::Aura},
    {"aura.structure_pct", "Aura: + damage to buildings % (grows 1 % a minute)", 0, 0, 100, MB::Aura},
    {"aura.attack_speed", "Aura: + attack speed %", 0, 0, 1'000, MB::Aura},
    {"aura.cd_pct", "Aura: cooldowns %", 100, 5, 1'000, MB::Aura},
    {"aura.heal_embargo", "Aura: healing grows from 50 % to 100 % over 25 minutes", 0, 0, 1, MB::Aura},
    {"aura.minion_aoe_pct", "Aura: area skills on minions %", 100, 0, 100, MB::Aura},
    {"aura.melee_defence", "Aura: melee champions + elemental defence", 0, 0, 1'000, MB::Aura},
    {"aura.balance", "Aura: per-champion balance table (balance.<champion> lines)", 0, 0, 1, MB::Aura},
    {"aura.health_pct", "Aura: + max health %", 0, 0, 500, MB::Aura},
    // the boss buff (S-TT-2)
    {"boss.first_ms", "The boss first at (ms, 0 = the map's)", 0, 0, 3'600'000, MB::Boss},
    {"boss.respawn_ms", "The boss comes back after (ms, 0 = the map's)", 0, 0, 3'600'000, MB::Boss},
    {"boss.buff_ms", "Crest of Wrath lasts (ms)", 180'000, 1'000, 3'600'000, MB::Boss},
    {"boss.ghost_ms", "… the champions walk through units (ms)", 180'000, 0, 3'600'000, MB::Boss},
    {"boss.minion_pct", "… the minions' bonus %", 100, 0, 1'000, MB::Boss},
    {"boss.minion_radius", "… only minions near a champion of the team (units, 0 = all of them)", 0, 0, 5'000, MB::Boss},  // [tune-3v3]
    {"boss.fear_ms", "… a minion's first contact fears the enemy minions near (ms, 0 = none)", 0, 0, 10'000, MB::Boss},
    // the snowball (S-ARAM-3)
    {"snowball.force", "Everyone has the Ice Seeker on H", 0, 0, 1, MB::Snowball},
    {"snowball.range", "Ice Seeker: range", 1'600, 200, 5'000, MB::Snowball},
    {"snowball.cd_ms", "… cooldown (ms)", 80'000, 1'000, 600'000, MB::Snowball},
    {"snowball.width", "… width", 80, 10, 400, MB::Snowball},
    {"snowball.damage", "… true damage", 15, 0, 5'000, MB::Snowball},
    {"snowball.damage_level", "… + per level", 5, 0, 500, MB::Snowball},
    {"snowball.reveal_ms", "… reveals the hit enemy (ms)", 3'000, 0, 30'000, MB::Snowball},
    {"snowball.recast_ms", "Ice Dash: open for (ms)", 3'000, 0, 30'000, MB::Snowball},
    {"snowball.dash_speed", "Ice Dash: speed", 2'500, 500, 10'000, MB::Snowball},
    {"snowball.refund_pct", "Ice Dash: cooldown back %", 25, 0, 100, MB::Snowball},
    // frost pups (S-ARAM-4)
    {"pups.treats", "Pup Treats at the start", 1, 0, 10, MB::Pups},
    {"pups.treats_max", "Pup Treats held at most", 2, 0, 10, MB::Pups},
    {"pups.turret_treats", "+ treats for the team's first turret kill", 1, 0, 10, MB::Pups},
    {"pups.split_at", "A pup fed this many treats splits", 10, 2, 100, MB::Pups},
    // rounds (Arena)
    {"round.shop_ms", "Bouts: shop phase (ms)", 45'000, 3'000, 600'000, MB::Rounds},
    {"round.shop_short_ms", "… when everyone is ready (ms)", 6'000, 1'000, 600'000, MB::Rounds},
    {"round.combat_ms", "… longest fight (ms)", 120'000, 10'000, 3'600'000, MB::Rounds},
    {"round.end_ms", "… pause after a fight (ms)", 3'000, 0, 60'000, MB::Rounds},
    {"round.health", "Spirit Pool (team health)", 100, 1, 10'000, MB::Rounds},
    {"round.reset", "Health and cooldowns reset each phase", 1, 0, 1, MB::Rounds},
    {"round.dummy", "A training dummy in the shop phase", 1, 0, 1, MB::Rounds},
    {"round.winners", "Places that count as a win", 4, 1, kMaxTeams, MB::Rounds},
    // the closing ring (Arena; Blitz's closing flame)
    {"ring.start_ms", "Circle of Flame starts after (ms)", 30'000, 0, 600'000, MB::Ring},
    {"ring.close_ms", "… closes for (ms)", 5'000, 500, 60'000, MB::Ring},
    {"ring.pause_ms", "… then waits (ms)", 5'000, 0, 60'000, MB::Ring},
    {"ring.radius", "… starts at (units)", 1'600, 300, 20'000, MB::Ring},
    {"ring.min_radius", "… smallest (units)", 250, 0, 10'000, MB::Ring},
    {"ring.steps", "… closes in steps", 6, 1, 50, MB::Ring},
    {"ring.damage_pct", "Scorch: % of max health a second (true)", 6, 0, 100, MB::Ring},
    {"ring.damage_grow", "… + % per second outside", 2, 0, 100, MB::Ring},
    {"ring.grievous", "… healing cut %", 40, 0, 100, MB::Ring},
    {"ring.char", "Scorch Circle stacks stay", 1, 0, 1, MB::Ring},
    {"ring.whole_map_ms", "A closing circle over the whole map at (ms, 0 = none)", 0, 0, 7'200'000, MB::Ring},
    // battle objects (Arena, Butcher's Bridge)
    {"lotus.hp", "Spirit Lotus: hits to open", 3, 1, 50, MB::Battle},
    {"lotus.first_ms", "… first after (ms)", 15'000, 0, 3'600'000, MB::Battle},
    {"lotus.respawn_ms", "… grows back (ms)", 25'000, 1'000, 3'600'000, MB::Battle},
    {"lotus.heal_pct", "… each hit heals % of max health", 6, 0, 100, MB::Battle},
    {"lotus.shield", "… shield (hundredths of % of max health)", 780, 0, 10'000, MB::Battle},
    {"lotus.shield_ms", "… shield lasts (ms)", 3'000, 0, 60'000, MB::Battle},
    {"lotus.mana_pct", "… mana % of max", 15, 0, 100, MB::Battle},
    {"lotus.refund_pct", "… cooldowns back %", 20, 0, 100, MB::Battle},
    {"cone.first_ms", "Geyser Cone: first after (ms)", 5'000, 0, 3'600'000, MB::Battle},
    {"cone.respawn_ms", "… comes back (ms)", 20'000, 1'000, 3'600'000, MB::Battle},
    {"cone.knock", "… throws units (units)", 600, 0, 3'000, MB::Battle},
    {"pillar.form_ms", "Earth Pillars rise over (ms)", 4'000, 0, 60'000, MB::Battle},
    {"pillar.damage_pct", "… a falling pillar: % max health (true)", 30, 0, 100, MB::Battle},
    {"pillar.knock_ms", "… stun (ms)", 660, 0, 10'000, MB::Battle},
    {"gate.travel_ms", "Wind Gate: travel (ms)", 1'750, 0, 30'000, MB::Battle},
    {"gate.cd_ms", "… closed after a use (ms)", 12'000, 0, 600'000, MB::Battle},
    {"cannon.vanish_ms", "Surge Cannon: aim for up to (ms)", 10'000, 500, 60'000, MB::Battle},
    {"cannon.range", "… throws up to (units)", 6'500, 500, 20'000, MB::Battle},
    {"cannon.range_late", "… after the outer turret fell (units)", 4'500, 500, 20'000, MB::Battle},
    {"cannon.shield", "… landing shield", 75, 0, 10'000, MB::Battle},
    {"cannon.shield_level", "… + per level", 16, 0, 1'000, MB::Battle},
    {"cannon.damage", "… landing damage (magic)", 120, 0, 10'000, MB::Battle},
    {"cannon.damage_level", "… + per level", 20, 0, 1'000, MB::Battle},
    {"cannon.knock_ms", "… knock-up (ms)", 1'250, 0, 10'000, MB::Battle},
    {"cannon.cd_ms", "… usable again after (ms)", 20'000, 0, 600'000, MB::Battle},
    // augments and forges (Arena)
    {"augment.choices", "Charms offered", 3, 1, 6, MB::Augments},
    {"augment.max", "Charms held at most", 6, 1, 20, MB::Augments},
    {"augment.rerolls", "Redraws for the whole match", 4, 0, 50, MB::Augments},
    {"augment.offers_max", "One charm offered to at most (players a round)", 4, 1, 32, MB::Augments},
    {"anvil.choices", "Elemental Forge: offers", 3, 1, 6, MB::Augments},
    // random events (Nexus Blitz)
    {"events.every_ms", "Omens every (ms, 0 = none)", 0, 0, 3'600'000, MB::Events},
    {"events.jitter_ms", "… up to this much later (ms)", 30'000, 0, 600'000, MB::Events},
    {"events.warn_ms", "… announced before (ms)", 30'000, 0, 600'000, MB::Events},
    {"events.first_ms", "… the first at (ms)", 300'000, 0, 3'600'000, MB::Events},
    {"events.length_ms", "… an omen lasts (ms)", 90'000, 10'000, 600'000, MB::Events},
    {"events.mask", "… which (bits: 1 closing flame, 2 hill, 4 escort, 8 dummy)", 15, 1, 15, MB::Events},
    {"events.gold", "… gold for each winner", 300, 0, 10'000, MB::Events},
    // On Fire! (Nexus Blitz)
    {"onfire.kills", "Ablaze after kills in a row (0 = never)", 0, 0, 50, MB::OnFire},
    {"onfire.burn", "… burns enemies near (a second)", 40, 0, 5'000, MB::OnFire},
    {"onfire.cd_pct", "… cooldowns run at %", 200, 100, 1'000, MB::OnFire},
    {"onfire.taken_melee", "… melee take + damage %", 25, 0, 500, MB::OnFire},
    {"onfire.taken_ranged", "… ranged take + damage %", 35, 0, 500, MB::OnFire},
    {"onfire.bounty", "… gold for its killer", 800, 0, 10'000, MB::OnFire},
    {"onfire.bounty_team", "… gold for the killer's team", 200, 0, 10'000, MB::OnFire},
    // sudden death (Nexus Blitz)
    {"sudden.at_ms", "Sudden death at (ms, 0 = never)", 0, 0, 7'200'000, MB::Sudden},
    {"sudden.end_ms", "… the match ends at (ms, 0 = never)", 0, 0, 7'200'000, MB::Sudden},
    {"sudden.golem_hp", "… shrine golem health", 40'000, 100, 1'000'000, MB::Sudden},
    {"sudden.golem_attack", "… shrine golem attack", 420, 0, 100'000, MB::Sudden},
    {"sudden.respawn_ms", "… death timers (ms)", 15'000, 1'000, 600'000, MB::Sudden},
    // brawlers (Black Market Brawlers)
    {"brawlers.shell_ms", "Tide Shells: one every (ms, 0 = none)", 0, 0, 3'600'000, MB::Brawlers},
    {"brawlers.kill", "… per kill", 2, 0, 100, MB::Brawlers},
    {"brawlers.assist", "… per assist", 1, 0, 100, MB::Brawlers},
    {"brawlers.epic", "… per epic monster (each teammate)", 1, 0, 100, MB::Brawlers},
    {"brawlers.cost", "A brawler costs (shells)", 5, 0, 100, MB::Brawlers},
    // ascension (Ascension)
    {"ascend.claim_ms", "Ascent: claiming the Mantle (ms)", 3'000, 0, 60'000, MB::Ascension},
    {"ascend.health", "Mantle: + health", 50, 0, 10'000, MB::Ascension},
    {"ascend.health_level", "… + per level", 50, 0, 1'000, MB::Ascension},
    {"ascend.power", "Mantle: + attack and ability power", 60, 0, 10'000, MB::Ascension},
    {"ascend.power_level", "… + per level", 12, 0, 1'000, MB::Ascension},
    {"ascend.pen_pct", "Mantle: + penetration %", 15, 0, 100, MB::Ascension},
    {"ascend.haste", "Mantle: + ability haste", 25, 0, 500, MB::Ascension},
    {"ascend.heal_cut", "Mantle: healing received − %", 50, 0, 100, MB::Ascension},
    {"ascend.return_ms", "The Elder Colossus returns after (ms)", 15'000, 0, 600'000, MB::Ascension},
    {"ascend.knock", "Mantle shockwave throws (units)", 600, 0, 3'000, MB::Ascension},
    // the star well (Dark Star)
    {"star.pull", "Star Well pull (units a second)", 80, 0, 2'000, MB::Star},
    {"star.pull_missing", "… + per % missing health", 4, 0, 100, MB::Star},
    {"star.radius", "… death core (units)", 220, 10, 3'000, MB::Star},
    {"star.no_death", "Champions die only in the well", 1, 0, 1, MB::Star},
    {"star.points", "… points per champion it takes", 5, 0, 1'000, MB::Star},
    // waves (Odyssey, Doom Bots)
    {"waves.every_ms", "Monster waves every (ms, 0 = none)", 0, 0, 3'600'000, MB::Waves},
    {"waves.count", "… monsters in the first wave", 6, 1, 100, MB::Waves},
    {"waves.grow", "… more in each next wave", 1, 0, 50, MB::Waves},
    {"waves.boss_at", "… the boss comes with wave (0 = none)", 0, 0, 1'000, MB::Waves},
    {"waves.team", "… they fight for team", 1, 0, kMaxTeams - 1, MB::Waves},
    {"doom.damage_pct", "Doom Constructs: bot damage %", 100, 10, 1'000, MB::Waves},
    {"doom.xp_pct", "… bot XP %", 100, 10, 1'000, MB::Waves},
    {"doom.player_haste", "… players + item haste", 0, 0, 1'000, MB::Waves},
    // the book of ultimates (Ultimate Spellbook)
    {"book.offers", "Avatar Scroll: ultimates offered (0 = none)", 0, 0, 6, MB::Book},
    {"book.pick_ms", "… time to pick (ms)", 30'000, 1'000, 600'000, MB::Book},
    {"book.cd_ms", "… its cooldown (ms)", 131'000, 1'000, 600'000, MB::Book},
    {"book.swap_first_ms", "… first swap at (ms)", 480'000, 0, 7'200'000, MB::Book},
    {"book.swap_every_ms", "… then every (ms)", 360'000, 10'000, 7'200'000, MB::Book},
    {"book.swap_gold", "… a swap gives gold", 300, 0, 10'000, MB::Book},
    {"book.swap_bonus", "… the first swaps that give gold and stats", 4, 0, 50, MB::Book},
    {"pick.summoners_only", "Allow only summoner spells on G/H", 0, 0, 1, MB::Pick},
    {"match.camp_radius", "Shared monster focus within this spawn radius (units, 0 = off)", 0, 0, 3'000, MB::Match},
    {"match.minion_focus", "League minions defend champions against direct attacks", 0, 0, 1, MB::Match},
    {"match.camp_respawn_ms", "Grouped camps return after the last kill (ms, 0 = individual)", 0, 0, 3'600'000, MB::Match},
    {"capture.damage_interrupt", "Circle capture pauses for each champion taking damage", 0, 0, 1, MB::Capture},
    {"capture.no_stealth", "Stealthed champions cannot capture or contest", 0, 0, 1, MB::Capture},
    {"capture.fixed_revert", "Opponents erase progress at the unattended decay rate", 0, 0, 1, MB::Capture},
    {"capture.vision_radius", "Owned point sight radius (units)", 1'000, 0, 5'000, MB::Capture},
    {"capture.true_sight", "Owned point detection radius (units, 0 = off)", 0, 0, 5'000, MB::Capture},
    {"capture.buff_stats", "Gold buff style: increase attack and elemental power instead of all damage", 0, 0, 1, MB::Capture},
    {"economy.minion_gold_flat", "Minion and monster gold adjustment before scaling", 0, -1'000, 1'000, MB::Economy},
    {"match.camp_mirror_x", "Reflect camps across the vertical centre line", 0, 0, 1, MB::Match},
    {"pad.wisp_energy", "Energy restored by a relic", 0, 0, 10000, MB::Pads},
    {"pad.wisp_fury", "Fury restored by a relic", 0, 0, 10000, MB::Pads},
};

namespace {
bool read_int(std::string_view v, std::int32_t& out) {
    while (!v.empty() && v.front() == ' ') v.remove_prefix(1);
    while (!v.empty() && v.back() == ' ') v.remove_suffix(1);
    std::int32_t x = 0;
    const auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), x);
    if (ec != std::errc() || p != v.data() + v.size()) return false;
    out = x;
    return true;
}
const ModeRules& defaults() {
    static const ModeRules d;
    return d;
}
}  // namespace

ModeRules::ModeRules() {
    for (std::size_t k = 0; k < v.size(); ++k) v[k] = kModeKeys[k].def;
}
std::int32_t ModeRules::at(ML l, int r, std::int32_t def) const {
    const auto& x = lists[std::size_t(l)];
    if (x.empty()) return def;
    return x[std::size_t(std::clamp(r - 1, 0, int(x.size()) - 1))];
}

bool parse_object(std::string_view text, ModeObject& out) {
    std::vector<std::string_view> w;
    while (!text.empty()) {
        while (!text.empty() && text.front() == ' ') text.remove_prefix(1);
        if (text.empty()) break;
        const std::size_t e = text.find(' ');
        if (w.size() == 4 || (w.size() == 3 && text.substr(0, e) != "m")) {  // the name: the rest of the line
            w.push_back(text);
            break;
        }
        w.push_back(text.substr(0, e));
        text = e == std::string_view::npos ? std::string_view{} : text.substr(e);
    }
    if (w.size() < 3) return false;
    ModeObject o;
    std::size_t k = 0;
    while (k < std::size(kObjKindKeys) && w[0] != kObjKindKeys[k]) ++k;
    if (k == std::size(kObjKindKeys)) return false;
    o.kind = ModeObjKind(k);
    std::int32_t x = 0, y = 0;
    if (!read_int(w[1], x) || !read_int(w[2], y) || !Grid::in_bounds(x, y)) return false;
    o.cell = {x, y};
    std::size_t i = 3;
    if (i < w.size() && w[i] == "m") o.mirrored = true, ++i;
    if (i < w.size()) o.name = std::string(w[i]);
    out = std::move(o);
    return true;
}
std::string object_line(const ModeObject& o) {
    return std::format("{} {} {}{}{}", kObjKindKeys[std::size_t(o.kind)], o.cell.first, o.cell.second, o.mirrored ? " m" : "",
                       o.name.empty() ? "" : " " + o.name);
}

bool set_mode_rule(ModeRules& m, std::string_view key, std::string_view value) {
    for (std::size_t k = 0; k < std::size(kModeKeys); ++k)
        if (key == kModeKeys[k].key) {
            std::int32_t x = 0;
            if (!read_int(value, x)) return false;
            m.v[k] = std::clamp(x, kModeKeys[k].lo, kModeKeys[k].hi);
            return true;
        }
    for (std::size_t l = 0; l < std::size(kModeListKeys); ++l)
        if (key == kModeListKeys[l]) {
            std::vector<std::int32_t> out;
            while (!value.empty()) {
                const std::size_t c = value.find(',');
                std::int32_t x = 0;
                if (!read_int(value.substr(0, c), x)) return false;
                if (l >= std::size_t(ML::TurretHp) && l <= std::size_t(ML::TurretHelpVictim)) {
                    if (out.size() >= (ML(l) == ML::TurretHeat ? 32u : 4u) || x < 0) return false;
                    switch (ML(l)) {
                        case ML::TurretPeriodMs: if (x < 200 || x > 5'000) return false; break;
                        case ML::TurretShotSpeed: if (x < 1 || x > 20'000) return false; break;
                        case ML::TurretHelpVictim: if (x > 1) return false; break;
                        case ML::TurretHp: if (x > 100'000) return false; break;
                        default: if (x > 10'000) return false; break;
                    }
                }
                out.push_back(x);
                value = c == std::string_view::npos ? std::string_view{} : value.substr(c + 1);
            }
            m.lists[l] = std::move(out);
            return true;
        }
    if (key == "shop.deny") return m.shop_deny = std::string(value), true;
    if (key == "pad.wisp_fury_users") return m.wisp_fury_users = std::string(value), true;
    if (key == "shop.allow") return m.shop_allow = std::string(value), true;
    if (key == "shop.extra") return m.shop_extra = std::string(value), true;  // [U-699]
    if (key == "shop.start") return m.shop_start = std::string(value), true;
    if (key == "boss.monster") return m.boss = std::string(value), true;
    if (key == "object") {
        ModeObject o;
        if (!parse_object(value, o)) return false;
        m.objects.push_back(std::move(o));
        return true;
    }
    if (key.starts_with("balance.")) return true;  // (per-champion balance rows: read by mode_balance, lol_modes.cpp)
    return false;
}

std::vector<std::pair<std::string, std::string>> mode_rule_lines(const ModeRules& m) {
    std::vector<std::pair<std::string, std::string>> out;
    const ModeRules& d = defaults();
    for (std::size_t k = 0; k < std::size(kModeKeys); ++k)
        if (m.v[k] != d.v[k]) out.push_back({kModeKeys[k].key, std::to_string(m.v[k])});
    for (std::size_t l = 0; l < std::size(kModeListKeys); ++l)
        if (!m.lists[l].empty()) {
            std::string s;
            for (const std::int32_t x : m.lists[l]) s += (s.empty() ? "" : ",") + std::to_string(x);
            out.push_back({kModeListKeys[l], s});
        }
    if (!m.shop_deny.empty()) out.push_back({"shop.deny", m.shop_deny});
    if (!m.wisp_fury_users.empty()) out.push_back({"pad.wisp_fury_users", m.wisp_fury_users});
    if (!m.shop_allow.empty()) out.push_back({"shop.allow", m.shop_allow});
    if (!m.shop_extra.empty()) out.push_back({"shop.extra", m.shop_extra});  // [U-699]
    if (!m.shop_start.empty()) out.push_back({"shop.start", m.shop_start});
    if (!m.boss.empty()) out.push_back({"boss.monster", m.boss});
    for (const ModeObject& o : m.objects) out.push_back({"object", object_line(o)});
    return out;
}

// ================================================================ the presets
// A preset = rule lines (the same text a map file or version.txt holds). The objects' cells belong to the preset's map.
// The numbers follow research/lol-modes.md; "(proposal)" = no source had it.
namespace {
constexpr ModePreset kModePresets[] = {
    {"normal", "Normal", "the map as it is: no mode blocks", "", ""},
    // ---- Dominion (S-DOM-1 … S-DOM-4): five Spirit Seals on a ring, the Nation Flames drain by seals held fewer, pledges, blooms
    {"spirit_crossing", "Spirit Crossing", "5 v 5 on the Seal Ring: hold more Spirit Seals than the enemy and their Nation Flame burns down",
     "seal_ring",
     "allow.mode_economy 1\nallow.mode_match 1\nallow.capture_points 1\nallow.objective_score 1\nallow.mode_quests 1\nallow.map_pads 1\n"
     "allow.mode_picks 1\npick.summoners 1,2,3,4,5,6,7,12,13,14\n"  // [U-695] Dominion's spells: Garrison and Promote instead of Teleport and Smite
     "match.structures 0\nmatch.minions 0\nmatch.jungle 0\nmatch.win 1\n"
     "capture.ms 10000\ncapture.style 1\ncapture.speed 100,160,220,270,300\ncapture.revert_ms 30000\ncapture.interrupt_ms 2500\n"
     "capture.minions 1\ncapture.minion_ms 30000\nscore.start 500\nscore.drain 1\nscore.kill 2\nscore.kill_floor 100\n"
     "quest.first_ms 300000\nquest.repeat_ms 300000\nquest.damage 20\nquest.mark_pct 10\n"
     "pad.heal_missing_pct 0\npad.heal_max_pct 20\npad.heal_beam_ms 0\npad.heal_respawn_ms 30000\npad.heal_first_ms 0\npad.heal_first2_ms 0\n"
     "pad.speed_pct 40\npad.speed_ms 6000\n"
     "economy.start_level 3\neconomy.start_gold 1400\neconomy.passive_gold 26\neconomy.passive_gold_ms 5000\neconomy.passive_gold_from_ms 0\n"
     "economy.passive_xp 72\neconomy.passive_xp_ms 10000\neconomy.respawn_pct 60\nshop.recall 2\nshop.recall_ms 4500\n"
     "object point 256 80 Gale Mill\nobject point 118 150 Ember Forge\nobject point 118 362 Stone Quarry\nobject point 394 150 Earth Bore\n"
     "object point 394 362 Ash Grave\nobject heal 150 182 m\nobject heal 150 330 m\nobject heal 256 112\nobject heal 256 222\nobject heal 222 256 m\n"
     "object speed 256 290\nobject speed 226 240\nobject speed 286 240\nobject core 236 256 m\nobject spawn 24 256 1\nobject spawn 487 255 2"},
    // ---- Twisted Treeline (S-TT-1 … S-TT-3) on the Foggy Swamp: two altars, the Swamp Monster's crest, the Wisp Bloom
    {"twin_altars", "Twin Altars", "3 v 3 on the Foggy Swamp: take the Spirit Altars for team buffs; the Swamp Monster's Crest of Wrath strengthens your minions",
     "foggy_swamp",
     "allow.mode_economy 1\nallow.capture_points 1\nallow.map_pads 1\nallow.boss_buff 1\n"
     "capture.ms 9000\ncapture.style 0\ncapture.radius 400\ncapture.unlock_ms 150000\ncapture.seal_ms 90000\ncapture.reward_gold 80\n"
     "capture.vision 1\ncapture.minions 0\ncapture.shoot 0\ncapture.two_step 0\ncapture.minions_capture 0\ncapture.buff_style 1\n"
     "capture.speed 100,150,190\ncapture.damage_interrupt 1\ncapture.interrupt_ms 2000\ncapture.no_stealth 1\n"
     "capture.revert_ms 9000\ncapture.fixed_revert 1\ncapture.true_sight 400\n"
     "capture.buff_speed_pct 10\ncapture.buff_heal_pct 1\neconomy.minion_gold_flat 3\n"
     "boss.monster Swamp Monster\nboss.first_ms 600000\nboss.respawn_ms 360000\nboss.buff_ms 180000\nboss.ghost_ms 180000\nepic.vilemaw.on 0\n"
     "pad.wisp_missing_pct 20\npad.wisp_first_ms 150000\npad.wisp_respawn_ms 90000\n"
     "economy.start_gold 850\n"
     "object altar 196 256 m\nobject wisp 256 296"},
    // ---- ARAM (S-ARAM-1 … S-ARAM-6) on the Howling Gorge
    {"frostbridge", "Frostbridge Brawl", "5 v 5 on one lane: random champions with a bench, Life Blooms, the Ice Seeker, frost pups; no recall, buy only when dead",
     "howling_gorge",
     "allow.mode_economy 1\nallow.mode_picks 1\nallow.map_pads 1\nallow.mode_aura 1\nallow.snowball 1\nallow.frost_pups 1\nallow.summoner_spells 1\n"
     "pick.mode 2\npick.offers 2\npick.third_pct 15\npick.summoners 1,2,3,4,5,6,7,11,12\n"  // ([U-695] no Teleport or Smite there; Clarity only there)
     "economy.start_level 3\neconomy.start_gold 1400\neconomy.passive_gold 60\neconomy.passive_gold_ms 10000\neconomy.passive_gold_from_ms 60000\n"
     "economy.passive_xp 5\neconomy.passive_xp_ms 1000\neconomy.near_minion_gold 6\neconomy.near_minion_radius 1250\neconomy.kill_bounty 180\n"
     "economy.respawn_s 11,13,15,17,19,21,22,24,26,28,30,32,34,36,38,40\n"
     "shop.recall 0\nshop.buy 1\nshop.fountain_regen 0\nshop.base_gates_ms 15000\n"
     "pad.heal_missing_pct 8\npad.heal_beam_ms 2500\npad.heal_beam_radius 850\npad.heal_beam_pct 16\npad.heal_respawn_ms 90000\n"
     "pad.heal_first_ms 105000\npad.heal_first2_ms 150000\n"
     "aura.summoner_haste 70\naura.mana_regen 10\naura.heal_others_pct 50\naura.far_damage_pct 80\naura.far_range 1000\naura.structure_pct 25\n"
     "aura.minion_aoe_pct 75\naura.melee_defence 15\naura.balance 1\n"  // [U-769] its balance.<champion> rows named built-ins: gone
     "snowball.force 1\npups.treats 1\npups.treats_max 2\n"
     "object heal 200 330 m 1\nobject heal 132 398 m 2\nobject mist_gate 80 432 m\nobject pup 238 262 m\nobject pup 266 234 m"},
    // ---- Arena (a5): teams of two, bouts, the Spirit Pool, Circle of Flame, lotuses, pillars, charms, forges
    {"ember_pit", "Ember Pit", "2 v 2 v 2 v 2: bouts in the pits, a shop phase between them, Charms of the Four, the Circle of Flame; last team standing",
     "ember_pit",
     "allow.mode_economy 1\nallow.mode_match 1\nallow.round_phases 1\nallow.closing_ring 1\nallow.battle_objects 1\nallow.augments 1\n"
     "match.teams 4\nmatch.team_size 2\nmatch.structures 0\nmatch.minions 0\nmatch.jungle 0\nmatch.win 2\n"
     "shop.buy 2\nshop.recall 0\neconomy.start_gold 0\neconomy.passive_gold 0\n"
     "round.level 3,5,7,9,11,12,13,14,15,16,17,18\nround.gold 500,500,0,2500,0,2250,500,0,2250,500,0,2250\n"
     "round.damage 15,15,15,15,20,20,20,20,30,30,30,30,35,35,35,35,100\nround.health 100\nround.winners 2\n"
     "augment.rounds 1,5,8,11\naugment.rarity 0,1,1,2\nanvil.rounds 3,7,10\nanvil.kind 1,0,0\n"
     "ring.start_ms 30000\nring.close_ms 5000\nring.pause_ms 5000\nring.radius 1600\n"
     "object pit 150 150\nobject pit 362 362\nobject pit 362 150\nobject pit 150 362\n"
     "object lotus 150 128\nobject lotus 362 384\nobject lotus 362 128\nobject lotus 150 384\n"
     "object pillar 130 150\nobject pillar 170 150\nobject pillar 342 362\nobject pillar 382 362\nobject cone 150 172\nobject cone 362 340\n"
     "object pillar 362 170\nobject pillar 150 342\nobject gate 342 140\nobject gate 382 160\n"
     "object spawn 40 256 1\nobject spawn 471 255 2\nobject spawn 256 40 3\nobject spawn 255 471 4\n"
     "object spawn 40 40 5\nobject spawn 471 471 6\nobject spawn 40 471 7\nobject spawn 471 40 8\n"
     "object forge 52 268 m\nobject forge 268 52\nobject forge 243 459"},
    {"ember_pit_8", "Ember Pit: eight teams", "8 teams of two in the pits, four fights at a time",
     "ember_pit", "@ember_pit\nmatch.teams 8\nround.winners 4"},
    // ---- [U-693] legacy modes
    {"spirit_rush", "Spirit Rush", "Omens (random events) every few minutes, Ablaze streaks, the shrines march as golems at 18:00",
     "foggy_swamp",
     "allow.random_events 1\nallow.on_fire 1\nallow.sudden_death 1\nallow.mode_aura 1\nallow.mode_economy 1\nallow.closing_ring 1\nallow.capture_points 1\n"
     "events.every_ms 180000\nevents.jitter_ms 30000\nevents.warn_ms 30000\nevents.first_ms 240000\nevents.length_ms 90000\nevents.gold 300\n"
     "onfire.kills 3\nsudden.at_ms 1080000\nsudden.end_ms 1800000\naura.summoner_haste 70\neconomy.team_share_pct 30\neconomy.passive_xp 10\n"
     "economy.passive_xp_ms 5000\nshop.recall_ms 4500\nshop.recall 2\ncapture.ms 6000\ncapture.style 0\ncapture.shoot 0\ncapture.minions 0"},
    {"rapid_spirit", "Rapid Spirit", "Boundless Energy: no skill costs, +300 ability haste, +25 % tenacity, +60 speed, more attack speed and XP",
     "",
     "allow.mode_aura 1\nallow.mode_economy 1\naura.cost_pct 0\naura.health_cost_pct 50\naura.haste 300\naura.summoner_haste 300\naura.tenacity 25\n"
     "aura.move_speed 60\naura.attack_speed 50\naura.heal_embargo 1\naura.shield_pct 70\naura.balance 1\neconomy.passive_xp 90\n"
     "economy.passive_xp_ms 30000\neconomy.kill_bounty 200\neconomy.minion_gold_pct 150"},  // [U-769] (its balance row named a built-in)
    {"rapid_spirit_random", "Rapid Spirit: all random", "Rapid Spirit with random champions", "", "@rapid_spirit\nallow.mode_picks 1\npick.mode 1"},
    {"rapid_spirit_2014", "Rapid Spirit (first)", "The first Rapid Spirit (2014): cooldowns −80 %, no mana costs (unverified numbers)", "",
     "allow.mode_aura 1\naura.cost_pct 0\naura.cd_pct 20\naura.attack_speed 50"},
    {"sloth_spirit", "Sloth Spirit", "Costs doubled, cooldowns tripled, everyone slow", "",
     "allow.mode_aura 1\naura.cost_pct 200\naura.cd_pct 300\naura.move_speed -225\naura.attack_speed 0"},
    {"one_soul", "One Soul", "The team votes and plays one champion; +70 summoner haste, +40 speed out of combat", "",
     "allow.mode_picks 1\nallow.mode_aura 1\npick.mode 3\naura.summoner_haste 70\naura.ooc_move_speed 40"},
    {"mirror_pond", "Mirror Pond", "Both teams play the same champion, on the Howling Gorge", "howling_gorge",
     "@frostbridge\npick.mode 4"},
    {"avatar_scroll", "Avatar Scroll", "Pick an ultimate of another champion for your H key; swap it every 6 minutes", "",
     "allow.spellbook 1\nallow.mode_economy 1\nallow.mode_aura 1\nbook.offers 4\nbook.cd_ms 131000\neconomy.start_level 3\neconomy.start_gold 950\n"
     "aura.summoner_haste 80\naura.ooc_move_speed 40\naura.health_pct 10"},
    {"ascent", "Ascent", "Kill the Elder Colossus and claim the Mantle of the Avatar; a race to 200 points", "seal_ring",
     "allow.ascension 1\nallow.objective_score 1\nallow.capture_points 1\nallow.mode_economy 1\nallow.mode_match 1\n"
     "match.structures 0\nmatch.minions 0\nmatch.jungle 0\nmatch.win 1\nscore.race 1\nscore.target 200\nscore.race_kill 1\nscore.race_kill_buffed 5\n"
     "score.race_boss 5\nscore.kill 0\ncapture.score 3\ncapture.style 0\ncapture.shoot 0\ncapture.minions 0\ncapture.two_step 0\ncapture.seal_ms 30000\n"
     "capture.ms 4000\nscore.drain 0\neconomy.start_level 3\neconomy.start_gold 1300\neconomy.passive_gold 56\neconomy.passive_gold_ms 10000\n"
     "shop.recall 0\nshop.buy 1\nvision_pct 60\n"  // ([U-695] the sandstorm: much less sight)
     "object claim 256 256 Lion Turtle\nobject altar 150 150\nobject altar 362 150\nobject altar 256 400\nobject spawn 24 256 1\nobject spawn 487 255 2"},
    {"six_winds", "Six Winds", "Six players a team on any map", "", "allow.mode_match 1\nmatch.team_size 6"},
    {"voyage_rescue", "Voyage: Rescue", "Five players against waves of monsters and a final boss; Charms over time", "",
     "allow.monster_waves 1\nallow.augments 1\nallow.mode_match 1\nwaves.every_ms 45000\nwaves.count 4\nwaves.grow 2\nwaves.boss_at 10\nwaves.team 1\n"
     "match.win 5\naugment.at_min 2,6,10,14,18\naugment.rarity 0,1,1,2,2"},
    {"dying_star", "Dying Star", "3 v 3, a Star Well in the middle pulls everyone in; only the well kills; first to 100", "seal_ring",
     "allow.star_well 1\nallow.objective_score 1\nallow.mode_match 1\nallow.mode_economy 1\nallow.map_pads 1\nmatch.team_size 3\nmatch.structures 0\n"
     "match.minions 0\nmatch.jungle 0\nmatch.win 1\nscore.race 1\nscore.target 100\nscore.race_kill 0\nscore.kill 0\nscore.drain 0\nstar.points 5\n"
     "economy.start_level 3\neconomy.start_gold 0\neconomy.passive_gold 0\nshop.buy 3\npad.heal_max_pct 100\npad.heal_missing_pct 0\npad.heal_beam_ms 0\n"
     "pad.heal_first_ms 0\npad.heal_first2_ms 0\npad.heal_respawn_ms 30000\n"
     "object well 256 256\nobject heal 200 200 m\nobject heal 312 200 m\nobject spawn 24 256 1\nobject spawn 487 255 2"},
    {"doom_constructs", "Doom Constructs", "Your team against boosted bots; survive 15 minutes", "",
     "allow.monster_waves 1\nallow.mode_match 1\ndoom.damage_pct 160\ndoom.xp_pct 155\ndoom.player_haste 50\nwaves.team 1\nmatch.win 3\n"
     "match.time_limit_ms 900000\nmatch.survive_team 0"},
    {"smugglers_brawlers", "Smugglers' Brawlers", "Earn Tide Shells, hire a brawler that joins every wave, upgrade it", "",
     "allow.brawlers 1\nbrawlers.shell_ms 60000\nbrawlers.kill 2\nbrawlers.assist 1\nbrawlers.epic 1\nbrawlers.cost 5\n"
     "brawlers.upgrade 5,10,20\nbrawlers.attack 10,30,60\nbrawlers.health 100,300,600"},
    {"duel_pit", "Duel Pit", "1 v 1 on one lane; two kills, 100 minion kills or the first turret wins", "howling_gorge",
     "allow.mode_match 1\nallow.mode_economy 1\nmatch.team_size 1\nmatch.win 4\nshowdown.kills 2\nshowdown.cs 100\nshowdown.turret 1\n"
     "economy.start_level 3\neconomy.start_gold 1400\nshop.recall 1"},
    {"tidewreck_bridge", "Tidewreck Bridge", "The single lane with Surge Cannons by the fountains and a Spirit Lotus", "howling_gorge",
     "@frostbridge\nallow.battle_objects 1\nobject cannon 52 450 m\nobject lotus 180 330 m\nlotus.respawn_ms 60000\nlotus.first_ms 40000\n"
     "lotus.refund_pct 8\nlotus.heal_pct 6\nlotus.mana_pct 15\nlotus.shield 1200\nlotus.shield_ms 12000"},
    {"old_frostbridge", "Frostbridge Brawl (old)", "Frostbridge Brawl before 2018: flat Life Blooms by level, a faster Ice Seeker (2015 numbers), redraws", "howling_gorge",
     "@frostbridge\npick.mode 1\npick.rerolls 2\npad.heal_missing_pct 0\npad.heal_flat 55\npad.heal_flat_level 5\npad.heal_beam_ms 0\n"
     "pad.heal_respawn_ms 60000\npad.heal_first_ms 180000\npad.heal_first2_ms 180000\nsnowball.range 2500\nsnowball.cd_ms 20000\nsnowball.width 100\n"
     "snowball.damage 5\nsnowball.damage_level 3"},
    {"seal_trio", "Seal Trio", "Three seals, first to take 500 from the enemy Nation Flame", "seal_ring",
     "@spirit_crossing\nscore.drain 2\nobject point 256 80 Gale Mill\nobject point 118 362 Stone Quarry\nobject point 394 362 Ash Grave"},
    {"old_altars", "Twin Altars (old)", "Twin Altars before V5.11: altars give gold per kill, attack and elemental power", "foggy_swamp",
     "@twin_altars\ncapture.unlock_ms 180000\ncapture.buff_style 2\ncapture.buff_gold 3\ncapture.buff_damage_pct 10\ncapture.buff_stats 1\neconomy.minion_gold_flat 0"},
    // ---- [U-699] the old 3v3 mode (Twisted Treeline, V5.11 … V7.x: the last years of the old runes and masteries) as OUR OWN preset on our
    // own map (the Crescent Hollow): the League game system; only the classic runes and masteries in the loadout (no keystones, trees,
    // shards, aspects); its summoner spells (all of that time but the Ice Seeker; Moon Calm left the map at V5.22: the 2015 variant); its
    // item rules (no wards, the Crescent Lamp sweeper, the map's own items, the Witchcap-like hood instead of the Hourglass and the Crown);
    // the altars (S-TT-1: open at 2:30, 9 s, sealed 90 s, 80 gold, vision, 1 altar +10 % speed, 2 altars 1 % health a kill); the Web Mother
    // (sec-epic's objective: 10:00, every 6:00, the Mother's Wrath on the minions; the Crest's 3 min of walking through units from the
    // boss block); the Wisp Bloom (2:30, 90 s); 850 gold at level 1 (S-TT-3)
    {"hollow_altars", "Hollow Altars", "3 v 3 on two lanes in the Crescent Hollow: take the Spirit Altars, slay the Web Mother; the old runes and masteries",
     "crescent_hollow",
     "allow.league 1\nallow.dota 0\nallow.smite 0\nallow.margonem 0\nallow.mode_economy 1\nallow.mode_picks 1\nallow.capture_points 1\nallow.map_pads 1\n"
     "allow.boss_buff 1\nallow.objectives 1\nallow.summoner_spells 1\nallow.aspects 0\nallow.snowball 0\nallow.objective_score 0\nallow.mode_quests 0\n"
     // [U-784] Keep lane assignment for the jungle bot, without modern role trials, companions or ward quests.
     "rule.lol_position_era 1\nrule.level_cap 18\nrule.lol_smite_era 3\nrule.lol_jungle_item_era 3\nrule.lol_support_era 2\nrule.ward_era 2\n"
     "loadout.parts runes, quints, masteries\npick.summoners_only 1\npick.summoners 1,2,3,4,5,6,7,8,9\n"
     "shop.no_wards 1\nshop.start Crescent Lamp\nshop.extra Wisp-Witch Hood,Moonpetal Spellblade,Hollow Reaver\n"
     "shop.deny Hourglass of Ages,Masterforged Hourglass of Ages,Crown of Ages,Masterforged Crown of Ages\n"
     "capture.ms 9000\ncapture.style 0\ncapture.radius 400\ncapture.speed 100,150,190\ncapture.unlock_ms 150000\ncapture.seal_ms 90000\n"
     "capture.reward_gold 80\ncapture.vision 1\ncapture.minions 0\ncapture.shoot 0\ncapture.two_step 0\ncapture.minions_capture 0\n"
     "capture.damage_interrupt 1\ncapture.interrupt_ms 2000\ncapture.no_stealth 1\n"
     "capture.revert_ms 9000\ncapture.fixed_revert 1\ncapture.true_sight 400\n"
     "capture.buff_style 1\ncapture.buff_speed_pct 10\ncapture.buff_heal_pct 1\neconomy.minion_gold_flat 3\n"
     "capture.team_play 1\ncapture.fog_seen 1\n"  // [tune-3v3] T02: the whole team plays the altars from 2:30; T12: their capture seen through the fog
     "boss.monster Web Mother\nboss.buff_ms 180000\nboss.ghost_ms 180000\n"
     // [tune-3v3] how the old mode PLAYED (research/tt-gameplay-study.md, its tuning list T01 … T14):
     // T06 the Crest (V5.11): the minion table near a living champion of the team (1 600) and the fear of the first contact (how long:
     // our number), not the Gloom-like aura of the League objective
     "boss.minion_pct 100\nboss.minion_radius 1600\nboss.fear_ms 1500\nepic.vilemaw.aura 0\n"
     // T09 the Wisp Bloom = the Ghost Relic: 94 … 315 health and 90 … 328 mana by level, + 20 % speed fading over 5 s, 2:30, 90 s
     "pad.wisp_missing_pct 0\npad.wisp_flat 94\npad.wisp_flat_level 13\npad.wisp_mana 90\npad.wisp_mana_level 14\n"
     "pad.wisp_speed_pct 20\npad.wisp_speed_ms 5000\npad.wisp_speed_fade 1\npad.wisp_first_ms 150000\npad.wisp_respawn_ms 90000\n"
     "economy.start_gold 850\neconomy.start_level 1\n"
     // T07 death timers 20 s at level 1 … 37 s at 18 (V1.0.0.52; V5.11 "smoothed" them without numbers)
     "economy.respawn_base_ms 20000\neconomy.respawn_level_ms 1000\n"
     // T04 the matches end: turrets about the old mode's (≈ 55 % of ours outside, the Nation Shrine's turret kept), the bots push together
     // from 12:00 (Riot's target: 15 … 20 minutes)
     "allow.mode_match 1\nmatch.structure_hp_pct 55,60,70,100,100,100\nmatch.group_ms 720000\nmatch.lane_push 1\nmatch.unstick 1\n"
     "match.camp_radius 320\nmatch.minion_focus 1\nmatch.camp_respawn_ms 75000\n"
     // T05 the jungle: camps first at 1:05 (the wiki's timer box and camp boxes; the V5.11 note says 1:35), back after 75 s, ≈ 95 gold and
     // 280 XP a camp of three (one camp = level 2, a full clear = level 3: V5.11's camps of level 2); no buff camp (the map's third camp is a
     // plain one)
     "match.camps_first_ms 65000\nunit.Wandering_Spirit.respawn 62\nunit.Wandering_Spirit.gold 45\nunit.Wandering_Spirit.xp 67\n"
     "unit.Wandering_Spirit.hp 45\nunit.Spirit_Wolf.respawn 62\nunit.Spirit_Wolf.gold 45\nunit.Spirit_Wolf.xp 67\nunit.Spirit_Wolf.hp 45\n"
     "object altar 206 256 m\nobject wisp 256 330"},
    {"hollow_altars_2015", "Hollow Altars (2015)", "Hollow Altars before V5.11: gold per kill, attack and elemental power. Moon Calm may be picked",
     "crescent_hollow", "@hollow_altars_classic\nrule.ward_era 3\npick.summoners 1,2,3,4,5,6,7,8,9,10,12"},
    // ---- [U-695] the legacy modes the first presets missed (research/lol-modes.md a5, a7)
    {"ember_pit_6", "Ember Pit: six trios", "6 teams of three in the pits (an event of the bouts)", "ember_pit",
     "@ember_pit\nmatch.teams 6\nmatch.team_size 3\nround.winners 3"},
    {"duel_pit_2v2", "Duel Pit: two on two", "2 v 2 on one lane; the team's kills and minion kills count together", "howling_gorge",
     "@duel_pit\nmatch.team_size 2"},
    {"six_winds_hollow", "Six Winds of the Hollow", "Six players a team in the Crescent Hollow (the 3 v 3 map's six-a-side event)", "crescent_hollow",
     // [U-784] The six-a-side event keeps its existing unrestricted specials and default equipment eras.
     "@hollow_altars\nallow.mode_match 1\nmatch.team_size 6\npick.summoners_only 0\npick.summoners 1,2,3,4,5,6,7,8,9,10\npick.loadout 24\n"
     "match.camp_radius 0\nmatch.minion_focus 0\nmatch.camp_respawn_ms 0\n"
     "rule.lol_position_era -\nrule.level_cap -\nrule.lol_smite_era -\nrule.lol_jungle_item_era -\nrule.lol_support_era -\nrule.ward_era -"},
    {"pup_king", "Legend of the Pup King", "The single lane before the Ice Seeker: everyone throws the frost pup's first snowball (long, quick, weak), random champions",
     "howling_gorge",
     "@frostbridge\npick.mode 1\nsnowball.range 2500\nsnowball.cd_ms 20000\nsnowball.width 100\nsnowball.damage 5\nsnowball.damage_level 3\n"
     "pups.treats 2\npups.treats_max 4"},
    // [tune-3v3] T08 (last: a preset's index goes over the network) the eras of the altars: 5.11 (hollow_altars, the default) and the classic ones before it (gold per kill, then more damage)
    {"hollow_altars_classic", "Hollow Altars: classic altars", "Before V5.11: one altar gives gold per kill, two raise attack and elemental power",
     "crescent_hollow", "@hollow_altars\ncapture.unlock_ms 180000\ncapture.buff_style 2\ncapture.buff_gold 3\ncapture.buff_damage_pct 10\n"
     "capture.buff_stats 1\neconomy.minion_gold_flat 0"},
};
static_assert(std::size(kModePresets) > 1);

int g_preset = 0;
std::uint64_t g_switches = 0;

// the preset's lines with "@other" (the other preset's lines first) expanded
std::vector<std::pair<std::string, std::string>> preset_lines(int i, int depth = 0) {
    std::vector<std::pair<std::string, std::string>> out;
    if (i <= 0 || i >= int(std::size(kModePresets)) || depth > 3) return out;
    std::string_view t = kModePresets[i].lines;
    std::vector<std::string> objects_off;  // (an "@" base's objects are replaced when this preset places its own of a kind)
    while (!t.empty()) {
        const std::size_t n = t.find('\n');
        std::string_view line = t.substr(0, n);
        t = n == std::string_view::npos ? std::string_view{} : t.substr(n + 1);
        if (line.empty()) continue;
        if (line.front() == '@') {
            for (std::size_t k = 0; k < std::size(kModePresets); ++k)
                if (kModePresets[k].id == line.substr(1)) {
                    auto base = preset_lines(int(k), depth + 1);
                    out.insert(out.end(), base.begin(), base.end());
                }
            continue;
        }
        const std::size_t sp = line.find(' ');
        const std::string key(line.substr(0, sp)), value(sp == std::string_view::npos ? std::string_view{} : line.substr(sp + 1));
        if (key == "object" && depth == 0 && !out.empty()) {  // own objects of a kind replace the base's of that kind
            const std::string kind = value.substr(0, value.find(' '));
            if (std::ranges::find(objects_off, kind) == objects_off.end()) {
                objects_off.push_back(kind);
                std::erase_if(out, [&](const auto& kv) { return kv.first == "object" && kv.second.starts_with(kind + " "); });
            }
        }
        out.push_back({key, value});
    }
    return out;
}
struct PresetCache {
    int preset = -1;
    std::uint64_t switches = ~0ull;
    MapRules rules;  // only the preset's lines on an empty MapRules
    AllowList blocks;
    std::vector<std::pair<std::string, std::string>> lines;
};
PresetCache& preset_cache() {
    static PresetCache c;
    if (c.preset != g_preset || c.switches != g_switches) {
        c.preset = g_preset, c.switches = g_switches;
        c.rules = MapRules{};
        c.lines = preset_lines(g_preset);
        for (const auto& [k, v] : c.lines) set_map_rule(c.rules, k, v);
        c.blocks = AllowList{};
        for (int b = 0; b < int(MB::Count); ++b)
            if (const int s = int((g_switches >> (2 * b)) & 3); s == 1 || s == 2)
                set_allow(c.blocks, kMechs[std::size_t(mode_mech(MB(b)))].key, s == 2 ? "1" : "0");
    }
    return c;
}
}  // namespace

std::span<const ModePreset> mode_presets() { return kModePresets; }
int mode_preset_index(std::string_view id) {
    for (std::size_t i = 0; i < std::size(kModePresets); ++i)
        if (kModePresets[i].id == id) return int(i);
    return -1;
}
void set_mode_preset(int preset, std::uint64_t switches) {
    preset = std::clamp(preset, 0, int(std::size(kModePresets)) - 1);
    if (preset == g_preset && switches == g_switches) return;
    g_preset = preset, g_switches = switches;
    rules_changed();
    version_context_changed();  // [U-698] a version's patches may be for this mode
}
int mode_preset() { return g_preset; }
const MapRules& preset_rules() { return preset_cache().rules; }
const std::vector<std::pair<std::string, std::string>>& mode_preset_lines() { return preset_cache().lines; }  // [U-698]
const AllowList& lobby_block_allow() { return preset_cache().blocks; }
void apply_preset_lines(MapRules& r) {
    const auto& c = preset_cache();
    if (c.lines.empty()) return;
    if (std::ranges::any_of(c.lines, [](const auto& kv) { return kv.first == "object"; })) r.mode.objects.clear();  // (its own places)
    for (const auto& [k, v] : c.lines) set_map_rule(r, k, v);
}
std::string_view mode_balance_line(std::string_view champion) {
    for (const auto& [k, v] : preset_cache().lines)
        if (k.starts_with("balance.") && std::string_view(k).substr(8) == champion) return v;
    return {};
}

const ModeRules& mode_rules() {
    static ModeRules m;
    static unsigned gen = 0;
    static const MapDef* map = nullptr;
    if (gen != rules_gen() || map != &cur_map()) {
        gen = rules_gen(), map = &cur_map();
        m = cur_rules().mode;
    }
    return m;
}

const std::vector<ModeObject>& mode_objects() { return mode_rules().objects; }
int mode_team_count() { return mode_on(MB::Match) ? std::clamp(mode_rules()[MK::Teams], 2, kMaxTeams) : 2; }
bool mode_summoner_listed(std::uint8_t s) {
    const auto& l = mode_rules().list(ML::PickSummoners);
    return mode_on(MB::Pick) && std::ranges::find(l, std::int32_t(s)) != l.end();
}
bool mode_summoner_allowed(std::uint8_t s) { return !mode_on(MB::Pick) || mode_rules().list(ML::PickSummoners).empty() || mode_summoner_listed(s); }
bool name_listed(std::string_view list, std::string_view name) {
    while (!list.empty()) {
        const std::size_t c = list.find(',');
        std::string_view n = list.substr(0, c);
        while (!n.empty() && n.front() == ' ') n.remove_prefix(1);
        while (!n.empty() && n.back() == ' ') n.remove_suffix(1);
        if (n == name) return true;
        list = c == std::string_view::npos ? std::string_view{} : list.substr(c + 1);
    }
    return false;
}

// ================================================================ augments (Charms of the Four): our names, Arena's families
namespace {
using SK = StatKey;
constexpr std::uint8_t kFighter = 1, kMage = 2, kTank = 4, kSupport = 8;
constexpr AugmentDef kAugments[] = {
    // (stat values in the stat's own hundredths: 1'500 attack % = +15 %, 40'000 health = +400)
    // clay (silver): stat percents and small triggers
    {"Stone Fist", "+15 % attack", 0, AugEffect::Stat, std::uint8_t(SK::Attack), true, 1'500, 0, 0, kFighter},
    {"Quick Hands", "+40 % attack speed", 0, AugEffect::Stat, std::uint8_t(SK::AttackSpeed), false, 4'000, 0, 0, kFighter},
    {"Iron Hide", "+20 defence and elemental defence", 0, AugEffect::Stat, std::uint8_t(SK::Defence), false, 2'000,
     std::uint8_t(SK::ElementalDefence), 2'000, kTank},
    {"Ember Mind", "+30 ability power", 0, AugEffect::Stat, std::uint8_t(SK::AbilityPower), false, 3'000, 0, 0, kMage},
    {"Light Feet", "+30 move speed", 0, AugEffect::Stat, std::uint8_t(SK::MoveSpeed), false, 3'000, 0, 0, kFighter | kSupport},
    {"Deep Roots", "+400 health", 0, AugEffect::Stat, std::uint8_t(SK::Health), false, 40'000, 0, 0, kTank},
    {"Clear Stream", "+20 ability haste", 0, AugEffect::Stat, std::uint8_t(SK::Haste), false, 2'000, 0, 0, kMage | kSupport},
    {"Steady Stance", "+20 % tenacity", 0, AugEffect::Stat, std::uint8_t(SK::Tenacity), false, 2'000, 0, 0, kTank | kFighter},
    {"Bedrock Will", "Holding an enemy in place: +5 defence and elemental defence for 10 s (up to 10 times)", 0, AugEffect::ImmobileArmor,
     0, false, 500, 0, 0, kTank},
    {"Spirit Harvest", "Takedowns: +4 attack and ability power for good", 0, AugEffect::TakedownPower, 0, false, 400, 0, 0, kFighter | kMage},
    {"Bounty Mark", "300 gold now", 0, AugEffect::Gold, 0, false, 300, 0, 0, kFighter | kMage | kTank | kSupport},
    {"Finisher", "+10 % damage to enemies below half health", 0, AugEffect::Executioner, 0, false, 10, 0, 0, kFighter | kMage},
    {"Sap Drinker", "+8 % omnivamp", 0, AugEffect::Stat, std::uint8_t(SK::Omnivamp), false, 800, 0, 0, kFighter},
    {"Long Reach", "+12 % skill range", 0, AugEffect::Stat, std::uint8_t(SK::SkillRange), false, 1'200, 0, 0, kMage},
    // jade (gold): triggered shields / heals, conversions, bigger stats
    {"Mountain Body", "+1000 health, 10 % less damage dealt", 1, AugEffect::Stat, std::uint8_t(SK::Health), false, 100'000,
     std::uint8_t(SK::DamageDealt), -1'000, kTank},
    {"Thinking Cap", "Each fight starts with a shield of 300 % of your ability power", 1, AugEffect::ShieldStart, 0, false, 300, 0, 0,
     kMage | kSupport},
    {"Dawn Resolve", "Below 60 % health: heal 25 % of max health over 3 s (once a minute)", 1, AugEffect::LowHeal, 0, false, 25, 0, 0,
     kFighter | kTank},
    {"Rhythm of Flame", "Critical hits: +6 % attack speed for 4 s (up to 5)", 1, AugEffect::CritSpeed, 0, false, 600, 0, 0, kFighter},
    {"Keen Edge", "+25 % critical chance", 1, AugEffect::Stat, std::uint8_t(SK::CritChance), false, 2'500, 0, 0, kFighter},
    {"Tide Blessing", "+25 % heal and shield power", 1, AugEffect::Stat, std::uint8_t(SK::HealShieldPower), false, 2'500, 0, 0, kSupport},
    {"Storm Caller", "+60 ability power, +10 ability haste", 1, AugEffect::Stat, std::uint8_t(SK::AbilityPower), false, 6'000,
     std::uint8_t(SK::Haste), 1'000, kMage},
    {"Earth Shell", "+40 defence and elemental defence", 1, AugEffect::Stat, std::uint8_t(SK::Defence), false, 4'000,
     std::uint8_t(SK::ElementalDefence), 4'000, kTank},
    {"Hunter's Mark", "+20 % damage to enemies below half health", 1, AugEffect::Executioner, 0, false, 20, 0, 0, kFighter | kMage},
    {"Twin Blades", "+30 attack, +20 % attack speed", 1, AugEffect::Stat, std::uint8_t(SK::Attack), false, 3'000, std::uint8_t(SK::AttackSpeed),
     2'000, kFighter},
    {"Gold Rush", "750 gold now", 1, AugEffect::Gold, 0, false, 750, 0, 0, kFighter | kMage | kTank | kSupport},
    {"Spirit Feast", "Takedowns: +8 attack and ability power for good", 1, AugEffect::TakedownPower, 0, false, 800, 0, 0, kFighter | kMage},
    // spirit-glass (prismatic): rule-bending ones
    {"Untouchable Avatar", "Casting your ultimate: 2 s untargetable (once every 8 s)", 2, AugEffect::UltShield, 0, false, 2'000, 0, 8'000,
     kFighter | kMage},
    {"Chain of Storms", "35 % of your damage to champions also hits the nearest other enemy champion within 800", 2, AugEffect::ChainHit, 0,
     false, 35, 0, 0, kMage | kFighter},
    {"Circle of Ash", "75 % of your healing on yourself becomes magic damage to enemies within 1000", 2, AugEffect::HealToDamage, 0, false, 75,
     0, 0, kTank | kSupport},
    {"Orbiting Stars", "Six stars circle you; each hits an enemy champion it touches for 40 magic damage", 2, AugEffect::Orbit, 0, false, 6,
     0, 40, kMage | kTank},
    {"Avatar's Might", "+30 % attack and ability power", 2, AugEffect::Stat, std::uint8_t(SK::AbilityPower), true, 3'000,
     std::uint8_t(SK::Attack), 3'000, kFighter | kMage},
    {"Titan Frame", "+2500 health", 2, AugEffect::Stat, std::uint8_t(SK::Health), false, 250'000, 0, 0, kTank},
    {"Endless Spring", "+150 ability haste", 2, AugEffect::Stat, std::uint8_t(SK::Haste), false, 15'000, 0, 0, kMage | kSupport},
    {"Treasure Hoard", "1500 gold now", 2, AugEffect::Gold, 0, false, 1'500, 0, 0, kFighter | kMage | kTank | kSupport},
    {"Fury of the Four", "+75 % attack speed, +20 % critical chance", 2, AugEffect::Stat, std::uint8_t(SK::AttackSpeed), false, 7'500,
     std::uint8_t(SK::CritChance), 2'000, kFighter},
    {"Guardian Spirit", "+50 % heal and shield power, +300 health", 2, AugEffect::Stat, std::uint8_t(SK::HealShieldPower), false, 5'000,
     std::uint8_t(SK::Health), 30'000, kSupport | kTank},
};
constexpr ForgeStat kForgeStats[] = {
    {"Health +350", std::uint8_t(SK::Health), 35'000}, {"Attack +25", std::uint8_t(SK::Attack), 2'500},
    {"Ability power +40", std::uint8_t(SK::AbilityPower), 4'000}, {"Defence +25", std::uint8_t(SK::Defence), 2'500},
    {"Elemental defence +25", std::uint8_t(SK::ElementalDefence), 2'500}, {"Attack speed +30 %", std::uint8_t(SK::AttackSpeed), 3'000},
    {"Ability haste +20", std::uint8_t(SK::Haste), 2'000}, {"Move speed +20", std::uint8_t(SK::MoveSpeed), 2'000},
    {"Critical chance +20 %", std::uint8_t(SK::CritChance), 2'000}, {"Omnivamp +8 %", std::uint8_t(SK::Omnivamp), 800},
};
}  // namespace

std::span<const AugmentDef> augments() { return kAugments; }
std::span<const ForgeStat> forge_stats() { return kForgeStats; }

}  // namespace em
