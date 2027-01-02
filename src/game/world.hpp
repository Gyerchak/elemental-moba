#pragma once
// [X-04][X-05][X-06] The match simulation: fixed tick (default 128 Hz [U-102]), integer math,
// plain arrays of units / effects (own minimal ECS [X-83]). Server-authoritative [X-01]:
// players and bots only send Cmds, the World decides everything.
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/wall_rules.hpp"
#include "core/core.hpp"
#include "core/channel_rules.hpp"
#include "core/ward_rules.hpp"  // [sec-vision]
#include "game/content.hpp"
#include "game/attack_pose.hpp"
#include "game/mechanics/form_state.hpp"
#include "game/ai/bot_level.hpp"  // [U-752]
#include "game/fx_script.hpp"  // [U-726]
#include "game/loadout/loadout.hpp"
#include "game/loadout/classic510_state.hpp"
#include "game/loadout/inspiration_state.hpp"
#include "game/loadout/resolve_state.hpp"
#include "game/loadout/sorcery_state.hpp"
#include "game/loadout/domination_state.hpp"
#include "game/loadout/reforged_state.hpp"
#include "game/mobs/objectives.hpp"  // [sec-epic]
#include "game/mobs/rules.hpp"
#include "game/mobs/smite_data.hpp"  // [U-690] (sec-smite)
#include "game/mechanics/lol_roles.hpp"  // [sec-roles] [U-687]
#include "game/mechanics/vision.hpp"
#include "game/match/maps.hpp"  // [U-574] cur_map() in classic_recall()
#include "game/match/pipeline.hpp"  // [U-732] talents_in_system() in default_features()
#include "game/mechanics/lol_modes.hpp"  // [U-691] [sec-modes]
#include "map/default_map.hpp"

namespace em {

namespace data { struct SummonerRow; }  // [U-695] (game/skills/summoners.hpp)

inline constexpr std::int32_t kSub = 256;  // [X-04] positions: 1 game unit = 256 sub-units (Q24.8)
inline constexpr int kTeams = 2;  // the usual match ([U-695] a mode may have up to kMaxTeams: World::modes.teams)
// An array of N copies of v (the per-team arrays that do not start at 0; N is kMaxTeams, they are indexed by team_slot)
template <class T, std::size_t N>
[[nodiscard]] constexpr std::array<T, N> filled_array(const T& v) {
    std::array<T, N> a{};
    a.fill(v);
    return a;
}
// Amount for this tick of a per-second rate, exact over time (no rounding drift).
[[nodiscard]] constexpr std::int64_t per_tick(std::int64_t per_s, std::uint64_t tick, std::uint32_t hz) {
    return per_s * std::int64_t(tick) / hz - per_s * std::int64_t(tick - 1) / hz;
}
inline constexpr std::int32_t kShopRange = 1'700;  // [X-100][U-400] game units around the fountain (was 1 100)
inline constexpr int kStashSlots = 6;               // [U-657] the stash at the fountain (Courier)
inline constexpr std::int32_t kSecretShopRange = 600;  // [U-657] game units around a secret shop of the map

enum class UnitKind : std::uint8_t { Champion, Minion, Turret, Inhibitor, Nexus, Monster, Boss };
enum class MinionType : std::uint8_t { Melee, Ranged, Siege, Super };

// [U-617] the shop is a building beside each fountain (towards the middle of the map); buying / selling works within kShopRange of it
inline constexpr std::int32_t kShopHitbox = 170;  // units: a click this close to the building (or on its picture) opens the shop
[[nodiscard]] std::pair<std::int32_t, std::int32_t> shop_point(Team t);  // units
[[nodiscard]] Shape shop_body(std::int32_t x, std::int32_t y, bool secret);  // [U-678] the circles of a solid shop standing at x / y (units)
// [U-745] where a champion may shop now (World::shop_places; the client gets them in NetMe::shop_at): one rule for the sim and the shop window
enum ShopAt : std::uint8_t {
    kShopAtMain = 1,       // in the range of my team's shop
    kShopAtDead = 2,       // dead: buying and selling anywhere (secret items excepted)
    kShopAtSecret = 4,     // at a secret shop (Dota-like): its own items
    kShopAtSide = 8,       // at a side shop (old Dota-like patches): the basic items
    kShopAtCourier = 16,   // alive away from the shop with the courier on: bought into the stash
    kShopAtAnywhere = 32,  // a mode's shop phase: anywhere into the bag
    kShopAtForge = 64,     // [U-614] forging out of combat: bought anywhere into the bag (nothing sold)
    kShopAtClosed = 128,   // [sec-modes] the mode's shop.buy refuses buying now (selling still works where it does)
};
inline constexpr std::uint8_t kShopAtSells = kShopAtMain | kShopAtDead | kShopAtSecret | kShopAtSide | kShopAtAnywhere;  // selling, the undo
// [U-745] where `d` goes when bought from these places: 0 into the bag, 1 into the stash (the courier brings it), −1 not sold here (why)
[[nodiscard]] int buy_place(const ItemDef& d, std::uint8_t at, std::string_view* why = nullptr);
// [U-745] the carry limits of a new item (one of it, one of its group, one mythic; "" = fine): `bag` = what I carry (`used`: places that go
// as its parts and do not count), `coming` = what the stash and my courier hold; `second`: a second one may come (a Lotus Keeper's slot)
[[nodiscard]] std::string bag_limit(const Bag& bag, std::span<const std::int16_t> coming, int item, const std::array<bool, kItemSlots>& used, bool second = false);
// [U-745] the bag place a bought item takes (−1: none): boots → the boots slot, special items → the special slot (a trinket swaps a
// trinket; [U-657] a second relic → an item slot), the rest → slots 1 … 8. (World::bag_slot: the simpler rule of things picked up)
[[nodiscard]] int buy_slot(const Bag& bag, const ItemDef& d, const std::array<bool, kItemSlots>& used);
[[nodiscard]] float structure_scale();  // [U-629] the buildings' size (1 = 100 %): the shop grows with it ([U-659] a building drawn like them)
// [U-649] how tall the map's trees, rocks, icebergs and walls are drawn (1 = 100 %): they grow with the champions' size rule, so
// they stand as high next to a champion as before the bigger units; only the picture (the game has no heights for them)
[[nodiscard]] float terrain_scale();

enum class CmdKind : std::uint8_t {
    Move, Attack, AttackMove, Cast, Stop, Buy, Sell, LevelUp, Stance, UseItem, Portal, Recall,
    // practice tool only [U-100]
    CheatGold, CheatLevel, CheatNoCooldowns,
    SetAutoAttack,  // slot 0 off / 1 on [U-158]
    Emote,          // slot = EmoteId [U-246]
    Ping,           // slot = PingKind, x / y = where [U-246]
    CancelCast,     // [U-265] Z: cancel the cast / channel (S does not)
    SourceForm,     // [U-674] unused: the water / ice switch is gone (the value stays so the commands after it keep their numbers)
    SetCompanion,   // [U-407] slot = CompanionKind
    Steer,          // [U-402] slot = skill, x / y = cursor (sent while the key is held)
    DrawPoint,      // [U-402] slot = skill, x / y = a point of the drawn path; item = 1 → the first point (clears)
    AttackWall,     // [U-393] x / y = a wall cell to hit with autoattacks (champions whose autos have hits_walls)
    Buyback,        // [U-478] dead: pay to come back now (feature Buyback)
    Glyph,          // [U-478] my team's structures invulnerable for 5 s (feature Glyph)
    Talent,         // [U-478] slot = tier × 2 + side (0 left, 1 right) (feature Talents)
    PracticeSize,   // [U-517] practice tool: slot = skill (255 = the model), x = change in %, y = 1: back to normal
    UndoShop,       // [U-619] take back my last shop buy / sell (only while I am still in the shop range and nothing else changed my items)
    UpgradeSkill,   // [U-614] slot = skill: buy one upgrade with the champion's own currency (in the shop range, or dead)
    // [U-657] Dota-like section (dota.cpp)
    DropItem,       // slot = bag slot: put it on the ground at x / y (near me)
    PickUp,         // target = a thing on the ground (an item, a rune): walk there and take it
    Courier,        // slot: 0 bring the stash to me, 1 go home (keeping what it carries), 2 a burst of speed, [sec-dota] 3 its shield
    // [sec-dota] [U-692] Dota-like section (dota_world.cpp, dota_economy.cpp)
    Interact,       // target = a map object (Eye of Wan Shi Tong, Spirit Gate, Watchtower Camp, Spirit Lotus Pond): walk there and channel
    Scan,           // x / y = where my team's Spirit Sight looks
    MoveItem,       // slot = from, x = to (bag slots): swap them (the backpack)
    NeutralPick,    // slot = which of the offered neutral items (a token / Spirit Stones)
    AimAttack,      // [U-690] (sec-smite) Mech::MouseAttack: an autoattack at x / y (the aim); slot = aim assist 0 off, 1 soft, 2 strong
    // [U-691][U-693] [sec-modes] League mode blocks (lol_modes.cpp): slot = ModeAct, item / target / x / y as each says
    ModeAct,
    BuyParts,       // [U-745] item: buy what I can afford of it — the whole item, else its parts, the dearest first (League's "Purchase Components")
};
// [sec-modes] what a CmdKind::ModeAct does
enum class ModeAct : std::uint8_t {
    Pick,     // take offer number `item` (charms, a forge, an ultimate of the Avatar Scroll)
    Redraw,   // redraw offer number `item` (one redraw)
    Feed,     // give a Pup Treat to the frost pup `target`
    Hire,     // Tide Shells: hire the team's brawler (item 0) / upgrade its attack (1) / its health (2)
    Capture,  // walk to the capture point `target` and capture it
    Use,      // use the battle object `target` (a Wind Gate, a Surge Cannon: x / y = where to land)
    Ready,    // the shop phase: I am ready (it ends sooner when everyone is)
};
inline constexpr CmdKind kLastCmdKind = CmdKind::BuyParts;  // [final-net2] the server refuses kinds above it (a newer client's): keep it the last one ([merge] was Courier: the Dota, Smite and mode orders after it were refused)

// [U-407] travel companions (see struct Companion)
enum class CompanionKind : std::uint8_t { SkyBison, PolarBearDog, MonkeyCat, Shirshu, Badgermole, Dragon, RhinoLizard, RunningLizard, DeerCat, Count };  // [U-560] +3
inline constexpr const char* kCompanionNames[] = {"Sky Bison", "Polar Bear-Dog", "Monkey-Cat", "Shirshu", "Badgermole", "Dragon", "Rhino-Lizard", "Running Lizard", "Deer-Cat"};
static_assert(std::size(kCompanionNames) == std::size_t(CompanionKind::Count));

// [U-246] emotes (Ctrl+1…6) and pings (like LoL + the bait ping)
enum class EmoteId : std::uint8_t { Laugh, Taunt, Dance, Joke, Wave, Cheer, Count };
enum class PingKind : std::uint8_t { Generic, Danger, Missing, OnMyWay, AssistMe, Bait, Count };
struct PingEvent {
    Team team = Team::Neutral;
    PingKind kind = PingKind::Generic;
    std::int32_t x = 0, y = 0;
    std::uint32_t from = 0;
    std::int64_t ms = 0;
};
struct Cmd {
    std::uint8_t lag_ms = 0;     // [X-03] half of the player's ping (≤ 100), filled in by the server: a thrown skill starts that far along
    CmdKind kind = CmdKind::Stop;
    std::uint8_t slot = 0;       // Slot for Cast / LevelUp, item slot for Sell / UseItem
    std::int16_t item = -1;      // Buy
    std::uint32_t target = 0;    // unit id
    std::int32_t x = 0, y = 0;   // game units
    std::int32_t sx = -1, sy = -1;  // [U-340] the chosen source (water / rock) for skills that start from one; −1 = none
};
// [U-580][U-581] Cmd::item of a Cast: the player's casting switches (−1 or 0 = the defaults: queue on, aim clamped to range)
inline constexpr std::int16_t kCastNoQueue = 1;  // a skill pressed during a cast is refused instead of queued
inline constexpr std::int16_t kCastWalkIn = 2;   // a skill aimed out of range walks into range first ([U-654] every kind; on UseItem too)
inline constexpr std::int32_t kWardRange = 600;  // [U-654] a ward is placed this near me
// [U-333] Cmd::item of a Move: append the point to my planned waypoints (Shift + right click) instead of replacing them
inline constexpr std::int16_t kMoveAppend = 1;
// [U-704] Cmd::item of a Move: a way held (the arrows, the face): walk the straight line to the point, sliding along what is in the way. A grid
// path (8 ways) for a point that is sent again every 110 ms walked only the path's first leg, at 0 / 45 / 90° — up to 22° off the way held in the
// turning cameras. (Older servers read it as a plain move.)
inline constexpr std::int16_t kMoveStraight = 2;
// [U-765] Cmd::item bit of a Move: the player's "finish the swing" setting — a move clicked during an autoattack's windup waits and goes
// right after the hit (without it, League-like: the move cancels the swing, at no cost). Move bits are tested as bits now (older servers
// read 1 / 2 alone)
inline constexpr std::int16_t kMoveAfterSwing = 4;
// A Stop on directional input release with finish-swing enabled. On a
// queued Move this means only a pending hop may consume the direction.
inline constexpr std::int16_t kMoveRelease = 8;
constexpr Cmd walk_release(bool finish_swing) {
    return finish_swing ? Cmd{.kind = CmdKind::Stop, .item = kMoveRelease} : Cmd{.kind = CmdKind::Stop};
}
// [U-765] CmdKind::AttackMove slot bits: 1 champions only [X-98], 2 the enemy nearest the clicked point [U-303], 4 League-like: the enemy
// nearest the clicked point within the attack-move area, none there: the nearest to me (as it walks on)
inline constexpr std::uint8_t kAmoveCursorFirst = 4;
inline constexpr std::size_t kMaxWaypoints = 10;

enum class OrderKind : std::uint8_t { None, Move, Attack, AttackMove, Cast, Recall, AttackWall, UseItem,  // [U-654] UseItem: walking into an item's range ([U-695] Recall: every teleport channel, D1)
                                      Interact };  // [sec-dota] walking to / channelling at a map object (target)
struct Order {
    OrderKind kind = OrderKind::None;
    std::uint32_t target = 0;
    std::int32_t x = 0, y = 0;  // game units
    std::uint8_t slot = 0;
    std::int32_t sx = -1, sy = -1;  // [U-340] chosen source
    std::uint8_t combo = 0;         // [U-579] 1 + the champion's combination cast on this key (0 = the key's own skill)
    // [U-628] following a target (Attack, a targeted Cast): x / y = where it was seen last, at seen_ms; an attack that an attack-move
    // picked goes on with that attack-move (to mx / my, its slot bits in mslot) when it ends
    std::int64_t seen_ms = 0;
    bool from_amove = false;
    std::int32_t mx = 0, my = 0;
    std::uint8_t mslot = 0;
};
inline constexpr std::int64_t kChaseMemoryMs = 2'000;  // [U-628] a target out of sight is followed to its last seen spot this long

struct AbilityRt {
    std::uint8_t rank = 0;
    std::int64_t cd_end_ms = 0;
    MulticastState mc;           // [U-106]
    std::uint32_t boulder = 0;   // [U-27] raised boulder waiting for its push
    std::uint8_t charges_used = 0;       // [U-433] charges spent (0 = all ready) …
    std::int64_t charge_next_ms = 0;     // … the next one comes back then
    std::uint32_t reset_on = 0;          // [U-621] a champion this skill hit: its takedown until reset_until resets the cooldown
    std::int64_t reset_until = 0;
    std::int64_t last_cast_ms = -1;      // [fin-kits] its last cast (ScaleBy::Waited of a multicast's later cast; −1 = never)
    CastStacks cast_stacks{};
    std::uint8_t decoy_attacks = 0;
};
// [U-746] cost_first: this cast is a later charge (the stock is not full) or a multicast's recast → it costs nothing
[[nodiscard]] constexpr unsigned next_cast_index(const SkillDef& d,const AbilityRt& a,std::int64_t now_ms) {
    return d.casts>1 && a.mc.casts_used<d.casts && now_ms<=a.mc.window_end_ms ? a.mc.casts_used : 0;
}
[[nodiscard]] constexpr bool later_cast_free(const SkillDef& d, const AbilityRt& a, std::int64_t now_ms) {
    if (!d.cost_first) return false;
    if (d.charges > 0) return a.charges_used > 0;
    const auto index = next_cast_index(d,a,now_ms);
    // An explicit recast price supersedes the free-recast default.
    return index && (index >= d.stages.size() || d.stages[index].cost < 0);
}

// [X-94] Collision layers. Every check uses the whole body border, not the centre [U-130].
enum CollideBits : std::uint8_t {
    kCollTerrain = 1,    // deep water, elevation step > 1 level [U-93]
    kCollTree = 2,       // living trees
    kCollWall = 4,       // map walls + temporary bent walls (stone / ice) [U-24]
    kCollStructure = 8,  // turrets, inhibitors, Nation Shrines: fixed walls, not bendable [X-95]
    kCollUnit = 16,      // unit vs unit [X-96]; [U-367] ON for everybody: two units collide when BOTH have it.
                         // Spirits, items / effects that let you pass through units clear it.
};
inline constexpr std::uint8_t kCollDefault = kCollTerrain | kCollTree | kCollWall | kCollStructure | kCollUnit;

struct BotMem {
    std::uint8_t lane = 1;
    std::uint8_t mode = 0;  // 0 lane, 1 retreat, 2 fight
    std::int64_t next_think_ms = 0;
    std::int64_t next_path_ms = 0;
    // [U-573] the slow plan (team and map, once a second) and what it chose
    std::int64_t next_plan_ms = 0;
    std::uint8_t goal = 0;        // BotGoal (bots.cpp): 0 my lane, 1 defend, 2 join a fight, 3 epic monster, 4 push
    std::uint32_t goal_unit = 0;  // the structure / ally / monster of the goal (0 = only the point)
    std::int64_t web_wait_until = 0, web_retry_ms = 0;  // staging at the pit, then give other goals a turn
    std::uint32_t skip_obj = 0;   // [U-695] a map object it could not reach (dota_bot leaves it alone a while) …
    std::int64_t skip_until = 0;  // … until then
    std::uint32_t skip_pick = 0;  // [U-695] a thing on the ground it walked to and could not take (Pickup::id)
    std::int32_t goal_x = 0, goal_y = 0;
    bool recall_to_shop = false;  // going home to spend gold
    bool autos_off = false;       // the bot picks every autoattack itself (auto-acquire off: no pushing by accident)
    BotLevel level = kDefaultBotLevel;  // [U-752]
    // Timers belong to visible opponents, not to the current nearest target.
    struct Contact {
        std::uint32_t id;
        std::int64_t first_ms, last_ms;
    };
    std::vector<Contact> contacts;
};

// [U-254][U-262] WHAT dealt a hit: autoattack, a skill (slot), an item, a burn (damage over time) …
enum class DmgFrom : std::uint8_t { Other, Auto, Skill, Item, Passive, Burn, Keystone, Combo, Chain, Turret, Minion, Monster, Fountain };  // ([U-710] Fountain)
struct DmgTag {
    DmgFrom from = DmgFrom::Other;
    std::uint8_t slot = 0;     // Skill: 0 P … 7 G
    std::int16_t item = -1;    // Item: item id
};
// one hit a champion took — kept for the last 30 s for the death recap [U-262]
// [U-311] what a unit is — skill rules (which units a skill hits / what stops it) and other rules use this
enum class UnitCategory : std::uint8_t { Champion, Minion, SiegeMinion, SuperMinion, Monster, EpicMonster, Turret, Inhibitor, Shrine, Count };
[[nodiscard]] constexpr std::uint16_t cat_bit(UnitCategory c) { return std::uint16_t(1u << int(c)); }
inline constexpr std::uint16_t kAllCategories = 0x1ff;
inline constexpr std::uint16_t kMinionCategories = cat_bit(UnitCategory::Minion) | cat_bit(UnitCategory::SiegeMinion) | cat_bit(UnitCategory::SuperMinion);
// [U-618] what a dash goes through: unit kinds (most dashes pass minions; set per skill) …
[[nodiscard]] constexpr std::uint16_t dash_passes_units(const SkillDef& d) {
    if (d.pass_units || d.burrow) return kAllCategories;
    return d.dash_units >= 0 ? std::uint16_t(d.dash_units & kAllCategories) : kMinionCategories;
}
// … and the collision layers it goes over (kCollTerrain cliffs / deep water, kCollTree, kCollWall; structures never)
[[nodiscard]] constexpr std::uint8_t dash_passes_terrain(const SkillDef& d) {
    constexpr std::uint8_t all = kCollTerrain | kCollTree | kCollWall;
    return d.dash_terrain >= 0 ? std::uint8_t(d.dash_terrain & all) : d.through_walls || d.burrow ? all : 0;
}

// [U-614] the nearest of n (4 or 8) base directions (SkillDef base_dirs); other n: d itself
[[nodiscard]] inline Dir snap_dir(Dir d, std::uint8_t n) {
    if ((n != 4 && n != 8) || (d.x == 0 && d.y == 0)) return d;
    Dir best = d;
    std::int64_t bd = -1;
    for (int i = 0; i < 64; i += 64 / n)
        if (const std::int64_t dot = std::int64_t(kDirs[std::size_t(i)].x) * d.x + std::int64_t(kDirs[std::size_t(i)].y) * d.y; bd < 0 || dot > bd) bd = dot, best = kDirs[std::size_t(i)];
    return best;
}

// [U-302] named monsters (the order = the network name id; net::kMobNames is the same list)
inline constexpr const char* kMobNameList[] = {"", "Spirit Wolf", "Wandering Spirit", "Cursed Spirit", "Angry Beast", "Bandit", "Face Stealer", "Bandit Archer", "Platypus Bear", "Knowledge Seeker", "Lion Turtle", "Sun Dragons", "Dark Spirit", "Swamp Monster",
                                               "Ward", "Sentry Ward", "Sand Soldier", "Water Tentacle", "Plant Sapling",  // ([fin-kits] summon looks 14 … 18)
                                               "Shrine", "Courier", "Smite Deployable",  // ([fin-sections] still objects)
                                               // [U-689] [sec-epic] the League-like objectives (22 … 38)
                                               "Ember Drake", "Tide Drake", "Stone Drake", "Gale Drake", "Storm Drake", "Mire Drake", "Elder Sun Dragon", "Great Gloom",
                                               "Gloom Grub", "Shade Mite", "Spirit Herald", "Spirit Charger", "Hungering Spirit", "Ravaging Spirit", "Thorned Spirit",
                                               "River Crab", "Web Mother",
                                               // [sec-roles] [U-687][U-693] the jungle hatchlings' bodies, the old Wight (39 … 42; [merge] the River Crab
                                               // is sec-epic's, 37: one crab)
                                               "Gale Hatchling", "Mossback Seedling", "Cinderclaw Pup", "Wight",
                                               // [sec-dota] [U-692] Dota-like objectives and map objects (Unit::still 4 … 7)
                                               "Ancient Colossus", "Spirit Idol", "Eye of Wan Shi Tong", "Watchtower Camp", "Spirit Lotus Pond", "Nation Banner",
                                               // [U-690] (sec-smite) the Smite section's monsters and lane units (models by their slug)
                                               "Ember Sovereign", "Ashen Oni", "Primal Cinder Beast", "Magma Colossus", "Awakened Colossus", "Ash Effigy", "Flame Seer", "Ox-Spirit King", "Totem of the Four Winds", "Fire-Ferret Manticore", "Pond Satyr-Spirit", "Chimera of Three Nations", "Saber-Moose Centaur", "Tree Dryad", "Sand Scorpion", "Dune Scorpion", "Void Lurker", "Wind Harpy", "Elder Wind Harpy", "Bandit Brute", "Moon-Spirit Queen", "Elder Cinder", "Cinder Imp", "Siege Golem", "Stone Ox", "Rune-Fire Charge",
                                               // [U-691][U-693] [sec-modes] the League modes' objects
                                               "Spirit Seal", "Spirit Altar", "Life Bloom", "Wind Ring", "Wisp Bloom", "Great Spirit Core", "Spirit Lotus",
                                               "Geyser Cone", "Earth Pillar", "Wind Gate", "Surge Cannon", "Elemental Forge", "Frost Pup", "Star Well",
                                               "Mist Gate", "Training Dummy", "Escort Boat",
                                               "Fountain Spirit",  // [U-710] a fountain spirit's body (models raava_spirit / vaatu_spirit by the viewer's team)
                                               // [avl-b3] [U-719] E6 summon looks (SkillDef summon_look = the index here, 93 … 95): Roku's dragon, Wan's
                                               // light spirits, Unavaatu's dark spirits (a pack's models fang, light_spirit, darkened_spirit; else the client
                                               // borrows one)
                                               "Fang", "Light Spirit", "Darkened Spirit",
                                               // [avl-b5] [U-719] E6 (96, 97): June's shirshu Nyla, Huan's monument (models shirshu, metal_monument)
                                               "Shirshu", "Metal Monument", "Standard Bearer", "Korg",
                                               "Cairn Golem", "Cairn Shard", "Briar Wolf", "Briar Pup", "Veil Wraith", "Veil Wisp"};
static_assert(std::size(kMobNameList) <= 255);  // mob_name_id iterates with a uint8_t.
struct TakenHit {
    std::int64_t ms = 0;
    std::uint32_t src = 0;
    DmgTag tag;
    std::int32_t amount = 0;  // HP lost (after defence and shields)
    std::int32_t shielded = 0;  // absorbed by shields
    std::uint8_t sub = 0;
    bool physical = false;
    std::uint8_t src_kind = 255;  // [U-302] what dealt it (UnitKind) …
    std::uint16_t src_extra = 0;  // … minion type / monster name id / champion ([roster16] was uint8: champions past 255)
    std::uint8_t cc = 255;      // [U-343] a crowd-control entry (StatusKind), amount 0 …
    std::int32_t cc_ms = 0;     // … and how long it held
    // [U-492] LoL-style damage record: before defences (pre-mitigation), what it would have been WITHOUT the attacker's
    // penetration (pre-penetration), and its type (0 normal, 1 true, 2 absolute); amount = post-mitigation
    std::int32_t pre = 0, pre_pen = 0;
    std::uint8_t dtype = 0;
};
struct Unit {
    std::uint32_t id = 0;
    UnitKind kind = UnitKind::Minion;
    Team team = Team::Neutral;
    bool alive = true;
    ChampId champ = -1;  // index into champions() ([roster16] was int8)
    MinionType mtype = MinionType::Melee;
    bool standard_bearer = false;  // [U-692] a melee minion carrying the lane standard
    std::uint8_t lane = 0;
    std::int8_t tier = 0;    // turrets: 1 outer … 3 base, 4 nexus turret
    std::string name;

    std::int32_t x = 0, y = 0;  // sub-units
    std::int32_t home_x = 0, home_y = 0;  // spawn / leash point (sub)
    Dir face;
    std::int32_t walk_phase = 0;
    bool moving = false;
    std::int64_t last_move_ms = -1'000'000;
    const BodyDef* body = &kHumanoidBody;
    const BodyDef* move_body = nullptr;  // [U-712] walking and blocking (League's pathing radius, Dota's hull); nullptr = the body itself

    Stats stats;       // final (level + items + passives)
    std::int32_t hp = 0, res = 0;  // hundredths
    std::int32_t res_max = 0, res_regen = 0;
    std::int32_t level = 1, skill_points = 1;
    std::int64_t xp = 0;
    std::int32_t gold = 500;
    std::int32_t sight = 1'200;    // game units
    std::int32_t attack_range = 40;
    std::int32_t as100 = 65;       // attacks / s × 100 (base)
    std::int32_t bounty = 300;
    StatusSet st;

    Order order;
    std::vector<std::pair<std::int16_t, std::int16_t>> path;  // cells
    // [U-333] planned move points (game units), the first = the Move order's own point; each is removed when reached. Empty = a plain move
    std::vector<std::pair<std::int32_t, std::int32_t>> waypoints;
    std::size_t path_i = 0;
    std::int64_t repath_ms = 0;
    std::int64_t stuck_ms = 0;
    bool path_pending = false;  // [U-287] walking straight; the real path search waits for the next tick

    std::int64_t attack_ready_ms = 0;
    std::int64_t windup_end_ms = 0;
    std::uint32_t windup_target = 0;
    AttackMotion attack_motion;

    std::array<AbilityRt, std::size_t(Slot::Count)> ab{};
    std::array<const SkillDef*, std::size_t(Slot::Count)> skill{};
    [[nodiscard]] constexpr Innate innate() const {
        const auto* p = skill[std::size_t(Slot::P)];
        return p ? p->innate : Innate::None;
    }
    std::int32_t stardust = 0, scalemail = 0;  // Permanent, including across respawn.
    std::int64_t poise_until = 0;  // A single move can spend this attack release.
    struct Surf {
        std::int64_t since = 0, sampled = 0;
        int charge_ms = 0;
        bool near = false;
    } rock_surf;
    Innate world_object = Innate::None;  // summoned guard, decoy or spirit
    std::uint32_t grove_owner = 0;      // monster marked by this champion
    std::int64_t grove_ready_ms = 0;
    std::int64_t effigy_idle_ms = 0;
    bool effigy_pose = false;
    std::array<std::uint8_t, 4> learned_hits{};
    std::array<std::uint32_t, 4> learned_on{};
    std::array<std::int64_t, 4> learned_time{};
    struct LearnedDot {
        std::uint32_t source = 0;
        std::uint8_t slot = 0, type = 0;
        bool magic = false;
        std::int32_t amount = 0, interval = 0;
        // For P only: spread the whole application across ticks, retaining fractional carry.
        std::int64_t next = 0, until = 0;
        int total = 0, ticks = 0, elapsed = 0, stacks = 1, carry = 0;
        int heal_pct = 0, death_heal_pct = 0;
    };
    struct HitStack {
        std::uint32_t source;
        std::uint8_t slot;
        int count;
        std::int64_t until;
    };
    std::vector<HitStack> hit_stacks;
    const SkillDef* stealth_pending = nullptr;
    std::int64_t stealth_start = 0;
    int stealth_duration = 0;
    std::vector<LearnedDot> learned_dots;
    struct Ignite {
        std::uint32_t source = 0;
        std::int64_t next = 0;
        std::int32_t per_tick = 0;
        int left = 0;
    } ignite;
    enum class Edge : std::uint8_t { None, Brush, River, Wall };
    struct Blade {
        Edge edge = Edge::None;
        std::int64_t trail_until = 0, dash_until = 0;
        std::int32_t trail_x = 0, trail_y = 0;
        Dir trail_dir;
        std::uint32_t dash_target = 0;
        bool concealed = false, nearby = false;
        struct Mark { std::uint32_t target; Edge edge; std::int64_t until; };
        std::vector<Mark> marks;
    } blade;
    [[nodiscard]] bool terrain_blade() const {
        return kind == UnitKind::Champion && skill[0] && skill[0]->terrain_blade;
    }
    [[nodiscard]] int duelist_era() const {
        return kind == UnitKind::Champion && skill[0] ? skill[0]->duelist_era : 0;
    }
    struct Duel {
        std::int64_t charged_until = 0, last_fill = 0, form_start = 0, sweep_until = 0;
        std::int32_t restore_hp = 0;
        std::uint8_t hits = 0;
        bool price = false, takedown = false, refill = false;
    } duel;
    std::int64_t cast_end_ms = 0;
    Order cast;           // the cast being wound up
    bool casting = false;
    std::int64_t channel_end_ms = 0;  // portal / recall
    std::uint32_t channel_interrupt = kIntRecall;  // [U-337] what breaks the running channel

