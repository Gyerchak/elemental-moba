#pragma once
#include <vector>
// [U-80][U-81][U-113][U-114][U-136] Items. In-game gold shop [?-01]. Data here = placeholder roster.
// [X-46] size / speed / cast items, [X-74] element-defensive items, [X-84] basic stat items.
// Stat units follow stats.hpp: hundredths (100 = 1.00 or 1 %).
#include <array>
#include <cstdint>
#include <string_view>
#include <unordered_map>

#include "core/elements.hpp"
#include "core/stats.hpp"
#include "core/stat_rules.hpp"  // [U-739]

namespace em {

enum class ItemActive : std::uint8_t { None, LotusTile, SpiritFlask, Falcon, Shadow,  // Shadow [U-478]: invisible
                                       // [U-614] worker dota: spell immunity (Dota), wards (Dota / Smite), relics (Smite): a cleanse
                                       // with a short crowd-control immunity, a sprint, a reveal of invisible enemies around
                                       SpellImmunity, Ward, SentryWard, Cleanse, Sprint, Reveal,
                                       Stasis,  // [U-589] League section
                                       // [U-657] Smite section relics: a blink, a short invulnerability, a self shield
                                       Blink, Bulwark, Barrier,
                                       // [U-656][U-657] the data active (ItemDef use_*): League items, Smite potions / elixirs
                                       Use,
                                       // [U-657] worker items-dota (mechanics/dota.cpp): casts its item skill (ItemDef::skill); a teleport
                                       // to an own building (pv 1: or ally) after pms; eats a tree (pv HP / s for pms; an ally clicked gets
                                       // a charge); cuts a tree or kills a ward; refreshes every cooldown; turns a minion / monster into pv
                                       // gold + pv2 XP; a bottle (charges: pv HP + pv2 mana over pms; keeps a rune); a wand (pv HP + pv2
                                       // mana per charge); switched on / off (pv ≥ 2: that many states, one `more` row each; pv2 HP / s
                                       // lost while on); used up for good (pv % of its stats stay, 0 = all; an ally clicked gets it);
                                       // a drink (pv HP + pv2 mana, over pms or at once; for me or an ally); smoke (allies within prange
                                       // hidden for pms); damage returned at pv2 % for pms (ItemPassive::DamageReturn)
                                       Skill, Teleport, EatTree, CutTree, Refresh, Midas, Bottle, Wand, Toggle, Consume, Drink, Smoke, Reflect,
                                       // [fin-sections] [U-614] a Smite-like deployable (smite.cpp place_deployable): pv2 kind (1 heals allies, 2
                                       // slows enemies, 3 sees invisible enemies), pv its strength (HP / s, slow %), prange its radius, pms its life
                                       Deploy,
                                       // [sec-vision] [U-688][U-693] a sweeper (ItemDef sweep_*): true sight around me (a drone) or at the aimed point
                                       Sweep,
                                       SpiritEye,  // [U-689] [sec-epic] the Spirit Eye: calls the Spirit Charger (lol_objectives.cpp)
                                       Banner,  // [sec-dota] [U-692] plants the Nation Banner (a drop of the Ancient Colossus; dota_world.cpp)
                                       Gate,  // [cmp-lol] [U-687] the Ridge Guard's Unbound Spirit Gate (role quest slot): the Spirit Gate teleport (lol_roles.cpp)
                                       BossStrike };  // [U-693] legacy objective relic
// [U-657] Dota-like item passives (mechanics/dota.cpp). Two items with the same passive: only the strongest works (Dota's rule).
// Numbers in ItemDef pv / pv2 / pms / prange (hundredths like the stats unless said):
enum class ItemPassive : std::uint8_t {
    None,
    Cleave,       // melee autoattacks also hit enemies within prange of the target for pv % of the damage
    ArmorCut,     // autoattacks take pv defence from the target for pms
    SlowOnHit,    // autoattacks slow by pv % for pms (pv2: damage per second of a poison for that time, points)
    BurnAura,     // enemies within prange take pv damage per second (points)
    ProcDamage,   // autoattacks: pv2 % chance of pv magic damage (points) that cannot be evaded
    SpellBlock,   // blocks one enemy skill, ready again pms after it worked
    DamageReturn, // pv % of the damage champions deal to me goes back to them
    MaxHpRegen,   // pv hundredths of a % of max HP regenerated per second (not for pms after damage from champions)
    EnemyArmorAura,  // enemies within prange lose pv defence
    MinionDamage, // autoattacks deal pv % more damage to minions and monsters (melee; ranged pv2 %)
    WandCharges,  // gains a charge (up to pv) when an enemy champion within 1 200 casts a skill; the use spends them all
    KillCharges,  // gains a charge (up to pv) when an enemy champion dies within 1 400
    BarrierCharges,  // gains a charge every pms (up to pv); taking damage from a champion spends them all as a shield of pv2 each
    AutoShield,   // falling under pv2 % HP by a champion's hit: no damage for pms, crowd control off (ready again 90 s later)
    ExtraShots,   // ranged autoattacks: pv2 % chance to hit up to 2 more enemies within prange for pv % damage
    PoisonMaxHp,  // autoattacks poison: pv hundredths of a % of the target's max HP per second for pms
    RegenCutAura, // enemies within prange regenerate pv % less
    Count
};
// [U-718] the names of ItemActive / ItemPassive as the version files write them (item.<name>.active / .passive)
inline constexpr const char* kItemActiveNames[] = {"None", "LotusTile", "SpiritFlask", "Falcon", "Shadow", "SpellImmunity", "Ward", "SentryWard", "Cleanse", "Sprint",
                                                   "Reveal", "Stasis", "Blink", "Bulwark", "Barrier", "Use", "Skill", "Teleport", "EatTree", "CutTree", "Refresh",
                                                   "Midas", "Bottle", "Wand", "Toggle", "Consume", "Drink", "Smoke", "Reflect", "Deploy", "Sweep", "SpiritEye", "Banner", "Gate", "BossStrike"};
static_assert(std::size(kItemActiveNames) == std::size_t(ItemActive::BossStrike) + 1);
inline constexpr const char* kItemPassiveNames[] = {"None", "Cleave", "ArmorCut", "SlowOnHit", "BurnAura", "ProcDamage", "SpellBlock", "DamageReturn", "MaxHpRegen",
                                                    "EnemyArmorAura", "MinionDamage", "WandCharges", "KillCharges", "BarrierCharges", "AutoShield", "ExtraShots",
                                                    "PoisonMaxHp", "RegenCutAura"};
static_assert(std::size(kItemPassiveNames) == std::size_t(ItemPassive::Count));
// [U-245] how many a champion may carry
enum class BuyLimit : std::uint8_t { Many, One, OnePerGroup };
enum class ItemGroup : std::uint8_t { None, Boots, ElementWard, Special };  // Special = the special slot (wards, falcons) [U-322]

// [U-322][U-336] the bag: slot 0 = the special slot (key 1), slots 1…8 = items (keys 2…9), slot 9 = boots (no key, no active)
// [sec-roles] [U-687] slot 10 = the League role quest slot: shut until a finished path trial opens it (a Far Strider: any item; a
// Lotus Keeper: one more ward item); its item is used by a click on it
inline constexpr int kItemSlots = 11;
inline constexpr int kSpecialSlot = 0, kBootsSlot = 9, kRoleSlot = 10;
using Bag = std::array<std::int16_t, kItemSlots>;

// (kNeutralItems: see the end of this file)
// [U-482] items can give "+30 % of a stat" (ItemDef::More{key, 3000, true}) — any stat, by name
// [U-478] the Feature bits items may need (same values as game/world.hpp Feature)
inline constexpr std::uint16_t kFeatScepterBit = 8, kFeatInvisBit = 32;
// [U-614] the game_rules Mech (index) of some items (checked against the Mech enum in economy.cpp)
inline constexpr std::uint8_t kItemMechSpellImmunity = 27, kItemMechAuras = 29, kItemMechWards = 32, kItemMechRelics = 35,
                              kItemMechStasis = 39,  // [U-589] League section
                              kItemMechConsumables = 60, kItemMechSmiteItems = 61,  // [U-657] Smite section
                              kItemMechEffects = 62,  // [U-656] League section: Mech::ItemEffects
                              kItemMechDeployables = 69,  // [fin-sections] Smite section: Mech::Deployables
                              kItemMechJunglePets = 80, kItemMechJungleRules = 82, kItemMechSupportQuest = 83, kItemMechMinionFx = 84,  // [sec-roles] League section
                              kItemMechSoloObjective = 106;  // [U-690] (sec-smite) Smite section: Mech::SoloObjective (the flame seer's bomb)
// [U-656] the sections (game_rules.hpp kSec…, checked in economy.cpp) an item may be sold in / hidden in (ItemDef section / replaced_in)
inline constexpr std::uint8_t kItemSecCore = 1, kItemSecLeague = 2, kItemSecDota = 4, kItemSecSmite = 8;

enum class RuneGift : std::uint8_t { None, Biscuit, Watch, Absorb, Avarice, Force, Skill };
inline constexpr std::size_t kRecipeSlots = 4;
struct ItemDef {
    std::string_view name;
    std::int32_t cost = 0;
    std::int32_t health = 0, attack = 0, elemental_power = 0, defence = 0, elemental_defence = 0;
    std::int32_t attack_speed = 0, move_speed = 0, elemental_haste = 0, non_elemental_haste = 0;
    std::int32_t cast_speed = 0, skill_speed = 0, skill_width = 0, skill_length = 0, skill_range = 0, skill_radius = 0;
    std::int32_t elemental_lethality = 0, elemental_penetration = 0, tenacity = 0, cc_amplify = 0, model_size = 0;
    std::int32_t resist_water = 0, resist_earth = 0, resist_fire = 0, resist_air = 0;
    ItemActive active = ItemActive::None;
    std::int32_t active_cd_ms = 0;
    bool unique = false;
    bool unit_collision = false;  // [X-96] (old: everybody body-blocks now [U-367])
    bool ghost = false;           // [U-367] the wearer walks through units (and units through it)
    std::int32_t slow_resist = 0, slow_resist_ice = 0;  // [U-218]
    std::int32_t mana_regen_base_pct = 0;  // base mana regeneration bonus in basis points
    std::int32_t move_speed_pct = 0;                    // [U-219] % move speed
    bool attack_while_moving = false;                   // [U-217] mechanic ready, no item uses it yet
    std::int32_t wall_damage = 0, wall_damage_stone = 0, wall_damage_ice = 0, wall_damage_metal = 0;  // [U-288]
    BuyLimit limit = BuyLimit::Many;                    // [U-245]
    ItemGroup group = ItemGroup::None;
    // [U-261] build path like LoL: the parts this item is made of (names). `cost` = the FULL price;
    // recipe price = cost − the parts. Buying uses the parts you carry and you pay only the rest.
    std::array<std::string_view, kRecipeSlots> from{};
    // [U-416] classic rule sets (LoL- / Dota-like): vamp + healing reduction; such items are sold only there
    std::int32_t lifesteal = 0, omnivamp = 0, grievous_on_hit = 0;
    bool classic_only = false;
    std::int32_t crit_chance = 0, crit_damage = 0;                     // [U-463]
    std::int32_t arcane_power = 0, martial_power = 0, skill_amp = 0;  // [U-464] % more skill damage by kind
    std::int32_t spellvamp = 0, on_hit_dmg = 0, on_hit_max_hp = 0;     // [U-473]
    // [U-476] ANY stat by name (StatKey) — new stats need no new item fields
    struct More { StatKey key = StatKey::Count; std::int32_t value = 0; bool pct = false; };  // [U-482] pct: value 100 = +1 % of the stat
    std::array<More, 8> more{};  // ([U-535] 8: own items may have many)
    // [U-478] only when switched on: `feature` = Feature bits the match must have; `mod` = a game-version mod
    // (versions/<name>/version.txt: mods = lol) — e.g. the LoL items exist only in that modified version
    std::uint16_t feature = 0;
    std::string_view mod{};
    bool scepter = false;           // [U-478] Scepter upgrades: carrying it upgrades the ultimate
    std::int32_t true_sight = 0;    // [U-478] Invisibility: sees invisible enemies within this radius
    std::uint8_t for_range = 0;     // [U-614] its stats count only for: 0 everybody, 1 melee champions, 2 ranged champions
    // [U-614] a revive on death (like SkillDef revive): 1 at the base, 2 where one died; after revive_ms, with revive_hp_pct % HP,
    // then the item waits revive_cd_ms
    std::int32_t revive = 0, revive_ms = 0, revive_cd_ms = 300'000, revive_hp_pct = 30;
    // [U-614] worker dota: the item is used up when its active is used (wards, dust); aura: its `more` stats also go to allied
    // champions within this range (Dota); mech: a game_rules Mech it belongs to (255 = none): not sold where it is not allowed
    bool consumed = false;
    std::int16_t aura = 0;
    std::uint8_t mech = 255;
    // [U-614] League section, forging: `upgrade` = the name of its masterwork (a forging skill turns it into that); a masterwork is
    // never sold, only forged
    std::string_view upgrade{};
    bool masterwork = false;
    // [U-656][U-657] the items of the sections (items_lol.hpp, items_dota.hpp, items_smite.hpp). Where an item is sold (item_available
    // in economy.cpp) besides `mech`: two switches that gate different things, both valid —
    //   section / replaced_in (the League and Dota sets): kItemSec* bits (= kSec* of game_rules.hpp). `section`: sold only where one of these sections is
    //     on (0 = everywhere); `replaced_in`: not sold where one is on (a core version whose section version takes over there).
    //   not_with (the Smite set): a Mech; not sold where it is allowed (a core version whose section version needs that Mech).
    // evolve_to: at champion level evolve_level and after evolve_stacks stacks the item turns into that one (Mech::ItemEvolution,
    // smite.cpp); `evolution` marks the result: never sold. info: one line of effect text (shown where its mech is allowed).
    std::uint8_t section = 0, replaced_in = 0;
    std::uint8_t not_with = 255;
    std::string_view evolve_to{};
    std::int32_t evolve_level = 0, evolve_stacks = 0;
    bool evolution = false;
    std::string_view info{};
    // stacks (one system for every set: economy.cpp): + stack_value of stack_key per stack, up to stack_max. A stack comes with
    // stack_on 1 = an autoattack hit (it must land: on-hit), 2 = a kill (any unit), 3 = time (every stack_ms while it is in the slot), 4 = a
    // champion takedown (kill or assist), [U-694] 5 = an autoattack that leaves (on-attack: a miss too; all lost stack_ms after the last
    // one); stack_reset: all lost on death. They work where the item's effects are allowed: an item with
    // mech ItemEffects (the League set) where Mech::ItemEffects is, every other item where Mech::ItemStacks (Smite section) is.
    StatKey stack_key = StatKey::Count;
    std::int32_t stack_value = 0, stack_max = 0, stack_ms = 0;
    std::uint8_t stack_on = 0;
    bool stack_reset = false;
    // the data active ItemActive::Use (economy.cpp; works where the item's own mech is allowed), on me and on allied champions
    // within use_radius (enemies there: slow, damage): use_stats for use_ms (potions, elixirs; like shield and haste 2.5 s when
    // 0), heal and shield in hundredths (a heal with use_ms is spread over it), haste = % move speed, use_blink = units toward the
    // cursor, use_dmg_atk = damage as % of my attack; [U-657] use_mana: the champion's resource back, in hundredths (like the heal:
    // spread over use_ms, else at once)
    std::array<More, 3> use_stats{};
    std::int32_t use_ms = 0, use_heal = 0, use_shield = 0, use_haste = 0, use_radius = 0, use_slow = 0, use_damage = 0, use_dmg_atk = 0, use_blink = 0, use_mana = 0;
    bool use_cleanse = false;
    // Positive range selects a single visible enemy champion instead of an area.
    // Drain uses the greater of use_damage and this percentage of target max HP.
    std::int32_t use_enemy_range = 0, use_drain_pct = 0;
    bool use_magic = false;
    // [U-656] League passives (mechanics/lol.cpp, Mech::ItemEffects): a skill arms the next autoattack (blade_*: flat + % of attack
    // + % of elemental power, own cooldown, magic or physical, slow %); on-hit slow % / % of the target's CURRENT health; skills
    // slow %; a shield when health drops under low_hp_pct % (flat + % of max health); damage returned to attackers % (+ grievous %);
    // gold per 10 s
    std::int32_t blade_dmg = 0, blade_atk = 0, blade_ap = 0, blade_cd_ms = 1'500, blade_slow = 0;
    bool blade_magic = false;
    std::int32_t on_hit_slow = 0, on_hit_cur_hp = 0, skill_slow = 0, on_hit_shred = 0;  // on_hit_shred: its defence −this % per hit (100 = 1 %), 6 stacks, 6 s
    std::int32_t low_hp_pct = 0, low_hp_shield = 0, low_hp_shield_pct = 0, low_hp_cd_ms = 60'000;
    std::int32_t reflect_pct = 0, reflect_grievous = 0, income = 0, aura_dps = 0;  // aura_dps: damage per second (hundredths) to enemies within 450
    // [U-656][U-657] worker items-dota: the Dota-like shop and its item rules (mechanics/dota.cpp)
    std::string_view icon{};       // its picture is this item's (empty = its own)
    bool secret = false;           // Dota-like: sold only at a secret shop of the map
    std::uint8_t charges = 0;      // it comes with this many uses; more of it stack in one slot (0 = not a charged item)
    std::uint8_t drop = 0;         // Dota-like: 0 can be dropped, 1 never leaves its owner, 2 falls where its carrier dies
    std::string_view skill{};      // active Skill: the item skill it casts (item_skill(), game/skills/item_skills.hpp)
    ItemPassive passive = ItemPassive::None;            // Dota-like passive (see ItemPassive) …
    std::int32_t pv = 0, pv2 = 0, pms = 0, prange = 0;  // … its numbers
    // ---- [fin-sections] [U-321] a mythic item (ItemTier::Mythic): a champion carries at most one (League's old rule; World::buy)
    bool mythic = false;
    // ---- [sec-vision] [U-688][U-693] wards, trinkets, sweepers (mechanics/stealth.cpp, mechanics/lol_vision.cpp; Mech::Wards)
    std::uint8_t ward = 0;              // the ward its active places (1 + WardId, core/ward_rules.hpp; 0: Ward = a watcher, SentryWard = a sentry); prange: how far (0 = 600)
    std::uint8_t eras = 0;              // [U-693] sold only in these League ward eras (bit per WardEra; 0 = in every one)
    std::uint8_t start_with = 0;        // [U-693] every champion starts with it in these eras (the trinket of the era, Explorer's ward)
    std::int32_t recharge_ms = 0, recharge_lv18_ms = 0;  // a trinket: one of its `charges` comes back every recharge_ms (at the average level 1 … 18)
    std::uint8_t level_req = 0;         // sold only from this champion level (the level-9 trinkets)
    std::uint8_t carry_max = 0;         // at most this many carried (its charges in one slot; 0: no limit)
    bool refill = false;                // its charges come back in the shop (Sightstone)
    std::int32_t sweep_ms = 0;          // Sweep: true sight for this long …
    std::int16_t sweep_r = 0, sweep_r18 = 0;  // … this wide at champion level 1 … 18
    std::uint8_t sweep_sees = 0;        // … showing these (kSee…; 0 = all)
    bool sweep_point = false;           // … at the aimed point (prange away at most) instead of a drone around me
    bool sweep_disables = false;        // … the hidden wards it shows are disabled
    // ---- [sec-roles] [U-687][U-693] League section: roles and the jungle (mechanics/lol_roles.cpp, lol_jungle.cpp)
    std::uint8_t role = 0;          // sold only to this position (1 + Position: 1 Ridge Guard … 5 Lotus Keeper; 0 anyone) where positions are on
    bool unsellable = false;        // never sold back (the support quest items, the hatchlings)
    bool jungle = false;            // a jungle item: needs Spirit Strike, one at a time; its carrier gets the jungle rules and penalties
    std::uint8_t pet = 0;           // a jungle hatchling (1 gale, 2 mossback, 3 cinderclaw; Mech::JunglePets)
    // the support quest: earning quest_gold with it (Shared Bounty + its gold per 10 s) turns it into quest_to (a jungle item of the old
    // eras: smite_uses Spirit Strikes with it turn it into quest_to); riches: its Shared Bounty (1 now: 20 s charges, 2 the old 35 s ones)
    std::int32_t quest_gold = 0;
    std::string_view quest_to{};
    std::uint8_t riches = 0, smite_uses = 0;
    std::string_view quest_up{};    // a Heart Bender's finished trial turns it into this one (tier 3 boots; one bought later turns at once)
    std::uint8_t smite_variant = 0; // carrying it changes Spirit Strike (lol_roles.hpp SmiteVariant)
    std::uint8_t enchant = 0;       // an enchantment of the 2015 era (lol_roles.hpp Enchant): bought onto a carried tier 2 jungle item
    // on minions / monsters (Mech::MinionItemEffects): + flat on-hit damage to minions / to monsters (hundredths), + % damage to monsters,
    // life steal on monsters (100 = 1 %), a burn of monster_burn points over 5 s on monsters hit
    std::int32_t vs_minion = 0, vs_monster = 0, vs_monster_pct = 0, monster_vamp = 0, monster_burn = 0;
    std::int32_t glean_gold = 0, glean_kills = 0, glean_bonus = 0;  // + glean_gold per minion kill up to glean_kills kills, then glean_bonus once
    // skills deal + true damage to champions and epic monsters: crack (melee; ranged half) + crack_leth % of lethality, every crack_cd_ms
    std::int32_t crack = 0, crack_leth = 0, crack_cd_ms = 0;
    // where the era rule of era_kind (1 support, 2 jungle items, 3 positions, 4 Smite legacy) has its mechanic on, sold only in eras era_min … era_max
    std::uint8_t era_kind = 0, era_min = 0, era_max = 255;
    // ---- [sec-dota] [U-692][U-693] the Dota-like map's items (core/items_dota_map.hpp): never sold, only dropped (the Colossus, the
    // Lotus Ponds); picked up = the Spirit Cloak of Rebirth (an extra life, Mech::Aegis); used up = the Avatar Shard (Unit::shard);
    // bought = the team's courier (rule dota.courier_mode 1: no item in the bag)
    bool dropped = false, aegis = false, shard = false, courier = false;
    // ---- [U-694] League section: on-attack effects (Mech::OnAttack, mechanics/lol.cpp lol_on_attack) — they fire the moment my autoattack
    // leaves (melee: its windup ends; ranged: the shot is launched), a miss, a blind or a dodge too. bolts: a ranged autoattack also shoots
    // this many bolts at the enemies closest to me within bolt_range (not its target, no buildings / wards), each bolt_pct % of the
    // autoattack's damage, an autoattack hit of its own (on-hit effects, a crit only with the main one; it sets off no on-attack effects)
    // (Runaan's-like). phantom_every: at the most stacks of its stack_on 5 stacks, every phantom_every-th autoattack applies its on-hit
    // effects twice (Guinsoo's-like). (stack_on 5 = stacks per autoattack that leaves, all gone stack_ms after the last one.)
    std::uint8_t bolts = 0, phantom_every = 0;
    std::int16_t bolt_pct = 0, bolt_range = 0;
    // ---- [U-699] a League mode's own item (the old 3v3 mode's): sold only where the mode lists it (shop.extra, match/modes.hpp)
    bool mode_only = false;
    // ---- [stacking] [U-739] the stacking rule (core/stat_rules.hpp) of what it puts on units: its use (shields, hastes, slows, stat
    // changes), its low-health shield, its auras, its cuts. Item keys same_source, other_source, max_stacks, source_is (Item: one
    // source = this item, whoever carries it; two of it on one champion are the same source either way), values
    StackRule stack{};
    // ---- [U-740] its stats count only while its carrier has not been quiet_event (game/content.hpp Quiet: combat, damaged …) for
    // quiet_ms (0 = always): out-of-combat boots. Item key quiet = <event> [ms]
    std::uint8_t quiet_event = 0;
    std::int32_t quiet_ms = 0;
    RuneGift gift = RuneGift::None;
    std::uint32_t league_id = 0;  // Optional edition catalogue ID. Network slots still use the stable item index.
};
// [U-739] the stacking rule of what this item puts on a unit, with its number (for "one source = the item")
[[nodiscard]] constexpr StackRule item_rule(const ItemDef& d) {
    StackRule r = d.stack;
    r.tag = stack_tag(d.name);
    return r;
}

inline constexpr std::array kBuiltinItems = {
    // [X-84] basics
    ItemDef{.name = "Long Spear", .cost = 350, .attack = 1'000},
    ItemDef{.name = "Spirit Pearl", .cost = 435, .elemental_power = 2'000},
    ItemDef{.name = "Ruby Heart", .cost = 400, .health = 15'000},
    ItemDef{.name = "Cloth Armour", .cost = 300, .defence = 1'500},
    ItemDef{.name = "Lotus Cape", .cost = 450, .elemental_defence = 2'500},
    ItemDef{.name = "Swift Dagger", .cost = 300, .attack_speed = 1'200},
    ItemDef{.name = "Sky Boots", .cost = 300, .move_speed = 2'500, .limit = BuyLimit::OnePerGroup, .group = ItemGroup::Boots},
    ItemDef{.name = "Hourglass Charm", .cost = 900, .elemental_haste = 2'000, .non_elemental_haste = 2'000, .from = {"Jade Amulet", "Jade Amulet"}},
    // [X-46] sizes / speeds / cast [U-113][U-114]
    ItemDef{.name = "Tidecaller's Reach", .cost = 1'100, .elemental_power = 2'500, .skill_range = 15'000, .from = {"Spirit Pearl"}},
    ItemDef{.name = "Ember Lens", .cost = 1'000, .elemental_power = 2'500, .skill_speed = 20'000, .from = {"Spirit Pearl"}},
    ItemDef{.name = "Monk's Beads", .cost = 950, .elemental_haste = 1'500, .cast_speed = 3'000, .from = {"Jade Amulet"}},
    ItemDef{.name = "Wide Stance Bracers", .cost = 1'200, .health = 20'000, .skill_width = 4'000, .skill_length = 4'000, .from = {"Ruby Heart"}},
    ItemDef{.name = "Lotus Tile", .cost = 800, .elemental_power = 1'500, .active = ItemActive::LotusTile, .active_cd_ms = 60'000, .limit = BuyLimit::One},
    // [X-74] element-defensive [U-136]: −25 % damage from one element
    ItemDef{.name = "Wet Wraps (vs fire)", .cost = 700, .health = 10'000, .resist_fire = 2'500, .limit = BuyLimit::One},
    ItemDef{.name = "Clay Plate (vs water)", .cost = 700, .health = 10'000, .resist_water = 2'500, .limit = BuyLimit::One},
    ItemDef{.name = "Windbreaker (vs air)", .cost = 700, .health = 10'000, .resist_air = 2'500, .limit = BuyLimit::One},
    ItemDef{.name = "Rootweave (vs earth)", .cost = 700, .health = 10'000, .resist_earth = 2'500, .limit = BuyLimit::One},
    // [U-129][X-82] model size items: bigger = tankier but easier to hit; smaller = the reverse
    ItemDef{.name = "Giant's Belt", .cost = 900, .health = 38'000, .model_size = 1'500, .from = {"Ruby Heart"}},
    ItemDef{.name = "Feather Sash", .cost = 800, .move_speed = 1'500, .model_size = -1'500},
    ItemDef{.name = "Mercury Treads", .cost = 1'100, .elemental_defence = 2'500, .move_speed = 4'500, .tenacity = 3'000, .limit = BuyLimit::OnePerGroup, .group = ItemGroup::Boots, .from = {"Sky Boots", "Lotus Cape"}, .quest_up = "Quicksilver Treads"},  // ([sec-roles] a Heart Bender's tier 3 boots)
    ItemDef{.name = "Binding Chains", .cost = 1'000, .health = 20'000, .cc_amplify = 2'000, .from = {"Ruby Heart"}},
    ItemDef{.name = "Void Shard", .cost = 1'200, .elemental_power = 4'000, .elemental_penetration = 2'000, .from = {"Spirit Pearl"}},
    // [U-81] unique Spiritual Water Flask
    ItemDef{.name = "Spiritual Water Flask", .cost = 2'800, .health = 30'000, .elemental_power = 5'000,
            .elemental_haste = 2'000, .active = ItemActive::SpiritFlask, .active_cd_ms = 360'000, .unique = true, .limit = BuyLimit::One},
    // [X-96] body blocking item
    ItemDef{.name = "Bulwark Pauldrons", .cost = 1'000, .health = 25'000, .defence = 1'500, .model_size = 500,
            .unit_collision = true, .limit = BuyLimit::One, .from = {"Cloth Armour", "Ruby Heart"}},
    // [U-218] slow resistance
    ItemDef{.name = "Current Striders", .cost = 900, .move_speed = 3'000, .slow_resist = 2'500, .limit = BuyLimit::OnePerGroup, .group = ItemGroup::Boots, .from = {"Sky Boots"}},
    ItemDef{.name = "Seal Fur Boots", .cost = 850, .health = 10'000, .move_speed = 2'500, .slow_resist_ice = 4'000, .limit = BuyLimit::OnePerGroup, .group = ItemGroup::Boots, .from = {"Sky Boots", "Ruby Heart"}},
    // [U-235] vision by falcon: delayed "ghost" information
    ItemDef{.name = "Messenger Falcon", .cost = 400, .active = ItemActive::Falcon, .active_cd_ms = 90'000, .limit = BuyLimit::One,
            .group = ItemGroup::Special},  // [U-322] the special slot
    // [U-219] percent move speed
    ItemDef{.name = "Sky Bison Charm", .cost = 1'300, .elemental_haste = 1'000, .move_speed_pct = 700, .from = {"Jade Amulet"}},
    // ---- [U-261] more placeholder items (Claude idea data). Basic → epic (from basics) → legendary (from epics).
    ItemDef{.name = "Jade Amulet", .cost = 400, .elemental_haste = 1'000},
    ItemDef{.name = "Iron Bracer", .cost = 350, .health = 8'000, .defence = 500},
    ItemDef{.name = "Quartz Chip", .cost = 400, .elemental_power = 1'500, .skill_speed = 5'000},
    ItemDef{.name = "Spirit Staff", .cost = 1'070, .elemental_power = 4'500, .from = {"Spirit Pearl", "Spirit Pearl"}},
    ItemDef{.name = "Kyoshi Fan Blade", .cost = 1'100, .attack = 2'500, .attack_speed = 1'500, .from = {"Long Spear", "Swift Dagger"}},
    ItemDef{.name = "Platinum Mail", .cost = 1'000, .health = 15'000, .defence = 3'000, .from = {"Cloth Armour", "Ruby Heart"}},
    ItemDef{.name = "Glacier Mantle", .cost = 1'100, .health = 10'000, .elemental_defence = 4'000, .from = {"Lotus Cape", "Ruby Heart"}},
    ItemDef{.name = "Prism Focus", .cost = 1'150, .elemental_power = 3'500, .skill_speed = 10'000, .skill_radius = 3'000, .from = {"Quartz Chip", "Spirit Pearl"}},
    ItemDef{.name = "Warden's Bracers", .cost = 950, .health = 18'000, .defence = 1'500, .tenacity = 1'500, .from = {"Iron Bracer", "Cloth Armour"}},
    ItemDef{.name = "Staff of the Moon Spirit", .cost = 3'000, .elemental_power = 9'000, .elemental_haste = 2'500, .limit = BuyLimit::One,
            .from = {"Spirit Staff", "Hourglass Charm"}},
    ItemDef{.name = "Comet Shard Crown", .cost = 3'100, .elemental_power = 8'000, .elemental_penetration = 3'500, .limit = BuyLimit::One,
            .from = {"Void Shard", "Spirit Staff"}},
    ItemDef{.name = "Dragon Bone Halberd", .cost = 3'100, .health = 15'000, .attack = 5'500, .attack_speed = 2'500, .limit = BuyLimit::One,
            .from = {"Kyoshi Fan Blade", "Ruby Heart", "Long Spear"}},
    ItemDef{.name = "Earth King's Bulwark", .cost = 2'900, .health = 45'000, .defence = 4'000, .elemental_defence = 3'000, .limit = BuyLimit::One,
            .from = {"Platinum Mail", "Glacier Mantle"}},
    ItemDef{.name = "Nomad Glider", .cost = 2'800, .elemental_haste = 2'500, .skill_speed = 20'000, .move_speed_pct = 800, .limit = BuyLimit::One,
            .from = {"Feather Sash", "Hourglass Charm"}},
    ItemDef{.name = "Fire Lord's Mantle", .cost = 3'000, .elemental_power = 7'000, .cast_speed = 3'000, .skill_width = 3'000, .limit = BuyLimit::One,
            .from = {"Monk's Beads", "Spirit Staff"}},
    ItemDef{.name = "Tidal Bracers", .cost = 2'900, .health = 30'000, .skill_width = 6'000, .skill_length = 6'000, .limit = BuyLimit::One,
            .from = {"Wide Stance Bracers", "Giant's Belt"}},
    ItemDef{.name = "Lens of the Four Nations", .cost = 3'000, .elemental_power = 6'000, .skill_speed = 15'000, .skill_range = 20'000, .limit = BuyLimit::One,
            .from = {"Tidecaller's Reach", "Prism Focus"}},
    ItemDef{.name = "Mountain Warden Plate", .cost = 2'800, .health = 35'000, .defence = 3'500, .tenacity = 2'500, .limit = BuyLimit::One,
            .from = {"Warden's Bracers", "Platinum Mail"}},
    // [U-288] wall breakers (Claude idea): against all walls, or one kind only
    ItemDef{.name = "Ice Pick", .cost = 400, .attack = 500, .wall_damage_ice = 10'000},
    ItemDef{.name = "Siege Maul", .cost = 1'000, .attack = 1'500, .wall_damage = 5'000, .from = {"Long Spear"}},
    ItemDef{.name = "Lodestone", .cost = 750, .elemental_power = 1'500, .wall_damage_metal = 8'000},
    ItemDef{.name = "Quarry Gloves", .cost = 650, .health = 8'000, .wall_damage_stone = 8'000},
    // [U-416] classic rule sets only (LoL- / Dota-like): lifesteal, omnivamp, healing reduction (appended: numbers stay)
    ItemDef{.name = "Leech Fang", .cost = 900, .attack = 1'000, .lifesteal = 1'000, .classic_only = true},
    ItemDef{.name = "Bloodthirst Blade", .cost = 3'200, .attack = 4'000, .limit = BuyLimit::One, .from = {"Leech Fang", "Long Spear"},
            .lifesteal = 1'800, .classic_only = true},
    ItemDef{.name = "Spirit Drinker", .cost = 2'600, .health = 20'000, .elemental_power = 3'000, .limit = BuyLimit::One,
            .from = {"Spirit Pearl", "Ruby Heart"}, .omnivamp = 1'000, .classic_only = true},
    ItemDef{.name = "Thorned Chain", .cost = 800, .attack = 1'500, .grievous_on_hit = 4'000, .classic_only = true},
    ItemDef{.name = "Withering Charm", .cost = 800, .elemental_power = 2'000, .grievous_on_hit = 4'000, .classic_only = true},
    // [U-463][U-464] crits (only champions that can crit use them) and skill power by kind of skill (Claude ideas)
    ItemDef{.name = "Keen Edge", .cost = 1'300, .attack = 1'000, .crit_chance = 1'500},
    ItemDef{.name = "Executioner Greatblade", .cost = 3'400, .attack = 5'500, .limit = BuyLimit::One, .from = {"Keen Edge", "Long Spear"},
            .crit_chance = 2'500, .crit_damage = 4'000},
    ItemDef{.name = "Rune Focus", .cost = 1'100, .health = 6'000, .arcane_power = 1'200},
    ItemDef{.name = "War Manual", .cost = 1'100, .attack = 800, .martial_power = 1'200},
    ItemDef{.name = "Prism Core", .cost = 2'400, .elemental_power = 2'500, .limit = BuyLimit::One, .skill_amp = 800},
    // [U-473] spellvamp and on-hit (Claude ideas)
    ItemDef{.name = "Siphon Tome", .cost = 1'200, .elemental_power = 2'000, .classic_only = true, .spellvamp = 1'000},
    ItemDef{.name = "Venom Edge", .cost = 1'500, .attack_speed = 2'000, .on_hit_dmg = 1'500, .on_hit_max_hp = 200},
    // [U-475][U-478] LoL ability power + magic penetration (Claude ideas) — only in the version with `mods = lol`
    ItemDef{.name = "Arcane Codex", .cost = 1'250, .more = {{{StatKey::AbilityPower, 4'000}}}, .mod = "lol"},
    ItemDef{.name = "Hollow Wand", .cost = 1'600, .more = {{{StatKey::AbilityPower, 3'000}, {StatKey::MagicPen, 1'500}}}, .mod = "lol"},
    // [U-482] LoL-modified: power for one kind of champion only
    ItemDef{.name = "Warrior's Focus", .cost = 1'400, .attack = 1'000, .more = {{{StatKey::SkillPower, 3'500}}}, .mod = "lol"},
    ItemDef{.name = "Mage's Focus", .cost = 1'400, .elemental_power = 1'000, .more = {{{StatKey::MagicPower, 3'500}}}, .mod = "lol"},
    // [U-484] support items (LoL mod): heal & shield power, self-healing, buff power
    ItemDef{.name = "Moonstone Charm", .cost = 2'300, .health = 20'000, .more = {{{StatKey::HealShieldPower, 1'000}, {StatKey::ManaRegen, 100}}}, .mod = "lol"},
    ItemDef{.name = "Vital Pendant", .cost = 1'600, .health = 25'000, .more = {{{StatKey::SelfHeal, 1'500}}}, .mod = "lol"},
    ItemDef{.name = "Banner of Command", .cost = 2'500, .health = 15'000, .defence = 1'500, .more = {{{StatKey::BuffPower, 1'200}}}, .mod = "lol"},
    ItemDef{.name = "Void Lens", .cost = 3'000, .limit = BuyLimit::One, .more = {{{StatKey::AbilityPower, 7'000}, {StatKey::MagicPenPct, 3'500}}}, .mod = "lol"},
    // [U-476] Dota 2 stats (Claude ideas)
    ItemDef{.name = "Ogre Band", .cost = 450, .more = {{{StatKey::Strength, 600}}}},
    ItemDef{.name = "Slippers of Speed", .cost = 450, .more = {{{StatKey::Agility, 600}}}},
    ItemDef{.name = "Sage Circlet", .cost = 450, .more = {{{StatKey::Intelligence, 600}}}},
    ItemDef{.name = "Triad Bracer", .cost = 1'100, .more = {{{StatKey::Strength, 500}, {StatKey::Agility, 500}, {StatKey::Intelligence, 500}}}},
    ItemDef{.name = "Mist Cloak", .cost = 1'500, .more = {{{StatKey::MagicResist, 1'500}, {StatKey::HpRegen, 400}}}},
    ItemDef{.name = "Dancer's Veil", .cost = 1'400, .more = {{{StatKey::AutoEvasion, 2'000}}}},  // [U-588] Dota evasion: autoattacks only
    ItemDef{.name = "Stout Buckler", .cost = 900, .health = 6'000, .more = {{{StatKey::DamageBlock, 2'000}, {StatKey::BlockChance, 5'000}}}},
    ItemDef{.name = "Skull Mace", .cost = 2'800, .attack = 2'500, .limit = BuyLimit::One,
            .more = {{{StatKey::BashChance, 1'500}, {StatKey::BashMs, 1'200}, {StatKey::BashDamage, 6'000}}}},
    ItemDef{.name = "Hunter's Sight", .cost = 2'600, .attack = 3'500, .limit = BuyLimit::One, .more = {{{StatKey::TrueStrike, 1}}}},
    ItemDef{.name = "Mana Leech Blade", .cost = 1'300, .attack = 1'000, .more = {{{StatKey::ManaBreak, 3'000}}}},
    ItemDef{.name = "Mana Spring", .cost = 900, .more = {{{StatKey::ManaRegen, 150}, {StatKey::Intelligence, 300}}}},
    // [U-482] "+x %" items (Claude ideas)
    ItemDef{.name = "Colossus Girdle", .cost = 2'600, .health = 10'000, .limit = BuyLimit::One, .more = {{{StatKey::Health, 1'200, true}}}},
    ItemDef{.name = "Battle Hymn", .cost = 2'800, .attack = 1'500, .limit = BuyLimit::One, .more = {{{StatKey::Attack, 1'000, true}}}},
    ItemDef{.name = "Sage's Lantern", .cost = 2'800, .elemental_power = 2'000, .limit = BuyLimit::One, .more = {{{StatKey::ElementalPower, 1'200, true}}}},
    // [U-478] items of the switchable features (Claude ideas)
    ItemDef{.name = "Sage Scepter", .cost = 4'200, .health = 17'500, .elemental_power = 3'000, .limit = BuyLimit::One,
            .more = {{{StatKey::Intelligence, 1'000}}}, .feature = kFeatScepterBit, .scepter = true},
    ItemDef{.name = "Sentry Lantern", .cost = 100, .feature = kFeatInvisBit, .true_sight = 900},
    ItemDef{.name = "Shade Blade", .cost = 3'000, .attack = 2'500, .attack_speed = 1'500, .active = ItemActive::Shadow, .active_cd_ms = 25'000,
            .limit = BuyLimit::One, .feature = kFeatInvisBit},
    // [U-613] health regeneration three ways (Claude ideas): flat, % of the base regen, % of the whole regen
    ItemDef{.name = "Spring Moss", .cost = 300, .more = {{{StatKey::HpRegen, 150}}}},
    ItemDef{.name = "Healer's Herbs", .cost = 450, .health = 5'000, .more = {{{StatKey::HpRegenBasePct, 5'000}}}},
    // [U-612] League section (the LoL mod): shield breaking, regen cut (Claude ideas)
    ItemDef{.name = "Shattering Fang", .cost = 2'500, .attack = 3'000, .limit = BuyLimit::One, .from = {"Long Spear"},
            .more = {{{StatKey::ShieldBreak, 3'500}}}, .mod = "lol"},
    ItemDef{.name = "Sundering Brand", .cost = 2'300, .elemental_power = 3'500, .limit = BuyLimit::One, .from = {"Spirit Pearl"},
            .more = {{{StatKey::ShieldBreakOnHit, 5'000}}}, .mod = "lol"},
    ItemDef{.name = "Withering Root", .cost = 900, .health = 12'000, .classic_only = true, .more = {{{StatKey::RegenCutOnHit, 6'000}}}},
    ItemDef{.name = "Oasis Pendant", .cost = 1'800, .health = 20'000, .limit = BuyLimit::One, .from = {"Healer's Herbs", "Spring Moss"},
            .more = {{{StatKey::HpRegenBasePct, 8'000}, {StatKey::HpRegen, 200}, {StatKey::HpRegen, 2'000, true}}}},
    // [U-614] Dota-like / Smite-like sections (worker dota; Claude ideas): each sold only where its mechanic is allowed
    ItemDef{.name = "Unbowed Talisman", .cost = 3'900, .attack = 2'400, .active = ItemActive::SpellImmunity, .active_cd_ms = 70'000,
            .limit = BuyLimit::One, .more = {{{StatKey::Strength, 1'000}}}, .mech = kItemMechSpellImmunity},
    ItemDef{.name = "Pack Banner", .cost = 2'200, .defence = 500, .limit = BuyLimit::One,
            .more = {{{StatKey::Attack, 1'000}, {StatKey::AttackSpeed, 1'000}, {StatKey::Defence, 300}}}, .aura = 1'200, .mech = kItemMechAuras},
    ItemDef{.name = "Watcher Stone", .cost = 75, .active = ItemActive::Ward, .consumed = true, .mech = kItemMechWards},
    ItemDef{.name = "Truth Stone", .cost = 50, .active = ItemActive::SentryWard, .consumed = true, .mech = kItemMechWards},
    ItemDef{.name = "Revealing Dust", .cost = 80, .active = ItemActive::Reveal, .active_cd_ms = 1'000, .consumed = true, .mech = kItemMechWards},
    ItemDef{.name = "Cleansing Beads", .cost = 300, .active = ItemActive::Cleanse, .active_cd_ms = 140'000, .limit = BuyLimit::One,
            .group = ItemGroup::Special, .mech = kItemMechRelics},
    ItemDef{.name = "Gale Relic", .cost = 300, .active = ItemActive::Sprint, .active_cd_ms = 90'000, .limit = BuyLimit::One,
            .group = ItemGroup::Special, .mech = kItemMechRelics},
    // [U-589][U-614] League section (the LoL mod): stasis, the new on-hit / vamp stats, a masterwork to forge (Claude ideas)
    ItemDef{.name = "Statue Charm", .cost = 2'900, .elemental_power = 6'000, .defence = 4'000, .active = ItemActive::Stasis, .active_cd_ms = 120'000,
            .limit = BuyLimit::One, .from = {"Spirit Pearl"}, .mod = "lol", .mech = kItemMechStasis, .upgrade = "Gilded Statue Charm"},
    ItemDef{.name = "Gilded Statue Charm", .cost = 2'900, .elemental_power = 8'000, .defence = 5'500, .active = ItemActive::Stasis, .active_cd_ms = 100'000,
            .limit = BuyLimit::One, .mod = "lol", .mech = kItemMechStasis, .masterwork = true},
    ItemDef{.name = "Storm Edge", .cost = 2'700, .attack_speed = 3'500, .limit = BuyLimit::One, .crit_chance = 2'000,
            .more = {{{StatKey::ChainDamage, 9'000}}}, .mod = "lol"},
    ItemDef{.name = "Twin Fang Blade", .cost = 2'800, .attack = 2'000, .attack_speed = 2'500, .limit = BuyLimit::One, .on_hit_dmg = 1'500,
            .more = {{{StatKey::DoubleHit, 5'000}}}, .mod = "lol"},
    ItemDef{.name = "Spellstrike Gauntlet", .cost = 2'600, .health = 15'000, .elemental_power = 3'000, .limit = BuyLimit::One, .on_hit_dmg = 4'000,
            .more = {{{StatKey::OnHitSkills, 10'000}}}, .mod = "lol"},
    ItemDef{.name = "Thirsting Chalice", .cost = 2'400, .attack = 1'500, .elemental_power = 2'500, .limit = BuyLimit::One,
            .more = {{{StatKey::PhysicalVamp, 800}, {StatKey::MagicVamp, 800}, {StatKey::TrueVamp, 1'500}}}, .mod = "lol"},
};

// [U-478] feature Neutral items: jungle monsters drop these (one neutral slot per champion; a better tier replaces it).
struct NeutralItem { ItemDef item; std::uint8_t tier; bool mint = false; };  // [U-693] old passive income
}  // namespace em
// [U-656][U-657] the items of the sections, each in its own header (the order is fixed: built-in, League, Dota, Smite)
#include "core/items_lol.hpp"
#include "core/items_dota.hpp"  // (also kNeutralItemsDota)
#include "core/items_smite.hpp"
#include "core/items_fin.hpp"  // [fin-sections] [U-317][U-321] items of the new stats, starters, potions
#include "core/items_vision.hpp"  // [sec-vision] [U-693] the old League vision items (ward eras)
#include "core/items_epic.hpp"  // [U-689] [sec-epic] the Spirit Eye
#include "core/items_dota_map.hpp"  // [sec-dota] [U-692] the Dota-like map's drops, the Avatar Shard, the team courier
namespace em {

// [U-535] The items IN USE: the built-in ones, then what the game version adds or changes (versions.cpp: item.<name>.<key> = …).
// [U-656] the built-in ones = kBuiltinItems, then the sections' own lists in a fixed order: League, Dota, Smite
[[nodiscard]] inline std::vector<ItemDef> builtin_items() {
    std::vector<ItemDef> v(kBuiltinItems.begin(), kBuiltinItems.end());
    v.insert(v.end(), kItemsLol.begin(), kItemsLol.end());
    v.insert(v.end(), kItemsDota.begin(), kItemsDota.end());
    v.insert(v.end(), kItemsSmite.begin(), kItemsSmite.end());
    v.insert(v.end(), kItemsFin.begin(), kItemsFin.end());  // [fin-sections]
    v.insert(v.end(), kItemsVision.begin(), kItemsVision.end());  // [sec-vision]
    v.insert(v.end(), kItemsEpic.begin(), kItemsEpic.end());  // [U-689] [sec-epic]
    v.insert(v.end(), kItemsDotaMap.begin(), kItemsDotaMap.end());  // [sec-dota]
    v.insert(v.end(), kItemsSmiteLegacy.begin(), kItemsSmiteLegacy.end());  // [U-693] append to keep earlier item IDs stable
    // Granted only by the selected Inspiration page. Kept out of purchase catalogues.
    const auto grant=[&](RuneGift gift,std::string_view name,std::string_view info) {
        v.push_back({.name=name,.active=ItemActive::Use,.consumed=true,.section=kItemSecLeague,.info=info,.charges=1,.gift=gift});
    };
    grant(RuneGift::Biscuit,"Inspiration Biscuit","Use for recovery. Use or sell for a permanent resource bonus.");
    grant(RuneGift::Watch,"Inspiration Stopwatch","One use after ten minutes. Enter stasis for 2.5 seconds.");
    grant(RuneGift::Absorb,"Minion Absorber","Consume an enemy lane minion and increase damage to its type.");
    grant(RuneGift::Avarice,"Tonic of Avarice","Bonus minion damage for 60 seconds, then 40 gold.");
    grant(RuneGift::Force,"Tonic of Force","Gain adaptive force for 60 seconds.");
    grant(RuneGift::Skill,"Tonic of Skill","Gain one skill point.");
    return v;
}
[[nodiscard]] inline std::vector<ItemDef>& item_store() {
    static std::vector<ItemDef> v = builtin_items();
    return v;
}
// [U-778] A version may replace a field in place or restore the same
// number of rows. Invalidate derived data on edits, independent of capacity.
inline std::uint64_t item_revision = 1;
inline void restore_items() {
    item_store() = builtin_items();
    ++item_revision;
}
struct ItemTable {
    const ItemDef& operator[](std::size_t i) const { return item_store()[i]; }
    [[nodiscard]] std::size_t size() const { return item_store().size(); }
    [[nodiscard]] auto begin() const { return item_store().cbegin(); }
    [[nodiscard]] auto end() const { return item_store().cend(); }
};
inline constexpr ItemTable kItems{};
inline constexpr std::int32_t kMaxElementResist = 6'000;  // [X-74] 60 %
inline constexpr std::int32_t kMaxSlowResist = 8'000;     // [U-218] 80 %

// ---------------------------------------------------------------- [U-261] build paths
[[nodiscard]] inline int item_index(std::string_view name) {
    // Item names are stable views for the lifetime of a version. The first
    // row of a duplicated name wins, exactly as with the linear lookup.
    struct Lookup {
        std::uint64_t revision = 0;
        std::unordered_map<std::string_view, int> names;
    };
    thread_local Lookup table;
    if (table.revision != item_revision) {
        table.names.clear();
        table.names.reserve(kItems.size());
        for (std::size_t i = 0; i < kItems.size(); ++i)
            table.names.try_emplace(kItems[i].name, int(i));
        table.revision = item_revision;
    }
    const auto it = table.names.find(name);
    return it == table.names.end() ? -1 : it->second;
}
enum class ItemTier : std::uint8_t { Basic, Epic, Legendary, Mythic };  // ([fin-sections] [U-321] Mythic: ItemDef::mythic)
[[nodiscard]] constexpr bool has_parts(const ItemDef& d) { return !d.from[0].empty(); }
[[nodiscard]] inline ItemTier item_tier(const ItemDef& d) {
    if (d.mythic) return ItemTier::Mythic;
    if (!has_parts(d)) return ItemTier::Basic;
    for (std::string_view p : d.from)
        if (const int part = p.empty() ? -1 : item_index(p); part >= 0 && has_parts(kItems[std::size_t(part)])) return ItemTier::Legendary;
    return ItemTier::Epic;
}
[[nodiscard]] inline std::int32_t parts_cost(const ItemDef& d) {
    std::int32_t c = 0;
    for (std::string_view p : d.from)
        if (const int part = p.empty() ? -1 : item_index(p); part >= 0) c += kItems[std::size_t(part)].cost;
    return c;
}
[[nodiscard]] inline std::int32_t recipe_cost(const ItemDef& d) { return d.cost - parts_cost(d); }
// [U-745] a part of some other item (the shop's "Builds into")
[[nodiscard]] inline bool builds_into_any(const ItemDef& d) {
    for (const ItemDef& o : kItems)
        for (std::string_view p : o.from)
            if (p == d.name) return true;
    return false;
}
// [U-745] a starter item (League's Starter tier: Doran's-like): cheap, no parts, a part of nothing; no boots, special or used-up item
[[nodiscard]] inline bool item_starter(const ItemDef& d) {
    return d.cost > 0 && d.cost <= 500 && !has_parts(d) && d.group == ItemGroup::None && !d.consumed && !d.charges && !builds_into_any(d);
}

// What buying `item` costs with these items in the bag: owned parts are used up (also parts of parts),
// you pay the rest. `used` = bag slots that disappear (true = used up).
struct BuyPlan {
    std::int32_t price = 0;
    std::array<bool, kItemSlots> used{};
};
namespace detail {
inline std::int32_t take(const Bag& bag, std::array<bool, kItemSlots>& used, int item, bool top) {
    // returns the gold this part saves (its full cost if carried, else what its own parts save)
    if (!top)
        for (std::size_t s = 0; s < bag.size(); ++s)
            if (!used[s] && bag[s] == item) {
                used[s] = true;
                return kItems[std::size_t(item)].cost;
            }
    std::int32_t saved = 0;
    for (std::string_view p : kItems[std::size_t(item)].from)
        if (const int part = p.empty() ? -1 : item_index(p); part >= 0) saved += take(bag, used, part, false);
    return saved;
}
}  // namespace detail
[[nodiscard]] inline BuyPlan plan_buy(const Bag& bag, int item) {
    BuyPlan b;
    b.price = kItems[std::size_t(item)].cost - detail::take(bag, b.used, item, true);
    return b;
}
// [U-261] the next item to buy on the way to `target` (−1 = wait for gold): the whole item when the gold pays the rest after my parts,
// else the next missing part (and its parts). [U-745] one rule for the bots, the auto-buy and the shop's "buy the next part"
[[nodiscard]] inline int next_buy(const Bag& bag, int gold, int target) {
    if (gold >= plan_buy(bag, target).price) return target;
    std::array<int, kRecipeSlots> need;
    need.fill(-1);  // −1 = nothing missing in that part slot (NOT 0: 0 is an item id)
    for (std::size_t k = 0; k < need.size(); ++k) {
        const std::string_view p = kItems[std::size_t(target)].from[k];
        if (p.empty()) continue;
        const int pi = item_index(p);
        int needed = 0, have = 0;
        for (std::size_t j = 0; j <= k; ++j) needed += kItems[std::size_t(target)].from[j] == p;
        for (std::int16_t it : bag) have += it == pi;
        need[k] = needed > have ? pi : -1;
    }
    for (int pi : need)
        if (pi >= 0)
            if (const int b = next_buy(bag, gold, pi); b >= 0) return b;
    return -1;
}

// ([U-656] the Dota-like items: tools/items/dota_items.py checks their parts and recipes — a compile-time check is too long here)
// every part of a built-in item exists and no recipe is negative
static_assert([] {
    auto price = [](std::string_view n) -> std::int32_t {
        for (const ItemDef& d : kBuiltinItems)
            if (d.name == n) return d.cost;
        return -1;
    };
    for (const ItemDef& d : kBuiltinItems) {
        std::int32_t parts = 0;
        for (std::string_view p : d.from)
            if (!p.empty()) {
                if (price(p) < 0) return false;
                parts += price(p);
            }
        if (d.cost - parts < 0) return false;
    }
    return true;
}());

// [U-478] Neutral items (Claude ideas). Tier = 1 + minutes / 10 (max 4); [U-657] the Dota-like ones: 5 tiers (dota.cpp).
inline constexpr std::array kNeutralItems = {
    NeutralItem{ItemDef{.name = "Mossy Charm", .health = 6'000, .more = {{{StatKey::HpRegen, 200}}}}, 1},
    NeutralItem{ItemDef{.name = "Fang Trinket", .attack = 800, .attack_speed = 1'000}, 1},
    NeutralItem{ItemDef{.name = "Glowing Pebble", .elemental_power = 1'500, .more = {{{StatKey::ManaRegen, 100}}}}, 1},
    NeutralItem{ItemDef{.name = "Swamp Boots", .move_speed = 1'500, .more = {{{StatKey::AutoEvasion, 800}}}}, 2},  // [U-588]
    NeutralItem{ItemDef{.name = "Spirit Bell", .elemental_power = 2'500, .tenacity = 1'000}, 2},
    NeutralItem{ItemDef{.name = "Bark Shield", .health = 12'000, .defence = 1'000}, 2},
    NeutralItem{ItemDef{.name = "Storm Feather", .attack_speed = 3'000, .more = {{{StatKey::BashChance, 800}, {StatKey::BashMs, 600}}}}, 3},
    NeutralItem{ItemDef{.name = "Moon Shard", .elemental_power = 4'000, .more = {{{StatKey::SkillAmp, 600}}}}, 3},
    NeutralItem{ItemDef{.name = "Titan Knuckle", .health = 10'000, .attack = 2'500}, 3},
    NeutralItem{ItemDef{.name = "Ancient Crown", .health = 20'000, .attack = 2'000, .elemental_power = 3'000}, 4},
    NeutralItem{ItemDef{.name = "Eclipse Shard", .more = {{{StatKey::SkillAmp, 1'500}, {StatKey::MagicResist, 1'500}}}}, 4},
};
// [U-657] every neutral item: the built-in ones, then the Dota-like ones (Unit::neutral is an index here)
[[nodiscard]] inline const std::vector<NeutralItem>& neutral_items() {
    static const std::vector<NeutralItem> v = [] {
        std::vector<NeutralItem> a(kNeutralItems.begin(), kNeutralItems.end());
        a.insert(a.end(), kNeutralItemsDota.begin(), kNeutralItemsDota.end());
        return a;
    }();
    return v;
}

constexpr void add_item(Stats& s, const ItemDef& i) {
    s.health.bonus += i.health;
    s.attack.bonus += i.attack;
    s.elemental_power.bonus += i.elemental_power;
    s.defence.bonus += i.defence;
    s.elemental_defence.bonus += i.elemental_defence;
    s.attack_speed.bonus += i.attack_speed;
    s.move_speed.bonus += i.move_speed;
    s.elemental_haste += i.elemental_haste;
    s.non_elemental_haste += i.non_elemental_haste;
    s.cast_speed += i.cast_speed;
    s.skill_speed += i.skill_speed;
    s.skill_width += i.skill_width;
    s.skill_length += i.skill_length;
    s.skill_range += i.skill_range;
    s.skill_radius += i.skill_radius;
    s.elemental_lethality += i.elemental_lethality;
    s.elemental_penetration += i.elemental_penetration;
    s.tenacity += i.tenacity;
    s.cc_amplify += i.cc_amplify;
    s.model_size += i.model_size;
    s.slow_resist = std::min(kMaxSlowResist, s.slow_resist + i.slow_resist);            // [U-218]
    s.slow_resist_ice = std::min(kMaxSlowResist, s.slow_resist_ice + i.slow_resist_ice);
    s.mana_regen_base_pct += i.mana_regen_base_pct;
    s.move_speed_pct += i.move_speed_pct;
    s.lifesteal += i.lifesteal;  // [U-416]
    s.omnivamp += i.omnivamp;
    s.crit_chance += i.crit_chance, s.crit_damage += i.crit_damage;  // [U-463]
    s.arcane_power += i.arcane_power, s.martial_power += i.martial_power, s.skill_amp += i.skill_amp;  // [U-464]
    s.spellvamp += i.spellvamp, s.on_hit_dmg += i.on_hit_dmg, s.on_hit_max_hp += i.on_hit_max_hp;        // [U-473]
    for (const ItemDef::More& m : i.more)                                                                // [U-476]
        if (!m.pct) add_stat(s, m.key, m.value);  // ([U-482] % bonuses: item_pct_bonuses, after every flat bonus)
    s.true_sight = std::max(s.true_sight, i.true_sight);                                                 // [U-478]
    s.grievous_on_hit = std::max(s.grievous_on_hit, i.grievous_on_hit);
    s.wall_damage += i.wall_damage;  // [U-288]
    s.wall_damage_stone += i.wall_damage_stone;
    s.wall_damage_ice += i.wall_damage_ice;
    s.wall_damage_metal += i.wall_damage_metal;
    s.resist_water = std::min(kMaxElementResist, s.resist_water + i.resist_water);
    s.resist_earth = std::min(kMaxElementResist, s.resist_earth + i.resist_earth);
    s.resist_fire = std::min(kMaxElementResist, s.resist_fire + i.resist_fire);
    s.resist_air = std::min(kMaxElementResist, s.resist_air + i.resist_air);
}

// [U-136] Damage left after the element resist.
[[nodiscard]] constexpr std::int32_t after_element_resist(std::int32_t dmg, Element e, const Stats& t) {
    const std::int32_t r = e == Element::Water ? t.resist_water
                         : e == Element::Earth ? t.resist_earth
                         : e == Element::Fire  ? t.resist_fire
                         : e == Element::Air   ? t.resist_air
                                               : 0;
    return std::int32_t(std::int64_t(dmg) * (10'000 - std::clamp(r, 0, kMaxElementResist)) / 10'000);
}

// [X-46] Lotus Tile: +40 cast speed for 5 s [U-114].
inline constexpr std::int32_t kLotusCastSpeed = 4'000, kLotusMs = 5'000;

static_assert([] {
    Stats s;
    for (int i = 0; i < 4; ++i) add_item(s, kBuiltinItems[13]);  // 4 × Wet Wraps → capped 60 %
    return s.resist_fire == kMaxElementResist && after_element_resist(1'000, Element::Fire, s) == 400 &&
           after_element_resist(1'000, Element::Water, s) == 1'000;
}());
static_assert(kBuiltinItems[13].resist_fire == 2'500 && kBuiltinItems[22].unique);

// [U-612] the flat value an item's `more` list gives to one stat
[[nodiscard]] constexpr std::int32_t item_more(const ItemDef& d, StatKey k) {
    std::int32_t v = 0;
    for (const ItemDef::More& m : d.more)
        if (m.key == k && !m.pct) v += m.value;
    return v;
}

// [U-482] the % bonuses of an item ([U-624] summed into `pcts`: applied once, after all flat bonuses)
constexpr void item_pct_bonuses(StatPcts& pcts, const ItemDef& i) {
    for (const ItemDef::More& m : i.more)
        if (m.pct && m.key != StatKey::Count) pcts[std::size_t(m.key)] += m.value;
}

}  // namespace em
