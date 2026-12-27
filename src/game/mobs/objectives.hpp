#pragma once
// [U-689][U-693] [sec-epic] LEAGUE-LIKE EPIC OBJECTIVES — the data of the objective system (the code: mechanics/lol_objectives.cpp).
// One data-driven system (Mech::Objectives, League section): WHICH objectives a map has (its objective slots), WHEN they come
// and WHAT they give is a table of numbers, `epic.<objective>.<key> = value`, that a map file, a game version (version.txt, also
// per map: map.<id>.epic.…) and the Map Maker set. `rule.epic_era = <era>` loads a whole era first (the eras of League's
// history, research/lol-epic-monsters.md Part L), then the single keys win. The monsters themselves are rows of kMonsters
// (monsters.hpp): the objective system only sets their level, stats and rewards from these numbers.
// Original League names live only in comments; the game shows our own (Part D).
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/match/layout.hpp"

namespace em {

// the objectives (their order = the wire ids of NetObjectives / NetCamp::epic − 2)
enum class ObjKind : std::uint8_t {
    Drake,     // the elemental drakes (and the single Dragon of the old eras)
    Elder,     // the Elder Dragon (in the same pit)
    Baron,     // Baron Nashor: the Great Gloom
    Grubs,     // Voidgrubs: Gloom Grubs (their Voidmites: Shade Mites)
    Herald,    // the Rift Herald: the Spirit Herald (its Eye, the Mercenary: the Spirit Charger)
    Atakhan,   // Atakhan (2025): the Hungering Spirit
    Scuttler,  // the Rift Scuttler: the River Crab
    Vilemaw,   // Vilemaw (Twisted Treeline): the Web Mother
    Count
};
inline constexpr const char* kObjIds[] = {"drake", "elder", "baron", "grubs", "herald", "atakhan", "scuttler", "vilemaw"};
static_assert(std::size(kObjIds) == std::size_t(ObjKind::Count));

// the drake kinds (Infernal, Ocean, Mountain, Cloud, Hextech, Chemtech) — the order = the wire id
enum class DrakeKind : std::uint8_t { Ember, Tide, Stone, Gale, Storm, Mire, Count };
inline constexpr const char* kDrakeMonsters[] = {"Ember Drake", "Tide Drake", "Stone Drake", "Gale Drake", "Storm Drake", "Mire Drake"};
inline constexpr const char* kDrakeElements[] = {"Ember", "Tide", "Stone", "Gale", "Storm", "Mire"};
static_assert(std::size(kDrakeMonsters) == std::size_t(DrakeKind::Count));
inline constexpr std::uint8_t kNoKind = 255;

// the places of a map the objectives use (MapDef::objective_slots; map file: objective <slot> <x> <y>)
enum class ObjSlot : std::uint8_t { DragonPit, BaronPit, RiverTop, RiverBot, AtakhanTop, AtakhanBot, VilemawPit, Count };
inline constexpr const char* kObjSlotIds[] = {"dragon_pit", "baron_pit", "river_top", "river_bot", "atakhan_top", "atakhan_bot", "vilemaw_pit"};
static_assert(std::size(kObjSlotIds) == std::size_t(ObjSlot::Count));
struct ObjSlotAt {
    ObjSlot slot = ObjSlot::DragonPit;
    CellPt cell{-1, -1};
    bool operator==(const ObjSlotAt&) const = default;
};

// ---- the numbers: epic.<objective>.<key> (ms in ms, HP / damage / defences in whole points, % in %)
// X(enum, objective, key, default = the 2026 game, lowest, highest)
#define EM_EPIC_KEYS(X)                                                                                                         \
    /* the drakes [W-Elemental] [P26.1] */                                                                                       \
    X(DrakeOn, "drake", "on", 1, 0, 1)                                                                                           \
    X(DrakeFirst, "drake", "first_ms", 300'000, 0, 7'200'000)                                                                    \
    X(DrakeRespawn, "drake", "respawn_ms", 300'000, 10'000, 3'600'000)                                                           \
    X(DrakePool, "drake", "pool", 0, 0, 2)              /* 0 the six kinds, 1 the four classic kinds, 2 the single Dragon */     \
    X(DrakeSecondDiffers, "drake", "second_differs", 1, 0, 1)                                                                    \
    X(DrakeRiftAt, "drake", "rift_at", 3, 0, 10)        /* the n-th drake's kind becomes the rift (0 = never) */                \
    X(DrakeSoulAt, "drake", "soul_at", 4, 0, 10)        /* a team's n-th drake gives the soul (0 = no soul) */                   \
    X(DrakeCapPerKind, "drake", "cap_per_kind", 0, 0, 10) /* (2016: at most 3 of one kind) */                                   \
    X(DrakeSlayer, "drake", "slayer", 0, 0, 2)          /* 0 a stack per kind, 1 the five stacks (2015), 2 none */               \
    X(DrakeSlayerSet, "drake", "slayer_set", 0, 0, 2)   /* the stack values: 0 = 2026, 1 = 2019, 2 = 2016 */                    \
    X(DrakeSoulSet, "drake", "soul_set", 0, 0, 1)       /* the soul values: 0 = 2026, 1 = 2019 */                               \
    X(DrakeTeamGold, "drake", "team_gold", 0, 0, 2'000) /* gold for every champion of the team (the old Dragon) … */            \
    X(DrakeTeamGoldLevel, "drake", "team_gold_level", 0, 0, 200) /* … + this per level of the dragon */                         \
    X(DrakeGold, "drake", "gold", 75, 0, 2'000)                                                                                  \
    X(DrakeXp, "drake", "xp", 160, 0, 5'000)                                                                                     \
    X(DrakeXpLevel, "drake", "xp_level", 20, 0, 500)                                                                             \
    X(DrakeComeback, "drake", "comeback_pct", 200, 100, 400)                                                                     \
    X(DrakeGrudge, "drake", "grudge_pct", 15, 0, 25)    /* less damage from champions per stack of their team */               \
    X(DrakeBreath, "drake", "breath_pct", 5, 0, 30)     /* its autoattacks: + % of the target's current health */              \
    X(DrakeKnock, "drake", "knock", 550, 0, 1'500)      /* Taking Flight: knocks back around it when a fight starts */          \
    X(DrakeLevelMin, "drake", "level_min", 6, 1, 30)                                                                             \
    X(DrakeLevelMax, "drake", "level_max", 18, 1, 30)                                                                            \
    X(DrakeHp, "drake", "hp", 3'625, 100, 100'000)                                                                               \
    X(DrakeHpLevel, "drake", "hp_level", 375, 0, 10'000)                                                                         \
    X(DrakeAd, "drake", "ad", 70, 0, 2'000)                                                                                      \
    X(DrakeAdLevel, "drake", "ad_level", 0, 0, 200)                                                                              \
    X(DrakeArmor, "drake", "armor", 34, 0, 500)                                                                                  \
    X(DrakeArmorLevel, "drake", "armor_level", 8, 0, 100)                                                                        \
    X(DrakeMr, "drake", "mr", 32, 0, 500)                                                                                        \
    X(DrakeMrLevel, "drake", "mr_level", 4, 0, 100)                                                                              \
    X(DrakeStoneHp, "drake", "stone_hp_pct", 115, 50, 300)                                                                       \
    X(DrakeBounty, "drake", "bounty", 500, 0, 3'000)                                                                             \
    /* the Elder Dragon [W-Elder] [RPN-Elder] */                                                                                 \
    X(ElderOn, "elder", "on", 1, 0, 1)                                                                                           \
    X(ElderAfter, "elder", "after_ms", 360'000, 0, 3'600'000) /* after a team's soul (its soul_at-th drake) */                  \
    X(ElderAt, "elder", "at_ms", 0, 0, 7'200'000)       /* > 0: from this time on only the Elder comes (2016: 35:00) */          \
    X(ElderRespawn, "elder", "respawn_ms", 360'000, 10'000, 3'600'000)                                                           \
    X(ElderMode, "elder", "mode", 0, 0, 1)              /* 0 burn + execute (2019+), 1 the old Elder (2016) */                  \
    X(ElderBuff, "elder", "buff_ms", 150'000, 10'000, 1'200'000)                                                                 \
    X(ElderBurnMin, "elder", "burn_min", 75, 0, 2'000)                                                                           \
    X(ElderBurnMax, "elder", "burn_max", 225, 0, 2'000)                                                                          \
    X(ElderBurnMs, "elder", "burn_ms", 3'000, 500, 10'000)                                                                       \
    X(ElderExecute, "elder", "execute_pct", 20, 0, 50)                                                                           \
    X(ElderExecuteMs, "elder", "execute_ms", 500, 0, 5'000)                                                                      \
    X(ElderLevelMin, "elder", "level_min", 13, 1, 30)                                                                            \
    X(ElderHp, "elder", "hp", 11'500, 100, 200'000)                                                                              \
    X(ElderHpLevel, "elder", "hp_level", 575, 0, 10'000)                                                                         \
    X(ElderAd, "elder", "ad", 105, 0, 2'000)                                                                                     \
    X(ElderGold, "elder", "gold", 100, 0, 2'000)                                                                                 \
    X(ElderTeamGold, "elder", "team_gold", 150, 0, 2'000)                                                                        \
    X(ElderTeamXp, "elder", "team_xp", 650, 0, 5'000)                                                                            \
    X(ElderBounty, "elder", "bounty", 500, 0, 3'000)                                                                             \
    /* Baron Nashor: the Great Gloom [W-Baron] [W-HoB] [W-Exalted] */                                                           \
    X(BaronOn, "baron", "on", 1, 0, 1)                                                                                           \
    X(BaronFirst, "baron", "first_ms", 1'200'000, 0, 7'200'000)                                                                  \
    X(BaronRespawn, "baron", "respawn_ms", 360'000, 10'000, 3'600'000)                                                           \
    X(BaronTelegraph, "baron", "telegraph_ms", 20'000, 0, 60'000)                                                                \
    X(BaronForms, "baron", "forms", 1, 0, 1)            /* three random pit forms (V14.1) */                                    \
    X(BaronLevelMin, "baron", "level_min", 11, 1, 30)                                                                            \
    X(BaronHp, "baron", "hp", 16'300, 100, 300'000)                                                                              \
    X(BaronHpLevel, "baron", "hp_level", 170, 0, 10'000)                                                                         \
    X(BaronAd, "baron", "ad", 175, 0, 3'000)                                                                                     \
    X(BaronAdLevel, "baron", "ad_level", 20, 0, 500)                                                                             \
    X(BaronEvery, "baron", "every_nth", 6, 0, 20)       /* every n-th autoattack casts the next ability (0 = none) */           \
    X(BaronCorrosion, "baron", "corrosion", 100, 0, 200) /* Void Corruption: stacks (each −0.5 armour / MR) … */                \
    X(BaronCorrosionCap, "baron", "corrosion_cap", 50, 0, 200) /* … the most it takes away */                                   \
    X(BaronBuffKind, "baron", "buff", 0, 0, 1)          /* 0 Hand of Baron (aura, recall), 1 Exalted (regeneration) */          \
    X(BaronBuff, "baron", "buff_ms", 180'000, 10'000, 1'200'000)                                                                 \
    X(BaronAdMin, "baron", "ad_min", 12, 0, 500)        /* the buff's attack damage at 20 min … */                              \
    X(BaronAdMax, "baron", "ad_max", 48, 0, 500)        /* … and at 40 min (fixed when taken) */                                \
    X(BaronApMin, "baron", "ap_min", 20, 0, 500)                                                                                 \
    X(BaronApMax, "baron", "ap_max", 80, 0, 500)                                                                                 \
    X(BaronRegenHp, "baron", "regen_hp_pct", 0, 0, 20)  /* Exalted: % max health every 5 s … */                                 \
    X(BaronRegenMana, "baron", "regen_mana", 0, 0, 200) /* … and mana every 5 s */                                              \
    X(BaronRecall, "baron", "recall_pct", 50, 10, 100)  /* the recall takes this % of its time */                               \
    X(BaronAura, "baron", "aura", 1, 0, 1)              /* empowered minions near the buffed champions */                       \
    X(BaronGold, "baron", "gold", 100, 0, 3'000)                                                                                 \
    X(BaronTeamGold, "baron", "team_gold", 150, 0, 3'000)                                                                        \
    X(BaronTeamXp, "baron", "team_xp", 650, 0, 5'000)                                                                            \
    X(BaronBounty, "baron", "bounty", 300, 0, 3'000)                                                                             \
    /* Voidgrubs: Gloom Grubs [W-Grubs] [W-Hunger] */                                                                            \
    X(GrubsOn, "grubs", "on", 1, 0, 1)                                                                                           \
    X(GrubsFirst, "grubs", "first_ms", 480'000, 0, 7'200'000)                                                                    \
    X(GrubsRespawn, "grubs", "respawn_ms", 0, 0, 3'600'000) /* 0 = once */                                                      \
    X(GrubsDespawn, "grubs", "despawn_ms", 885'000, 0, 7'200'000)                                                                \
    X(GrubsCount, "grubs", "count", 3, 1, 6)                                                                                     \
    X(GrubsHunger, "grubs", "hunger_at", 3, 1, 12)      /* Touch of the Void stacks for Hunger of the Void */                   \
    X(GrubsStacksMax, "grubs", "stacks_max", 3, 1, 12)                                                                           \
    X(GrubsLevelMin, "grubs", "level_min", 7, 1, 30)                                                                             \
    X(GrubsHp, "grubs", "hp", 1'300, 100, 50'000)                                                                                \
    X(GrubsHpLevel, "grubs", "hp_level", 200, 0, 5'000)                                                                          \
    X(GrubsAd, "grubs", "ad", 12, 0, 500)                                                                                        \
    X(GrubsAdLevel, "grubs", "ad_level", 2, 0, 100)                                                                              \
    X(GrubsMites, "grubs", "mites", 4, 0, 10)           /* Shade Mites each grub calls … */                                     \
    X(GrubsMiteMs, "grubs", "mite_ms", 12'000, 1'000, 60'000) /* … every this long in a fight */                                \
    X(GrubsMiteHp, "grubs", "mite_hp", 180, 10, 5'000)                                                                           \
    X(GrubsMiteHpLevel, "grubs", "mite_hp_level", 30, 0, 500)                                                                    \
    X(GrubsGold, "grubs", "gold", 30, 0, 1'000)                                                                                  \
    X(GrubsXp, "grubs", "xp", 65, 0, 1'000)                                                                                      \
    X(GrubsTouchMin, "grubs", "touch_min", 4, 0, 200)   /* Touch: true damage every 0.5 s to a structure hit (level 1 … */      \
    X(GrubsTouchMax, "grubs", "touch_max", 24, 0, 500)  /* … level 18; ranged champions 75 %) … */                             \
    X(GrubsTouchMs, "grubs", "touch_ms", 3'000, 500, 20'000) /* … for this long */                                              \
    X(GrubsHungerCd, "grubs", "hunger_cd_ms", 15'000, 1'000, 120'000) /* Hunger: an allied Shade Mite at a turret this often */ \
    X(GrubsMiteTurret, "grubs", "mite_turret_pct", 100, 0, 1'000) /* a summoned mite's bonus damage to turrets (75 % of it with own minions near) */ \
    X(GrubsBounty, "grubs", "bounty", 0, 0, 3'000)                                                                               \
    /* the Rift Herald: the Spirit Herald [W-Herald] [W-Eye] [BoL-Herald16] [BoL-Herald79] */                                   \
    X(HeraldOn, "herald", "on", 1, 0, 1)                                                                                         \
    X(HeraldFirst, "herald", "first_ms", 900'000, 0, 7'200'000)                                                                  \
    X(HeraldDespawn, "herald", "despawn_ms", 1'185'000, 0, 7'200'000)                                                            \
    X(HeraldRespawn, "herald", "respawn_ms", 0, 0, 3'600'000) /* 0 = once */                                                    \
    X(HeraldMax, "herald", "spawns", 1, 1, 5)                                                                                    \
    X(HeraldMode, "herald", "mode", 3, 0, 3)            /* 0 the Eye buff (2015), 1 corruption (2016), 2 Eye + summon (2017), 3 the rideable charger (2024) */ \
    X(HeraldLevelMin, "herald", "level_min", 9, 1, 30)                                                                           \
    X(HeraldHp, "herald", "hp", 7'000, 100, 200'000)                                                                             \
    X(HeraldHpLevel, "herald", "hp_level", 700, 0, 10'000)                                                                       \
    X(HeraldAd, "herald", "ad", 1, 0, 2'000)                                                                                     \
    X(HeraldAdLevel, "herald", "ad_level", 15, 0, 200)                                                                           \
    X(HeraldHit, "herald", "hit_pct", 20, 0, 50)        /* its autoattacks: + % of the target's current health */              \
    X(HeraldEye, "herald", "eye_pct", 12, 0, 50)        /* its open eye: a champion's hit takes this % of her max health */     \
    X(HeraldEyeClosed, "herald", "eye_closed_ms", 6'000, 0, 30'000)                                                              \
    X(HeraldEyeGap, "herald", "eye_gap_ms", 3'000, 0, 30'000)                                                                    \
    X(HeraldEyeMinHp, "herald", "eye_min_hp", 15, 0, 100)                                                                        \
    X(HeraldGold, "herald", "gold", 100, 0, 2'000)                                                                               \
    X(HeraldXp, "herald", "xp", 240, 0, 3'000)                                                                                   \
    X(HeraldPickup, "herald", "pickup_ms", 20'000, 1'000, 120'000) /* the Eye lies there this long */                           \
    X(HeraldHold, "herald", "hold_ms", 240'000, 10'000, 1'200'000) /* held this long, it summons by itself (2015 / 2016: the buff's time) */ \
    X(HeraldChannel, "herald", "channel_ms", 1'000, 0, 10'000)                                                                   \
    X(HeraldMercHp, "herald", "merc_hp", 2'500, 100, 100'000)                                                                    \
    X(HeraldMercHpLevel, "herald", "merc_hp_level", 270, 0, 5'000)                                                               \
    X(HeraldMercAd, "herald", "merc_ad", 80, 0, 1'000)                                                                           \
    X(HeraldCharge, "herald", "charge", 3'000, 0, 20'000) /* the charge's true damage to a structure … */                       \
    X(HeraldChargeCur, "herald", "charge_cur_pct", 0, 0, 100) /* … + % of her current health (2017) … */                        \
    X(HeraldChargeDecay, "herald", "charge_decay_pct", 67, 0, 100) /* … each next charge × this % … */                          \
    X(HeraldChargeSelf, "herald", "charge_self_pct", 66, 0, 100) /* … she loses this % of her current health */                 \
    X(HeraldRodeo, "herald", "rodeo", 1, 0, 1)          /* her summoner rides her and steers */                                \
    X(HeraldBounty, "herald", "bounty", 500, 0, 3'000)                                                                           \
    /* Atakhan: the Hungering Spirit [W-Atakhan] [W-Rose] [RPN-Atakhan] */                                                       \
    X(AtakhanOn, "atakhan", "on", 0, 0, 1)                                                                                       \
    X(AtakhanFirst, "atakhan", "first_ms", 1'200'000, 0, 7'200'000)                                                              \
    X(AtakhanDecide, "atakhan", "decide_ms", 840'000, 0, 7'200'000) /* the side is chosen (score) and the roses grow */         \
    X(AtakhanMode, "atakhan", "mode", 2, 1, 2)          /* 1 two forms (Ruinous / Voracious), 2 Thornbound */                   \
    X(AtakhanRuinous, "atakhan", "ruinous_score", 3'000, 0, 1'000'000) /* the score for the Ruinous form */                     \
    X(AtakhanRoses, "atakhan", "roses", 6, 0, 30)                                                                                \
    X(AtakhanLargeRoses, "atakhan", "large_roses", 6, 0, 30)                                                                     \
    X(AtakhanRoseGrow, "atakhan", "rose_grow_ms", 30'000, 0, 300'000)                                                            \
    X(AtakhanGloomRose, "atakhan", "gloom_rose_pct", 20, 0, 100) /* a rose grows where a champion died */                       \
    X(AtakhanPetalXp, "atakhan", "petal_xp", 20, 0, 200)                                                                         \
    X(AtakhanHpMin, "atakhan", "hp_min", 8'000, 100, 200'000)                                                                    \
    X(AtakhanHpMax, "atakhan", "hp_max", 18'400, 100, 200'000)                                                                   \
    X(AtakhanAdMin, "atakhan", "ad_min", 137, 0, 2'000)                                                                          \
    X(AtakhanAdMax, "atakhan", "ad_max", 212, 0, 2'000)                                                                          \
    X(AtakhanCrown, "atakhan", "crown_pct", 25, 0, 200) /* Ruinous: + % to the epic monster buffs */                            \
    X(AtakhanLife, "atakhan", "false_life_ms", 150'000, 0, 600'000) /* Voracious: back to life once while it lasts … */         \
    X(AtakhanTakedownGold, "atakhan", "takedown_gold", 40, 0, 500) /* … and gold per champion takedown */                       \
    X(AtakhanPurify, "atakhan", "purify_pct", 25, 0, 200) /* Thornbound: + % petal power and XP … */                            \
    X(AtakhanSpiritMin, "atakhan", "spirit_min", 10, 0, 100) /* … extra petals */                                               \
    X(AtakhanSpiritMax, "atakhan", "spirit_max", 20, 0, 100)                                                                     \
    X(AtakhanBlessPct, "atakhan", "bless_pct", 15, 0, 100) /* a kill blesses the ground: % current health, 1.5 s later */      \
    X(AtakhanGold, "atakhan", "gold", 50, 0, 2'000)                                                                              \
    X(AtakhanXp, "atakhan", "xp", 300, 0, 3'000)                                                                                 \
    /* the Rift Scuttler: the River Crab [W-Scuttler] */                                                                         \
    X(ScuttlerOn, "scuttler", "on", 1, 0, 1)                                                                                     \
    X(ScuttlerFirst, "scuttler", "first_ms", 175'000, 0, 7'200'000)                                                              \
    X(ScuttlerRespawn, "scuttler", "respawn_ms", 150'000, 10'000, 3'600'000)                                                     \
    X(ScuttlerMode, "scuttler", "mode", 0, 0, 1)        /* 0 two crabs, a shrine (2018+), 1 the early crab (one, no shrine) */  \
    X(ScuttlerShrine, "scuttler", "shrine_ms", 90'000, 0, 600'000)                                                               \
    X(ScuttlerSpeed, "scuttler", "speed_pct", 30, 0, 100)                                                                        \
    X(ScuttlerVision, "scuttler", "vision", 525, 0, 2'000)                                                                       \
    X(ScuttlerVoidborn, "scuttler", "voidborn_ms", 1'200'000, 0, 7'200'000) /* 0 = never */                                    \
    X(ScuttlerHpMin, "scuttler", "hp_min", 1'550, 100, 50'000)                                                                   \
    X(ScuttlerHpMax, "scuttler", "hp_max", 5'270, 100, 50'000)                                                                   \
    X(ScuttlerGoldMin, "scuttler", "gold_min", 55, 0, 1'000)                                                                     \
    X(ScuttlerGoldMax, "scuttler", "gold_max", 121, 0, 1'000)                                                                    \
    X(ScuttlerXpMin, "scuttler", "xp_min", 100, 0, 1'000)                                                                        \
    X(ScuttlerXpMax, "scuttler", "xp_max", 150, 0, 1'000)                                                                        \
    /* Vilemaw: the Web Mother [W-Vilemaw] */                                                                                    \
    X(VilemawOn, "vilemaw", "on", 1, 0, 1)                                                                                       \
    X(VilemawFirst, "vilemaw", "first_ms", 600'000, 0, 7'200'000)                                                                \
    X(VilemawRespawn, "vilemaw", "respawn_ms", 360'000, 10'000, 3'600'000)                                                       \
    X(VilemawHp, "vilemaw", "hp", 5'931, 100, 200'000)                                                                           \
    X(VilemawHpMin, "vilemaw", "hp_minute", 150, 0, 5'000) /* + health per minute */                                           \
    X(VilemawAd, "vilemaw", "ad", 113, 0, 2'000)                                                                                 \
    X(VilemawAdMin, "vilemaw", "ad_minute", 8, 0, 200)                                                                           \
    X(VilemawBuff, "vilemaw", "buff_ms", 180'000, 10'000, 1'200'000)                                                             \
    X(VilemawGold, "vilemaw", "gold", 190, 0, 3'000)                                                                             \
    X(VilemawXp, "vilemaw", "xp", 290, 0, 3'000)                                                                                 \
    X(VilemawAura, "vilemaw", "aura", 1, 0, 1) /* [tune-3v3] the Gloom-like minion aura (0: a mode's own Crest table instead) */  \
    X(VilemawPitRange, "vilemaw", "pit_range", 0, 0, 3'000) /* 0 keeps the roaming boss */                                       \
    X(VilemawMelee, "vilemaw", "melee_radius", 300, 0, 1'500)                                                                  \
    X(VilemawSlamEvery, "vilemaw", "slam_every", 4, 0, 50) /* every nth melee hit, 0 disables */                                \
    X(VilemawSlamWidth, "vilemaw", "slam_width", 240, 1, 1'500)                                                                 \
    X(VilemawWebMs, "vilemaw", "web_ms", 8'000, 0, 120'000) /* cooldown after pull, 0 disables */                               \
    X(VilemawWebWindup, "vilemaw", "web_windup_ms", 1'000, 100, 5'000)                                                         \
    X(VilemawPullMs, "vilemaw", "pull_ms", 500, 100, 3'000)                                                                     \
    /* objective bounties [Bounty] */                                                                                            \
    X(BountyMode, "bounty", "mode", 2, 0, 2)            /* 0 off, 1 V11.23, 2 V14.21 */                                         \
    X(BountyDelay, "bounty", "delay_ms", 15'000, 0, 120'000) /* on / off this long after the gap crosses the line */            \
    X(BountyGap, "bounty", "gap", 3'000, 100, 50'000)   /* the weighted lead (gold) that turns them on */                       \
    X(BountyMax, "bounty", "max_pct", 60, 0, 300)       /* the bounty grows with the lead up to + this % */                     \
    X(BountyOuter, "bounty", "outer_turret", 250, 0, 3'000)                                                                      \
    X(BountyInner, "bounty", "inner_turret", 400, 0, 3'000)                                                                      \
    /* the rift (the map changed by the rift's element) */                                                                       \
    X(RiftOn, "rift", "on", 1, 0, 1)                                                                                             \
    X(RiftCinderMs, "rift", "cinder_ms", 20'000, 1'000, 600'000) /* Ember: cinders appear this often … */                       \
    X(RiftCinderLife, "rift", "cinder_life_ms", 180'000, 1'000, 1'200'000) /* … and last this long */                          \
    X(RiftHoney, "rift", "honey_heal_pct", 8, 0, 50)    /* (own number) a honeyfruit heals % max health and mana */             \
    X(RiftBloomMs, "rift", "bloom_ms", 12'000, 1'000, 60'000)                                                                    \
    X(RiftBloomRadius, "rift", "bloom_radius", 1'000, 100, 3'000)                                                                \
    X(RiftCone, "rift", "cone_dist", 450, 100, 1'500)   /* a blast cone throws this far (Mire: twice) */                       \
    X(RiftGateCd, "rift", "gate_cd_ms", 30'000, 0, 300'000)                                                                      \
    X(RiftGateChannel, "rift", "gate_channel_ms", 750, 0, 5'000)                                                                 \
    X(RiftGale, "rift", "gale_pct", 20, 0, 100)                                                                                  \
    X(RiftGaleOoc, "rift", "gale_ooc_pct", 35, 0, 100)                                                                           \
    X(RiftRegrow, "rift", "regrow_ms", 60'000, 1'000, 600'000) /* a plant grows back */

enum class EpicKey : std::uint16_t {
#define EM_X(e, o, k, d, lo, hi) e,
    EM_EPIC_KEYS(EM_X)
#undef EM_X
    Count
};
struct EpicKeyInfo {
    const char* obj;
    const char* key;
    std::int64_t def, lo, hi;
};
inline constexpr EpicKeyInfo kEpicKeys[] = {
#define EM_X(e, o, k, d, lo, hi) {o, k, d, lo, hi},
    EM_EPIC_KEYS(EM_X)
#undef EM_X
};
static_assert(std::size(kEpicKeys) == std::size_t(EpicKey::Count));

// the resolved numbers of the current map and game version (lol_objectives.cpp epic_conf())
struct EpicConf {
    std::string era = "2026";
    std::array<std::int64_t, std::size_t(EpicKey::Count)> v{};
    [[nodiscard]] std::int64_t operator[](EpicKey k) const { return v[std::size_t(k)]; }
    [[nodiscard]] bool on() const { return era != "elemental"; }
};

// ---- the eras (rule.epic_era): each changes some keys of the 2026 game ([research] Part A, Part L)
struct EraSet { EpicKey key; std::int64_t value; };
struct EraDef {
    const char* id;
    const char* title;     // what the Map Maker shows (through tr())
    std::vector<EraSet> set;
};
// "elemental" = the objective system off (the map's own epic monsters), "custom" = the 2026 numbers to change key by key
[[nodiscard]] const std::vector<EraDef>& epic_eras();
[[nodiscard]] int epic_key_index(std::string_view obj, std::string_view key);  // −1: unknown
// one line "epic.<objective>.<key> = value" / "epic_era = <era>" into a list of raw lines; false = unknown key / era / bad number
bool check_epic_line(std::string_view key, std::string_view value);

// ---- Dragon Slayer stacks (per kind, by the number of that kind taken) and the souls — [W-Soul] A1.3 / A1.5, legacy L3 / L4
// slayer: value per stack of the kind (100 = 1 %, or one point of haste / move speed)
struct SlayerRow { std::int32_t a, b; };  // the kind's two numbers per stack (see lol_objectives.cpp obj_stats)
inline constexpr SlayerRow kSlayer[3][6] = {
    // 2026: Ember +3 % AD / AP, Tide 2 % missing HP / 5 s, Stone +5 % armour / MR, Gale +5 % slow resist and out-of-combat speed,
    // Storm +5 haste and +5 % attack speed, Mire +6 % tenacity and heal & shield power
    {{300, 300}, {200, 0}, {500, 500}, {500, 500}, {500, 500}, {600, 600}},
    // 2019 (V9.23 … V11.22): Cloud = ultimate haste 12 per stack (V11.1), Ocean 3 % missing health / 5 s; the Ember / Stone values of
    // that time are not in the sources: the 2026 ones (Storm / Mire did not exist then: their pool has the four classic kinds)
    {{300, 300}, {300, 0}, {500, 500}, {1'200, 0}, {500, 500}, {600, 600}},
    // 2016 (V6.9): Ember +8 % AD / AP, Ocean 4 % missing HP and mana / 5 s (V6.10), Mountain +10 % true damage to epics and turrets,
    // Cloud +25 out-of-combat move speed (V6.14) — 3 stacks of a kind at most
    {{800, 800}, {400, 400}, {1'000, 0}, {2'500, 0}, {500, 500}, {600, 600}},
};
// the soul's numbers (A1.5; 2019: L4 — only the bases changed there): base, % bonus AD, % AP, % bonus HP (hundredths of %), cooldown ms.
// Gale: base = % move speed (60 % for 6 s after the ultimate: lol_objectives.cpp); Storm: base = true damage at level 1 (52.94 at 18);
// Mire: base = % more damage and less damage taken below half health
struct SoulRow { std::int32_t base, bad, ap, bhp; std::int32_t cd_ms; };
inline constexpr SoulRow kSoul[2][6] = {
    {{100, 2'250, 1'350, 275, 3'000}, {150, 2'600, 1'700, 700, 0}, {220, 1'600, 1'200, 1'200, 5'000}, {15, 0, 0, 0, 30'000},
     {25, 0, 0, 0, 8'000}, {13, 0, 0, 0, 0}},
    {{90, 2'250, 1'350, 275, 3'000}, {180, 2'600, 1'700, 700, 0}, {225, 1'600, 1'200, 1'200, 5'000}, {10, 0, 0, 0, 30'000},
     {25, 0, 0, 0, 8'000}, {11, 0, 0, 0, 0}},
};
// [L2] the five Dragon Slayer stacks (V4.21 order): 1 +6 % AD / AP, 2 +15 % damage to turrets, 3 +5 % move speed,
// 4 +15 % damage to minions and monsters, 5 doubles them and burns (150 true over 5 s) for 180 s
inline constexpr std::int32_t kFiveStack[4] = {600, 1'500, 500, 1'500};

}  // namespace em