    std::array<std::int16_t, kItemSlots> items = [] {
        std::array<std::int16_t, kItemSlots> a{};
        a.fill(-1);
        return a;
    }();
    std::array<std::int64_t, kItemSlots> item_cd_ms{};
    // [U-656][U-657] the stacks of the item in each slot (economy.cpp): which item they belong to (a changed slot starts again),
    // how many, when the next time stack comes
    struct ItemStack { std::int16_t item = -1; std::int32_t n = 0; std::int64_t next_ms = 0; };
    std::array<ItemStack, kItemSlots> item_stack{};
    std::int64_t respawn_ms = 0;
    std::int32_t kills = 0, deaths = 0, assists = 0, cs = 0;
    PickId q_pick = 0, f_pick = -1, g_pick = -1;  // [leftovers] was int8: the Q option / specials the champion plays with
    bool stance_b = false;  // [U-72]
    bool no_cooldowns = false;  // practice cheat
    std::int64_t wind_sense_until = 0;
    std::int32_t tmp_size = 0;
    std::int64_t tmp_size_until = 0;
    std::uint8_t cast_stage = 0;        // [U-456] which cast of a multicast is being cast (0 = the first)
    std::int64_t ghost_until = 0;       // [U-471] a dash through units: no unit collision until then
    std::int64_t pass_cats_until = 0;   // [U-618] a dash through SOME units: these kinds (UnitCategory bits) do not block me until then
    std::uint16_t pass_cats = 0;
    // [U-478] switchable Dota features
    std::int64_t buyback_ready_ms = 0;  // Buyback: its cooldown
    // [U-619] my last shop buys / sells, newest last: the bag before and after, and the gold the step cost (negative = gained);
    // [U-745] the charges before and after (a charged item sold and taken back keeps what was left of it; more charges bought go
    // again). League's rule: cleared by leaving the shop, by combat (damage dealt to / taken from an enemy), by using an item (World::shop_log_ok)
    struct ShopStep { std::array<std::int16_t, kItemSlots> before, after; std::array<std::uint8_t, kItemSlots> ch_before{}, ch_after{}; std::int32_t gold_cost = 0; };
    std::vector<ShopStep> shop_log;
    std::array<std::int64_t, kItemSlots> bought_ms{};  // [U-745] when the item in each bag slot was bought (0: not bought; the Dota-like full sell-back)
    std::int8_t neutral = -1;           // Neutral items: index in kNeutralItems
    bool scepter = false;               // Scepter upgrades: carries a scepter item
    std::array<std::uint8_t, kTalentTiers> talents{};  // Talents at 10 / 15 / 20 / 25: bit 1 left, bit 2 right ([U-732] 3: both, late)
    std::int64_t transform_until = 0;   // [U-456] a Transform skill is active …
    std::int16_t transform_attack_pct = 0, transform_heal_pct = 0;  // … with these
    std::int64_t lotus_until = 0;
    // [U-524] thrown / pulled somewhere (grapple, grab, pin): nothing else moves it until it arrives; then pend_cc
    bool pulled = false;
    std::int64_t flip_end = 0;
    std::int32_t flip_x = 0, flip_y = 0, flip_ms = 0, flip_root_ms = 0;
    std::uint32_t flip_source = 0;
    std::int32_t pull_x = 0, pull_y = 0, pull_step = 0;  // sub, sub per tick
    std::uint8_t pull_over = 0;                          // [U-614] collision layers it flies over (a flip)
    StatusKind pend_cc = StatusKind::Count;
    std::int32_t pend_ms = 0, pend_val = 0;
    std::uint32_t pend_src = 0;
    std::uint8_t pend_sub = 0;
    bool pend_wall = false;   // [U-614] pend_cc only if a wall stops it (SkillDef wall_cc) …
    std::int32_t pend_dmg = 0;  // … with this damage
    // [U-614] stat changes for a time (debuffs, shred, buffs, stolen stats): flat ones join step 2, % ones step 3 of the stat
    // order (recompute_stats); units without recompute (minions, monsters) get `applied` added at once and taken back after
    struct TimedStat { StatKey key; std::int32_t value; bool pct; std::uint8_t stacks; std::int64_t until; std::uint32_t source; std::int32_t applied; std::uint8_t slow_ratio = 0; };
    std::vector<TimedStat> tstats;
    std::uint32_t companion_host = 0;
    std::int64_t companion_until = 0;
    Dir flee{0, 0};                 // [U-606] feared / panicking: the way it runs (chosen when it starts; 0, 0 = not running)
    std::int64_t sleep_at = 0;      // [U-524] drowsy until then
    std::int32_t sleep_ms = 0, sleep_val = 0;
    std::uint32_t sleep_src = 0;
    std::int32_t slide_x = 0, slide_y = 0, prev_x = 0, prev_y = 0;  // [U-52] sliding on ice (sub per tick)
    std::array<std::int16_t, 12> practice_size{};  // [U-517] practice tool: +% of each skill's size
    std::int32_t practice_model = 0;               // [U-517] practice tool: +model size (100 = 1 %)
    std::uint8_t cast_lag_ms = 0;                  // [X-03]
    std::int64_t surf_until = 0;                   // [U-556] Ice Surf
    std::int32_t surf_x = 0, surf_y = 0;
    bool casts = false;                            // [U-546] a minion, monster or structure with skills
    std::int64_t next_cast_scan_ms = 0;
    std::int32_t practice_hitbox = 0;              // [U-536] practice tool: the hitbox alone (1 = 1 %)
    std::uint8_t collision_pct = 50;               // [U-761] its collision box, % of its hitbox (Elemental-Moba system; World::move_pct)
    std::int64_t flask_until = 0;  // [U-81] immortal heal window
    std::int32_t flask_revive = 0; // revive heals left
    std::int64_t flask_next_ms = 0;
    std::int64_t untargetable_until = 0;
    std::int64_t stolen_until = 0;  // [X-55] Face Stealer took a skill
    std::uint8_t stolen_slot = 0;
    std::int64_t blocked_ms = 0;    // [U-13] minion stuck time
    std::uint8_t slot_dir = 0;      // [U-724] a chasing minion's place around its target (one of the 64 directions) …
    std::int64_t slot_ms = 0;       // … chosen again then
    std::uint8_t side_dir = 0;      // [U-724] a blocked minion steps aside this way …
    std::int64_t side_until = 0;    // … until then
    // [U-758] the stuck measure (World::measure_stuck, the sim tool's): the tick a step was last asked for (move_towards) and its way;
    // where the unit last got on and when
    std::uint64_t walk_tick = 0;
    Dir walk_dir;
    std::int32_t head_x = 0, head_y = 0;
    std::int64_t head_ms = 0;
    // [U-758] headway while walking (move_towards): where the unit last got kHeadwayUnits on and when (World::no_headway); the side it
    // last slid to along something in its way (+1 / −1)
    std::int32_t way_x = 0, way_y = 0;
    std::int64_t way_ms = 0;
    std::int8_t slide_side = 1;
    std::int64_t pass_allies_until = 0;  // [U-758] walking through allied bodies until then (two walking into each other in a narrow place)
    std::uint32_t last_hitter = 0;
    std::array<std::pair<std::uint32_t, std::int64_t>, 6> assist_by{};
    std::uint32_t aggro = 0;
    int camp_group = -1;  // shared focus, independent of Dota camp stacking
    bool returning_home = false;
    std::int64_t next_scan_ms = 0;
    std::int32_t lane_wp = 0;
    // Snapshot only on lane wave spawns. Zero keeps each existing default.
    std::uint16_t wave_rate_milli = 0, wave_contact_bp = 0, wave_acquire = 0;
    int player = -1;  // network player slot, −1 = none
    bool bot = false;
    BotMem botm;
    std::uint8_t collide = kCollDefault;  // [X-94]
    bool aggressive = false;              // [X-97] jungle monsters that attack on sight
    bool auto_attack = true;              // [X-99] idle champions hit enemies in range
    bool auto_acquired = false;
    std::int64_t heat_next_ms = 0, seismic_next_ms = 0;
    std::int64_t last_hurt_ms = -100'000;  // monsters leash [X-107]
    std::uint8_t shield_sub = std::uint8_t(SubElement::Physical);  // kind of my shield, shown on the HP bar [U-155]
    std::int64_t aggro_until = 0;          // minion "call for help" ends [X-108]
    std::int32_t fly_height = 120;         // [U-224] height while flying (Sky Ascension sets it)
    std::uint8_t lifted_by = 0;            // [U-249] kAirSelf / kAirAlly / kAirEnemy while in the air
    std::uint32_t last_victim = 0;         // who I hit last … [U-194] minion calls for help
    std::int64_t last_victim_ms = -100'000;
    std::int32_t redirect_x = 0, redirect_y = 0;  // [U-185] where redirected lightning goes (cursor at cast)
    // ---- loadout [U-177] and its keystone state
    Loadout loadout;
    classic510::State classic_state{};
    resolve_path::State resolve_state{};
    sorcery::State sorcery_state{};
    domination::State domination_state{};
    reforged::State rune_state{};
    inspiration::State inspiration_state{};
    std::uint32_t surge_target = 0;
    std::int8_t surge_count = 0;
    std::int64_t surge_ms = 0, stoneheart_ready_ms = 0, chirush_until = 0;
    // ---- statistics for the post-game screen [U-179]
    std::int32_t stat_high_hit = 0, stat_high_auto = 0;   // [U-371]
    std::int64_t stat_dmg_minions = 0, stat_dmg_monsters = 0;
    std::int64_t stat_dealt_pre = 0, stat_taken_pre = 0;  // [U-520] the same damage before any defence
    std::int64_t stat_dmg_champs = 0, stat_dmg_taken = 0, stat_healing = 0, stat_shielding = 0, stat_gold = 0;
    std::int64_t stat_keystone = 0;  // what the keystone did (see KeystoneDef::impact)
    // [U-587] the keystone's own effect for the post-game / match history: its best single value, how often it worked, the gold and
    // XP of kills it helped (the victim remembers whose keystone worked on it last, for 10 s)
    std::int64_t stat_ks_best = 0, stat_ks_gold = 0, stat_ks_xp = 0;
    std::int32_t stat_ks_uses = 0;
    std::uint32_t ks_hit_by = 0;
    std::int64_t ks_hit_ms = -1;
    std::array<std::int64_t, kItemSlots> item_impact{};  // [U-209] what each item's effect did this game
    std::array<std::int64_t, 4> stat_cut{}, cut_acc{};   // [U-612] HP my healing cut / regen cut / shield breaking (now / debuff) took away (+ hundredths not yet counted)
    std::vector<TakenHit> taken;   // [U-262] champions: hits taken in the last 30 s
    std::vector<TakenHit> dealt;   // [U-655] champions: my hits on enemies (not minions) in the last 30 s; src = the unit hit
    std::int64_t burn_acc = 0;     // [U-254] burn damage gathered since the last burn hit (hundredths)
    std::uint32_t burn_src = 0;
    std::int64_t burn_flush_ms = 0;
    std::int32_t spree = 0, multi = 0;  // [U-263] kills without dying / kills in a row (10 s each)
    std::int32_t death_streak = 0;      // [U-413] deaths without a kill (lowers the bounty)
    CompanionKind companion = CompanionKind::SkyBison;  // [U-407] chosen travel animal
    bool riding = false;                // [U-407] carried home by the companion: no moving, casting or attacking
    std::int64_t companion_ready_ms = 0; // [U-491] the companion can be called again (3 min from the call)
    std::int32_t practice_count = 0;
    std::vector<std::pair<std::uint32_t, std::int64_t>> proximity_cooldowns;
    int travel_charge = 100;
    std::int64_t travel_remainder = 0;
    std::int64_t passive_speed_until = 0;
    // Each tagged target retains its owner's speed reward through the mark.
    struct SpeedMark {
        std::uint32_t owner = 0;
        std::int64_t until = 0;
        std::int32_t amount = 0, duration = 0;
    };
    std::vector<SpeedMark> speed_marks;
    struct AllyStrike {
        std::uint32_t caster = 0;
        std::int64_t until = 0;
        std::int32_t damage = 0, slow = 0, slow_ms = 0;
        std::uint8_t remaining = 0;
        std::array<std::int64_t, 4> procced{-2, -2, -2, -2};
    } ally_strike;
    std::int32_t orb_defence100 = 0;
    std::int64_t proc_ready_ms = 0;     // [U-416] the passive's own cooldown (procs)
    std::uint32_t proc_last_target = 0;
    std::vector<std::pair<std::uint32_t, std::int64_t>> proc_target_cooldowns;
    // [U-828] Successful passive proc, followed by parts 1..4. Presentation only.
    std::array<std::int64_t,5> extra_cue_ms{-1, -1, -1, -1, -1};
    std::uint8_t audio_source = 0;  // [U-828] source before a form toggle, in NetFx vslot numbering
    std::int64_t audio_release_ms = -1;
    bool proc_reach = false;            // [U-763] the passive's proc is ready: its proc_ready_range is in attack_range (proc_reach_step)
    std::array<std::int64_t, kMaxTeams> sensed_until{};  // [U-431] sensed by team 0 / 1 (seismic, heat, sound) until then ([U-695] by team_slot)
    std::uint8_t steer_slot = 0;        // [U-402] steering this skill's projectiles …
    std::int32_t steer_x = 0, steer_y = 0;
    std::int64_t steer_until = 0;       // … while the key is held (refreshed by every Steer command)
    std::vector<std::pair<std::int32_t, std::int32_t>> draw_pts;  // [U-402] the drawn wall path (max 40 points)
    std::vector<std::pair<std::int32_t, std::int32_t>> steer_path;  // [U-686] the mouse's way while a drawn skill's key is held (oldest first, max 64)
    std::uint8_t draw_slot = 0;
    bool rage_boost = false;           // [U-268] the skill being cast was paid with rage
    std::int64_t avatar_until = 0;     // [U-279] Avatar State
    std::uint8_t cycle_mask = 0;       // [U-279] Elemental Cycle: elements used (bit per element)
    bool cycle_ready = false;          //         all four used → the next skill +40 %
    bool cycle_boost = false;          //         the skill being cast now gets it
    std::int32_t water = 0, water_max = 0;  // [U-339] carried water of champions whose resource is NOT water (the Avatar)
    std::int64_t magic_until = 0;      // [U-264] non-bender magic stance
    std::uint8_t awakened = 255;       // [U-296] a non-bender's awakened Element (255 = not awakened)
    std::uint8_t stance_el = 255;      // [U-448] the magic stance in use: an Element, or 4 = the own physical set
    std::array<const SkillDef*, 5> base_set{};  // [U-448] P Q W E R as before the awakening (the physical stance)
    std::uint8_t jbuff = 0;            // [U-366] JungleBuff the champion carries …
    std::int64_t jbuff_until = 0;      // … until then
    std::int8_t mob = -1;              // [U-308] index in kMonsters (game/mobs/monsters.hpp), −1 = not a monster
    std::uint32_t turret_last = 0;     // [U-309] turrets: the champion of the last shot …
    std::int32_t turret_streak = 0;    //         … and how many shots in a row
    std::int64_t turret_heat_ms = 0;   // [U-742] … the time of that shot (the heat ends turret.ramp_ms after it)
    std::uint8_t plates_lost = 0;      // [U-742] a turret: plates broken (each paid its gold: turret.plates)
    std::int64_t hg_left_ms = -1;      // [U-742] the homeguard part (homeguard.*): a champion last stood in its fountain with it then …
    std::int64_t hg_lock_until = 0;    // … none until (a hit dealt or taken) …
    std::int64_t deathguard_ms = -1;   // … its respawn with the Deathguard (−1: none)
    std::int64_t dried_ms = -1;        // [U-344] the moment a fire hit dried me (no burn from that hit)
    std::int64_t stat_dmg_from_champs = 0;  // [U-296] damage taken from champions (decides the random element)
    std::uint8_t magic_sub = 0;        //         its SubElement
    std::int64_t last_kill_ms = -100'000;
    std::uint8_t emote = 255;  // [U-246] EmoteId playing now (255 = none)
    std::int64_t emote_until = 0;
    std::array<std::pair<std::uint8_t, std::int64_t>, 2> presses{};  // [U-579] the last skill keys pressed before this one, and when
    const SkillDef* combo_cast = nullptr;  // [U-579] the last combination cast …
    std::uint8_t combo_slot = 0;           // … on this key (steering, the recap tag)
    Cmd queued{};              // [U-580] the skill pressed during a cast: cast right after it ([U-765] or a move during the windup: after the hit) …
    bool has_queued = false;   // … unless another action (a move, another skill) replaces it
    std::string fail;          // last refused order, shown to the player [X-103]
    std::int64_t fail_ms = -1;
    // [U-602][U-607] the last hits I took (skills and autoattacks) for the conditions HitBy / Hits and ScaleBy::Hits:
    // who, with which key (Slot number, 9 = autoattack), when. A ring: the oldest is replaced.
    struct RecentHit { std::uint32_t from = 0; std::uint8_t key = 0; std::int64_t ms = -100'000; };
    std::array<RecentHit, 8> recent_hits{};
    std::uint8_t recent_next = 0;
    // ---- [U-614] attacks / states / resources worker (coreB), see mechanics/kit.cpp
    Arsenal arsenal;
    DualPaths paths;
    TimeReserve bank;
    struct Spirit {
        ChampId champ = -1;
        PickId q = -1;
        int x = 0, y = 0, hp = 0;
        std::int64_t until = 0;
    };
    std::vector<Spirit> spirits;
    std::vector<std::pair<std::uint32_t, std::int64_t>> spirit_hits;
    Spirit taking;
    std::int64_t take_at = 0, possession_until = 0;
    std::array<AbilityRt, 4> saved_keys{};
    std::uint32_t rifle_owner = 0, gravity_owner = 0;
    std::int64_t rifle_until = 0, gravity_until = 0;
    std::uint8_t auto_mode = 0, auto_mode_back = 0;  // the autoattack mode now (0 = autos); a skill's mode goes back to auto_mode_back …
    std::int64_t auto_mode_until = 0;                // … then (0 = it stays)
    std::int16_t auto_ammo = -1;                     // shots left in this mode (−1 = full)
    std::uint8_t uphill_n = 0;                       // [U-696] Dota-like uphill misses (pseudo-random): attacks uphill since the last miss
    std::uint8_t hit_count = 0;                      // hits counted for a passive with proc_every …
    std::uint32_t hit_count_on = 0;                  // … on this unit (proc_same_target) …
    std::int64_t hit_count_ms = 0;                   // … the last one then
    std::uint8_t emp_hits = 0;                       // empowered autoattacks left (SkillDef empower_hits) …
    std::int64_t emp_until = 0;                      // … until then …
    const SkillDef* emp_def = nullptr;               // … from this skill
    std::int64_t charge_from_ms = 0;                 // a charge-up skill (SkillDef charge_up_ms) is held since then
    std::uint8_t esk_n = 0;                          // my next skills empowered (SkillDef empower_skills) …
    std::int64_t esk_until = 0;
    const SkillDef* esk_def = nullptr;               // … by this skill
    std::int16_t boost_pct = 0, boost_size = 0;      // the skill being cast now: + % damage, + % size (empowered, own bar)
    std::int64_t own_gain_ms = 0;                    // the own resource bar (ChampionDef own) last filled then
    Dir guard_dir{kOne, 0};                          // StatusKind::Guard: the side it blocks
    std::int64_t overheat_until = 0;                 // own bar at_full 2: overheated (silenced, stronger autoattacks) until then, then empty
    std::uint32_t frenzy_on = 0;                     // frenzied (StatusKind::Frenzy): the chosen target
    std::int32_t tsight = 0;                         // true sight from a skill (SkillDef true_sight) …
    std::int64_t tsight_until = 0;                   // … until then
    bool form_on = false;                            // in the second form (ChampionDef form): its skills are on Q W E R …
    std::int64_t form_until = 0;                     // … until then (0 = until a form skill switches back)
    std::array<const SkillDef*, 4> form_keep{};      // … the normal ones wait here …
    std::array<std::int64_t, 4> form_cd{};           // … and the other form's cooldowns
    std::int32_t coins = 0;                          // the champion's own currency (ChampionDef coin_…)
    std::array<std::uint8_t, std::size_t(Slot::Count)> upgrades{};  // skill upgrades bought with it
    // ---- [U-614] coreA: movement / terrain / objects
    struct PathPt { std::int32_t x, y; std::int64_t ms; };  // units
    std::vector<PathPt> walked;  // champions: where they were, every kPathStepMs for the last kPathKeepMs (SkillDef path_*)
    std::int64_t vanish_until = 0;   // gone (SkillDef vanish_ms) until then …
    std::uint32_t vanish_host = 0;   // … inside this unit (SkillDef enter) …
    std::int32_t vanish_x = 0, vanish_y = 0, vanish_dmg = 0;  // … where it vanished (units), the burst out of an enemy
    const SkillDef* vanish_def = nullptr;
    std::uint8_t taken_sub = 255;    // an element taken from the ground (SkillDef ground_elem; [avl-b3] or copied from a hit: copy_elem_ms; 255 none) …
    std::int64_t taken_until = 0;    // … kept until then
    std::uint8_t revive_mode = 0;    // coming back (SkillDef / ItemDef revive): 1 at the base, 2 where it died …
    std::int32_t revive_x = 0, revive_y = 0;
    std::int16_t revive_hp = 0;      // … with this % HP
    std::uint32_t master = 0;        // a summon or clone of this unit (SkillDef summon) …
    std::int64_t expire_ms = 0;      // … it vanishes then
    bool clone = false;              // … a copy of its master (enemies see a champion)
    std::int64_t controlled_until = 0; // temporarily suspend AI on an explicitly commanded unit
    [[nodiscard]] bool mobile_summon() const {
        return master && kind == UnitKind::Minion && summon_def && !ward && !still && !spirit_body &&
               !summon_def->trap_hits && summon_def->summon_ai <= 1;
    }
    std::int64_t phase_until = 0;    // walks through terrain until then (SkillDef phase_ms) …
    std::uint8_t phase_layers = 0;   // … these collision layers
    std::uint32_t carried_by = 0;    // carried along by this unit (SkillDef carry_ms) …
    std::int64_t carry_until = 0;    // … until then
    // ---- [U-614] Dota-like / Smite-like sections (worker dota): mechanics/dota.cpp, mechanics/smite.cpp
    bool broken = false;                  // Break was on at the last check (when it changes, the stats are counted again)
    const SkillDef* last_cast = nullptr;  // my last cast skill (skill stealing can take it; [U-614] a mimic, SkillDef borrow 3, casts it again)
    // A native copy ultimate remembers completed basic casts only. Summoners,
    // stolen spells and combo outcomes still keep their own last_cast history.
    std::uint8_t last_basic = 0;
    [[nodiscard]] bool copies_basic() const {
        const auto* r = skill[std::size_t(Slot::R)];
        if (!r || r->borrow != 3 || kind != UnitKind::Champion || champ < 0 ||
            std::size_t(champ) >= champions().size()) return false;
        const auto& kit = champions()[std::size_t(champ)];
        return kit.league_kit && r == &kit.r;
    }
    [[nodiscard]] const SkillDef* delivery(std::size_t slot) const {
        if (slot != std::size_t(Slot::R) || !copies_basic() ||
            last_basic < std::uint8_t(Slot::Q) || last_basic > std::uint8_t(Slot::E)) return skill[slot];
        const auto* d = skill[last_basic];
        return d && !d->ultimate && !d->borrow && !d->summoner && !d->part_key &&
               !lent[last_basic].on && steal_slot != last_basic &&
               d->kind != SkillKind::Passive && d->kind != SkillKind::None ? d : skill[slot];
    }
    std::uint8_t steal_slot = 0;          // a stolen skill sits on this key (0 = none) …
    std::int64_t steal_until = 0;         // … until then (0 = until the next steal) …
    bool steal_once = false;              // … or until it is cast once (SkillDef steal_once)
    const SkillDef* steal_keep = nullptr; // … the key's own skill waits here …
    std::uint8_t steal_keep_rank = 0;     // … with its rank and cooldown
    std::int64_t steal_keep_cd = 0;
    std::uint32_t steal_from = 0;         // picking a skill to steal: from this enemy …
    std::int64_t steal_pick_until = 0;    // … until then (the next skill key pressed picks it) …
    const SkillDef* steal_def = nullptr;  // … for this stealing skill
    std::uint8_t mc_left = 0, mc_slot = 0;  // multicast: casts still to come of this key …
    std::int64_t mc_next_ms = 0;          // … the next one then, at this point / unit
    std::int32_t mc_x = 0, mc_y = 0;
    std::uint32_t mc_target = 0;
    const SkillDef* mc_def = nullptr;
    std::int64_t immune_until = 0;        // spell immunity (magic damage, enemy debuffs and targeted skills) until then …
    std::uint8_t immune_uses = 0;         // … casts of it so far (each one is shorter)
    std::uint32_t attached_to = 0;        // attached to this ally (SkillDef attach) …
    const SkillDef* attach_def = nullptr; // … by this skill …
    std::int64_t attach_until = 0;        // … until then (0 = no end)
    std::int64_t aegis_until = 0;         // an extra life from a boss, kept until then
    std::int64_t cc_immune_until = 0;     // Smite: no new hard crowd control until then (during one and a short time after)
    std::uint8_t prog_step = 0;           // Smite: the autoattack progression step now …
    std::int64_t prog_ms = 0;             // … the last autoattack then
    bool ward = false;                    // a ward (SkillDef ward, ward items): stands still, never attacks
    // ---- [U-589 … U-614] League section worker (mechanics/lol.cpp)
    std::int64_t last_takedown_ms = -100'000;  // my last champion takedown (a kill or an assist) [U-594]
    std::uint32_t eaten_by = 0;                // devoured: inside this unit (the vanish fields carry it) [U-594]
    struct Lent {
        const SkillDef* keep = nullptr; std::int64_t until = 0, keep_cd = 0; std::uint8_t keep_rank = 0; bool once = false, on = false;
        const SkillDef* next = nullptr; std::int64_t next_until = 0; bool next_once = false;  // lent at the next tick (not inside the cast that lends it)
        std::int16_t item = -1;  // borrowed active only, never a bag slot
    };
    std::array<Lent, std::size_t(Slot::Count)> lent{};  // borrowed skills: what the key held before, until when (once: one cast)
    ChampId look_champ = -1;                   // seen as this champion (a form taken from the fallen: by all; a disguise: by enemies) …
    bool look_all = false;
    std::int64_t look_until = 0;               // … until then
    const SkillDef* cycle_def = nullptr;       // cards: this skill's cycle runs since cycle_from …
    std::int64_t cycle_from = 0;
    std::uint8_t card = 0;                     // … the card picked (1 … 3) waits for the next autoattack
    std::uint8_t style = 0, style_key = 255;   // style grades, the key of the last hit, when
    std::int64_t style_at = 0;
    std::int64_t bailout_until = 0;            // saved from death until then (then: draining from drain_from to drain_until)
    std::int64_t drain_from = 0, drain_until = 0;
    std::vector<std::pair<StatKey, std::int32_t>> stacks;  // permanent stacks (SkillDef stack_key)
    std::int32_t stack_size = 0;
    std::int32_t grit = 0;                     // stored grit (hundredths)
    std::uint32_t killed_by = 0;               // the champion that killed me last … (avenge)
    std::int64_t killed_ms = -100'000;
    std::uint8_t chain_n = 0, double_n = 0;    // autoattacks toward the next charged one / the next double hit
    std::uint8_t phantom_n = 0;                // [U-694] autoattacks at the most on-attack stacks toward the next phantom hit (ItemDef phantom_every)
    std::array<std::int64_t, kMaxTeams> shown_until{}; // seen by team 0 / 1 wherever it is until then (a map reveal) ([U-695] by team_slot)
    std::int64_t seek_next_ms = 0;
    // [U-656] item effects: the autoattack armed by a skill until then (lol.cpp); a potion's heal still to come (economy.cpp);
    // the next income tick and aura burn (lol.cpp)
    std::int64_t blade_until = 0, pot_until = 0, income_next_ms = 0, aura_next_ms = 0;
    std::int32_t pot_left = 0;
    std::int64_t pot_res_until = 0;  // [U-657] a drink's resource (ItemDef use_mana) still to come, until then
    std::int32_t pot_res_left = 0;
    // ---- [U-656][U-657] worker items-dota: the Dota-like items and section (dota.cpp)
    std::array<std::uint8_t, kItemSlots> item_charges{};  // uses left of a charged item (ItemDef charges) per bag slot
    std::array<std::uint8_t, kItemSlots> item_state{};    // per bag slot: a switched item is on (1); a bottle keeps a rune (1 + RuneKind)
    std::array<std::int16_t, kStashSlots> stash = [] {   // Courier: bought away from the shop, waiting at the fountain
        std::array<std::int16_t, kStashSlots> a{};
        a.fill(-1);
        return a;
    }();
    std::array<std::uint8_t, kStashSlots> stash_charges{};
    std::vector<std::int16_t> used_up;      // items used up for good (ItemActive::Consume): their stats stay (pv %, 0 = all)
    std::int64_t hit_by_champ_ms = -100'000;  // the last damage from an enemy champion (blinks wait, regeneration stops)
    std::int64_t regen_until = 0;           // a regeneration item / rune heals until then (damage from a champion ends it) …
    std::int32_t regen_hp = 0, regen_res = 0;  // … this much a second (hundredths)
    std::int64_t smoke_until = 0;           // hidden in smoke: seen by no enemy until it attacks or an enemy champion comes near
    std::int64_t return_until = 0;          // a returning item's active: damage from champions goes back until then
    std::int32_t tp_x = -1, tp_y = -1;      // a teleport item's channel (OrderKind::Recall) ends here (units; −1 = the fountain)
    std::uint32_t pick_id = 0;              // walking to this thing on the ground to take it (Pickup::id)
    bool respawn_guard = false;             // [U-695] Dota-like: born with an enemy champion in its base: invulnerable until it acts
    std::uint8_t death_seen = 0;            // [U-695] a monster's last death was seen by team 0 … 7 (bit = team_slot): Smite-like camp timers ([U-738] a minion's too: its killing hit)
    // ---- [fin-sections] sections worker
    std::uint8_t scepter_slot = 255;          // [U-657] the key a scepter changed (255: none) …
    const SkillDef* scepter_keep = nullptr;   // … and what it held before (nullptr: the key was free, the skill was added)
    // a still object of the map (a minion-kind unit that never walks; its model by its name, net::kMobNames): 1 a Dota-like shrine,
    // 2 a courier's body (Courier moves it; courier_of = its owner), 3 a Smite-like deployable, [sec-dota] 4 an Eye of Wan Shi Tong,
    // 5 a Watchtower Camp, 6 a Spirit Lotus Pond, 7 a Nation Banner (dota_world.cpp), [sec-roles] 8 a jungle hatchling's body (courier_of
    // = its owner; lol_jungle.cpp), [sec-modes] 10 a mode object (kStillMode, lol_modes.hpp), [U-710] 11 a fountain spirit's body (kStillSpirit:
    // its FountainSpirit moves it)
    std::uint8_t still = 0;
    std::uint32_t courier_of = 0;
    std::int64_t still_until = 0, still_ready = 0;  // shrine: heals until / ready again then; deployable: gone then
    std::uint8_t still_kind = 0;                    // deployable: 1 heals allies, 2 slows enemies, 3 sees invisible enemies
    std::int32_t still_value = 0, still_radius = 0;
    // ---- [fin-kits] [U-614] kit mechanics (kit.cpp, companions.cpp, lol.cpp)
    const SkillDef* summon_def = nullptr;   // a summon: the skill that made it (its summon_ai, damage, crowd control) …
    std::int32_t summon_hit = 0;            // … that skill's damage at the cast (points)
    std::int64_t summon_next_ms = 0;        // … a striker's next slam
    std::uint32_t summon_on = 0;            // … a trap rushing at this unit
    std::uint8_t evolved = 0;               // bit per key (Slot) that evolved (ChampionDef evolved)
    std::uint8_t evolved2 = 0, evolved3 = 0;  // [U-734] … and evolved again (ChampionDef evolved_more)
    std::int16_t pickups = 0;               // my map pickups taken (SkillDef pickup_ms, ScaleBy::Pickups)
    std::int64_t pickup_next_ms = 0;        // the next one appears then
    // ---- [fin-bending] [U-59] frostbite and [U-614] bleeding gathered since their last hit (like burn_acc) and their source
    std::int64_t bleed_acc = 0, frost_acc = 0, dot_flush_ms = 0;
    std::uint32_t bleed_src = 0, frost_src = 0;
    // ---- [sec-vision] [U-688][U-693] vision and stealth (mechanics/stealth.cpp: core; mechanics/lol_vision.cpp: League section)
    std::int64_t camo_until = 0;           // camouflaged until then: enemies see it only with an enemy champion within camo_r (or true sight)
    std::int32_t camo_r = 0;               // … its detection radius (several sources: the smallest)
    std::uint32_t camo_field = 0;          // … given by this ally camouflage field (Cloak of Mist): outside it enemies see a silhouette
    std::int64_t shimmer_until = 0;        // hit while hidden: enemies see where it is (only that) until then
    std::array<std::int64_t, kMaxTeams> bared_until{};  // attacked a champion from fog / a bush: team 0 / 1 sees 300 around it until then ([U-695] by team_slot)
    std::array<std::int16_t, kMaxTeams> bared_r{};      // … [U-695] or this radius (the Dota-like caster vision; 0 = the League 300)
    const SkillDef* stealth_def = nullptr; // a skill's own stealth (SkillDef stealth): it hides again after stealth_wait …
    std::int64_t stealth_ready_ms = 0;     // … when it may hide again (an attack, a cast or a hit put it off)
    std::uint8_t tsight_sees = 0;          // what the skill's / item's true sight (tsight) shows (kSee…, 0 = all) …
    bool tsight_disables = false;          // … and it disables the hidden wards it shows (a sweeper)
    std::int64_t sweep_until = 0;          // a sweeper drone follows me until then (the client draws it; tsight is its eye)
    std::uint8_t ward_id = 0;              // a ward: 1 + its WardId (core/ward_rules.hpp)
    std::int64_t ward_born = 0;            // … placed then (the oldest is replaced; early gold)
    std::int64_t arm_until = 0;            // a ward / trap: seen by everybody until then, then hidden
    std::int64_t disabled_until = 0;       // a ward: disabled (no sight, shown) until then
    std::uint32_t revealed_by = 0;         // … the champion whose true sight showed it last (it gets the bounty too)
    std::int64_t ward_seen_ms = 0;         // … the last time it saw an enemy champion (vision score; Farsight's end)
    std::int64_t vision_ms = 0;            // a champion: its vision score in ms of ward life (provided + denied); 60 000 = 1 point
    std::int64_t ward_credit_ms = 0;       // a ward: the score it gave its owner so far
    std::array<std::int64_t, kItemSlots> item_recharge{};  // a trinket's next charge then (ItemDef recharge_ms), per bag slot
    std::int64_t stealth_end = 0;          // a cast skill's stealth window ends then (0: a passive's, no end)
    // ---- [sec-dota] [U-692][U-693] Dota-like section (dota_world.cpp, dota_economy.cpp)
    std::int32_t leash_x = 0, leash_y = 0;  // Leash: where it began (units)
    bool shard = false;                     // the Avatar Shard's upgrade (a shard used up, a Spirit Idol's gift)
    std::uint8_t attr_bonus = 0;            // the old Attribute Bonus: points put in (+2 to each attribute each)
    std::int16_t camp = -1;                 // a monster of this camp (World::camps)
    std::uint32_t stacker = 0;              // its camp was stacked by this champion (a share of its gold)
    std::array<std::int64_t, kItemSlots> bag_ready{};  // an item taken out of the backpack works again then
    std::uint32_t interact_on = 0;          // channelling at this map object (OrderKind::Interact)
    std::int64_t gate_ready_ms = 0;         // Spirit Gates: usable again then
    std::int64_t roar_until = 0;            // Roar of Retribution: takes more damage until then
    std::int64_t rune_dr_until = 0;         // the invisibility rune: less damage taken until then …
    std::int16_t rune_dr = 0;               // … this %
    bool regen_keep = false;                // the regeneration rune: damage does not end it
    std::int16_t stones = 0;                // Spirit Stones (the neutral items of rule dota.neutral_era 3)
    std::array<std::int16_t, 4> offer{-1, -1, -1, -1};  // neutral items to pick one from (index in neutral_items(); a token / stones)
    std::int32_t backdoor_lost = 0;         // a structure: HP lost under the Nation Shield (it comes back)
    std::uint8_t courier_level = 0;         // a courier's body: its owner's level then (its bounty)
    // ---- [U-690][U-693] (sec-smite) Smite section (mechanics/smite*.cpp)
    std::uint16_t smite_camp = 0;             // a Smite monster: 1 + its spot (World::smite_spots_); a camp comes back when all of it died
    std::uint8_t burden = 0, burden_kind = 0; // the gold boss's curse on me: stacks, smite::Burden …
    std::int64_t burden_until = 0;            // … until then
    std::int64_t smite_next_ms = 0;           // a boss: its next curse stack / charge; a champion: its next aimed free shot
    bool effigy_up = false;                   // the fire giant raised its effigy in this life
    std::int64_t vuln_until = 0;              // its effigy fell: 15 % more damage taken until then
    std::array<std::int32_t, 2> meter{};      // the totem: damage of each team (hundredths) toward taking it
    std::vector<std::pair<std::uint8_t, std::int64_t>> sbuffs;  // my Smite buffs: smite::BuffId, until
    std::uint8_t speed_stacks = 0;            // the speed buff's jungle-kill stacks
    std::int64_t tele_ready_ms = 0;           // a base teleporter again then
    bool shop_open = true;                    // rule fountain_shop: may shop (the start, after a death) until it leaves the base
    std::int64_t aim_until = 0;               // [U-690] an aimed autoattack (Mech::MouseAttack): its shot flies straight at aim_x / aim_y …
    std::int32_t aim_x = 0, aim_y = 0;        // … (units) and can miss
    bool phoenix_back = false;                // a phoenix that came back: it regenerates up to 70 %
    std::uint8_t imp_stacks = 0;              // fire imps taken: + the higher of attack / elemental power (for good)
    // ---- [final-sim] World::size_pct and the body's reach, kept for one tick (the collision loops asked ~18 000 times a tick);
    // valid while the tick, the model size, the practice hitbox and the body are the ones it was made with
    mutable std::uint64_t size_tick = ~0ull;
    mutable std::int32_t size_model = 0, size_practice = 0, size_value = 0, size_reach = 0;
    mutable std::int32_t size_move = 0, size_move_reach = 0;  // [U-761] World::move_pct and the walking body's reach
    mutable const BodyDef* size_body = nullptr;
    // ---- [U-689][U-693] [sec-epic] League-like objectives (mechanics/lol_objectives.cpp)
    std::uint8_t obj = 0;             // 1 + ObjKind: an objective's monster (its scheduler spawns, levels and rewards it; 0 = none) …
    std::uint8_t obj_form = 0;        // … its kind / form (a drake: DrakeKind; the Great Gloom, the Hungering Spirit: 1 + the form)
    std::uint8_t obj_index = 0;       // … which one of its kind (grubs, crabs)
    std::uint16_t obj_count = 0;      // … its autoattacks (an ability every n-th); a Spirit Charger's charges so far
    std::int64_t obj_next_ms = 0;     // … its next own thing (a grub's mites, the eye opens again, the next charge)
    std::int64_t obj_fight_ms = -1;   // … in a fight since then (−1: not)
    std::array<std::int64_t, 2> obj_dmg{};  // … the damage each team's champions dealt it in this fight (a steal: the team with less took it)
    std::uint32_t obj_owner = 0;      // a summoned Shade Mite / Spirit Charger: its champion …
    std::uint32_t obj_target = 0;     // … the turret it goes for (a charge on its way) …
    std::int32_t obj_gx = -1, obj_gy = -1;  // … where its rider steers it (units; −1: nobody steers)
    // champions: the timed objective buffs (lost on death), the Spirit Eye, the soul's timers, rift pickups, Atakhan's buffs
    std::int64_t baron_until = 0, elder_until = 0;
    std::int32_t baron_ad = 0, baron_ap = 0;  // the Great Gloom's buff: fixed when it was taken
    std::int64_t eye_until = 0;       // holding the Spirit Eye until then (then it calls the Charger by itself) …
    std::int16_t eye_keep = -1;       // … what the special slot held before …
    std::int64_t eye_call_ms = 0;     // … calling the Charger: the channel ends then
    std::uint8_t recalls = 0;         // empowered recalls left (the Spirit Eye's)
    std::int64_t soul_ready_ms = 0, soul_calm_ms = 0, soul_haste_until = 0;  // the soul: its cooldown, the stone shield's calm, the gale's burst
    std::int64_t hunger_next_ms = 0;  // Hunger of the Gloom: the next allied mite then
    std::int16_t cinders = 0;         // Ember rift: cinders taken (+1 haste each)
    std::int64_t gate_ms = 0;         // standing in a Spirit Gate since then (0: not)
    std::int64_t life_until = 0;      // Borrowed Life (Atakhan, Voracious): back once while it lasts
    std::int64_t doom_until = 0;      // the old Herald buffs (2015 Doom's Eve / 2016 corruption): until then, kept through death …
    std::int32_t doom_stacks = 0;     // … the corruption stacks (100: the next autoattack spends them)
    // ---- [sec-roles] [U-687][U-693] League section: positions, path trials, the jungle (mechanics/lol_roles.cpp, lol_jungle.cpp)
    std::uint8_t position = 255;          // lol::Position (255 = none: positions are off)
    std::int32_t trial = 0;               // path trial points ×100 …
    bool trial_done = false;              // … finished (its rewards are on)
    std::int64_t trial_next_ms = 0, trial_lane_next_ms = 0;  // the next passive points
    std::int32_t cap_add = 0, xp_more = 0;          // Ridge Guard: + level cap, + % XP (100 = 1 %)
    std::uint8_t gate_slot = 255;         // Ridge Guard: the key of the given Unbound Spirit Gate (255 none; [cmp-lol] kGateInSlot: an item in the role quest slot)
    std::int64_t recall_ready_ms = 0;     // Heart Bender: the empowered recall is ready then
    std::int32_t trials_gold = 0;         // what Shared Bounty and the quest item's gold earned (the support quest) …
    std::uint8_t riches = 0;              // … Shared Bounty charges …
    std::int64_t riches_next_ms = 0;      // … the next one comes then
    std::int32_t minion_gold = 0, monster_gold = 0;  // gold from minions / monsters (Beast Hunter's Toll)
    std::int32_t early_kills = 0;         // minion kills before 5:00 (the support's minion gold cut) …
    std::int64_t kill_min_ms = 0;         // … and in the minute since then
    std::int32_t min_kills = 0;
    std::int32_t gleaned = 0;             // minions killed with a Gleaning item
    std::uint8_t treats = 0, stored = 0;  // offerings eaten / stored bonus offerings …
    std::int64_t treat_next_ms = 0;       // … the next stored one comes then
    std::uint8_t pet = 0;                 // lol::Pet of my hatchling (it stays after the item is used up) …
    std::uint8_t smite_stage = 0;         // … Spirit Strike's stage (0, 1 roused, 2 ancestral: the hatchling's buff is mine for good)
    std::uint32_t pet_unit = 0;           // … its body (a still unit that follows me)
    std::int64_t pet_next_ms = 0;         // … its next bite
    std::uint8_t pet_tail = 0;            // … bites left after I stop fighting
    bool great_first = false;             // my first great monster was killed (its bonus XP)
    std::int16_t embers = 0;              // Cinder Rake (0 … 100)
    std::int64_t gale_until = 0, moss_calm_ms = 0, ember_next_ms = 0;
    std::uint8_t smites = 0;              // Spirit Strikes used (the old jungle items upgrade after 5)
    std::uint8_t smite_keep = 0;          // the variant of the tier 2 jungle item an enchantment was put on
    std::int64_t crack_ready_ms = 0;      // Citadel Cracker's own cooldown
    std::uint32_t challenged = 0;         // Challenging Spirit Strike: this champion is marked …
    std::int64_t challenged_until = 0;    // … until then
    std::int64_t challenge_next_ms = 0;   // … my next burn on the champion I marked
    std::int16_t gale_pct = 0;            // Gale Stride: the speed now (it fades until gale_until)
    std::uint32_t riches_fx = 0;          // Shared Bounty: the skill (effect id) that spent a charge last
    std::int64_t crack_armed_until = 0;   // Citadel Cracker: a takedown armed my next hit on a turret / epic monster
    // ---- [sec-roles] [U-614] Zaahen-like kit (kit.cpp): champion stacks (SkillDef champ_stacks) and the alive revive (revive 3)
    std::uint8_t cstacks = 0;             // champion stacks now …
    std::int64_t cstack_until = 0, cstack_fall_ms = 0;  // … full time until then, then falling (the next step then)
    std::uint8_t cstack_step = 0;         // … the step it falls next
    std::int64_t rise_until = 0;          // rising (invulnerable, cannot act) until then …
    std::int32_t rise_heal = 0;           // … healing this much a second (hundredths)
    // ---- [U-691][U-693] [sec-modes] League mode blocks (mechanics/lol_modes.cpp, lol_arena.cpp)
    std::uint32_t cap_point = 0;           // capturing this point (its unit; capture.style 1: a channel) …
    std::int64_t cap_block_until = 0;      // … a broken channel: not again until then
    std::int64_t mark_until = 0;           // Mark of Resolve (+ damage) until then (−1 until death)
    std::int64_t core_until = 0, core_next_ms = 0;  // the Great Spirit Core's strike until then / the next one possible
    std::int64_t crest_ghost_until = 0;    // boss reward independent of shorter dash and stance timers
    std::int64_t crest_until = 0;          // Crest of Wrath recipient or minion empowered by one
    bool crest_feared = false;             // [tune-3v3] … its first contact feared the enemy minions (boss.fear_ms)
    std::uint8_t pup_treats = 0;           // Pup Treats held ([merge] not treats: the roles' hatchling offerings)
    std::int16_t shells = 0;               // Tide Shells
    bool ablaze = false;                   // Ablaze now (kills in a row: Unit::spree)
    bool mantle = false;                   // the Mantle of the Avatar (Ascension)
    std::int64_t claim_since = 0;          // standing in the claim circle since (0: not)
    bool ready = false;                    // the shop phase: ready
    std::vector<std::uint8_t> charms;      // charms held (index in augments())
    std::int32_t charm_power = 0;          // takedown stacks (hundredths of attack and ability power)
    std::int64_t charm_heal_ready = 0, charm_ult_ready = 0, charm_crit_until = 0, charm_armor_until = 0;
    std::uint8_t charm_crit_n = 0, charm_armor_n = 0;
    std::uint8_t offer_kind = 0;           // what is offered now: 0 nothing, 1 charms, 2 forge stats, 3 forge items, 4 ultimates
    std::array<std::int16_t, 6> mode_offer{};  // … the offers ([merge] not offer: sec-dota's neutral items) (augment / forge stat / item / champion index) …
    std::uint8_t offer_n = 0;              // … how many
    std::int64_t offer_until = 0;          // … picked at random then
    std::uint8_t rerolls = 0;              // redraws left
    std::int16_t book_champ = -1;          // the Avatar Scroll: whose ultimate is on H …
    std::uint8_t book_swaps = 0;           // … swaps so far
    std::uint32_t snow_target = 0;         // the Ice Seeker hit this enemy: Ice Dash open until snow_until
    std::int64_t snow_until = 0;
    std::int8_t round_team = -1;           // rounds: the fight (pair index) I am in (−1: none)
    std::int64_t use_ready = 0;            // a Surge Cannon / Wind Gate usable again then
    std::vector<std::uint8_t> forged;      // Elemental Forge stats taken (index in forge_stats())
    bool ooc = false;                      // out of combat (aura.ooc_move_speed): counted with it
    std::uint8_t scorch = 0, char_n = 0;   // seconds outside the Circle of Flame now; Scorch Circle stacks for good
    // ---- [avl-b2] [U-719] Avatar Legends engine work (kit.cpp)
    std::int64_t project_until = 0;        // E1 my spirit is out of my body until then (SkillDef project_ms) …
    const SkillDef* project_def = nullptr; // … by this skill (its recast wakes me) …
    std::int32_t project_sight = 0;        // … and sees this far
    bool spirit_body = false;              // E1 the body a projected spirit left (a still clone of its master)
    bool bending_lost = false;             // E2 the key in stolen_slot lost its bending (an ally Avatar gives it back)
    std::int32_t pup_x = -1, pup_y = -1;   // E3 a puppet: where its bloodbender walks it (−1: it stands) …
    std::uint32_t pup_on = 0;              // … the unit it strikes for its bloodbender
    bool giant = false;                    // E7 in a giant form (SkillDef giant) while tmp_size lasts
    // ---- [avl-b3] [U-719] Avatar Legends batch 3 (SkillDef elem_all, copy_elem_ms, a passive's summons)
    std::int64_t elem_all_until = 0;           // E10 my casts fire one version per element until then …
    const SkillDef* elem_all_def = nullptr;    // … the skill that started it (how many, how strong)
    bool taken_next = false;                   // E10 taken_sub was copied from a hit: only my next damaging cast takes it
    std::int64_t pet_back_ms = 0;              // E6 my passive's summons (a companion) come (back) then (0 = at once)
    // ---- [avl-b4] [U-719] Avatar Legends batch 4 (legends.cpp)
    std::int64_t own_comet_until = 0;  // E9 under my own comet until then (SkillDef comet) …
    std::uint8_t own_comet_pct = 0;    // … at this % of its strength
    std::int64_t absorb_until = 0;     // the damage I take is stored until then (SkillDef absorb_pct) …
    std::int64_t absorbed = 0;         // … this much of it so far (hundredths); the skill's hits add a part of it
    // ---- [avl-b6] [U-719] Avatar Legends batch 6 (legends.cpp)
    std::uint32_t ride_on = 0;         // E5 a passenger: I ride on this unit (SkillDef passengers) …
    std::int64_t ride_until = 0;       // … until then …
    std::uint8_t ride_cast = 0;        // … and may: 0 only ride, 1 cast, 2 cast and autoattack
    std::int64_t run_from = 0;         // momentum (SkillDef momentum_ms): I run on in one direction since then (0: I stand) …
    std::int32_t run_x = 0, run_y = 0, run_dx = 0, run_dy = 0;  // … where I was last tick and the way I went (sub-units)
    bool run_full = false;             // … at full speed (its proc came)
    // ---- [U-740] the last time of events "not been … for a time" asks for (the others: last_hurt_ms, last_victim_ms, last_move_ms,
    // the skills' last_cast_ms; last_event_ms below)
    std::int64_t last_cc_ms = -100'000;    // I carried crowd control from another unit (each tick it is on)
    std::int64_t last_auto_ms = -100'000;  // I made an autoattack
    std::int64_t last_item_ms = -100'000;  // I used an item's active
    std::int64_t last_heal_ms = -100'000;  // my health went up by a heal
    std::array<std::int64_t, 4> elem_hit_ms{-100'000, -100'000, -100'000, -100'000};  // damage of each element hit me (Element order)
    std::uint16_t quiet_items = 0;         // the item slots whose quiet (ItemDef quiet_ms) holds now: a change recomputes my stats

    [[nodiscard]] constexpr std::int32_t ux() const { return x / kSub; }
    [[nodiscard]] constexpr std::int32_t uy() const { return y / kSub; }
    [[nodiscard]] constexpr bool can_attach_to(const Unit& ally, std::int32_t range) const {
        const auto reach = std::int64_t(range) + 100;
        return ally.alive && ally.id != id && ally.team == team && ally.kind == UnitKind::Champion &&
               !ally.attached_to && dist2(ally.ux(), ally.uy(), ux(), uy()) <= reach * reach;
    }
    [[nodiscard]] UnitCategory category() const;  // [U-311]
    [[nodiscard]] bool is_structure() const {
        return kind == UnitKind::Turret || kind == UnitKind::Inhibitor || kind == UnitKind::Nexus;
    }
    [[nodiscard]] bool flying() const { return st.has(StatusKind::Flying); }
};
// [U-740] the last time this event happened to / by this unit (conditions.cpp) …
[[nodiscard]] std::int64_t last_event_ms(const Unit& u, Quiet e);
// … and: it has not happened for more than ms (or never)
[[nodiscard]] bool quiet_for(const Unit& u, Quiet e, std::int64_t ms, std::int64_t now_ms);

// ([U-726] FxKind, the shape helpers fx_shape … hit_pose: game/fx_script.hpp, the shape script shared by the sim and the client)

// Snapshot the bonus on release. A later cast or stance swap cannot alter a flying attack.
struct AttackBonus {
    std::int32_t damage = 0;
    std::uint8_t slot = 0, type = 0;
    bool magic = false;
    int weapon = -1;
};

struct Effect {
    std::uint32_t id = 0;
    FxKind kind = FxKind::Bolt;
    Team team = Team::Neutral;
    std::uint32_t owner = 0;
    std::uint32_t target = 0;  // homing (autos, tower shots); [U-614] Orb: the unit it is attached to
    const SkillDef* def = nullptr;
    bool crit = false;        // [U-463] a critical autoattack on its way
    bool missed = false;      // [U-696] an autoattack shot that misses (an uphill miss rolled when it left: World::uphill_miss)
    std::uint32_t impact_target = 0;
    bool contact_area = false, delayed_control = false, accelerated = false;
    bool copied = false;  // alternate appearance when repeating a basic spell
    std::int32_t follow_damage = 0;  // snapshot for a delayed mark or chain
    bool volley_shot = false;
    std::uint8_t rank_steps = 0;  // learned ranks above one at launch
    // Health lost after mitigation during this instance, in hundredths.
    std::int32_t recoverable = 0;
    bool discharge = false;
    struct DustField {
        Slot slot = Slot::Count;
        int stacks = 0;  // snapshot at cast, so the center and rim always agree
        std::uint32_t focus = 0;
        int contact_ms = 0, pulse = 0;
    } dust;
    std::uint8_t heat = 0, sweet_heat = 0;  // [U-523]
    std::uint8_t geo = 0, sweet_zone = 0, sweet_size = 0;  // [U-461][U-462] Geo / SweetZone of this cast (0 = Auto)
    std::int32_t inner = 0;   // [U-462] Ring / Arc hole
    std::int16_t sweet = -1;  // [U-456] this cast stage's own sweet spot (-1 = the skill's)
    std::uint8_t stage = 0;   // [U-763] the cast of a multicast it came from, 1 … 3 (0 = a skill without casts, a 4th cast and later): its look
    SubElement sub = SubElement::Physical;
    Flow flow = Flow::Plain;
    std::int32_t x = 0, y = 0;    // sub
    std::int32_t vx = 0, vy = 0;  // sub per tick
    std::int32_t travel_left = 0; // sub
    std::int32_t travel_total = 0; // sub, at launch (sweet spots [U-222])
    Dir dir;
    std::int32_t radius = 0, width = 0, length = 0;  // units
    std::int32_t damage = 0;      // points
    bool physical = false;
    StatusKind cc = StatusKind::Count;
    std::int32_t cc_ms = 0, cc_val = 0, knock = 0;
    std::int64_t born_ms = 0, arm_ms = 0, end_ms = 0, next_tick_ms = 0;
    std::int32_t tick_ms = 500;
    bool pierce = false, group = false, ally = false;
    std::int8_t feeds = 0;          // [U-135] a zone that can be fed: how many times group bending made it grow
    // [U-640] its combination (core/combos.hpp): id (0 = none; every joined skill shares it), abilities in it, its level, the
    // generic effect of the meeting this skill took part in (its hits put that effect's crowd control) and the rule that made it
    std::uint32_t mix = 0;
    std::uint8_t mix_n = 0;
    MixLevel mix_lv = MixLevel::Minimal;
    MixFx mix_fx = MixFx::None;
    const MixRule* mix_rule = nullptr;
    bool mix_out = false;           // [U-640] a combined ability's unique outcome (its hits are tagged DmgFrom::Combo)
    std::uint32_t seed = 0;
    std::array<std::uint32_t, 24> hit{};
    std::uint8_t nhit = 0;
    std::uint32_t last_wall_cell = ~0u;  // [U-288] one hit per wall cell per effect
    std::int32_t light = 0;
    std::int64_t light_until = 0;
    bool dead = false;
    bool picked = false;            // [U-599] a dropped thing taken (it leaves nothing behind)
    bool trap = false;              // [U-614] a trap still waiting for an enemy
    std::uint32_t guard_target = 0;
    std::int32_t guard_defence100 = 0;
    std::int32_t gx = 0, gy = 0, gspeed = 0;  // [U-614] Orb: where it flies to (sub) and how fast (sub per tick)
    std::int32_t draw_step = 0;     // [U-686] a drawn or pursuing skill's own speed (sub per tick; its velocity is turned every tick, never re-measured)
    bool dash = false;              // [U-622] it drags its owner (a Dash skill, or a multicast's Dash cast: def->kind is the skill's first kind)
    std::uint8_t cond_on = 0;       // [U-602] bit per SkillDef::conds row: its OverGround passed for this effect (at the cast or in flight)
    std::int32_t landing_x = 0, landing_y = 0, landing_radius = 0;
    bool kill_mana_paid = false;
    bool auto_shot = false;         // [U-614] an autoattack shot (a pellet, a landing shot): it hits as an autoattack
    std::uint8_t armed = 0;         // [U-694] the on-attack marks its autoattack got when it left (kArm… bits: what its hit sets off)
    bool cast_stack_credited = false;  // A burst awards at most one stack.
    bool only_damage = false;       // [U-694] a homing shot that only deals its damage (no autoattack hit, no on-hit): on-attack companion bolts
    const SkillDef::Cond* roll_pick = nullptr;  // [U-614] the "random" condition row this cast rolled (dota.cpp)
    Stats src;                      // caster stats (pen, CC amplify)
    std::int32_t power_pct = 100;
    std::int32_t base_height = 0;   // [U-216] ground height where it was cast
    // [U-510] the hitbox keys work from these
    std::int32_t base_radius = 0, base_width = 0, base_length = 0, key_fwd = 0;
    Dir base_dir;
    // ---- [fin-kits] [U-614]
    std::int64_t wait_from_ms = 0;  // ScaleBy::Waited counts from then (0 = born_ms)
    bool piece = false;             // a piece of a split projectile (it does not split again)
    std::uint8_t jumps = 0;         // the bounces it already made (SkillDef bounce)
    std::uint8_t hits_before_jump = 0;
    bool lost_bounce_target = false;
    [[nodiscard]] constexpr bool can_bounce() const {
        return def && travel_left > 0 && (lost_bounce_target ||
               (jumps < def->bounce && nhit > hits_before_jump));
    }
    constexpr void begin_bounce(std::uint32_t next, std::int32_t distance, std::int64_t now) {
        dead = false;
        hits_before_jump = nhit;
        if (!lost_bounce_target) {
            ++jumps;
            end_ms = now + 5'000;
        }
        lost_bounce_target = false;
        // A locked shot follows the next unit until impact or expiry, as on first launch.
        if (target && def && def->targeted && !back) {
            target = next;
            travel_left = 2 * kMapUnits * kSub;
        } else travel_left = (distance + 120) * kSub;
    }
    bool visual_only = false;  // timing and shape only, no second collision pass
    bool back = false;              // a returning projectile on its way back (SkillDef returns)

    [[nodiscard]] std::int32_t ux() const { return x / kSub; }
    [[nodiscard]] std::int32_t uy() const { return y / kSub; }
    AttackBonus attack_bonus{};
};

struct LightOut {
    std::int32_t x = 0, y = 0, radius = 0;
    std::uint8_t strength = 100;
};
struct TimedLight {  // [U-256] afterglow of fire skills, burning trees; [U-514] fades out slowly like embers
    LightOut l;
    std::int64_t until = 0, born = 0;
};
struct WaveOut {
    SenseWave w;
    std::int64_t ms = 0;
    Team team = Team::Neutral;
    std::uint32_t only_for = 0;  // 0 = whole team
};
struct CellChange {
    std::int16_t x = 0, y = 0;
    std::uint32_t raw = 0;
    std::uint8_t pub = 0, more = 0, pad[2]{};  // [U-288] pub bit 1 = a change by time: every map shows it at once; [U-436] bit 2 / 4 = only
                                               // the Fire / Earth team's map (its own bending: the creator's team sees it without vision);
                                               // `more` (was a pad byte, same size): bit i = the team with index i + 2 (teams 3 … 8)
};
static_assert(sizeof(CellChange) == 12, "CellChange goes over the wire as it is: `more` took a pad byte");
struct Tether {  // [U-456] a chain from a skill hit: still in the area at `until` → pulled to the anchor
    std::uint32_t src = 0, dst = 0;
    std::int32_t ax = 0, ay = 0, radius = 0, pull = 0;
    std::int64_t until_ms = 0;
    const SkillDef* def = nullptr;
    std::int32_t dmg = 0;  // the second hit when it pulls (= the first hit)
    SubElement sub = SubElement::Physical;
    bool physical = true;
    bool to_anchor = false;  // [U-524] only a line (a grapple): from the caster to the anchor
    std::uint8_t rank_steps = 0, pulses_done = 0;
    std::int32_t sight_link = 0;
    bool copied = false;
};
struct ReturnPad {
    std::uint32_t owner, id, dash;
    Slot key;
    const SkillDef* def;
    std::int32_t x, y;  // subunits
    std::int64_t until_ms, ready_ms = 0;
    bool copied = false, queued = false;
};
struct GroundMark {  // [U-603] marked ground a skill left (SkillDef ground_mark): faint, seen by every team that saw it
    std::int32_t x = 0, y = 0, radius = 0;  // units
    std::int64_t until_ms = 0;
    std::uint32_t owner = 0;
    Team team = Team::Neutral;
    std::uint8_t id = 0;                     // SkillDef::ground_mark
    SubElement sub = SubElement::Physical;   // its look (the element's colour)
    std::uint8_t seen = 0;                   // bit per team that has seen it (they keep seeing it until it ends)
    // [fin-kits] [U-614] a side mark (vital, SkillDef mark_sides): it follows the unit `on`, beside it on `side` (0 north, 1 east, 2 south,
    // 3 west); `def` = the skill that put it (what setting it off does)
    std::uint32_t on = 0;
    std::uint8_t side = 0;
    const SkillDef* def = nullptr;
};
struct ElevLayer {  // [U-440] one raise of the ground on one cell: they ADD UP and each ends on its own
    std::int16_t x = 0, y = 0;
    std::int8_t amount = 0;
    std::int64_t until_ms = 0;
};
struct WallCell {  // [U-288] a player-made wall cell
    std::int32_t hp = 0, max = 0;
    std::uint32_t seg = 0;  // [U-380] its wall segment (shared HP), 0 = a single cell
};
struct WallSeg {  // [U-380] one 100-unit piece of a skill wall: all its cells share the HP and fall together
    std::int32_t hp = 0, max = 0;
    std::vector<std::uint32_t> cells;
    std::int64_t until_ms = 0;
    // [U-443] its shape for drawing: centre (units), direction along it, thickness, height, kind, who made it
    std::int32_t x = 0, y = 0;
    Dir along{kOne, 0};
    std::int16_t thick = 66;
    std::uint8_t level = 2, kind = 0;
    Team team = Team::Neutral;
    bool drawn = false;  // Optional segment art. Damage and physics still use kind.
};
struct WallBreak {  // [U-341] a wall piece fell: broken by a hit (pushed in dx / dy) or crumbled by time (0 / 0)
    std::int16_t x = 0, y = 0;
    std::int16_t dx = 0, dy = 0;  // direction × 1000
    std::uint8_t kind = 0;        // Wall
    std::int64_t ms = 0;
};
struct DeathRecap {
    std::uint32_t victim = 0, killer = 0;
    std::int64_t ms = 0;
    std::vector<TakenHit> hits;  // the fight that killed (gap < 10 s, at most 30 s)
    std::vector<TakenHit> dealt;  // [U-655] what the victim dealt in that time (at least the last 10 s); src = the unit it hit
};
// [U-263] announcements (the client turns them into text + announcer voice)
enum class AnnounceKind : std::uint8_t {
    FirstBlood, Kill, DoubleKill, TripleKill, QuadraKill, PentaKill, Shutdown,
    KillingSpree, Rampage, Unstoppable, Dominating, Godlike, Legendary,  // 3, 4, 5, 6, 7, 8+ kills without dying
    Ace, Executed, TurretDestroyed, InhibitorDestroyed, ShrineDestroyed, BossSlain, MinionsSpawned,
    Awakened,  // [U-296] a = the champion, b = its new Element
    // [U-689] [sec-epic] objectives: b = the monster (unit id; Spawning: it comes in 20 s), Stolen: a = the thief; SoulGained / RiftFormed:
    // b = DrakeKind; Bounty: the team whose bounties turned on (b = 1) / off (b = 0)
    ObjectiveSpawning, ObjectiveStolen, SoulGained, RiftFormed, ObjectiveBounty,
    Count
};
struct Announce {
    AnnounceKind kind = AnnounceKind::Kill;
    std::uint32_t a = 0, b = 0;  // killer / victim (or the structure)
    Team team = Team::Neutral;    // the team that scored
    std::int64_t ms = 0;
    std::uint8_t a_kind = 255;    // [U-363] what the killer was (shown even when it is not on screen) …
    std::uint16_t a_extra = 0;    // … its minion type / monster name id / champion ([roster16] was uint8)
};
// [X-103] every damage instance, for floating numbers / swing marks on the client
struct HitEvent {
    std::uint32_t src = 0, dst = 0;
    std::int32_t amount = 0;  // HP points after defence and shields
    std::int64_t ms = 0;
    std::uint8_t is_auto = 0, sub = 0;
    std::uint8_t flags = 0;  // kHitSweet, kHitPhysical, kHitDot [U-222][U-223][U-254]
    std::uint8_t popup = 0;  // [U-734] the look of its number
    std::uint8_t ability = 0; // verified Q..G source, zero when there is no distinct cast
};
inline constexpr std::uint8_t kHitSweet = 1, kHitPhysical = 2, kHitDot = 4, kHitCrit = 8, kHitFountain = 16;  // [U-463] ([U-710] a fountain's hit)
inline constexpr std::uint8_t kHitMix = 32;  // [U-716] a combined ability's hit (a skill in a combination, or its unique outcome): its own number look (16 is the fountain's)
// [U-738] the hit that killed a minion / monster (the client plays its death on it); a death without damage (an execute, a drained health)
// gets a hit of 0 HP with only this flag
inline constexpr std::uint8_t kHitKill = 64;
// [U-640] skills met (a combination, a unique outcome, an enemy clash): a short label at the spot on the client
struct MixEvent {
    std::int32_t x = 0, y = 0;  // game units
    std::int64_t ms = 0;
    std::uint8_t kind = 0;      // 0 a combination, 1 a unique outcome, 2 an enemy clash
    ChampId champ = -1;         // kind 0 / 1: whose rule (champion index; −1 = kMixRules); kind 2: −1 ([roster16] was int8)
    std::uint8_t rule = 0;      // index in kMixRules / that champion's combos / kClashRules
    MixLevel level = MixLevel::Minimal;
    std::uint8_t n = 0;         // abilities in the combination (clash: % left of the stronger)
    MixFx fx = MixFx::None;
    Team team = Team::Neutral;  // who made it (a clash: Neutral)
};
// [U-159][X-109] gold / XP gained on a kill, shown as small text where it died
struct RewardEvent {
    std::uint32_t to = 0;
    std::int32_t x = 0, y = 0, gold = 0, xp = 0;
    std::int64_t ms = 0;
};
// [U-235] falcons: fly to a spot, watch, fly back; on landing the team sees the recording as ghosts
struct GhostUnit {
    std::uint32_t id = 0;
    ChampId champ = -1;  // [roster16] was int8
    std::uint8_t team = 0, kind = 0;
    std::int32_t x = 0, y = 0;
};
struct GhostFrame {
    std::int64_t t = 0;  // ms since the watch began
    std::vector<GhostUnit> units;
};
struct FalconRun {
    std::uint32_t owner = 0;
    Team team = Team::Neutral;
    std::int32_t x = 0, y = 0;    // game units
    std::int32_t tx = 0, ty = 0;  // the spot to watch
    std::uint8_t state = 0;       // 0 flying out, 1 watching, 2 flying back, 3 landed (replaying)
    std::int64_t watch_from = 0, replay_from = 0;
    std::vector<GhostFrame> frames;
};
inline constexpr std::int32_t kFalconSpeed = 900;      // units / s
inline constexpr std::int64_t kFalconWatchMs = 8'000;
inline constexpr std::int64_t kFalconFrameMs = 250;

struct FeedLine {
    std::int64_t ms = 0;
    std::string text;
};

struct MatchConfig {
    std::uint32_t tick_hz = 128;                 // [U-102]
    bool soft_cap = false;                       // [X-45]
    std::int64_t first_wave_ms = 65'000;         // [X-08]
    std::int64_t wave_period_ms = 30'000;
    std::int64_t start_ms = 0;                   // practice: start later in the day/moon cycle
    bool practice = false;                       // [U-100] cheats allowed
    std::uint32_t seed = 1;
    bool classic_recall = false;                 // [U-407] true = the old 6 s recall channel instead of a companion
    // [U-416][U-454] ONE unified game: every system is on (vamp, healing reduction, denies, the elemental systems).
    // `ruleset` only narrows it down when wanted: only the LoL-like code (no denies) or only the Dota-like code.
    std::uint8_t ruleset = 0;                    // RuleSet
    std::uint8_t mode = 0;                       // [U-454] GameMode (how champions are picked) — a different thing
    std::uint8_t map = 0;                        // [U-420] index in maps() (game/match/maps.hpp)
    std::uint16_t features = 0;                  // [U-478] Feature bits switched on (map default, the lobby owner changes them)
    std::uint8_t preset = 0;                     // [U-691] [sec-modes] the mode preset (mode_presets(), match/modes.hpp) …
    std::uint64_t blocks = 0;                    // … and the blocks the lobby switched (set_mode_preset)
};
// [U-478] Dota 2 features that a map / game mode can switch on — all OFF by default (dota.cpp)
enum Feature : std::uint16_t {
    kFeatBuyback = 1, kFeatCourier = 2, kFeatNeutralItems = 4, kFeatScepter = 8, kFeatTalents = 16, kFeatInvisibility = 32, kFeatGlyph = 64,
};
inline constexpr int kFeatureCount = 7;
// [U-478] an item can be bought in this match: its feature is on, its version mod is active, its rule set allows it.
// features = 0xFFFF in menus (show everything the version has).
[[nodiscard]] bool item_available(const ItemDef& d, std::uint16_t features, std::uint8_t ruleset);
// Inventory also includes explicitly granted starters and the forged versions of sold items.
[[nodiscard]] bool league_inventory_item(const ItemDef& d);
[[nodiscard]] bool league_inventory_item(int index);  // cached for repeated passive checks
[[nodiscard]] bool item_allowed(const ItemDef& d);  // [U-591] false: it gives stats and every one of them is disallowed here
[[nodiscard]] WardEra current_ward_era();           // [sec-vision] [U-693] the League ward era now (the rule value ward_era)
[[nodiscard]] bool lol_item_era_ok(const ItemDef& d);  // [sec-roles] [U-693] an old era's item: sold in this era (lol_roles.cpp)
[[nodiscard]] bool mode_item_allowed(const ItemDef& d);  // [U-691] [sec-modes] shop.deny / shop.allow of the mode (lol_modes.cpp)
// [U-699] only the loadout parts this match uses (the game key loadout.parts; [leftovers] pick.loadout is its alias); a bot with none of them left gets the old pages of its class
[[nodiscard]] Loadout mode_loadout(Loadout l, int champ, bool bot);
inline constexpr const char* kFeatureNames[] = {"Buyback", "Courier", "Neutral items", "Scepter upgrades", "Talents", "Invisibility", "Glyph"};
inline constexpr const char* kFeatureDescs[] = {
    "dead: pay gold to come back at once", "buy anywhere: a courier brings the item", "jungle monsters drop neutral items",
    "a scepter item upgrades your ultimate", "levels 10 / 15 / 20 / 25: pick one of two bonuses",
    "invisibility + true sight (turrets, wards)", "make your team's structures invulnerable for 5 s"};
enum class RuleSet : std::uint8_t { AllSystems, LeagueLike, DotaLike, SmiteLike, Count };  // ([U-614] SmiteLike added at the end)
inline constexpr const char* kRuleSetNames[] = {"As the map and version say", "LoL-like", "Dota-like", "Smite-like"};  // [U-591] what is allowed: game_rules
[[nodiscard]] constexpr bool classic_rules(std::uint8_t) { return true; }  // [U-454] vamp + healing reduction: always on
// [U-695] the Dota features a match starts with: the map's, and every one where the rule set is the Dota-like one (the lobby owner still
// switches each of them); [U-732] Talents: where the game key talents lists the rule set's system (by default the Dota-like one)
[[nodiscard]] inline std::uint16_t default_features(int map, std::uint8_t ruleset) {
    const std::uint16_t own = map_at(map).features;
    const unsigned dota = ruleset == std::uint8_t(RuleSet::DotaLike) ? ((1u << kFeatureCount) - 1) & ~unsigned(kFeatTalents) : 0u;
    return std::uint16_t(own | dota | (talents_in_system(ruleset) ? unsigned(kFeatTalents) : 0u));
}
// ([sec-dota] D7: denies are gated once, by the mechanic Denies of the allow lists — the old rule-set check is gone)
[[nodiscard]] constexpr bool lol_rules(std::uint8_t r) { return r != std::uint8_t(RuleSet::DotaLike) && r != std::uint8_t(RuleSet::SmiteLike); }  // [U-612] the League-only mechanics
// [U-454] game modes: how the champions are chosen (maps and systems are separate choices)
enum class GameMode : std::uint8_t { Classic, BlindPick, AllRandom, Count };
inline constexpr const char* kGameModeNames[] = {"Classic", "Blind Pick", "All Random"};
inline constexpr const char* kGameModeDescs[] = {"pick your champion, see the others' picks", "nobody sees the enemy picks until the match",
                                                 "everyone gets a random champion"};

// [U-407] Travel companions: recall calls the chosen animal from the base; it runs to the champion and carries them
// home. Cannot be interrupted or cancelled; the rider can be hit and killed on the way.
inline constexpr std::int32_t kCompanionSpeed = 1'500;  // units / s, both ways [U-429]
struct Companion {
    std::uint32_t owner = 0;
    CompanionKind kind = CompanionKind::SkyBison;
    std::int32_t x = 0, y = 0;  // game units
    bool carrying = false;      // false: on the way to the champion; true: carrying them home
    bool revive = false;        // [U-495] fetching a dead champion's body (+50 % speed, no cooldown)
};

// [U-657] Dota-like section: things on the ground to pick up (dropped items, neutral items, runes) and the couriers
enum class RuneKind : std::uint8_t { DoubleDamage, Haste, Illusion, Invisibility, Regeneration, Arcane, Shield, Bounty, Water, Wisdom, Count };
inline constexpr const char* kRuneNames[] = {"Double damage", "Haste", "Illusion", "Invisibility", "Regeneration", "Arcane", "Shield",
                                             "Bounty", "Water", "Wisdom"};
static_assert(std::size(kRuneNames) == std::size_t(RuneKind::Count));
struct Pickup {
    std::uint32_t id = 0;
    std::uint8_t kind = 0;        // 0 an item, 1 a neutral item, 2 a rune, [fin-kits] 4 a champion's own map pickup (SkillDef pickup_ms; what = 0)
                                  // ([merge] [sec-smite] 5 a pot / vase standing (spot = its prop), 6 a fallen buff; [sec-epic] 20 … 28 the objectives')
    std::int16_t what = -1;       // the item / neutral item (index) / RuneKind
    std::uint8_t charges = 0;
    std::uint8_t spot = 0;        // runes: the spot list (0 power, 1 bounty, 2 wisdom)
    std::int32_t x = 0, y = 0;    // game units
    std::int64_t ms = 0;          // when it was put there
    std::uint32_t owner = 0;      // [fin-kits] kind 4: the champion it is for (only it takes it; its team sees it)
};
inline constexpr std::int32_t kPickupReach = 150;  // units: taken from this close
struct Courier {
    std::uint32_t owner = 0;
    std::int32_t x = 0, y = 0;    // game units
    std::uint8_t state = 0;       // 0 waits at the fountain, 1 brings items, 2 goes home
    std::array<std::int16_t, kStashSlots> carry{-1, -1, -1, -1, -1, -1};
    std::array<std::uint8_t, kStashSlots> carry_charges{};
    std::int64_t burst_until = 0, burst_ready = 0;
    std::uint32_t body = 0;          // [fin-sections] its body: a unit that can be attacked and killed (Unit::courier_of) …
    std::int64_t dead_until = 0;     // … killed: back at the fountain then
    std::uint32_t to = 0;            // [sec-dota] [U-693] a team courier (rule dota.courier_mode 1): the teammate it serves now
    std::int64_t shield_until = 0, shield_ready = 0;  // [sec-dota] its shield
};
inline constexpr std::int32_t kCourierSpeed = 700;  // units / s (a burst: twice as fast for 5 s, every 60 s)

// [U-710] the fountain's circle (units): it heals there [X-12]; the fountain spirit wakes there (rule guardian_area)
inline constexpr std::int32_t kFountainRadius = 700;
// [U-710] the core fountain guardian (mechanics/fountains.cpp): each team's spirit sleeps over its fountain. An enemy stepping into the
// circle (rule guardian_area) wakes it: it grows in guardian_wake_ms, chases the first targetable enemy that came in (untargetable ones
// are skipped), hits it and the others round it; with nobody to chase it goes home at its base speed and shrinks asleep there in
// guardian_sleep_ms (a shrink broken off grows back from the size it has). No hitbox: nothing targets it, it passes through everything.
// Its body (a still unit, kStillSpirit) is made at its first wake: before that the sleeping spirit is only the client's picture.
inline constexpr std::uint8_t kStillSpirit = 11;
inline constexpr std::int32_t kSpiritFull = 1'000'000;  // FountainSpirit::size when fully awake
struct FountainSpirit {
    Team team = Team::FireNation;
    std::uint32_t body = 0;            // its unit (0: none yet)
    std::int32_t x = 0, y = 0;         // where it is (sub-units, as Unit::x)
    std::int32_t size = 0;             // 0 asleep … kSpiritFull awake
    std::vector<std::uint32_t> came;   // the enemies that stepped into the circle, the first first (the dead leave; asleep, those gone out)
    std::uint32_t target = 0;          // whom it chases (0: nobody: home)
    std::int64_t charge_ms = -1;       // its chase started then (the speed grows from it; −1: not chasing)
    std::int64_t next_hit_ms = 0;      // its next autoattack
    std::int64_t last_ms = 0;          // its last step (the growth by the time passed)
    std::uint8_t element = 0;          // the next autoattack's element: 0 Fire, 1 Air, 2 Water, 3 Earth (kSpiritElements)
};
inline constexpr SubElement kSpiritElements[] = {SubElement::Fire, SubElement::Air, SubElement::Water, SubElement::Earth};
// which fountain a match has (World::fountain_kind): the core spirit, or a section's own (it switches the spirit off)
enum class FountainKind : std::uint8_t { None, Spirit, League, Dota, Smite };

// The terrain timers: walls collapse [U-24], trees regrow [U-14], lava cools [X-56], fog clears [X-57].
// [U-679] BurnDown: a burning tree (bare, standing) falls into a burnt tree, then regrows
// [U-741] Catch: a tree touched by fire catches (it burns when this ends); Sapling: a burnt / broken tree becomes a young tree (then Regrow)
enum class CellTimerKind : std::uint8_t { Restore, LavaToStone, Regrow, BurnDown, Catch, Sapling };
struct CellTimer {
    std::int16_t x = 0, y = 0;
    std::uint32_t raw = 0;
    std::int64_t at_ms = 0;
    CellTimerKind kind = CellTimerKind::Restore;
    bool iced = false;  // [U-356] lava: already cooled by ice once (rest time halved)
    std::uint32_t maker = 0;  // [U-658] lava: the unit that left it (its burn is theirs; 0 = nobody's)
};
// [U-658] the lava of one cell for one unit (World::lava_cell)
struct LavaCell {
    const Unit* by = nullptr;  // whose it is (nullptr: nobody's — the map's own, an eruption's)
    std::int32_t pct = 0;      // how much of its burn the unit takes (hundredths of %; 0: none, or no lava)
    bool left = false;         // a skill left it there: it cools soon
};

// Prepares the default map for a match (camps cleared, spirit island) — same on server and client.
void prepare_match_grid(Grid& g);

class World {
public:
    explicit World(MatchConfig cfg = {}, bool legacy_epics = false);

    // Setup
    std::uint32_t add_champion(Team team, int champ, int q_pick, int f_pick, int g_pick, bool bot, int player,
                               std::string name, Loadout loadout = {});
    void command(std::uint32_t unit_id, const Cmd& c);
    void step();  // one fixed tick

    // Queries
    [[nodiscard]] Unit* find(std::uint32_t id);
    [[nodiscard]] const Unit* find(std::uint32_t id) const;
    [[nodiscard]] bool visible_to(Team t, const Unit& u) const;
    [[nodiscard]] bool visible_to(Team t, const Effect& e) const;
    [[nodiscard]] bool hit_seen(Team t, const HitEvent& h) const;  // [U-738] a team sees this hit (its target, or the death it dealt)
    [[nodiscard]] Shape hitbox(const Unit& u) const;
    [[nodiscard]] std::int32_t kind_size_pct(const Unit& u) const;  // [U-629] the base size of its kind (rule values), in %
    [[nodiscard]] std::int32_t size_pct(const Unit& u) const;   // the hitbox
    [[nodiscard]] std::int32_t reach_of(const Unit& u) const;   // [final-sim] body_reach(*u.body, size_pct(u)), kept for the tick
    [[nodiscard]] std::int32_t model_pct(const Unit& u) const;  // [U-536] the picture
    // [U-712] the body for walking and blocking (terrain, units, structures): the hitbox, or the hitbox system's own circle for it
    [[nodiscard]] Shape move_shape(const Unit& u, std::int32_t x, std::int32_t y) const;
    [[nodiscard]] Shape move_shape(const Unit& u) const { return move_shape(u, u.ux(), u.uy()); }
    [[nodiscard]] std::int32_t move_reach(const Unit& u) const;
    // [U-761] the size % of the walking body: a circle system's own walking circle (move_body); in the Elemental-Moba system the collision
    // box, collision_pct % of the hitbox (game key hitbox.collision; buildings keep theirs); what blocks and is blocked uses only it
    [[nodiscard]] std::int32_t move_pct(const Unit& u) const;
    [[nodiscard]] int body_class(const Unit& u) const;  // [U-712] BodyClass in the circle systems; −1: keeps its own body (wards, map objects)
    // [U-712] how far a unit-targeted skill reaches: League-like centre to centre, else edge to edge
    [[nodiscard]] std::int64_t target_gap(const Unit& a, const Unit& b) const;
    [[nodiscard]] std::int64_t face_min() const;  // [U-715] the facing (Q14 cosine) needed to walk / cast: ours 60°, Dota-like 11.5°
    [[nodiscard]] Shape shape_of(const Effect& e) const;
    [[nodiscard]] FxScript script_of(const Effect& e) const;
    // [U-726] the size of a unit's cast now: its multicast stage's own (stage_sized), an empowered cast's (+ boost_size %), a charge-up's
    // range so far; how full a charge-up is now (0 … 1 000; 1 000: none held); how long its cast takes (a charge-up: until full)
    void cast_sized(const Unit& u, const SkillDef& d, std::size_t stage, ResolvedAbility& r) const;
    [[nodiscard]] std::int64_t charged(const Unit& u, const SkillDef& d) const;
    [[nodiscard]] std::int64_t cast_time(const Unit& u, Slot s) const;  // [U-726] its shape script now (fx_script.hpp: the client reads the same)
    [[nodiscard]] bool targetable(const Unit& u, bool turret = false) const;
    [[nodiscard]] bool vulnerable(const Unit& u) const;  // structure order rules
    [[nodiscard]] std::int64_t edge_gap(const Unit& a, const Unit& b) const;
    [[nodiscard]] ResolvedAbility resolved(const Unit& u, Slot s, bool copied = false, int* follow_damage = nullptr) const;
    [[nodiscard]] bool in_base(const Unit& u) const;
    [[nodiscard]] bool in_shop(const Unit& u) const;  // [U-617] within kShopRange of my team's shop building
    [[nodiscard]] bool classic_recall() const { return cfg.classic_recall || cur_rules().classic_recall || (mode_on(MB::Economy) && mode_rules()[MK::Recall] == 2); }  // [U-574] match or map setting ([sec-modes] shop.recall 2)
    [[nodiscard]] std::pair<std::int32_t, std::int32_t> fountain(Team t) const;  // units
    [[nodiscard]] std::int32_t attack_period_ms(const Unit& u) const;
    // [U-765] the windup of u's autoattack (ms) and how far out of range its started swing still lands (units; the hitbox system's rule)
    [[nodiscard]] std::int32_t attack_windup_ms(const Unit& u) const;
    [[nodiscard]] std::int32_t swing_hold(const Unit& u) const;
    [[nodiscard]] bool committed_swing(const Unit& u, const Unit& target) const {
        return u.windup_end_ms && u.windup_target == target.id && swing_hold(u) == kUnlimitedSwingHold;
    }
    [[nodiscard]] const Effect* active_recovery(const Unit& caster, const SkillDef& skill) const;
    [[nodiscard]] bool can_cast_now(const Unit& u, Slot s, std::string* why = nullptr, std::int32_t sx = -1, std::int32_t sy = -1) const;
    // [U-426] a skill that only acts on something in the world (lava, water, a lifted stone…) is refused when there is
    // nothing — it is never "burned" on nothing (no cooldown, no cost). Returns the reason, or "" when it may be cast.
    [[nodiscard]] bool sensed_by(Team t, const Unit& o) const { return t != Team::Neutral && o.sensed_until[team_slot(t)] > now_ms; }
    [[nodiscard]] bool can_target(const Unit& caster, const SkillDef& d, const Unit& t) const;  // [U-431] seen, or sensed if allowed
    [[nodiscard]] std::string_view nothing_to_act_on(const Unit& u, const SkillDef& d, std::int32_t sx, std::int32_t sy) const;
    [[nodiscard]] bool has_passive(const Unit& u, PassiveId p) const;
    // ---- water and elevation [U-188..U-191]
    [[nodiscard]] bool on_deep_water(const Unit& u) const;  // centre on unfrozen deep water
    [[nodiscard]] bool on_any_water(const Unit& u) const;   // deep or shallow water
    [[nodiscard]] bool on_ground_water(const Unit& u) const;  // [U-292] shallow water or a puddle (not frozen, not deep)
    // [U-293] cold passing through steam: the steam around (x, y) falls as water (or ice); those there get wet
    void condense_steam(std::int32_t x, std::int32_t y, std::int32_t radius, const Unit* by, bool as_ice);
    // [U-293] a waterbender casting a water / ice skill next to a puddle / ice patch (or in the rain) bends from it: + the bonus %, the
    // source is used up. [U-674] Ice and water are both water: either is drawn from; the skill stays what it is (an ice skill is ice)
    int draw_from_water_source(const Unit& u, SubElement sub);
    // [U-294] a big water source near the unit (river / sea / pole ice / ice wall, or a puddle / ice patch → used up
    // when `consume`). Waterbenders carry only a little water: ice walls need this.
    // returns 0 none, 1 a lasting source (river / sea / pole / ice wall), 2 a puddle / ice patch (index in *patch),
    // 3 only the mud of the map [U-527], 4 only the rain of a stormy place [U-638]
    [[nodiscard]] int big_water_near(const Unit& u, std::size_t* patch = nullptr) const;
    void use_water_source(const Unit& u);  // a puddle / ice patch used for an ice wall is gone
    // [U-339][U-340] water as numbers
    enum class WaterSource : std::uint8_t { None, Lasting, Patch, IceWall, Mud, Rain };  // [U-513] Mud = half a source  // river / sea / glacier, puddle / ice patch, ice wall; [U-638] rain
    [[nodiscard]] static int source_pct(WaterSource w);  // [U-513][U-638] 100 = a full source; mud and rain are weaker
    [[nodiscard]] WaterSource water_source_at(std::int32_t x, std::int32_t y, std::size_t* patch = nullptr) const;
    // a water skill has its water: a chosen source in reach, or one near the caster (then it costs no carried water)
    [[nodiscard]] bool water_sourced(const Unit& u, const SkillDef& d, std::int32_t sx, std::int32_t sy) const;
    void take_from_source(const Unit& u, std::int32_t sx, std::int32_t sy);
    // [U-398] water moved away from a lasting source: shallow water → wet ground, deep → shallow, for ms
    void drain_water(std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t ms);
    // [U-378] a rock to bend (lift a rock, then throw it): any stone wall cell — a map rock, a bent wall, a thrown rock
    [[nodiscard]] bool mud_at(std::int32_t x, std::int32_t y) const;  // [U-513]
    [[nodiscard]] int water_source_pct(const Unit& u, std::int32_t sx, std::int32_t sy) const;  // [U-513][U-638] of the source the water comes from
    [[nodiscard]] std::string_view missing_need(const Unit& u, const SkillDef& d) const;  // [U-510] what the skill relies on and is not here
    void animate_hitbox(Effect& e);  // [U-510] SkillDef::keys
    void start_pull(Unit& u, std::int32_t to_x, std::int32_t to_y, std::int32_t speed);  // [U-524] sub, units per s
    bool step_pull(Unit& u);                                                              // true while it flies
    // [U-600] THE pull: up to `dist` units toward (x, y) (units), stopping `stop` short of it, at `speed` units / s
    void pull_toward(Unit& dst, std::int32_t x, std::int32_t y, std::int32_t dist, std::int32_t stop, std::int32_t speed, std::uint32_t src_id);
    void note_displaced(Unit& dst, std::uint32_t src_id, std::int32_t ms);  // [U-343][U-600] a displacement in the death recap
    void flip_over(Unit& dst, const Unit& by, std::int32_t dist, std::int32_t speed, std::uint32_t src_id, int duration = 0, int root_ms = 0);  // [U-614] thrown over `by`
    [[nodiscard]] bool grounding_field(const Effect& e, const Unit& u, std::uint8_t moves) const;
    [[nodiscard]] bool grounded(const Unit& u, std::uint8_t moves) const;  // [U-614] u stands in a field that forbids these kMove… skills
    // [U-614] carried along (SkillDef carry_ms); kicked units and bodies (SkillDef kick)
    void carry(Unit& dst, const Unit& by, std::int32_t ms);
    bool step_carried(Unit& u);  // true while carried
    struct Kick { std::uint32_t unit = 0, src = 0; Team team = Team::Neutral; const SkillDef* def = nullptr; std::int32_t vx = 0, vy = 0, left = 0, dmg = 0;
                  SubElement sub = SubElement::Physical; std::vector<std::uint32_t> hit; };
    std::vector<Kick> kicks_;
    void kick_unit(Unit& dst, const Effect& e, std::int32_t dist = 0);  // ([fin-kits] dist > 0: this far instead of the skill's kick)
    void wall_stop(Unit& dst, const Effect& e, bool now, bool pin = false);  // [U-614] SkillDef wall_cc: now (a push stopped), when its pull is stopped, at a pin's wall
    void wall_flash(const Unit& u, SubElement sub);        // the hit on the wall (seen)
    void step_barrier(Effect& b);                          // [U-614] SkillDef barrier: follow the owner, destroy what it blocks
    [[nodiscard]] bool barrier_blocks(const Effect& b, const Effect& f) const;
    void hit_walls_in(Effect& e, const Shape& sh);         // [U-614] an area skill with wall_hit_pct hits the wall cells it covers
    void summon(Unit& u, const SkillDef& d, std::int32_t x, std::int32_t y, std::int32_t ms);  // [U-614] units: x, y
    void step_summon(Unit& s);
    void summons_move(Unit& u, const Effect& proto, std::int32_t x, std::int32_t y, std::int64_t speed);  // [fin-kits] my standing summons fly there
    void step_summon_ai(Unit& s, const Unit& m, const SkillDef& d);  // [fin-kits] a summon with summon_ai (guard, trap, striker)
    void step_pets(Unit& u);  // [avl-b3] [U-719] E6 my passive's summons (a companion): by me while I live, back after its cooldown
    static constexpr std::int32_t kBallLeash = 1'300;  // [U-614] the ball comes back to its owner when farther
    [[nodiscard]] Effect* ball_of(std::uint32_t owner);
    void step_orb(Effect& b);
    bool start_vanish(Unit& u, const SkillDef& d, std::int32_t px, std::int32_t py, std::uint32_t target, std::int32_t range, std::int32_t dmg);
    bool step_vanished(Unit& u);  // true while gone
    void come_out(Unit& u, std::int32_t x, std::int32_t y);  // units
    bool try_revive(Unit& dead);  // on death: a revive ready? (then it comes back later)
    [[nodiscard]] std::optional<SubElement> ground_element(std::int32_t x, std::int32_t y, std::int32_t range) const;  // [U-614] units
    std::vector<Unit> units_pending_;  // [U-614] made while the units step: added after it
    void step_kicks();
    [[nodiscard]] bool kicked(std::uint32_t id) const { return std::ranges::any_of(kicks_, [&](const Kick& k) { return k.unit == id; }); }
    [[nodiscard]] std::int64_t reduce_damage(const Unit* src, const Unit& dst, std::int64_t dmg, bool physical, bool is_auto) const;  // [U-614]
    // [U-764] the post-mitigation damage modifiers (Stats post_mit_*) on what is left of a hit (hundredths); dot: damage over time (no block)
    [[nodiscard]] std::int64_t post_mitigation(const Unit* src, const Unit& dst, std::int64_t hund, bool dot) const;
    // [U-614] a stat change for a time on u (stacks up to max_stacks, each new one refreshes the time)
    // ([U-739] rule: the skill's / item's stacking rule; its Usual parts: u's own, then the table of `kind`: kStackStat, kStackAura)
    void add_timed_stat(Unit& u, StatKey key, std::int32_t value, bool pct, std::int32_t ms, std::uint8_t max_stacks, std::uint32_t source,
                        StackRule rule = {}, int kind = kStackStat);
    void step_timed_stats(Unit& u);
    [[nodiscard]] bool zone_protects(const Unit* src, const Unit& dst) const;  // [U-614] Field zones (SkillDef zone)
    void grow_bushes(std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t ms);  // [U-614] units
    void step_dropped(Effect& e);                          // [U-599] a thing on the ground: walked over = picked up
    void pick_up(Effect& e, Unit& by);                     // [U-599]
    // [U-614] a skill's thing goes onto the ground at (x, y) sub (flying drop_fly_ms first, drop_ahead further along dir)
    void drop_thing(const SkillDef& d, Team team, std::uint32_t owner, std::int32_t x, std::int32_t y, Dir dir, SubElement sub, const Stats& src);
    bool pin_to_wall(const Effect& e, Unit& o);                                           // [U-524]
    void grapple_hit(Effect& e, Unit* unit, std::int32_t x, std::int32_t y);              // [U-524] x, y in units
    [[nodiscard]] bool rock_source_at(std::int32_t x, std::int32_t y) const;  // a puddle is used up, an ice wall melts a bit
    [[nodiscard]] static bool water_skill(const SkillDef& d) { return base_element(d.sub) == Element::Water; }
    [[nodiscard]] bool elevated(const Unit& u) const;       // flying or riding water → melee / ground can't hit
    [[nodiscard]] bool can_hit_elevated(const Effect& e) const;
    // [U-216] heights (game units): terrain level × 40 + airborne 60 / water ride 80 / flying 120
    [[nodiscard]] std::int32_t unit_height(const Unit& u) const;
    [[nodiscard]] std::int32_t ground_height(std::int32_t ux, std::int32_t uy) const;
    [[nodiscard]] std::int32_t effect_reach(const Effect& e) const;      // highest point the hitbox reaches
    [[nodiscard]] bool reaches(const Effect& e, const Unit& target) const;

    MatchConfig cfg;
    Grid grid;
    std::vector<Unit> units;
    std::vector<Effect> fx;
    std::vector<ReturnPad> return_pads;
    [[nodiscard]] const ReturnPad* return_pad(const Unit& u, Slot key) const;
    void step_return_pads();
    struct Infection {
        std::uint32_t owner, target, cast;
        std::int64_t until_ms;
        const SkillDef* def;
        std::int32_t damage;
    };
    std::vector<Infection> infections;
    void step_infections();
    [[nodiscard]] const Unit* directed_decoy(const Unit& caster, const SkillDef& d) const;
    struct Volley {
        Effect projectile;
        std::int64_t start = 0, end = 0;
        int emitted = 0, rounds = 0;
        Slot slot = Slot::Count;
    };
    std::vector<Volley> volleys;
    // Per-target records persist until the last sibling projectile has passed.
    struct ShotContact {
        const SkillDef* def;
        std::uint32_t owner, target;
        std::int64_t born_ms, until_ms;
    };
    std::vector<ShotContact> shot_contacts;
    [[nodiscard]] const Volley* active_volley(const Unit& caster, const SkillDef& d) const;
    void step_volleys();
    void impact(Effect& e, std::uint32_t primary);
    bool projectile_contact(Effect& e, std::int32_t from_x, std::int32_t from_y);
    void lob_path_vision(const Effect& e, std::int32_t from_x, std::int32_t from_y);
    void step_fuse(Effect& e);
    void grant_travel_shield(Effect& e, Unit& target);
    void prepare_extra_shot(Unit& u);

    std::uint64_t tick = 0;
    std::int64_t now_ms = 0;
    SkyState sky;
    bool over = false;
    Team winner = Team::Neutral;
    std::vector<VisionMap> vision = std::vector<VisionMap>(kTeams);  // [U-695] one per team of the match (modes.teams): vis(team)
    [[nodiscard]] const VisionMap& vis(Team t) const { return vision[std::min(team_slot(t), vision.size() - 1)]; }
    LightMap light;
    std::vector<LightOut> lights;          // rebuilt at 16 Hz, team-neutral [U-117]
    std::uint64_t lights_tick = 0;         // [U-280] tick of the last lights rebuild (the server sends lights only then)
    // [U-371] every 15 s (and once at the end): the graphs after the match. [U-755] dmg_minions / dmg_monsters were added at the end
    struct TimelinePoint { std::uint32_t unit; std::int32_t ms, gold, xp, dealt, taken, healing, cs, dmg_minions, dmg_monsters; };
    std::vector<TimelinePoint> timeline;
    std::int64_t timeline_next_ms_ = 0;    // [U-755] when the next point is taken
    void sample_timeline();                // [U-755] one point per champion now (step() every 15 s; the server once more when the match is over)
    std::vector<TimedLight> glows;         // [U-256] lights that stay a while (skill afterglow, burning trees)
    std::vector<LightOut> lava_lights_;    // [U-256] glowing magma, rebuilt every 2 s
    std::int64_t lava_lights_ms_ = -10'000;
    std::vector<WaveOut> waves;            // last 2 s of sense waves [U-141..U-143]
    std::vector<CellChange> cell_changes;  // for the network (cleared by the server)
    std::vector<FeedLine> feed;            // kill feed / events
    std::vector<HitEvent> hits;            // last 1 s of damage [X-103]
    std::uint8_t hit_flags_ = 0;             // flags for the next HitEvent (set around deal_damage)
    std::uint8_t hit_popup_ = 0;             // [U-734] … and the look of its number
    std::uint8_t dmg_type_ = 0;              // [U-492] for the next deal_damage: 0 normal, 1 true, 2 absolute
    std::int16_t skill_break_ = 0;           // [U-612] for the next deal_damage: the skill's own shield breaking %
    std::int32_t last_pre_ = 0, last_pre_pen_ = 0;  // [U-492] the last hit's pre-mitigation / pre-penetration damage
    DmgTag dmg_tag_{};                     // [U-254] source of the next hit (set around deal_damage; Other = guess)
    bool own_lava_ = false;                // [U-658] the next hit is own / allied lava: its maker is no attacker (set around deal_damage / apply_hit)
    bool backfire_ = false;                // [U-672] the own_lava_ hit is a combustion backfire (the kill feed says so; set around deal_damage)
    std::vector<Announce> announces;       // [U-263] (the server sends and clears them)
    std::vector<DeathRecap> recaps;        // [U-262] (the server sends and clears them)
    bool first_blood = false;
    // [final-net2] the step's test hooks that already ran in THIS match (bit 1 EM_KILL_TURRET, 2 the EM_TEST_CUES totem, 4 EM_BURN_TREES):
    // they were function statics, shared by every match in one process (a server's next match, a hosted practice): only the first got them
    std::uint8_t test_hooks_done = 0;
    // [U-287] profiler (build/sim_run --profile; the server logs slow ticks): ms per part of the last step
    // ([final-sim] "units" was everything from the units' step to the minions' spacing: split into units / sections / spacing)
    static constexpr int kProfParts = 13;
    static constexpr const char* kProfNames[kProfParts] = {"match", "bots", "collision", "units", "effects", "terrain",
                                                           "lights", "vision", "senses", "falcons", "cleanup", "sections", "spacing"};
    bool profile = false;
    std::array<double, kProfParts> prof_ms{};
    double prof_unit_ms = 0;      // [final-sim] profile: the slowest single unit step of the last step_units …
    std::uint32_t prof_unit = 0;  // … and its unit
    int prof_path_cells = 0;      // [final-sim] the path search cells the units' step used
    // [U-287] A* budget per tick, in explored cells: a tick never gets stuck in pathfinding ([final-sim] a cell costs ~0.3 µs with the
    // ×3 bodies, not 0.1: 15 000 cells were one champion's 4-4.6 ms search, the worst ticks of the bot matches at 7.2-7.5 ms; 9 000 ≈ 2.7 ms)
    static constexpr int kPathCellsPerTick = 9'000;
    int path_budget_ = kPathCellsPerTick;
    std::vector<RewardEvent> rewards;      // last 1 s of kill rewards [X-109]
    std::vector<MixEvent> mix_events;      // [U-640] last 1 s of skills meeting
    std::vector<PingEvent> pings;          // last 4 s of pings [U-246]
    std::vector<Cloud> clouds;             // steam / smoke / sand / snow [U-241]
    std::vector<FalconRun> falcons;        // [U-235]
    void step_falcons();
    std::vector<std::uint8_t> cloud_cells; // cloud_mask() for vision
    // [U-592] the size rule values of the kinds of units (minion, structure, monster; then one per champion), read once a tick:
    // size_pct is asked thousands of times a tick (every body test) and each rule_value looked through the rule levels
    std::array<std::int32_t, 3> size_rule_{};
    std::vector<std::int32_t> champ_size_rule_;
    void refresh_size_rules();
    StatSystem hitbox_sys_ = StatSystem::Core, turn_sys_ = StatSystem::Core;  // [U-712][U-715] read once a tick (refresh_size_rules)
    bool collision_box_ = true;  // [U-761] game key hitbox.collision (refresh_size_rules)
    void apply_hitbox_system(Unit& u) const;  // [U-712] at spawn_unit: the system's circles (nothing in ours)
    std::vector<Cloud> mask_clouds_;       // [U-592] the clouds cloud_cells was made of (team 1's vision uses it a few ticks later)
    std::vector<VisionCache> vision_cache_;  // [U-592] structures' vision (they never move): rays only when the ground or clouds there change
    void add_cloud(CloudKind k, std::int32_t x, std::int32_t y, std::int32_t radius, std::int64_t ms);
    void break_cell(int cx, int cy);       // a tree / bush there breaks (regrows later) [U-657]
    void scorch(const Effect& e, bool patch = true);  // [U-227][U-244] burn / break trees and set the ground on fire under a skill ([fin-bending] patch: the burning ground)
    void cool_lava(std::int32_t x, std::int32_t y, std::int32_t radius);  // [U-225][U-241]
    void dry(Unit& u);                     // [U-241] remove wet
    void reward(Unit& champ, const Unit& dead, std::int32_t gold, std::int64_t xp);
    void earn_gold(Unit& u, std::int32_t gold);  // [leftovers] EVERY gold a unit earns: its purse and the post-game "gold earned" (stat_gold)
    void keystone_used(Unit& u, std::int64_t value, Unit* on = nullptr);  // [U-587] counts what the keystone did (value: see KeystoneDef::impact)
    void refuse(Unit& u, std::string why); // tell the player why an order did nothing [X-103]
    std::array<std::int32_t, kMaxTeams> team_kills{};  // ([U-695] by team_slot)

    // used by sim parts
    std::uint32_t next_id = 1;
    std::unordered_map<std::uint32_t, std::size_t> index;
    std::vector<CellTimer> cell_timers;
    std::int64_t lava_melt_next_ = 0;  // [U-356]
    std::array<std::int32_t, kMaxTeams> lion_stacks{};  // [U-364] by team_slot (the epic is a 2-team thing, but any team may kill it)
    std::vector<Companion> companions;          // [U-407]
    void step_companions();
    void call_companion(Unit& u);  // [U-364] Lion Turtle stacks per team (permanent)
    struct WallMove { std::vector<std::uint32_t> segs; std::int32_t dx = 0, dy = 0; int steps = 0; std::int64_t next_ms = 0; };
    std::vector<WallMove> wall_moves_;           // [?-41]
    // [?-41] 1 pushed, 0 no wall in reach; [fin-bending] [U-314] 2 too heavy for this bend power (100 = weight 1.00)
    int push_wall(Unit& u, std::int32_t tx, std::int32_t ty, std::int32_t range, std::int32_t power = 100);
    [[nodiscard]] std::int32_t wall_group_weight(std::uint32_t seg) const;  // [U-314] the weight of the wall this piece belongs to
    void step_wall_moves();
    void apply_unit_tweak(Unit& u);             // [U-546]
    void unit_cast_skills(Unit& u);             // [U-546]
    void apply_monster_growth(Unit& m);         // [U-365] stats for its respawn count
    [[nodiscard]] bool natural_wall(int cx, int cy) const;  // [U-360] a map rock (no timer brings it down)
    void lava_melts_walls();
    void drop_rock(std::int32_t x, std::int32_t y, bool magma);  // [U-359] a thrown rock stays where it lands
    // [X-94] collision helpers
    std::vector<std::uint8_t> struct_block;  // cells under alive structures (never bendable) [X-95]
    std::vector<std::uint8_t> clearance;     // cells to the nearest blocker (Chebyshev, max 7) for A*
    std::vector<Circle> rock_bodies_;        // [U-386] stone skills (boulders) this tick: they block like walls (kCollWall)
    // [U-678] the map's buildings that are no units (each team's shop, the secret shops): solid like a structure (kCollStructure,
    // never bent, paths go round, skills stop at them); reach = how far from the first circle's middle the shape goes (a quick test)
    struct FixedBody { Shape s; std::int32_t reach = 0; };
    std::vector<FixedBody> fixed_bodies_;
    void make_fixed_bodies();
    [[nodiscard]] bool fixed_at(std::int32_t x, std::int32_t y) const;  // inside one (units)
    std::vector<Effect> fx_pending_;         // [U-383] effects made while the effect loop runs (added after it)
    std::vector<ElevLayer> elev_layers_;     // [U-440]
    ElevRules elev_;                         // [U-696] the map's elevation system (cur_elevation(): when the World is made, every tick)
    std::vector<Tether> tethers;             // [U-456]
    void step_tethers();
    // [U-672] a combustion cast broken by a stun / knock-up / silence / displacement (interrupt, combat.cpp): it blows up on the caster and
    // the allies near them at the next tick (step_backfires), for the rule value combustion_backfire_pct of the skill's damage
    struct Backfire { std::uint32_t unit = 0; const SkillDef* def = nullptr; std::uint8_t slot = 0; };
    std::vector<Backfire> backfires_;
    void step_backfires();
    // ---- [U-614] coreA: the walked path and trails (movement.cpp)
    static constexpr std::int64_t kPathStepMs = 100, kPathKeepMs = 10'000;
    void record_path(Unit& u);
    // the walked path of the last `ms` (oldest first, ending where u stands now), units
    [[nodiscard]] std::vector<std::pair<std::int32_t, std::int32_t>> walked_path(const Unit& u, std::int32_t ms) const;
    struct TrailRun { std::uint32_t owner = 0; std::int64_t until = 0, piece_ms = 0; Effect proto; std::int32_t lx = 0, ly = 0; bool first = true; };
    std::vector<TrailRun> trails_;  // SkillDef trail_ms: a field left piece by piece on the owner's way
    void step_trails();
    // [U-402][U-614] wall segments along a path (units) up to `length` long; reach > 0: only those within reach of u
    void raise_along(const Unit& u, const std::vector<std::pair<std::int32_t, std::int32_t>>& pts, std::int64_t length, std::int64_t reach,
                     Wall kind, std::int32_t life, bool earthbending, const WallSpec& ws);
    void raise_ground(int cx, int cy, int amount, std::int64_t until_ms);  // adds a layer
    void apply_elevation(int cx, int cy);    // the cell's height = its ground + every active layer
    void step_elevation();
    bool clearance_dirty = true;
    std::uint64_t clearance_tick_ = ~0ull;  // [U-592] the tick the collision maps were last built
    // [final-sim] where the ground changed since then (World::set_cell, cells): only around it is the clearance built again;
    // clearance_full_ = the whole map (a structure fell or came back, or the first build)
    int clr_x0_ = kGridSize, clr_y0_ = kGridSize, clr_x1_ = -1, clr_y1_ = -1;
    bool clearance_full_ = true;
    void rebuild_collision_maps();
    [[nodiscard]] bool clearance_blocked(int x, int y) const;  // [final-sim] (rebuild_collision_maps)
    void stamp_structures(int x0, int y0, int x1, int y1);       // [final-sim] struct_block within those cells
    void structure_cells_changed(const Unit& s);                 // [final-sim] a structure fell / came back: its cells are built again
    // drop: layers not counted [U-618]; ground_there: the ground height of that spot, not of mine (placing); [U-758] what: the kBlock… bits of
    // what was in the way
    [[nodiscard]] int body_violations(const Unit& u, std::int32_t x_sub, std::int32_t y_sub, std::uint8_t drop = 0, bool ground_there = false,
                                      std::uint8_t* what = nullptr) const;
    static constexpr std::uint8_t kBlockWall = 1, kBlockTree = 2, kBlockCliff = 4, kBlockStructure = 8, kBlockUnits = 16;
    // [U-758] units stuck on their way, for the sim tool (play never reads it; measure_stuck runs only with stuck_watch): a unit that wants to
    // walk (move_towards asked this tick) but is still within kStuckSpan units of where it was over kStuckMs ago. Each such tick counts by who
    // (champion, lane minion, monster, other) and what is in its way (one step ahead), and by where (a square of 8 × 8 cells)
    enum class StuckWhy : std::uint8_t { Wall, Tree, Cliff, Structure, Units, Water, Nothing, Count };
    static constexpr const char* kStuckWhyNames[] = {"wall", "tree", "cliff", "structure", "units", "water", "nothing"};
    static constexpr const char* kStuckWhoNames[] = {"champions", "minions", "monsters", "others"};
    static constexpr std::int32_t kStuckSpan = 24, kStuckMs = 500;
    struct StuckStats {
        std::array<std::array<std::int64_t, std::size_t(StuckWhy::Count)>, 4> ticks{};  // who × why
        std::array<std::int64_t, 4> walking{};                                         // ticks wanting to walk, by who
        std::array<int, 4> spells{};                                                   // stuck spells (each over kStuckMs), by who
        std::array<std::int64_t, 4> longest_ms{};
        std::unordered_map<std::uint32_t, std::array<std::int64_t, std::size_t(StuckWhy::Count)>> where;  // square (y × 64 + x) → ticks by why
    } stuck;
    bool stuck_watch = false;
    void measure_stuck();
    [[nodiscard]] std::uint8_t collide_mask(const Unit& u) const;
    [[nodiscard]] bool protected_cell(int cx, int cy) const;
    std::int64_t next_wave_ms = 0;
    std::int32_t wave_no = 0;
    std::uint32_t rng = 1;

    std::uint32_t random();
    [[nodiscard]] std::uint64_t state_hash() const;  // [U-592] a cheap fingerprint of the match: the same seed and commands = the same value
    Unit& spawn_unit(Unit u);
    Effect& spawn_fx(Effect e);
    void set_cell(int cx, int cy, Cell c);
    void add_feed(std::string text);
    void recompute_stats(Unit& u);
    void duel_stats(Unit& u, Stats& stats) const;
    void duel_cast(Unit& u, Slot slot);
    void duel_refresh(Unit& u, const Unit& other);
    void duel_hit(Unit& u, Unit& target);
    void duel_step(Unit& u);
    void duel_fill(Unit& u, int amount);
    void duel_takedown(Unit& u);
    bool duel_rise(Unit& u);
    void begin_rise(Unit& u, int ms, int hp);
    [[nodiscard]] int duel_recharge(const Unit& u, std::size_t slot, const SkillDef& d) const;

    // sim_units.cpp
    void step_units();
    void move_towards(Unit& u, std::int32_t tx, std::int32_t ty, std::int32_t speed_sub);
    void follow_path(Unit& u, std::int32_t speed_sub = 0);  // ([U-758] speed_sub 0: its own speed)
    bool next_waypoint(Unit& u);  // [U-333] the Move reached its point: on to the next planned one (false = none left)
    void path_to(Unit& u, std::int32_t tx, std::int32_t ty);
    // [U-579] skill combinations (casting.cpp): the combination this key press completes (1 + index, 0 = none) …
    [[nodiscard]] std::uint8_t combo_pressed(Unit& u, std::uint8_t slot);
    [[nodiscard]] const SkillDef* combo_def(const Unit& u, std::uint8_t combo) const;  // … and its skill
    [[nodiscard]] bool steering(const Unit& u, const SkillDef* d) const;  // [U-402][U-579] u holds the key of the skill d (steer)
    // [U-579][U-621] the key that holds skill d (or the combination cast on it; the last one); u.skill.size() = none
    [[nodiscard]] std::size_t slot_of(const Unit& u, const SkillDef* d) const;
    // [U-582] a unit whose body my path goes around (blocks me, near me, not what I walk to)
    [[nodiscard]] bool body_in_my_way(const Unit& u, const Unit& o, std::int32_t gx, std::int32_t gy) const;
    void stamp_bodies(const Unit& u, std::int32_t gx, std::int32_t gy, std::vector<std::pair<std::uint32_t, std::uint8_t>>& undo);
    std::int32_t move_speed_sub(const Unit& u) const;
    void turn_towards(Unit& u, Dir want);
    void chase_step(Unit& u, const Unit& t);  // [U-724] a minion walks to a free place around the target it cannot reach yet
    // [U-758] walking to a unit out of reach (an attack, a targeted skill) until within `reach` of its centre: straight while the way is
    // clear, else on a path searched again only when needed; never into a wall
    void chase(Unit& u, const Unit& t, std::int64_t reach);
    // [U-758] walking to a point on a path (a monster going home …): searched again when the point moved off the path's end or no headway
    void walk_path_to(Unit& u, std::int32_t x, std::int32_t y, std::int32_t speed_sub);
    static constexpr std::int32_t kHeadwayUnits = 16, kHeadwayMs = 600;
    [[nodiscard]] bool no_headway(const Unit& u) const { return now_ms - u.way_ms > kHeadwayMs; }  // [U-758] walking but not getting on
    // [U-758] the straight way from the unit to (x, y) (units) is clear for its body: the ground (clearance) and, for a champion, the
    // bodies it walks round (body_in_my_way of a walk to gx, gy)
    [[nodiscard]] bool way_clear(const Unit& u, std::int32_t x, std::int32_t y, std::int32_t gx, std::int32_t gy) const;
    [[nodiscard]] int body_cells(const Unit& u) const;  // [U-758] the cells the walking body reaches past its own (the path search's k)
    bool sidestep(Unit& u, std::int32_t tx_sub, std::int32_t ty_sub);  // [U-724] a blocked minion steps aside round the others (true: it did)
    bool walkable_at(const Unit& u, std::int32_t x_sub, std::int32_t y_sub, std::uint8_t drop = 0) const;
    [[nodiscard]] bool keeps_dry(const Unit& u, std::int32_t xs, std::int32_t ys) const;  // [U-651] false: a minion on dry ground would step into water
    void place_on_walkable(Unit& u);
    void place_toward(Unit& u, std::int32_t from_x, std::int32_t from_y);  // [final-sim] a new thing aimed at a point: back toward from (units)
    void resolve_overlaps(Unit& u);  // [X-94] push out of structures / body-blocking units
    void separate_minions();         // [U-299] minions softly keep apart (no stacking, no hard blocking)
    void regen(Unit& u);
    // sim_combat.cpp
    void deal_damage(Unit* src, Unit& dst, std::int32_t points, SubElement sub, bool physical, bool is_auto,
                     const Stats* src_stats = nullptr);
    // after defence: shields, HP, statistics, hit events, death [U-254] (burns come in here directly)
    void apply_hit(Unit* src, Unit& dst, std::int32_t hund, SubElement sub, bool physical, bool is_auto, const Stats* src_stats = nullptr);
    void announce(AnnounceKind k, std::uint32_t a, std::uint32_t b, Team t);
    Unit make_monster(std::string_view name, std::int32_t x_sub, std::int32_t y_sub);  // [U-308]
    // [U-302] index of a monster's name in kMobNameList (0 = not a named monster)
    [[nodiscard]] static std::uint8_t mob_name_id(const Unit& u);
    // [U-302][U-655] what a unit was, for the recap and the kill feed: minion type / champion / monster name id (with its UnitKind)
    [[nodiscard]] static std::uint16_t unit_extra(const Unit& u) {  // ([roster16] uint16: a champion number)
        return std::uint16_t(u.kind == UnitKind::Minion ? int(u.mtype) : u.kind == UnitKind::Champion ? int(u.champ) : mob_name_id(u));
    }
    // [U-264] the element a skill really has now (a non-bender in a magic stance turns physical into magic)
    [[nodiscard]] SubElement skill_sub(const Unit& u, const SkillDef& d) const {
        if (league_combat()) return SubElement::Physical;
        if (u.magic_until > now_ms && d.sub == SubElement::Physical && d.kind != SkillKind::MagicStance) return SubElement(u.magic_sub);
        return d.sub;
    }
    void tick_ignite(Unit& u);
    void blade_cast(Unit& u, Slot slot, Effect e, std::int32_t x, std::int32_t y, std::uint32_t target);
    void blade_hit(Unit& u, Unit& victim, Unit::Edge edge, bool empowered);
    void blade_step(Unit& u);
    [[nodiscard]] Unit::Edge blade_terrain(int x, int y, int search) const;
    void blade_reveal(Unit& u);
    // Each front has one hit list, including where two branches of a wall meet.
    struct BladeWave {
        struct Point { int x, y, arrival_ms; };
        std::uint32_t owner = 0;
        Slot slot = Slot::Q;
        Unit::Edge edge = Unit::Edge::None;
        std::int64_t start = 0;
        int x = 0, y = 0, range = 0, damage = 0, front = 0;
        Dir dir;
        bool burst = false;
        std::vector<std::uint32_t> contacts, exploded;
        std::vector<Point> rim;
        std::size_t next = 0;
    };
    std::vector<BladeWave> blade_waves;
    void step_blade_waves();
    void heal(Unit& u, std::int32_t hundredths, const Unit* from = nullptr);  // [U-484] from = who gives it
    void apply_cc(const Stats& src_stats, std::uint32_t src_id, Unit& dst, StatusKind k, std::int32_t ms,
                  std::int32_t value, SubElement sub = SubElement::Physical, StackRule rule = {});  // ([U-739] its stacking rule)
    bool knock(Unit& dst, std::int32_t from_x, std::int32_t from_y, std::int32_t dist_units, std::uint32_t src_id = 0);  // [U-614] true: a wall stopped it
    static constexpr std::int32_t kKnockSpeed = 1'200;  // [U-368] units / s: a displacement holds the unit dist / speed
    static constexpr std::uint8_t kCcDisplaced = 254;   // [U-368] TakenHit::cc marker for a displacement
    void interrupt(Unit& u, std::uint32_t event);  // [U-337] break the cast / channel if its rules say so
    void update_attack(Unit& u);
    bool follow_target(Unit& u, const Unit* t, bool ok);  // [U-628] remember / walk to the last seen spot; false = this step is done
    void end_target_order(Unit& u);                       // [U-628] the target is gone: back to the attack-move it came from, or idle
    void update_attack_wall(Unit& u);  // [U-393]
    void passive_proc(Unit& u, Unit* target, std::uint8_t trigger, std::int32_t pre_hit_hp = 0);  // [U-416] the champion passive's proc (with its cooldown)
    void fire_auto(Unit& u, Unit& target);
    // [U-765] one autoattack of `a` on `t` after its defences, hundredths of HP, as fire_auto + land_auto + deal_damage would deal it now
    // without crits, dice (a chance block) or on-hit extras (the last-hit marker, the bots' last hits)
    [[nodiscard]] std::int64_t auto_damage_preview(const Unit& a, const Unit& t) const;
    void auto_extras(Unit& u, Unit& primary, std::int32_t dmg, SubElement sub, bool physical, std::int32_t pre_hit_hp = 0);
    // [U-217][U-614] jumps from `from` to up to `count` more enemies within `range` of the last one, each pct % of the one before
    void chain_hits(Unit& u, Unit& from, std::int32_t dmg, int count, std::int32_t range, int pct, SubElement sub, bool physical);
    // ---- [U-614] attacks / states / resources worker (coreB): mechanics/kit.cpp
    [[nodiscard]] const AutoAttackDef& auto_def(const Unit& u) const;  // the autoattack mode in use
    void set_auto_mode(Unit& u, int mode);
    void release_auto(Unit& u, Unit& t, std::int32_t dmg, SubElement sub, bool crit, AttackBonus bonus = {});
    bool land_auto(Unit* u, Unit& t, std::int32_t dmg, SubElement sub, bool physical, bool crit, const Stats* src, AttackBonus bonus = {});
    [[nodiscard]] AttackBonus attack_bonus(const Unit& u, const Unit& t, const SkillDef& d) const;
    void league_attack_bonus(Unit& u, Unit& t, AttackBonus bonus, const Stats* src);
    void add_hit_stack(Unit& source, Unit& target, std::size_t slot, const SkillDef& d);
    void apply_passive_dot(Unit& source, Unit& target, const SkillDef& passive);
    void tick_learned_dots(Unit& target);
    struct PendingHit {
        std::uint32_t owner = 0, target = 0;
        std::int64_t at_ms = 0;
        std::int32_t dmg = 0;
        SubElement sub = SubElement::Physical;
        bool crit = false;
        int followup_pct = 0;
    };
    std::vector<PendingHit> auto_hits_;  // the later hits of split autoattacks
    struct Echo { std::uint32_t src = 0, dst = 0; std::int64_t until = 0; std::int16_t pct = 0; std::int64_t sum = 0; const SkillDef* def = nullptr; SubElement sub = SubElement::Physical; };
    std::vector<Echo> echoes_;           // marks that repeat damage later (SkillDef echo_pct)
    bool echo_pop_ = false;              // (an echo's own damage is not recorded again)
    bool form_command(Unit& u, const Cmd& c);
    void form_step(Unit& u);
    void form_death(Unit& u);
    void form_takedown(Unit& u, const Unit& dead);
    void form_resolve(const Unit& u, Slot s, ResolvedAbility& r) const;
    void finish_possession(Unit& u);
    void arsenal_switch(Unit& u, int cost);
    bool arsenal_cast(Unit& u, Slot s, int x, int y, const ResolvedAbility& r);
    void arsenal_hit(Unit& u, Unit& t, int weapon, int dealt, int power, bool ability);
    std::int64_t credit_xp(Unit& u, std::int64_t xp);
    [[nodiscard]] bool sun_disc_site(const Unit& owner, const Unit& ruin) const;
    bool world_innate_command(Unit& u, const Cmd& c);
    void step_effigy_pose(Unit& u);
    void world_innate_death(Unit& dead);
    void step_world_object(Unit& s);
    [[nodiscard]] bool grove_protects(const Unit* src, const Unit& target) const;
    void tend_grove(Unit& u, Unit& target, bool finishing);
    void release_grove(Unit& u, const Unit& target);
    void step_kit();                     // every tick: split hits, timers of modes
    // ---- [fin-kits] [U-614] (kit.cpp): marks others set off and marks on a side, evolution, ended projectiles, throws
    void mark_set_off(Unit* src, Unit& dst, bool is_auto, DmgFrom from);  // a hit on dst: the marks it sets off (SkillDef mark_trigger, mark_sides)
    void pay_mark(Unit& owner, Unit& dst, const SkillDef& d, int damage = 0);  // a mark set off: its damage and heal
    void put_side_marks(const Unit& owner, const Unit& o, const SkillDef& d);  // side marks (vitals) on o
    bool vital_near(Unit& u, const SkillDef& p);              // a passive's side mark on the nearest enemy champion (false: none near)
    [[nodiscard]] int side_of(const Unit& t, const Unit& from) const;  // the side of t (0 north, 1 east, 2 south, 3 west) from stands on
    void step_evolution(Unit& u);                              // a key evolves (ChampionDef evolved)
    [[nodiscard]] const SkillDef* own_skill(const Unit& u, std::size_t slot) const;  // [final-sim] a key's own skill: evolved, aspects (kit.cpp)
    [[nodiscard]] int evolve_step(const Unit& u, std::size_t slot) const;              // [U-734] 0 not evolved, 1 evolved, 2 / 3 evolved again
    void effect_ended(const Effect& e);                        // a projectile ended: it splits, bounces on
    bool pop_my_skill(Unit& u, const SkillDef& d);             // pop_recast: my waiting blasts go off, my projectiles split (true: any)
    void throw_unit(Unit& u, Unit& o, const Effect& e, std::int32_t x, std::int32_t y, std::int32_t dist);  // CondDo::Throw
    void recall_drops(Unit& u, const Effect& proto, std::int64_t speed);  // SkillDef recall_drops
    void split_bolt(const Effect& e);                          // SkillDef split
    bool count_hit(Unit& u, const Unit* target, std::uint8_t kind);  // count for the passive (0 cast, 1 auto hit, 2 skill hit): true on the N-th
    void empower_autos(Unit& u, const SkillDef& d);                    // the next autoattacks get stronger
    void gain_charge(Unit& u, std::uint8_t why, const SkillDef* by = nullptr);  // a charge comes back (SkillDef charge_on bits; by = the skill that hit)
    void skill_boost(Unit& u, std::size_t slot);           // finish_cast: is this cast empowered (next-skill empowerment, a full own bar, heat)?
    void own_gain(Unit& u, std::int32_t amount);           // the own resource bar fills (ChampionDef own)
    void set_form(Unit& u, bool on);                       // into / out of the second form (ChampionDef form)
    void upgrade_skill(Unit& u, std::size_t slot);         // a skill upgrade bought with the own currency
    [[nodiscard]] bool guarded(const Unit* src, const Unit& dst) const;  // StatusKind::Guard blocks a hit from src
    void cut_bushes(std::int32_t x, std::int32_t y, std::int32_t radius);  // terrain.cpp: bushes there are cut (they grow back)
    void give_gold(Unit& from, Unit& to, const SkillDef& d);  // a skill's gold effect (SkillDef gold_give)
    [[nodiscard]] std::int64_t kept_xp(const Unit& u, std::int64_t shared, std::int64_t solo) const;  // ChampionDef xp_keep_pct
    struct AutoCc { StatusKind kind = StatusKind::Count; std::int32_t ms = 0, val = 0; } next_auto_cc_{};  // an empowered hit's cc (for release_auto)
    // ---- [sec-roles] [U-614] Zaahen-like kit mechanics (kit.cpp)
    void champ_stack_hit(Unit& u, const Unit& target);          // my hit on an enemy champion: a champion stack (SkillDef champ_stacks)
    void champ_stack_pcts(StatPcts& pcts, const Unit& u) const;  // recompute_stats: their % of the stat
    void kit_rise_step(Unit& u);                                // every tick: falling stacks, the rise
    bool kit_rise(Unit& u);                                     // it would die now: an alive revive (revive 3)? (apply_hit)
    [[nodiscard]] std::int32_t lvl_cd(const Unit& u, const SkillDef& d) const;  // the cooldown by my level bracket (lvl_cd_ms)
    void kit_turn(Effect& e);                                   // a returning bolt turns: its cc and pull, the way back's damage
    void kit_leap(Unit& u, const SkillDef& d, std::int32_t x, std::int32_t y);  // a leap to the point (units)
    void kit_skill_hit(const Effect& e, Unit& owner, Unit& o);  // a skill hit: champion stacks, the heal per champion
    // ---- [avl-b2] [U-719] Avatar Legends engine work (legends.cpp): E1 projection, E2 bending loss, E3 puppets, E7 giants
    void legends_step();                                        // every tick: projections, giant forms, lost keys that ran out
    void legends_cast(Unit& u, const SkillDef& d, std::int32_t px, std::int32_t py, std::int32_t dur_ms);  // a cast starts them
    bool legends_command(Unit& u, const Cmd& c);                // a spirit's attack refused, my puppets steered: true = done
    void start_projection(Unit& u, const SkillDef& d, std::int32_t ms);
    void end_projection(Unit& u, bool hit);                     // wake in the body (hit: stunned a moment)
    bool spirit_body_hit(const Unit* src, Unit& body);          // a hit on a left body wakes its spirit; true = nothing more happens
    void take_bending(Unit& o, const Unit& by, const SkillDef& d);  // a key of o loses its bending (SkillDef bend_loss_ms)
    void restore_bending_near(Unit& u, std::int32_t x, std::int32_t y, std::int32_t r);  // an Avatar gives it back (restore_bending)
    // [avl-b5] an area skill's ally effect (SkillDef ally_cc, not a targeted skill's): the allied champion it touches gets it
    // (a Field at every tick; a moving or bursting one once per pass); false = not such a skill / not allowed here
    bool give_ally_cc(const Effect& e, Unit& a);
    [[nodiscard]] std::uint32_t puppet_of(const Unit& p) const;  // its bloodbender (a puppet), else 0
    [[nodiscard]] std::int32_t puppet_value(std::uint32_t by, const Unit& dst, std::int32_t most) const;  // 1 = one more puppet
    bool puppet_step(Unit& p);                                  // a puppet walks / strikes for its bloodbender: true = only that
    void puppets_cast(Unit& u, std::int32_t x, std::int32_t y); // the recast: my puppets cast at the point
    // ---- [avl-b4] [U-719] Avatar Legends batch 4 (legends.cpp): E9 own comet, a mimic of what I saw, absorb, quench, guard, squad cleanse
    [[nodiscard]] SkyState sky_for(const Unit& u) const;        // the sky as it works for u (with its own comet)
    [[nodiscard]] const SkillDef* seen_skill(const Unit& u, const SkillDef& d) const;  // borrow 4: the last skill another champion cast near u
    bool absorb_hit(Unit& dst, std::int32_t hund);              // apply_hit: stored instead of taken? (true = nothing more happens)
    [[nodiscard]] std::int32_t absorbed_part(const Effect& e, const Unit& o) const;  // what a hit of an absorbing skill adds (hundredths)
    void quench_at(const Unit& u, std::int32_t x, std::int32_t y, std::int32_t r);  // enemy projectiles, blasts and zones there are gone
    std::int32_t guard_share(Unit* src, Unit& dst, std::int32_t hund);  // an ally guardian takes its part of the hit: what is left for dst
    bool squad_cleanse(Unit& dst, std::uint32_t src_id, StatusKind k);  // proc 8: an ally's passive cleanses dst of the cc that just landed
    void scent_hit(const Unit& src, Unit& dst);  // [avl-b5] [U-719] a passive's reveal_ms: an enemy champion src hurt is shown to src's team
    // ---- [avl-b6] [U-719] Avatar Legends batch 6 (legends.cpp): E5 passengers
    void board_passengers(Unit& u, const SkillDef& d, std::int32_t ms);  // allies near u get on for ms (SkillDef passengers)
    void passenger_step(Unit& p);                               // every tick: moved with the carrier, flying when it flies; off when over
    void get_off(Unit& p);                                      // a passenger steps down where it is
    void momentum_step(Unit& u, const SkillDef& p);             // every tick: a passive's momentum builds or is lost
    // ---- [U-473] League of Legends mechanics (game/mechanics/lol.cpp): vamp, crits, on-hit, fear
    void lol_after_damage(Unit* src, Unit& dst, std::int32_t hund, bool is_auto, bool physical);
    void lol_on_hit(Unit& u, Unit& target, std::int32_t dmg, SubElement sub, bool physical);
    // ---- [U-589 … U-614] League section worker (lol.cpp)
    void lol_skill_hit(Effect& e, Unit* owner, Unit& o, bool sweet, std::int32_t hp_before);  // a skill hit landed (effects.cpp)
    void lol_execute(Unit* by, Unit& o);
    // a cast's League parts (casting.cpp); false: the cast ends here (e.g. nobody to devour)
    bool lol_cast(Unit& u, const SkillDef& d, Slot slot, std::int32_t px, std::int32_t py, std::uint32_t target, std::int32_t range, std::int32_t dur_ms,
                  std::int32_t dmg);
    void lol_after_cast(Unit& u, const SkillDef& d, std::int32_t from_x, std::int32_t from_y);  // after it acted (a team teleport follows a blink)
    [[nodiscard]] bool lol_recast_ready(const Unit& u, const SkillDef& d) const;  // a recast that needs no cooldown (spit out, pick a card)
    bool lol_recast(Unit& u, const SkillDef& d);                                  // … done
    [[nodiscard]] const char* lol_refuses(const Unit& u, const SkillDef& d) const;  // style_need …
    void lol_finished(Unit& u, std::size_t slot, const SkillDef& cast);                                  // after a cast: a borrowed one-cast skill goes back
    void lol_drop_active(const Unit& source, std::uint32_t payload);
    bool lol_use_active(Unit& u, std::int16_t item, std::int32_t x, std::int32_t y, std::uint32_t target);
    void activate_item_effect(Unit& u, std::int16_t item, std::size_t slot, Unit* enemy, std::int32_t tx, std::int32_t ty);
    void lol_borrow(Unit& u, std::size_t slot, const SkillDef* d, std::int64_t until, bool once);
    void lol_give_back(Unit& u, std::size_t slot);
    void lol_lend_now(Unit& u, std::size_t slot);
    [[nodiscard]] bool lol_bailout(Unit& u);                 // it would die now: saved? (apply_hit)
    void lol_on_death(Unit& dead, Unit*& killer);            // on_kill: what the League mechanics end; the berserk kill's credit
    void lol_takedown(Unit* k, const std::vector<Unit*>& helpers, Unit& dead);
    void lol_step();                                         // every tick
    void lol_items_step(Unit& u);                            // [U-656] low-health shields, income, a burning aura
    void lol_item_hit_taken(Unit& src, Unit& dst, std::int32_t hund, bool is_auto);  // [U-656] damage returned to attackers
    void lol_item_skill_hit(Unit& owner, Unit& o);           // [U-656] skills slow
    void lol_item_cast(Unit& u);                             // [U-656] a skill arms the next autoattack (blade)
    void lol_stacks(Stats& s, const Unit& u) const;          // recompute_stats: permanent stacks
    [[nodiscard]] bool lol_forge_here(const Unit& u) const;  // buying out of the shop (forge_anywhere)
    void lol_picked(const Effect& e, Unit& by);              // my thing on the ground picked up
    void lol_pickups();                                      // [fin-kits] champions' own map pickups (SkillDef pickup_ms): appear, taken
    void lol_proc_self(Unit& u, const SkillDef& p);          // a takedown passive: its own buffs, reset, stacks
    void lol_devour(Unit& eater, Unit& o, const SkillDef& d, std::int32_t ms);
    void lol_hit_taken(Unit* src, Unit& dst, std::int32_t hund, bool is_auto);  // grit, a disguise seen through, style, brittle
    void lol_brittle(const Unit& src, Unit& o, std::int32_t pct, std::int32_t ms);
    void lol_play_card(Unit& u, Unit& target);
    void lol_add_stack(Unit& u, const SkillDef& d);
    bool double_hit_ = false;  // a double hit is being dealt (no third one)
    // ---- [U-694] League section: on-attack effects (lol.cpp). kArm…: what an autoattack's on-attack counting armed for its hit
    static constexpr std::uint8_t kArmDouble = 1, kArmChain = 2, kArmPhantom = 4, kArmBolt = 8;  // (kArmBolt: a bolt's own hit: it sets off nothing)
    std::uint8_t lol_on_attack(Unit& u, Unit& target, std::int32_t dmg, bool crit, const SkillDef* skill);  // an autoattack leaves (skill: one that applies them) → kArm… bits
    void lol_armed_hit(Unit& u, Unit& target, std::int32_t dmg, SubElement sub, bool physical, std::uint8_t arm);  // its hit does what it armed
    std::uint8_t next_auto_arm_ = 0;  // fire_auto → release_auto: the first hit's marks
    std::uint8_t auto_armed_ = 0;     // the marks of the autoattack hit that is landing now (land_auto → lol_on_hit)
    void lol_charm_step(Unit& u, std::int32_t speed);  // [U-605]
    bool driven_step(Unit& u);                          // [U-604][U-606] taunt, fear, panic (charm: League) — movement.cpp
    void lol_step_sleep(Unit& u);  // [U-524]
    [[nodiscard]] bool lol_silenced(const Unit& u) const;
    static void lol_modified_power(Stats& s, const ChampionDef& c);  // [U-482] skill / magic power → ability power
    std::int64_t lol_healing(const Unit& u, std::int64_t hundredths, bool regen = false);  // [U-612] regen: the regen cut, else the healing cut
    void lol_break_shields(Unit* src, Unit& dst);                       // [U-612] shield breaking on a hit
    void lol_credit_cut(Unit& src, int what, std::int64_t hundredths);  // [U-612] 0 healing cut, 1 regen cut, 2 shields broken, 3 by the debuff
    // [U-209][U-612] what an item stat did, credited to the items that give it, split by value_of(item)
    template <class F> void credit_items(Unit& u, std::int64_t amount, F&& value_of) {
        std::int64_t total = 0;
        for (std::int16_t it : u.items) total += it >= 0 ? value_of(kItems[std::size_t(it)]) : 0;
        if (amount > 0 && total > 0)
            for (std::size_t sl = 0; sl < u.items.size(); ++sl)
                if (u.items[sl] >= 0) u.item_impact[sl] += amount * value_of(kItems[std::size_t(u.items[sl])]) / total;
    }
    // [U-484] what a GIVER adds: heal & shield power, self-healing, buff power (from = nullptr: no giver, e.g. regen)
    [[nodiscard]] std::int64_t lol_given_heal(const Unit* from, const Unit& to, std::int64_t hundredths) const;
    [[nodiscard]] std::int32_t lol_given_shield(const Unit* from, std::int32_t hundredths, const Unit* to = nullptr) const;
    [[nodiscard]] std::int32_t lol_buff(const Unit* from, std::int32_t value) const;  // any other buff: × (1 + buff power)  // [U-481] any healing → what lands
    // [U-614][U-764] League: the damage-dealt modifier of src's hits on the raw damage (100 = 1 %); what a flat post-mitigation block takes of a hit
    [[nodiscard]] std::int32_t lol_damage_dealt(const Unit& src) const;
    [[nodiscard]] std::int64_t lol_post_block(std::int64_t hund, std::int64_t block) const;
    // ---- [U-474] own mechanics (game/mechanics/bending_cc.cpp): chi block, disarm, subdue
    [[nodiscard]] bool chi_blocked(const Unit& u, Element el) const;
    [[nodiscard]] SubElement auto_sub(const Unit& u) const;           // what the unit's autoattack is made of
    [[nodiscard]] const char* skill_block_reason(const Unit& u, const SkillDef& d) const;  // nullptr = may cast
    [[nodiscard]] bool auto_allowed(const Unit& u) const;
    // ---- [fin-bending] (mechanics/bending_cc.cpp; the ticks in combat.cpp): [U-59] cold and the roots of bending, [U-614] bleeding
    [[nodiscard]] bool bends(const Unit& u, Element el) const;  // a champion bender of this element (the Avatar: of every one)
    [[nodiscard]] bool bends_metal(const Unit& u) const;        // a metal champion, or a metalbending special picked
    // the bending rules of a status about to land: it may turn into another (k, ms, value change); false = it does not land
    [[nodiscard]] bool bending_cc(const Unit& dst, std::uint32_t src, StatusKind& k, std::int32_t& ms, std::int32_t& value) const;
    void bending_cc_landed(Unit& dst, StatusKind k);  // what it ends when it has landed (cold puts burns out, a burn warms …)
    void warm(Unit& u);                               // fire: the cold statuses and the plant / ice roots end
    void step_dots(Unit& u);                          // frostbite and bleeding: gathered, dealt every 0.5 s
    [[nodiscard]] bool strength_covers(const Unit& u, const SkillDef& d) const;  // [U-314] elemental strength works for this skill
    [[nodiscard]] std::int32_t bend_power(const Unit& u, const SkillDef& d) const;  // [U-314] the heaviest wall it bends (100 = 1.00)
    // [U-247] snow near u (terrain.cpp): −1 none, a snow cloud's index (bending it takes it away), clouds.size() = the ground's snow
    [[nodiscard]] std::ptrdiff_t find_snow(const Unit& u, std::int32_t range) const;
    // ---- [U-476] Dota 2 mechanics (game/mechanics/dota.cpp)
    void dota_attributes(Stats& s, Unit& u, const ChampionDef& d);
    [[nodiscard]] std::int64_t dota_magic_resist(std::int64_t dmg, const Unit& dst) const;
    [[nodiscard]] std::int64_t dota_block(const Unit& dst, std::int64_t dmg);
    void dota_on_hit(Unit& u, Unit& target);
    void dota_dispel(Unit& u, bool strong, bool debuffs);
    // ---- [U-588][U-590] chances, evasions, criticals: ONE system for every section (game/mechanics/chances.cpp)
    [[nodiscard]] bool chance(std::int64_t pct100);  // a roll, 100 = 1 % (0 or less: no roll, never)
    static constexpr std::uint8_t kEvSkill = 1, kEvAuto = 2, kEvElemental = 4, kEvRanged = 8;  // the kind of a hit
    static constexpr std::uint8_t kEvaded = 1, kUntouched = 2;  // evade(): dodged / dodged even though unavoidable
    [[nodiscard]] std::uint8_t evade(const Unit& target, std::uint8_t kind, bool unavoidable);
    [[nodiscard]] bool auto_evaded(Unit& attacker, const Unit& target, SubElement sub, bool ranged);
    // [U-696] Dota-like elevation: does this ranged autoattack miss uphill (rolled now: launch = it leaves now, else it arrives now)
    [[nodiscard]] bool uphill_miss(Unit& attacker, const Unit& target, bool launch);
    // what of a skill hit happens: on = kFx… bits, land_pct = % of the damage that lands; false = dodged, nothing happens
    [[nodiscard]] bool skill_hit_effects(const Effect& e, const Unit* owner, const Unit& o, std::uint8_t& on, std::int32_t& land_pct);
    bool roll_crit(const Unit& u, std::int32_t& dmg, const SkillDef* skill, bool sweet);  // autoattacks: skill = nullptr
    [[nodiscard]] std::int32_t roll_very(const Unit& u, std::int32_t& dmg);  // × very_damage, or 10'000
    bool enemy_cc(const Stats& src, const Unit& dst, StatusKind k, std::int32_t& ms, std::int32_t& value);  // false: dodged
    std::int32_t very_ = 10'000;  // [U-588] the hit being dealt is "very": × this on its CC's duration and strength
    bool unavoid_cc_ = false;     // [U-588] the CC being applied cannot be evaded
    // ---- [U-478] switchable Dota features (dota.cpp)
    [[nodiscard]] bool feature(std::uint16_t f) const { return (cfg.features & allowed_features() & f) != 0; }  // ([U-591] allowed here)
    std::array<std::int64_t, kMaxTeams> glyph_until{}, glyph_ready{};  // (by team_slot)
    [[nodiscard]] std::int32_t buyback_cost(const Unit& u) const;
    void dota_buyback(Unit& u);
    void dota_glyph(Unit& u);
    void dota_talent(Unit& u, int tier, int side);
    [[nodiscard]] std::uint8_t talent_picks(const Unit& u) const;  // [U-732] its picked talents (talent_bits) where talents are on, else 0
    void bot_talents(Unit& u);                                      // [U-732] a bot picks its due talents (before it spends its skill points)
    void dota_neutral_drop(Unit& killer, const Unit& monster);
    // ---- [U-656][U-657] worker items-dota: Dota-like shop, couriers, things on the ground, runes, item passives (dota.cpp)
    std::vector<Pickup> pickups;
    std::vector<Courier> couriers;
    // ---- [U-710] fountains (mechanics/fountains.cpp; the sections' own: lol.cpp, dota.cpp, smite_rules.cpp)
    std::vector<FountainSpirit> spirits;
    [[nodiscard]] static FountainKind fountain_kind();  // (the client asks too: the allow lists)
    [[nodiscard]] std::int32_t fountain_reach(Team t, std::int32_t want) const;  // units: never as far as the own nexus's attackers
    [[nodiscard]] std::int32_t spirit_speed() const;                             // its base move speed (units / s)
    [[nodiscard]] static std::int32_t spirit_hit_radius();                       // its hit area round the main target (units; the client draws it)
    [[nodiscard]] bool fountain_foe(const Unit& o, Team t) const;               // an enemy of team t a fountain acts on
    [[nodiscard]] Unit* fountain_nearest(Team t, std::int64_t range);           // … the nearest it sees within range (edge)
    void step_fountains();
    void step_spirit(FountainSpirit& s);
    void spirit_strike(FountainSpirit& s, Unit& body, Unit& target);
    void fountain_hit(Unit* src, Unit& dst, std::int32_t points, SubElement sub, bool physical, std::uint8_t dtype, bool is_auto = false);
    void fountain_regen(const Unit& u, std::int64_t& hp, std::int64_t& res) const;  // per second, hundredths: the own fountain's heal
    // [U-742] the homeguard part (fountains.cpp): its move speed bonus now (hundredths of %), the step that grants it in the fountain, its
    // end on a hit dealt or taken, the Deathguard on a respawn
    [[nodiscard]] std::int32_t homeguard_pct(const Unit& u) const;
    void homeguard_step(Unit& u);
    void homeguard_hit(Unit& a, Unit& b);
    void homeguard_respawn(Unit& u);
    void lol_fountain();
    [[nodiscard]] bool lol_fountain_regen(const Unit& u, std::int64_t& hp, std::int64_t& res) const;
    void dota_fountain();
    [[nodiscard]] bool dota_fountain_regen(const Unit& u, std::int64_t& hp, std::int64_t& res) const;
    std::vector<std::pair<std::uint32_t, std::pair<std::int32_t, std::int64_t>>> dota_fountain_stacks_;  // [U-710] unit, (hits, until)
    void smite_fountain();
    [[nodiscard]] bool smite_fountain_regen(const Unit& u, std::int64_t& hp, std::int64_t& res) const;
    std::array<std::int64_t, kMaxTeams> fountain_next_ms_{};  // [U-710] a section fountain's next shot / tick (by team_slot)
    std::array<std::int32_t, kMaxTeams> fountain_danger_{};   // [U-710] how far round each team's fountain it hurts (units; 0: it does not)
    [[nodiscard]] bool in_enemy_fountain(Team mine, std::int64_t x, std::int64_t y, std::int64_t margin = 0) const;  // (the bots keep out)
    std::uint32_t next_pickup_id = 1;
    std::array<std::int64_t, 3> rune_next_ms{};  // the next power / bounty / wisdom runes (0 = not counted yet)
    std::array<std::array<std::uint8_t, 5>, kMaxTeams> neutral_drops{};  // Dota-like neutral items dropped per team (team_slot) and tier
    [[nodiscard]] bool in_secret_shop(const Unit& u) const;
    [[nodiscard]] static int bag_slot(const Bag& bag, const ItemDef& d);  // where a new item goes (boots / special / 1…8; −1 = full)
    void put_in_bag(Unit& u, int slot, std::int16_t item, std::uint8_t charges);
    bool stack_charges(Unit& u, int item, int count = -1);                     // a charged item already in the bag: its charges grow (true = done)
    bool to_stash(Unit& u, int item);                          // bought away from the shop: into the stash (false = it is full)
    void dota_courier_cmd(Unit& u, std::uint8_t what);
    void step_couriers();
    void dota_drop_item(Unit& u, int slot, std::int32_t x, std::int32_t y, std::uint32_t ally = 0);
    void dota_pick_up(Unit& u, std::uint32_t id);              // within reach: take it now
    void drop_pickup(std::uint8_t kind, std::int16_t what, std::uint8_t charges, std::int32_t x, std::int32_t y);
    void step_runes();
    void take_rune(Unit& u, RuneKind k);
    bool dota_use_item(Unit& u, int slot, const ItemDef& d, std::int32_t x, std::int32_t y, std::uint32_t target);  // the Dota-like actives
    void dota_item_stats(Unit& u, Stats& s, StatPcts& pcts);   // switched / used-up items, the stacking rules (recompute_stats)
    void dota_item_on_hit(Unit& u, Unit& target, std::int32_t dmg);  // autoattack passives
    std::int32_t dota_item_hurt(Unit& dst, Unit* src, std::int32_t hund, bool physical);  // ([sec-dota] physical: the hit's kind)  // damage taken (hundredths): returns, barriers, the auto shield → what is left
    void dota_champion_died(Unit& dead);                       // urns gain charges, items that fall where it died
    bool cast_item_skill(Unit& u, const SkillDef& k, std::int32_t x, std::int32_t y, std::uint32_t target);  // false = refused
    void step_dota_items(Unit& u);                             // auras, regeneration, charges over time
    [[nodiscard]] int item_with_passive(const Unit& u, ItemPassive p) const;  // the bag slot whose item has it strongest (−1: none)
    // ---- [U-614] Dota-like / Smite-like sections (worker dota): dota.cpp, smite.cpp
    [[nodiscard]] bool keystone_on(const Unit& u, KeystoneId k) const;  // the keystone works (has it, not under Break)
    void step_dota();                                                    // break, steals, multicasts, attaching, auras, wards
    bool dota_on_cast(Unit& u, const SkillDef& d, Slot slot, std::int32_t x, std::int32_t y, std::uint32_t target);  // finish_cast: true = the cast was only a detach
    void dota_roll(const SkillDef& d, std::int32_t& dmg, std::int32_t& cc_ms);  // random damage / crowd-control time of a cast
    [[nodiscard]] const SkillDef::Cond* dota_roll_row(const SkillDef& d);  // the "random" condition row a cast rolled (nullptr = none)
    const SkillDef::Cond* roll_pick_ = nullptr;                          // … for the skill being cast now
    void dota_skill_hit(Unit& owner, Unit& o, const SkillDef& d);        // a skill hit: stealing, mana burn
    bool dota_steal_key(Unit& u, std::uint8_t slot);                     // a key pressed while picking a skill to steal: true = used
    void dota_steal(Unit& u, Unit& from, const SkillDef* skill, const SkillDef& by);
    void dota_steal_end(Unit& u);
    void dota_attach_end(Unit& u);
    // [U-695] D10: the immunity family in ONE place — what Invulnerable, Stasis, spell immunity (immune_until + DebuffImmune), Ethereal and
    // Undying stop (SpellShield eats a whole skill: effects.cpp). The status kinds stay for the HUD; every check asks here (combat.cpp).
    enum class Block : std::uint8_t {
        AnyDamage,       // no damage of any type, burns too (Invulnerable, Stasis)
        MagicDamage,     // an enemy's elemental / arcane skill damage (spell immunity)
        PhysicalDamage,  // physical damage (Ethereal, Mech::Ethereal)
        EnemyTarget,     // an enemy's targeted skill (spell immunity)
        Cc,              // this crowd control / debuff (Stasis lets nothing else land; DebuffImmune by its groups)
        Death,           // an execute (Invulnerable, Undying, Stasis)
    };
    [[nodiscard]] bool blocks_effect(const Unit& dst, Block what, bool by_enemy = true, StatusKind cc = StatusKind::Count) const;
    void dota_share_heal(Unit& u, std::int64_t hundredths);             // attached: a part of my healing goes to the ally too
    bool dota_aegis(Unit& dead);                                         // dying with the extra life: back where it fell
    void smite_hard_cc(Unit& dst, StatusKind k);                         // a hard CC landed: the immunity window starts
    [[nodiscard]] bool smite_cc_immune(const Unit& dst, StatusKind k) const;
    [[nodiscard]] std::int32_t smite_progression(Unit& u);               // the % of this autoattack in its progression chain
    [[nodiscard]] std::int64_t smite_pierce(const Stats& attacker, std::int64_t def) const;  // [U-657] penetration on a physical defence
    void smite_evolve(Unit& u);                                          // [U-657] items that reached their level / stacks turn into the next one
    void dota_spell_immunity(Unit& u, std::int32_t ms, std::int32_t less_ms, std::int32_t min_ms);  // each use shorter
    // [U-478] attacking / casting ends invisibility ([sec-vision] and camouflage, stealth.cpp; why: kStealthKeepCasts a cast, kStealthKeepAutos
    // an autoattack — a skill's stealth that keeps through it stays)
    void reveal(Unit& u, std::uint8_t why = 0);
    // ---- [sec-vision] [U-688][U-693] vision and stealth, core (mechanics/stealth.cpp): true sight, camouflage, the shimmer, wards
    // a ward of `w` (WardId) at x / y (units): sight / true sight / life < 0 = the ward's own (a skill's ward gives its own numbers)
    // ([U-695] limit ≥ 0: a rule's limit instead of the WardDef's; team_limit: it counts the team's wards of this kind, not the player's group)
    void place_ward(Unit& owner, std::int32_t x, std::int32_t y, WardId w, std::int32_t sight = -1, std::int32_t true_sight = -1, std::int32_t life_ms = -1,
                    std::int32_t limit = -1, bool team_limit = false);
    [[nodiscard]] bool true_sighted(Team t, const Unit& u) const;   // a true-sight source of team t that shows u is near it
    [[nodiscard]] std::int32_t true_sight_of(const Unit& u) const;  // [U-614] items / stats, a detection skill, a ward, a turret (rule value)
    [[nodiscard]] std::uint8_t sees_of(const Unit& u) const;        // what that true sight shows (kSee… bits)
    [[nodiscard]] std::uint8_t hidden_as(const Unit& u) const;      // what kind of hidden thing u is: kSeeHidden / kSeeCamo / kSeeWards / kSeeTraps (0: none)
    [[nodiscard]] bool stealthed(const Unit& u) const;              // invisible or camouflaged now (not vanished)
    [[nodiscard]] bool in_sight(Team t, const Unit& u) const;       // [U-140] a point of its hitbox on a cell team t sees
    [[nodiscard]] bool camo_spotted(Team t, const Unit& u) const;   // a camouflaged u: an enemy champion of t within its radius
    // what team t gets of a unit it does not see: 0 nothing, 1 its shimmer (hit while hidden: where it is), 2 a silhouette (obscured)
    [[nodiscard]] std::uint8_t ghost_to(Team t, const Unit& u) const;
    void ripple(Unit& dst, const Unit* src);  // a hit on a hidden unit: it shimmers (the rule value shimmer_ms)
    [[nodiscard]] std::int32_t average_level() const;  // of every champion in the match (ward lives, trinket recharges)
    [[nodiscard]] WardEra ward_era() const;            // [U-693] the rule value ward_era
    void step_stealth();                               // every tick: arming, disabling, regeneration, camouflage, a skill's stealth, the vision score
    void ward_killed(Unit* k, Unit& ward);             // a ward died: its bounty, XP, the vision score of its killer
    void stealth_from(Unit& u, const SkillDef& d, std::int32_t ms);  // a skill's stealth starts (SkillDef stealth)
    void veil_step(const Effect& field);               // an ally camouflage field (SkillDef veil): its allies inside
    void sync_orb_guard(Effect& orb, const Unit* owner);
    void grant_mobility_shield(Unit& caster, const SkillDef& d, Slot slot, std::uint32_t target);
    bool ally_cast(Unit& u, const SkillDef& d, std::uint32_t target);  // a point-and-click skill on an ally: its ally effect (true: the cast ends)
    void attack_reveal(Unit& u, const Unit& target);   // League: a champion attacked a champion from fog / a bush (lol_vision.cpp) …
    bool dota_caster_vision(Unit& u, const Unit& target);  // … [U-695] Dota-like: any attack on an enemy shows the attacker (dota_world.cpp)
    bool sweep(Unit& u, const ItemDef& d, std::int32_t x, std::int32_t y);  // a sweeper / an elixir of sight (lol_vision.cpp)
    void trinket_step(Unit& u);                        // trinket charges come back (lol_vision.cpp)
    void trap_limit(const Unit& owner, const SkillDef& d);  // a trap skill at its limit: the oldest goes (stealth.cpp)
    bool bot_vision(Unit& u);                          // a bot's wards, trinkets, sweepers, enemy wards, ally casts (lol_vision.cpp; true: it acted)
    void add_glow(std::int32_t x, std::int32_t y, std::int32_t radius, std::uint8_t strength, std::int64_t ms);  // [U-514]
    void attack_on_the_move(Unit& u);
    void start_cast(Unit& u, const Order& o);
    void finish_cast(Unit& u);
    // [U-581][U-654] casting out of range (casting.cpp): how far from me the aimed point of the cast `o` may lie (the cast it
    // will be: a multicast's stage, a combination on its key; 0 = it aims at no point) …
    [[nodiscard]] std::int64_t aim_range(Unit& u, const Order& o);
    bool walk_into_range(Unit& u, std::int16_t bits, const Order& o);  // … the player's kCastWalkIn bit: true = walking there first
    // the cast starts now ([U-456] a free cast inside a running one keeps that one); false = another cast runs: it waits
    bool cast_order(Unit& u, const Order& o);
    [[nodiscard]] std::int32_t item_range(const Unit& u, int slot) const;  // [U-654] (economy.cpp) how near the item's active acts (0 = anywhere / on me)
    // [U-621] cooldown refunds / resets (casting.cpp): pct % of what is left + ms off one key …
    void refund_cooldown(Unit& u, std::size_t slot, std::int32_t pct, std::int32_t ms, std::int32_t floor_ms = 0);
    void cd_reset(Unit& u, const SkillDef& d, std::size_t own_slot, std::size_t exclude_slot = std::size_t(Slot::Count));
    void skill_hit_resets(Unit& owner, const SkillDef& d, const Unit& target);  // … checked on its hit
    // ---- [U-602][U-607][U-603] conditions, scaling, marked ground (mechanics/conditions.cpp)
    std::vector<GroundMark> ground_marks;
    // does the row's condition pass (before its `negate`)? t = the target (nullptr: none), e = the skill's effect (OverGround
    // in flight), px / py = the point for ground conditions without a target (units)
    [[nodiscard]] bool cond_passes(const SkillDef::Cond& c, const Unit& me, const Unit* t, const Effect* e, std::int32_t px, std::int32_t py) const;
    [[nodiscard]] bool sky_is(int what) const;  // SkyIs (also the needs Night / Day and full_moon_only)
    // my marked ground `id` (0 = any of mine) under (x, y), or nearest to it within `reach` (−1: under it only)
    [[nodiscard]] const GroundMark* my_ground(const Unit& me, int id, std::int32_t x, std::int32_t y, std::int32_t reach = -1) const;
    void leave_ground_mark(const Unit& u, const SkillDef& d, std::int32_t x, std::int32_t y, std::int32_t radius, int rank, int dur_pct);
    void step_ground_marks();
    // a cast-time row: passes for the cast aimed at (tx, ty) within `range`? to_x / to_y: where the thing that passes is
    bool cast_cond(const SkillDef::Cond& c, const Unit& u, std::int32_t tx, std::int32_t ty, std::int64_t range, std::uint32_t target,
                   std::int32_t* to_x = nullptr, std::int32_t* to_y = nullptr, std::uint32_t* who = nullptr, bool protect_mark = false) const;
    [[nodiscard]] std::string_view cond_refuses(const Unit& u, const SkillDef& d, bool recast, Slot slot = Slot::Count) const;  // CondDo::Refuse / Recast ("" = may cast)
    // the hit-time rows for the target t of e (checked BEFORE the hit) + the scaling
    struct CondHit { std::int32_t dmg_pct = 0, cc_time_pct = 0, knock = 0, cc_val = -1; StatusKind cc = StatusKind::Count; bool cc_set = false, reset = false; };
    [[nodiscard]] CondHit cond_hit(const Effect& e, const Unit& me, const Unit& t) const;
    std::uint8_t cond_depth_ = 0;  // CondDo::Skill casts another skill: at most one level deep
    bool guarding_ = false;        // [avl-b4] [U-719] a guardian's part of a hit is being dealt (it is never shared again)
    void cond_flight(Effect& e);                                 // CondDo::Speed / Size as a moving skill passes the ground
    // [U-607] + % damage; [fin-kits] waited_ms: how long the skill waited (ScaleBy::Waited)
    [[nodiscard]] std::int32_t scale_pct(const SkillDef& d, const Unit& me, const Unit& t, std::int64_t waited_ms = 0) const;
    void note_hit(Unit& t, std::uint32_t from, std::uint8_t key);  // [U-602] remember a hit (Unit::recent_hits)
    [[nodiscard]] int recent_hits_from(const Unit& t, std::uint32_t from, int key = -1) const;  // −1 any key
    [[nodiscard]] int effect_targets(const Effect& e) const;  // [U-614] CondIf::Alone: the enemies e hit + the ones it touches now
    void cast_skill(Unit& u, Slot slot, std::int32_t tx, std::int32_t ty, std::uint32_t target, bool copied = false);
    void step_effects();
    void step_storms();                    // [U-562] natural lightning in the map's stormy places
    std::vector<std::int64_t> storm_next_;  // when each place (and its mirror) strikes next
    void step_eruptions();                 // [U-638] the map's volcanoes erupt now and then
    std::vector<std::int64_t> erupt_next_;  // when each volcano (and its mirror) erupts next
    std::int64_t erupt_every_ms_ = 0;       // (the map's rule; 0 = no eruptions)
    void discharge_field(Effect& e);
    void effect_hits(Effect& e);
    // [U-739] another area (Field) of the same skill also on o: by the skill's stacking rule (table kStackArea) only one of them hits
    [[nodiscard]] bool area_hits(const Effect& e, const Unit& o) const;
    [[nodiscard]] bool stops_at(const Effect& e, const Unit& o) const;  // [U-312] a bolt / boulder that hit o ends there
    // ---- [U-658] lava hurts everyone it touches: its caster and allies too (the rule value lava_friendly_pct)
    [[nodiscard]] std::int32_t own_lava_pct(std::uint32_t maker) const;    // the % (hundredths) for the maker's own team
    [[nodiscard]] bool lava_hurts_own(const Effect& e, const Unit& o) const;  // e is lava of o's own team that hurts o
    void lava_on_own(const Effect& e, Unit* owner, Unit& o);                 // its damage and burn on o (nobody's kill)
    void effect_interactions(Effect& e, std::size_t i);  // mechanics/interactions.cpp
    // ---- [U-640] combined abilities (mechanics/interactions.cpp, core/combos.hpp)
    // a and b (own or ally skills) meet at x, y: the rule that fits joins them (false: none fits)
    bool mix_meet(Effect& a, Effect& b, std::int32_t x, std::int32_t y);
    void mix_same_target(Effect& e, const Unit& o);  // e hits o: skills that hit o within kMixWindowMs meet e (before the damage)
    void mix_clash(Effect& a, Effect& b);            // enemy skills that meet (kClashRules)
    void cast_mix_outcomes();                        // the unique outcomes found this tick (after the effect loop)
    struct MixHit {
        std::uint32_t unit = 0, fx = 0, owner = 0;
        Team team = Team::Neutral;
        const SkillDef* def = nullptr;
        SubElement sub{};
        std::int64_t ms = 0;
        std::uint32_t mix = 0;  // its combination then (kept up to date when it joins)
        std::uint8_t mix_n = 0;
        MixLevel mix_lv = MixLevel::Minimal;
        const MixRule* mix_rule = nullptr;
    };
    std::vector<MixHit> mix_hits_;                   // skill hits of the last kMixWindowMs (same target)
    struct MixOut { std::uint32_t owner = 0; const SkillDef* def = nullptr; std::uint8_t slot = 1; std::int32_t x = 0, y = 0; Dir dir; };
    std::vector<MixOut> mix_outs_;
    // [U-734] skills made of parts (casting.cpp): each part waits for its time after the cast of its key's skill (ChampionDef parts)
    struct PartCast {
        std::uint32_t owner = 0, target = 0;
        std::uint8_t part = 0, slot = 0;
        std::int64_t at_ms = 0;
        std::int32_t x = 0, y = 0, from_x = 0, from_y = 0;  // the aimed point; where the caster stood
    };
    std::vector<PartCast> part_casts_;
    void queue_parts(Unit& u, Slot s);  // finish_cast: the parts of the skill on this key wait for their time
    void cast_parts();                  // each tick (after the effects): the parts whose time came
    std::uint32_t next_mix_ = 1;
    bool cast_at_ = false;                           // cast_skill from (cast_at_x_, cast_at_y_), not from the caster
    std::int32_t cast_at_x_ = 0, cast_at_y_ = 0;
    // [X-58] the units in the shallow water connected to o's cell (not o, not flying, not of team `not_of`); none off water
    [[nodiscard]] std::vector<Unit*> in_linked_water(const Unit& o, Team not_of);
    void on_kill(Unit* killer, Unit& dead, bool own_lava = false);  // ([U-658] own lava: killer = its maker, nobody's kill)
    // sim_terrain.cpp
    // [U-288] walls with HP
    std::unordered_map<std::uint32_t, WallCell> walls;  // key = y × kGridSize + x
    bool cell_public_ = false;                           // set_cell: the change is public (by time / destruction)
    Team cell_team_ = Team::Neutral;                     // [U-436] set_cell: this team made it → its map shows it at once
    void add_wall_cell(int cx, int cy, Wall kind);
    void damage_wall(int cx, int cy, std::int32_t amount, Dir from = {});  // ≤ 0 HP → the cell falls (public)
    std::vector<WallBreak> wall_breaks;  // [U-341] the last second of falling wall pieces (for the animation)
    // hit on a wall cell by an effect: damage by element + the owner's wall stats
    void hit_wall(Effect& e, const Unit* owner, int cx, int cy);
    // casting next to a wall that feeds this skill: +15 % damage, the wall loses HP. Returns the bonus %.
    int draw_from_wall(const Unit& u, SubElement sub);
    [[nodiscard]] int draw_from_ground(const Unit& u, SubElement sub) const;  // [U-638] mud skills by mud, lava skills by lava: the bonus %
    void raise_wall(std::int32_t x, std::int32_t y, Dir along, std::int32_t length, Wall kind, std::int32_t life_ms,
                    Team by_team, bool earthbending, const WallSpec& ws = {});
    void raise_ring(std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t life_ms, Team by_team,
                    Wall kind = Wall::Stone, const WallSpec& ws = {});
    // [U-380] one segment (100 long, ws.thick wide, centred at x / y); units that fit on it are lifted on top
    void raise_segment(std::int32_t x, std::int32_t y, Dir along, Wall kind, std::int32_t life_ms, Team by_team, bool earthbending,
                       const WallSpec& ws);
    std::unordered_map<std::uint32_t, WallSeg> segs;  // [U-380]
    std::uint32_t next_seg_ = 1;
    void raise_pillar(std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t life_ms, Team by_team);
    void lava_pool(std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t life_ms, std::uint32_t maker);  // ([U-658] whose lava)
    [[nodiscard]] LavaCell lava_cell(const Unit& u, int cx, int cy) const;  // [U-658]
    void steam_cloud(std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t life_ms);
    void freeze_water(std::int32_t x, std::int32_t y, std::int32_t radius, std::int32_t life_ms);  // [U-188] water → ice floor
    void burn_cell(int cx, int cy, bool down = false);  // [U-679] down: burnt at once (lava), else it burns in stages ([U-741] it catches first)
    void ignite_tree(int cx, int cy);                    // [U-741] a standing tree burns now (its catching ended)
    void fire_out(int cx, int cy);                       // [U-741] the smoke, light and embers of the fire on that cell are gone
    void douse_trees(const Effect& e);                   // [U-679] water on burning trees puts them out ([U-741] and on catching ones)
    void follow_drawn(Effect& e, Unit& by);  // [U-686] a drawn skill's head this tick (effects.cpp)
    void step_terrain();
    std::vector<std::pair<int, int>> earth_events;  // [U-142] where earth was bent this tick (cells)
    std::vector<Team> earth_event_team;
    // sim_match.cpp
    void setup_match(bool legacy_epics);
    void spawn_structures();  // mobs/structures.cpp
    void spawn_jungle(bool legacy_epics);      // mobs/jungle.cpp
    void step_match();
    void spawn_wave();
    void step_minion(Unit& u);
    [[nodiscard]] rules::MinionPriority minion_priority(const Unit& me, const Unit& enemy) const;
    [[nodiscard]] int minion_rank(const Unit& me, const Unit& enemy) const;  // [U-742] … in the minions part's order (minion.priority)
    [[nodiscard]] bool siege_wave(int n) const;                             // [U-742] wave n brings a siege minion (minion.*, the map's)
    void step_turret(Unit& u);
    void step_monster(Unit& u);
    struct CampGroup {
        std::vector<std::uint32_t> members;
        std::vector<std::pair<std::uint32_t, std::int64_t>> attackers;
        std::uint32_t focus = 0;
        std::int64_t outside_ms = -1;
    };
    std::vector<CampGroup> camp_groups;
    void join_camp(Unit& u);
    void camp_focus(Unit& u, const Unit* attacker = nullptr);
    std::int64_t give_xp(Unit& u, std::int64_t xp);  // returns XP really gained (sky boosts)
    void level_up(Unit& u, Slot s);
    void respawn(Unit& u);
    void buy(Unit& u, int item);
    // [final-sim] (economy.cpp); [sec-roles] second: a second "only one" item may go into the role quest slot (a finished Lotus Keeper)
    [[nodiscard]] std::string carry_limit(const Unit& u, int item, const std::array<bool, kItemSlots>& used, bool second = false) const;
    void shop_step(Unit& u, const std::function<void()>& act);  // [U-619] run a buy / sell and log it for the undo
    void undo_shop(Unit& u);
    // [U-745] the shop like League's (economy.cpp): where I may shop (ShopAt bits), buying what I can afford of an item (the whole, else
    // its parts), selling, what selling a bag slot pays now (−1: not here / never; `why`), whether my undo history still holds
    [[nodiscard]] std::uint8_t shop_places(const Unit& u) const;
    void buy_parts(Unit& u, int item);
    void sell(Unit& u, int slot);
    [[nodiscard]] std::int32_t sell_value(const Unit& u, int slot, std::string_view* why = nullptr) const;
    [[nodiscard]] bool shop_log_ok(const Unit& u) const;
    void use_item(Unit& u, int slot, std::int32_t target_x = 0, std::int32_t target_y = 0, std::uint32_t target = 0);
    // [U-656][U-657] the item effects every item set shares (economy.cpp; each item only where its own section allows it)
    void item_stack_event(Unit& u, std::uint8_t on);            // a hit (1) / kill (2) / champion takedown (4): item stacks grow
    void item_stack_stats(Stats& s, const Unit& u) const;       // recompute_stats: stat per stack
    void items_step(Unit& u);                                   // every tick: a potion's heal / mana over time, stacks over time (3)
    void items_on_death(Unit& dead);                            // a potion's heal / mana ends, stack_reset stacks are lost
    void use_item_data(Unit& u, const ItemDef& d, std::size_t slot, std::int32_t tx, std::int32_t ty);  // ItemActive::Use
    void item_blink(Unit& u, std::int32_t tx, std::int32_t ty, std::int32_t range);  // to the farthest free spot toward the cursor
    // sim_senses.cpp
    void step_vision(int only_team = -1);  // −1 = every team
    void step_senses();
    void step_lights();
    // bots.cpp
    void step_bot(Unit& u);
    void bot_level_up(Unit& u);     // [U-752] a bot spends its skill points (its level's order)
    bool bot_mode_plan(Unit& u);    // [U-691] [sec-modes] (ai/bot_modes.cpp) once a second: offers, ready, brawlers, pups, a mode goal
    bool bot_mode_urgent(Unit& u);  // before the rest: the Circle of Flame, the Star Well, a lotus
    bool bot_mode_goal(Unit& u);    // walking to the mode goal and holding it
    // ---- [fin-sections] sections worker: summoner spells (world.cpp), scepter skills, couriers and shrines (dota.cpp), Smite deployables
    // and objective buffs (smite.cpp)
    bool cast_summoner(Unit& u, const SkillDef& d, Slot slot, std::int32_t tx, std::int32_t ty, std::uint32_t target);  // [U-575] false: the usual cast goes on
    bool bot_summoners(Unit& u);                                           // [U-575] a bot's summoner spells (true: it used one)
    [[nodiscard]] std::pair<int, int> bot_summoner_picks(const ChampionDef& c) const;  // [U-575] Flash-like + one that fits the role
    [[nodiscard]] std::pair<int, int> bot_special_picks(const ChampionDef& c) const;   // [final-sim] two element specials by class (bots.cpp)
    void scepter_skills(Unit& u);                                          // [U-657] recompute_stats: a scepter replaces / adds a skill
    void section_stats(const Unit& u, Stats& s, StatPcts& pcts) const;     // recompute_stats, end of step 2: item sets, per-item passives
    void step_sections();                                                  // every tick: shrines, deployables (World::step)
    void step_still(Unit& u);                                              // a still object stays where it was put (movement.cpp)
    void courier_body(Courier& c, Unit& owner);                            // [U-657] (dota.cpp) its body: made, followed, killed
    bool shrines_made_ = false;
    void step_shrines();                                                   // [U-657] Dota-like shrines (dota.cpp)
    void place_deployable(Unit& u, const ItemDef& d, std::int32_t x, std::int32_t y);  // [U-614] Smite-like deployables (smite.cpp)
    void step_deployables();
    void smite_objective_buff(Team t, const Unit& boss);                   // [U-614] Smite-like objective buffs (smite.cpp)
    // ---- [U-689][U-693] [sec-epic] League-like objectives (mechanics/lol_objectives.cpp; the numbers: mobs/objectives.hpp)
    struct ObjTeam {
        std::array<std::uint8_t, 6> drakes{};   // drakes taken per kind (DrakeKind); the single Dragon of the old eras counts as Ember
        std::uint8_t drake_total = 0;           // all drakes taken (the five stacks of 2015: min(5, this))
        std::int64_t aspect_until = 0;          // 2015: the fifth stack's Aspect of the Dragon lasts until then
        std::uint8_t soul = kNoKind;            // the soul's kind
        std::uint8_t elders = 0, barons = 0, heralds = 0, grubs = 0;  // taken (grubs = Touch of the Gloom stacks)
        bool hunger = false;                    // Hunger of the Gloom
        std::int32_t petals = 0;                // Crimson Petals (Atakhan's roses)
        std::uint8_t crown = 0;                 // Atakhan taken: 1 Crown of Ravaging (Ruinous), 2 Borrowed Life (Voracious), 3 purified (Thornbound)
        std::int64_t wrath_until = 0;           // the Web Mother's buff (its minions empowered) until then
        std::int64_t gap_since = -1;            // objective bounties: the team fell behind the line then (−1: it is not) …
        bool bounty = false;                    // … its bounties are on …
        std::int32_t bounty_pct = 0;            // … + this % on the base
        bool operator==(const ObjTeam&) const = default;
    };
    // a zone of the rift / a shrine (kind 1 a Gale zone, 2 a Tide Shrine: its team's champions crossing it get faster)
    struct ObjZone { std::uint8_t kind = 0; Team team = Team::Neutral; std::int32_t x = 0, y = 0, r = 0; std::int64_t until = 0; };
    struct ObjVision { Team team = Team::Neutral; std::int32_t x = 0, y = 0, sight = 0; std::int64_t until = 0; };  // a team sees there
    // later: 1 an Elder execute (dst), 2 a blessed ground's blast (x, y), 3 a gate's dash ends (dst at x, y)
    struct ObjLater { std::uint8_t kind = 0; std::uint32_t src = 0, dst = 0; std::int32_t x = 0, y = 0; std::int64_t at = 0; Team team = Team::Neutral; };
    struct ObjBurn { std::uint32_t dst = 0, src = 0; std::int64_t until = 0, next = 0; std::int32_t per = 0; };  // Touch: a structure burns
    struct ObjState {
        bool on = false;                        // the system runs in this match (Mech::Objectives, an era, the map's slots)
        std::array<ObjTeam, 2> team{};
        std::array<CellPt, std::size_t(ObjSlot::Count)> slot{};  // the map's slots ({−1, −1}: none)
        std::uint8_t picked = 0, rift = kNoKind, next_kind = kNoKind, last_kind = kNoKind;  // the drake line
        std::array<std::uint8_t, 6> spawned{};  // drakes spawned per kind (cap_per_kind)
        std::int64_t rift_ms = -1;              // the rift formed then
        bool elder_phase = false;               // the pit holds the Elder now
        std::uint8_t baron_form = 0;            // 1 + the Great Gloom's form (0: not chosen yet)
        std::uint8_t herald_spawns = 0;
        std::array<std::int64_t, std::size_t(ObjKind::Count)> next{};  // the next spawn of each objective (−1: none planned)
        std::array<std::int64_t, 2> score{};    // Atakhan: the top / bottom half's score until it decides
        std::uint8_t atakhan_side = 255, atakhan_form = 0;  // 0 top, 1 bottom; 1 Voracious, 2 Ruinous, 3 Thornbound
        std::int64_t next_cinder = 0, next_tick = 0;
        std::vector<ObjZone> zones;
        std::vector<ObjVision> vision;
        std::vector<ObjLater> later;
        std::vector<ObjBurn> burns;
    };
    ObjState obj_;
    [[nodiscard]] const EpicConf& epic() const;                    // the numbers of this map and game version (cached)
    [[nodiscard]] std::int64_t ek(EpicKey k) const { return epic()[k]; }
    void obj_setup();                                              // spawn_jungle: the objectives' units (waiting) on the map's slots
    [[nodiscard]] bool obj_takes(CellPt c) const;                  // spawn_jungle: a map epic standing on a used slot stays away
    void obj_step();                                               // every tick (World::step)
    void obj_killed(Unit* killer, const std::vector<Unit*>& near, Unit& dead, Team kt);  // on_kill: an objective's monster died
    void obj_champion_died(Unit& dead, Unit* killer, const std::vector<Unit*>& helpers);  // on_kill: buffs end, Atakhan, bounties
    void obj_structure_died(Unit& dead, Team kt);                  // on_kill: a turret's bounty
    std::int32_t obj_hit_scale(Unit* src, Unit& dst, std::int32_t hund, bool is_auto);  // apply_hit before the shields: grudge, the eye, souls
    void obj_after_hit(Unit* src, Unit& dst, std::int32_t hund, bool is_auto, const Stats* src_stats = nullptr);
    void obj_stats(const Unit& u, Stats& s, StatPcts& pcts) const;  // recompute_stats: slayer stacks, souls, the Gloom's buff, petals
    void obj_monster_step(Unit& u, Unit& target);                   // step_monster: a fighting objective's own abilities
    bool obj_unit_step(Unit& u);                                    // step_minion: a summoned mite / the Spirit Charger (true: done)
    [[nodiscard]] std::int32_t obj_recall_pct(const Unit& u) const; // the recall's time % (an empowered recall: less)
    void obj_recall_used(Unit& u);                                  // an Eye's empowered recall is used up
    void obj_use_eye(Unit& u, int slot);                            // the Spirit Eye's active (economy.cpp use_item)
    [[nodiscard]] bool obj_steer(Unit& u, const Cmd& c);            // a ride on the Spirit Charger: a move steers her (true: taken)
    [[nodiscard]] bool obj_bot(Unit& u);                            // bots.cpp: play the objectives (true: the bot has its goal)
    [[nodiscard]] bool obj_bot_commit(Unit& u);                     // [tune-3v3] the team is on the Web Mother: stay (true: the goal set)
    void obj_spawn(Unit& u, std::string_view monster);              // the objective's unit comes alive as this monster
    void obj_level(Unit& u);                                        // its level and stats by now
    void obj_team_changed(Team t);                                  // a team's objective stats changed: its champions count again
    void obj_drake_next();                                          // the drake line: the next kind
    void obj_rift(std::uint8_t kind);                               // the rift forms (the map changes)
    void obj_rift_step();                                           // its pickups and zones
    void obj_baron_form(Unit& b);                                   // the Great Gloom's pit form
    void obj_atakhan_decide();                                      // Atakhan: the side, the roses
    void obj_bounties();                                            // every second: the objective bounties
    [[nodiscard]] std::int32_t obj_bounty(Team t, ObjKind k) const; // the bounty gold a team gets for this objective now (0: none)
    void obj_picked(Pickup& p, Unit& by);                           // an objective's pickup walked over
    void obj_mite(Unit& owner, Unit& turret);                       // Hunger: an allied Shade Mite at this turret
    void obj_summon_charger(Unit& u);                               // the Spirit Eye calls the Spirit Charger
    [[nodiscard]] std::uint8_t obj_rodeo_of(const Unit& u) const;   // 1: rides a Spirit Charger
    // ---- [sec-roles] [U-687][U-693] League section: positions, path trials, Shared Bounty (lol_roles.cpp)
    [[nodiscard]] bool positions_on() const;                    // Mech::Positions, and not the free-lanes era
    [[nodiscard]] bool trials_on() const;                       // Mech::RoleQuests in the era of trials
    void lol_set_position(Unit& u, std::uint8_t pos);           // its lane, its Spirit Strike (only the jungler's), the support item
    [[nodiscard]] int own_lane(const Unit& u) const;            // the lane of my position (−1: none / the jungle)
    [[nodiscard]] bool in_own_lane(const Unit& u) const;        // in and around it
    void lol_roles_step();                                      // every tick: passive trial points, Shared Bounty charges, the jungle step
    void trial_points(Unit& u, std::int32_t pts);               // ×100; finishing the trial gives its rewards
    void trial_done(Unit& u);
    void lol_minion_reward(const Unit& c, const Unit& dead, std::int32_t& gold, std::int64_t& xp) const;  // penalties on one minion's reward
    void lol_minion_killed(Unit& k, const Unit& dead, std::int32_t gold);  // a last hit on a minion: trial points, Gleaning, the Far Strider's gold
    void lol_structure_killed(Unit* k, const Unit& dead, Team kt);         // a turret takedown: trial points
    void lol_role_takedown(Unit& x, const Unit& dead);                     // a champion takedown: trial points and rewards
    void lol_role_damage(Unit& src, Unit& dst, std::int32_t hund);         // my damage landed (hundredths): Heart Bender points, monster vamp
    [[nodiscard]] const char* lol_buy_refuses(const Unit& u, const ItemDef& d) const;  // a position / jungle / era item I may not buy (nullptr: may)
    [[nodiscard]] std::int32_t lol_price(const Unit& u, const ItemDef& d, std::int32_t price) const;  // a cheaper ward after the Lotus trial
    void lol_bought(Unit& u, int slot);                         // after a buy: a tier 3 boot for a finished Heart Bender, an enchantment
    [[nodiscard]] bool lol_role_slot_takes(const Unit& u, const ItemDef& d) const;  // the role quest slot is open for this item
    bool lol_bounty_hit(Unit& u, Unit& target, bool is_auto);   // Shared Bounty on my hit (true: the minion was executed)
    void bounty_gold(Unit& u, std::int32_t gold);               // the support quest's gold (it finishes the quest)
    void lol_recalled(Unit& u);                                 // the Heart Bender's empowered recall (the companion comes from half way)
    void lol_gate_arrival(Unit& u);                             // the Ridge Guard's Spirit Gate arrival shield
    [[nodiscard]] bool lol_gate_key(const Unit& u, std::size_t slot) const { return u.gate_slot == slot; }
    static constexpr std::uint8_t kGateInSlot = 254;                       // [cmp-lol] the gate is an item in the role quest slot
    void lol_use_gate(Unit& u, int slot, std::int32_t tx, std::int32_t ty);  // [cmp-lol] using it there (lol_roles.cpp)
    bool spirit_gate(Unit& u, const SkillDef& d, std::int32_t tx, std::int32_t ty);  // the Spirit Gate's teleport (false: nothing near the point)
    // ---- [sec-roles] the jungle: Spirit Strike, hatchlings, great monsters (lol_jungle.cpp)
    [[nodiscard]] bool jungler(const Unit& u) const;            // carries a jungle item or a hatchling's growth (the jungle rules apply)
    [[nodiscard]] const lol::SmiteEra& strike_era() const;  // ([merge] not smite_era(): that is the Smite section's era)
    [[nodiscard]] std::uint8_t smite_variant(const Unit& u) const;  // the old upgrades from items (0 none)
    [[nodiscard]] std::int32_t strike_damage(const Unit& u, const Unit& on) const;  // what my Spirit Strike deals to it now (the bots)
    bool lol_smite(Unit& u, const SkillDef& d, Slot slot, std::uint32_t target, std::int32_t tx, std::int32_t ty);  // League's Smite
    void lol_smite_charges(Unit& u, Slot slot);                 // the first charges of a match (the second comes at second_ms)
    void lol_jungle_step(Unit& u);                              // hatchling bites and heals, offerings, the buffs
    void lol_monster_killed(Unit* kc, Unit& dead, const std::vector<Unit*>& sharers, std::int32_t gold);  // offerings, great monster rewards
    [[nodiscard]] std::int32_t lol_monster_damage(const Unit* src, const Unit& dst, std::int32_t points) const;  // jungler ± %
    void lol_item_hit(Unit& u, Unit& target);                   // my autoattack hit: items on minions / monsters, Shared Bounty, Cinder Rake, marks
    void lol_role_skill_hit(Unit& u, Unit& target, std::uint32_t fx);  // my skill hit: Citadel Cracker, Shared Bounty, Cinder Rake
    void lol_pet_body(Unit& u);                                 // the hatchling's body follows me
    // ---- [sec-dota] [U-692][U-693] the Dota-like section: map objects, the Colossus, Idols, camps, scan (dota_world.cpp); gold, XP,
    // respawns, buyback, denies, the backpack, neutral items (dota_economy.cpp). Every number: a dota.* rule (match/dota_rules.hpp)
    struct Camp { std::int32_t x = 0, y = 0; std::vector<std::uint8_t> mobs; };  // a neutral camp: its middle (units), its monsters (kMonsters)
    std::vector<Camp> camps;
    std::int64_t camp_next_ms = 0;
    // [U-695] when a dead monster comes back, for the timers: a Dota-like camp on its next minute; a Smite-like camp member waiting for
    // the rest of its camp: −1 (no time yet); else its own respawn
    [[nodiscard]] std::int64_t respawn_at(const Unit& u) const {
        // A grouped member waits for the last kill. No countdown exists yet.
        if (!u.alive && u.camp_group >= 0 && u.respawn_ms == 0) return -1;
        if (u.camp >= 0 && u.respawn_ms <= 0) return camp_next_ms;
        return u.respawn_ms >= INT64_MAX / 4 ? -1 : u.respawn_ms;
    }
    bool dota_made_ = false;                       // the map objects were made
    std::int32_t colossus_kills = 0;               // the Ancient Colossus died this often
    Team colossus_by = Team::Neutral;              // … the team that killed it last (its roar is for them)
    std::array<std::int64_t, kMaxTeams> scan_until{}, scan_ready{};  // Spirit Sight of each team (by team_slot): looking until, ready again then …
    std::array<std::int32_t, kMaxTeams> scan_x{}, scan_y{};         // … where (units)
    std::array<std::int8_t, kMaxTeams> scan_n = filled_array<std::int8_t, kMaxTeams>(-1), glyph_n = filled_array<std::int8_t, kMaxTeams>(-1);  // charges of each team's Spirit Sight / glyph (−1: full, not counted yet)
    bool use_charge(std::int8_t& n, std::int64_t& ready, std::int32_t most, std::int64_t every_ms);
    // [U-695] the shop's ward stock of each team (Owl Totem, Truth Totem; −1: not counted yet = the start stock): dota.observer_* / sentry_*
    std::array<std::array<std::int8_t, 2>, kMaxTeams> ward_stock = filled_array<std::array<std::int8_t, 2>, kMaxTeams>({std::int8_t(-1), std::int8_t(-1)});
    std::array<std::array<std::int64_t, 2>, kMaxTeams> ward_stock_ready{};
    bool take_ward_stock(Unit& u, const ItemDef& d, bool take);
    void dota_respawn_guard(Unit& u, bool born);  // [U-695] (respawn: born; command / the economy step: it acted, or the enemies left)
    [[nodiscard]] int neutral_tier(bool dota) const;  // [U-695] D5: the neutral item tier now (one table for drops and offers)  // a Dota-like ward: one left? (false: none, refused) take: bought, one less
    std::uint16_t rune_bag_ = 0;                   // power runes already drawn in this cycle (bit per RuneKind)
    std::int32_t rune_cycle = 0;                   // cycles of power runes so far
    std::array<std::array<std::uint64_t, 2>, kMaxTeams> neutral_got{};  // neutral items a team got (by team_slot) (bit per index in neutral_items())
    std::array<bool, kMaxTeams> glyph_refreshed{};         // the glyph's one refresh (rule dota.glyph_refresh) happened
    std::int64_t outpost_xp_next = 0;
    void step_dota_world();                        // every tick (step_sections)
    void dota_make_objects();
    void step_colossus(Unit& c);
    [[nodiscard]] RuneKind next_power_rune();      // the power rune bag (dota.cpp)
    [[nodiscard]] int courier_level(const Courier& c) const;  // its owner's level (a team courier: the best of the team)
    [[nodiscard]] bool team_courier() const;       // rule dota.courier_mode 1 (the old team courier)
    void dota_monster_stats(Unit& m);              // a Colossus / Idol (re)appears: its numbers now (apply_monster_growth)
    void give_lotus(Unit& u);                      // a Spirit Lotus into the bag (3 → Great, 2 Great → Greater)
    void step_camps();
    void dota_interact(Unit& u, std::uint32_t target);  // CmdKind::Interact
    void dota_interact_done(Unit& u);                   // its channel ended (movement.cpp)
    void dota_scan(Unit& u, std::int32_t x, std::int32_t y);
    [[nodiscard]] bool scan_found(Team t) const;        // my team's Spirit Sight finds enemy champions now
    std::int32_t dota_hurt(Unit& dst, Unit* src, std::int32_t hund, bool physical);  // apply_hit (dota_item_hurt): ethereal, idols, banners …
    void dota_monster_died(Unit* killer, Unit& dead, Team kt);  // on_kill: camps, the Colossus's drops, an Idol's gifts, Spirit Stones
    [[nodiscard]] std::int64_t wave_period_ms() const;            // [U-742] the time to the next minion wave (match.cpp)
    [[nodiscard]] bool minute_camps() const;                      // [U-742] the camps come on the minute (the section's, or spawns.minute_camps)
    [[nodiscard]] std::int64_t camp_time_s(const Unit& u, bool first) const;  // [U-742] the spawns part's first / respawn time of a camp (0 none)
    [[nodiscard]] bool backdoor_protected(const Unit& s) const;
    [[nodiscard]] std::int32_t backdoor_cut_pct() const;  // [U-742] the turret part's backdoor protection, else the Dota-like section's
    [[nodiscard]] std::int32_t backdoor_regen() const;
    [[nodiscard]] std::int32_t turret_fortified(const Unit& t, std::int32_t hund) const;  // [U-742] turret.fortify_*: what is left of a hit
    void turret_plates(Unit& t);                                                           // [U-742] turret.plates: broken plates pay
    [[nodiscard]] bool enemy_minion_near(const Unit& s, std::int64_t r) const;  // [merge] an enemy lane minion within r (both backdoor rules)
    [[nodiscard]] bool minion_pulls(const Unit& minion, const Unit& monster) const;  // a lane minion fights a neutral that fights its team
    [[nodiscard]] bool neutral_asleep(const Unit& m) const;
    [[nodiscard]] std::int32_t night_speed(const Unit& u) const;  // + move speed (units / s) at night
    [[nodiscard]] bool in_side_shop(const Unit& u) const;
    void plant_banner(Unit& u, std::int32_t x, std::int32_t y);
    // D1: THE teleport (scrolls, recall, the teleport spell, Spirit Gates, Watchtower Camps): a channel of ms, then teleport_now
    void start_teleport(Unit& u, std::int32_t x, std::int32_t y, std::int64_t ms, std::uint32_t interrupt_bits);
    void teleport_now(Unit& u, std::int32_t x, std::int32_t y);  // units
    // dota_economy.cpp
    [[nodiscard]] std::int64_t net_worth(const Unit& u) const;
    [[nodiscard]] std::int32_t kill_bounty(const Unit& dead) const;      // D6: the one kill bounty (each section its numbers)
    [[nodiscard]] std::int64_t kill_xp(const Unit& dead) const;          // … and its XP
    [[nodiscard]] std::int64_t respawn_time_ms(const Unit& dead) const;
    void assist_gold(Unit* k, Unit& dead, const std::vector<Unit*>& helpers, std::int32_t bounty);
    void dota_passive_gold();
    [[nodiscard]] Unit* hero_deny_by(const Unit& u);              // an ally may deny u: the enemy whose debuff makes it deniable
    [[nodiscard]] int backpack_from() const;                            // the first backpack slot (kItemSlots: none)
    [[nodiscard]] bool in_backpack(int slot) const { return slot >= backpack_from() && slot < kBootsSlot; }
    // [U-692] An equipped item's stats and passives wait for the same backpack delay as its active.
    [[nodiscard]] bool item_equipped(const Unit& u, std::size_t slot) const {
        return u.items[slot] >= 0 && u.bag_ready[slot] <= now_ms && !in_backpack(int(slot)) && league_inventory_item(u.items[slot]);
    }
    void move_item(Unit& u, int from, int to);
    void neutral_pick(Unit& u, int choice);
    [[nodiscard]] static bool neutral_available(std::size_t index);  // [U-693] era-gated neutral drops and offers
    void neutral_offer(Unit& u, int tier);
    void dota_attribute_bonus(Unit& u);
    void step_dota_economy(Unit& u);                                    // every tick per champion: backpack cooldowns, stones crafting
    // ---- [U-690][U-693] (sec-smite) the Smite section: bosses, camps, buffs, pots, solo-lane objectives, moon phases (smite_objectives.cpp),
    // structures, modes, the aimed autoattack, ward / shop rules (smite_rules.cpp). Each part behind its Mech; numbers: smite_data.hpp,
    // the Smite block of MonsterDef, the rule values.
    struct SmiteSpot { std::int32_t x = 0, y = 0; std::string_view what; std::int64_t back_ms = 0; };  // units; a camp / monster / prop spot
    std::vector<SmiteSpot> smite_spots_;          // the match's Smite monster spots (mirrors included)
    struct SmiteProp { std::int32_t x = 0, y = 0; std::uint8_t kind = 0; std::int64_t back_ms = 0; };
    std::vector<SmiteProp> props_;                // breakable pots / vases (back_ms: broken, back then; 0 = standing or not yet out)
    struct SmiteSite { std::int32_t x = 0, y = 0; std::int32_t prog = 0; Team owner = Team::Neutral; bool open = false; };
    std::vector<SmiteSite> sites_;                // ritual sites (moon phases) / capture sites (Domination-like): prog −1000 Fire … +1000 Earth
    struct SmiteTele { std::int32_t x = 0, y = 0; Team team = Team::Neutral; };
    std::vector<SmiteTele> teles_;                // base teleporters
    struct Strike { std::uint32_t src = 0, dst = 0; std::int64_t at = 0; std::int32_t dmg = 0; SubElement sub = SubElement::Physical; bool physical = false; };
    std::vector<Strike> strikes_;                 // Star Strike: the second hits to come
    std::array<std::int64_t, 2> fury_ward_until{}, towers_off_until{}, struct_weak_until{};  // per team: structures stronger / silent / weaker
    std::array<bool, 2> oni_wave{}, star_strike{};
    std::array<std::uint8_t, 2> primal_stacks{}, vengeant{};
    std::array<std::int32_t, 2> tickets{}, shards{}, siege_points{}, capture_points{}, siege_kills{};
    std::array<std::uint8_t, 2> siege_beasts{}, golems{};  // queued for the next wave
    std::uint8_t moon_phase = 0;
    bool smite_started_ = false;
    bool smite_boss_strike(Unit& u, const ItemDef& d, std::uint32_t target, std::int32_t x, std::int32_t y);
    [[nodiscard]] static std::uint8_t smite_era();                    // [U-693] the era in use (smite::Era; kNow unless legacy_era says)
    [[nodiscard]] int smite_mob(std::string_view name) const;        // the kMonsters row of this name for the era (−1: none)
    [[nodiscard]] std::int64_t smite_timer(RuleKey k, std::int64_t table_ms) const;  // a rule value in s (0 = the table's ms)
    [[nodiscard]] bool smite_jungle() const;                          // the map's Smite jungle replaces its own (spawn_jungle)
    void smite_spawn_jungle();                                        // (jungle.cpp spawn_jungle)
    void smite_spawn_at(const SmiteSpot& s, std::uint16_t spot);
    void smite_monster_stats(Unit& m);                                // scaling by the match minute (apply_monster_growth)
    void step_smite();                                                // every tick (step_sections)
    bool smite_step_monster(Unit& m);                                 // a Smite monster's own rules (step_monster; true: it stands still)
    void smite_monster_died(Unit& dead, Unit* killer, const std::vector<Unit*>& near, Team kt);  // (on_kill)
    void smite_champion_died(Unit& dead, Unit* killer, Team kt);      // (on_kill) bounty of the curse, buffs fall, tickets, points
    void smite_minion_died(Unit& dead, Team kt);                      // (on_kill) tickets, points
    void smite_structure_died(Unit& dead);                            // (on_kill) the titan loses health
    [[nodiscard]] int titan_rules() const;                            // [U-742] the titan's rules: 0 none, 1 Smite's, 2 Smite 2's (nexus.titan)
    void smite_give_buff(Unit& c, std::uint8_t buff, const Unit* from);
    [[nodiscard]] bool smite_has_buff(const Unit& u, std::uint8_t buff) const;
    [[nodiscard]] const smite::BuffDef* smite_buff_with(const Unit& u, std::int32_t smite::BuffDef::* field) const;  // the strongest of mine
    [[nodiscard]] std::int32_t smite_regen_pct(const Unit& u) const;  // (resources.cpp) + % resource regeneration
    [[nodiscard]] std::int64_t smite_damage(const Unit* src, const Unit& dst, std::int64_t dmg) const;  // (reduce_damage) curses, buffs, backdoor, titan
    bool smite_meter_hit(Unit* src, Unit& dst, std::int32_t hund);    // (apply_hit) the totem's meters: true = it took the hit
    void smite_skill_hit(Unit& owner, Unit& o, std::int32_t dealt);   // (effects.cpp) Star Strike
    [[nodiscard]] bool smite_titan_guarded(const Unit& u) const;      // (vulnerable) the titan while every phoenix stands
    void smite_structures_made();                                     // (setup_match) phoenixes shoot, the titan
    void smite_respawned(Unit& u);                                    // (step_match) a phoenix comes back at 25 %
    void smite_wave_spawned(std::uint32_t first_id);                  // (spawn_wave) boosted waves, siege beasts, golems
    [[nodiscard]] bool smite_shop_closed(const Unit& u) const;        // (in_shop) fountain_shop
    bool smite_teleport(Unit& u, std::int32_t x, std::int32_t y);     // (Portal command) a base teleporter: true = used
    void smite_aim_attack(Unit& u, const Cmd& c);                     // (AimAttack command) the aimed autoattack
    [[nodiscard]] Unit* smite_aim_target(const Unit& u, std::int32_t x, std::int32_t y, int assist);
    void smite_free_shot(Unit& u);                                    // the aimed shot with no target: straight along the aim
    void smite_bomb(Unit& b);                                         // the Rune-Fire Charge bursts (step_deployables)
    void smite_stats(const Unit& u, Stats& s, StatPcts& pcts) const;  // (section_stats) imps, moon shards, the moon queen
    bool smite_bot(Unit& u);                                          // (step_bot) pots, dropped buffs, the bomb, camps: true = busy
    bool dota_bot(Unit& u);  // [U-695] (step_bot) the Dota-like habits: buyback, courier, runes, map objects, stacking (dota_world.cpp)
    // [U-695] how often the sections' systems were used in this match (the sim tool prints them; play never reads them)
    struct SectionUses {
        int runes = 0, buybacks = 0, courier_calls = 0, wards = 0, stacks = 0, map_objects = 0, colossus = 0, idols = 0, glyphs = 0, talents = 0,
            neutral_items = 0, pots = 0, smite_bosses = 0, smite_buffs = 0;
    } uses;
    void smite_props_step();
    void smite_break_pot(std::size_t pickup, Unit& by);  // [U-695]
    void smite_swing_pots(Unit& u);                      // [U-695] a melee swing at the air
    void smite_sites_step();
    void smite_moon_step();
    // ---- [U-691][U-693] [sec-modes] League modes as systems (mechanics/lol_modes.cpp, lol_arena.cpp; numbers: match/modes.hpp)
    ModeState modes;
    void step_modes();                                                     // every tick (World::step)
    void mode_setup();                                                     // the objects and the teams' state (the first tick)
    void mode_new_champion(Unit& u);                                       // add_champion: start gold and level, treats, redraws
    bool mode_start_items(Unit& u);                                        // [U-699] the first tick: the mode's start items (true: instead of the era's)
    bool mode_summoner(Unit& u, const SkillDef& d, const data::SummonerRow& row, std::int32_t tx, std::int32_t ty);  // [U-695] Bastion Vow, Raise the Guard
    void mode_stats(const Unit& u, Stats& s, StatPcts& pcts) const;        // recompute_stats: aura, charms, mantle, buffs (flat; % in step 3)
    void mode_ability(const Unit& u, const SkillDef& d, ResolvedAbility& r) const;  // resolved(): costs and cooldowns of the aura
    [[nodiscard]] std::int32_t mode_damage(const Unit* src, const Unit& dst, std::int32_t points) const;  // deal_damage: before defences
    void mode_damage_dealt(Unit* src, Unit& dst, std::int32_t hund);      // apply_hit: after the damage landed (chains, strikes)
    [[nodiscard]] std::int64_t mode_heal(const Unit* from, const Unit& to, std::int64_t hundredths) const;  // heal(): the aura's cuts
    [[nodiscard]] std::int32_t mode_shield(std::int32_t hundredths) const;  // shields given (aura.shield_pct)
    bool mode_spares(Unit& dead, Unit* killer);                            // on_kill: true = it does not die (the star well)
    void mode_on_kill(Unit* killer, Unit& dead, Team kt);                  // on_kill: score, streaks, shells, treats, bouts
    [[nodiscard]] std::int64_t mode_respawn_ms(const Unit& dead, std::int64_t normal) const;  // on_kill: the death timer
    [[nodiscard]] std::string_view mode_buy_refused(const Unit& u) const;  // buy(): "" = may buy here and now (shop.buy)
    void mode_cmd(Unit& u, const Cmd& c);                                  // CmdKind::ModeAct
    void mode_respawned(Unit& u);                                          // respawn(): treats, the shop, a team's spawn
    [[nodiscard]] std::pair<std::int32_t, std::int32_t> mode_spawn(Team t) const;  // a team's own spawn object (−1: the map's fountain)
    [[nodiscard]] bool mode_fountain_heals() const;
    [[nodiscard]] bool mode_recall_off() const;
    [[nodiscard]] const char* recall_refusal() const;  // [U-752] nullptr if the rules allow returning home
    [[nodiscard]] std::int64_t mode_recall_ms() const;                     // 0: the game's channel
    void mode_cast(Unit& u, const SkillDef& d, Slot s);                    // finish_cast: Untouchable Avatar …
    // the blocks (lol_modes.cpp)
    void step_capture();
    void step_score();
    void step_quests();
    void step_pads();
    void step_pups();
    void step_crest();  // [tune-3v3] the Crest's table near the team's champions (boss.minion_radius), the fear of the first contact
    void step_events();
    void step_sudden();
    void step_ascension();
    void step_star_well();
    void step_waves();
    void step_mode_economy();
    void mode_check_win();
    void mode_end(Team winner_team);                                       // the match ends: placements by score / team health
    std::uint32_t mode_unit(ModeObj& o, Team team);                        // a still unit for an object (its kind's name)
    bool mode_object_hit(Unit* src, Unit& dst, std::int32_t points);       // deal_damage: a hit on a mode object (true: handled)
    void mode_healed(Unit& u, const Unit* from, std::int64_t hundredths);  // heal(): charms that act on heals
    [[nodiscard]] std::int64_t mode_xp(const Unit& u, std::int64_t xp) const;  // give_xp: XP %, the level cap
    [[nodiscard]] std::int32_t mode_bounty(std::int32_t gold) const;       // a champion kill's gold
    [[nodiscard]] std::int32_t mode_unit_gold(std::int32_t gold) const;    // a minion / monster's gold
    [[nodiscard]] bool mode_buy_anywhere() const;                          // shop.buy 2 (in the shop phase) / 3
    void mode_minion(Unit& u);                                             // a point minion walks to its point (step_minion)
    void mode_minion_spawned(Unit& m);                                     // spawn_wave: the Crest of Wrath
    void crest_table(Unit& m, int sign);                                   // [tune-3v3] the Crest's stats on (1) / off (−1) a minion
    void mode_brawler(Unit& m, int& nth);                                  // spawn_wave: a hired brawler instead of a melee minion
    bool star_kill_ = false;                                               // the death being dealt is the Star Well's
    void snowball_cast(Unit& u, const SkillDef& d, std::int32_t tx, std::int32_t ty);  // the Ice Seeker / Ice Dash (cast_summoner)
    void snowball_hit(Unit& u, Unit& target);
    // Arena (lol_arena.cpp)
    void step_rounds();
    void step_rings();
    void step_battle_objects();
    void round_start_shop();
    void round_start_fight();
    void round_end_fight();
    void round_reset_unit(Unit& u, bool to_spawn);
    void offer_charms(Unit& u, int rarity);
    void offer_forge(Unit& u, int kind);
    void offer_book(Unit& u);
    void pick_offer(Unit& u, int i);
    void redraw_offer(Unit& u, int i);
    void step_charms(Unit& u);
    [[nodiscard]] bool hostile(const Unit& a, const Unit& b) const;        // other teams, and in rounds only the ones of my fight
};

// Small shared helpers for effects.
[[nodiscard]] constexpr bool fire_family(SubElement s) { return base_element(s) == Element::Fire; }
[[nodiscard]] inline bool already_hit(const Effect& e, std::uint32_t id) {
    for (int i = 0; i < e.nhit; ++i)
        if (e.hit[std::size_t(i)] == id) return true;
    return false;
}
inline void mark_hit(Effect& e, std::uint32_t id) {
    if (e.nhit < e.hit.size()) e.hit[e.nhit++] = id;
}

// Interpolate in subunits, clamping the last simulation tick to the landing point.
[[nodiscard]] constexpr int flip_coordinate(int start, int end, std::int64_t now, std::int64_t landing, int duration) {
    if (duration <= 0 || now >= landing) return end;
    const auto elapsed = std::max<std::int64_t>(0, now - (landing - duration));
    return start + int((std::int64_t(end) - start) * elapsed / duration);
}
// [U-313] Keep the numerator unrounded until the three health terms are combined.
[[nodiscard]] constexpr std::int64_t ranked_max_hp(std::int64_t mx, int pct, int step, int extra_ranks, int mob_cap) {
    const auto amount = mx * std::min(10'000, pct + step * extra_ranks);
    return mob_cap > 0 ? std::min(amount, std::int64_t(mob_cap) * 1'000'000) : amount;
}
[[nodiscard]] inline std::int64_t pct_hp_part(const SkillDef& d, const Unit& o, int extra_ranks = 0) {
    const std::int64_t mx = o.stats.health.total(), cur = std::max(0, o.hp);
    const bool mob = o.kind == UnitKind::Minion || o.kind == UnitKind::Monster || o.kind == UnitKind::Boss;
    const auto max_part = ranked_max_hp(mx, d.pct_max_hp, d.pct_max_hp_rank, extra_ranks, mob ? d.pct_max_hp_mob_cap : 0);
    return (cur * d.pct_current_hp + max_part + (mx - cur) * d.pct_missing_hp) / 10'000;
}

// [X-58] mark every connected shallow-water cell from (sx, sy) (mechanics/interactions.cpp)
void flood_water(const Grid& g, int sx, int sy, std::vector<std::uint8_t>& mark, std::vector<std::pair<int, int>>& cells);

// Body table for the network (index ↔ BodyDef).
[[nodiscard]] const BodyDef& body_by_index(int i);
[[nodiscard]] int body_index(const BodyDef* b);  // −1: not one of the standard bodies
[[nodiscard]] int unit_body_index(const Unit& u);  // [U-510]
[[nodiscard]] int unit_move_body_index(const Unit& u);  // [U-761] its walking body (a circle system's walking circle, else its hitbox's)

}  // namespace em
