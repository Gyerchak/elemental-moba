#pragma once
// ======================================================================================
//  [U-680] [fin-aspects] ASPECTS — the loadout's sixth part. Every champion offers kAspectOptions (6) of them; the player
//  picks kAspectPicks (2). An aspect changes ONE skill the champion already has (P W E R T Y — never Q, F or G: those come
//  from the loadout) with .champ skill lines (docs/champion-file.md §3: any field — numbers, conditions w.if…, scaling,
//  stat changes, procs …). No mechanics of its own: the changed SkillDef goes through the usual systems.
//    · at most kAspectVariants aspects per skill;
//    · aspects with the same group > 0 exclude each other (the variants of a skill); the others stack, in their order;
//    · an ultimate only by an aspect marked `ultimate` (rare: at most one per champion);
//    · `w.if+ = …` / `w.stat+ = …` = the first free condition row / stat change of that skill.
//  Data: built-in champions game/loadout/aspects_data.cpp (by name), own champions .champ aspect1 … aspect6, game versions
//  aspect.<champion>.<id>.<key>. Off: the mechanic "aspects" of the allow lists (allow.aspects = 0).
//  Applied at match start (World::add_champion) like the other loadout parts; the client shows the same changed skill.
// ======================================================================================
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "game/content.hpp"
#include "game/loadout/loadout.hpp"  // [final-sim] (bot_loadout)

namespace em {

inline constexpr int kAspectPicks = 2, kAspectVariants = 3;

[[nodiscard]] bool aspects_on();  // the mechanic is allowed now (map + game version)
[[nodiscard]] int aspect_slot(const AspectDef& a);  // the Slot number of the skill its lines change (P 0 … G 8), −1 = none / mixed
[[nodiscard]] std::vector<std::string> aspect_lines(const AspectDef& a);  // its change, one line each
[[nodiscard]] std::string_view aspect_id(const AspectDef& a);
[[nodiscard]] const SkillDef* champion_skill(const ChampionDef& c, int slot);  // its own skill on that key (P W E R T Y), else nullptr
// "" = fine, else the reason: one place / the rules across all of them (variants per skill, ultimates)
[[nodiscard]] std::string aspect_problem(const ChampionDef& c, int i);
[[nodiscard]] std::string aspects_problem(const ChampionDef& c);
[[nodiscard]] bool aspects_exclude(const ChampionDef& c, int a, int b);  // two places that cannot be picked together
// the picks a champion may play with (places with an aspect, no two that exclude each other, 2 at most; 0 when off)
[[nodiscard]] int aspect_picks();  // [U-695] how many a champion picks here (kAspectPicks; Dota-like / Smite-like: their rule)
[[nodiscard]] std::uint8_t validated_aspects(int champ, std::uint8_t picks);
// the skill on `slot` with the picked aspects applied (err: the reason when a line failed)
// ([final-sim] base: another skill of that key to change, e.g. its evolved one; [U-732] more: changes applied after the aspects —
// the picked talents' skill lines, those of other skills are skipped)
[[nodiscard]] SkillDef aspect_applied(const ChampionDef& c, int slot, std::uint8_t picks, std::string* err = nullptr, const SkillDef* base = nullptr,
                                      std::span<const std::string_view> more = {});
// the same, kept (the pointer stays valid for good); nullptr = no picked aspect changes that skill ([final-sim] evolved: of the
// key's evolved skill, ChampionDef evolved; [U-732] talents: the picked talents (talent_bits), their changes of this skill too)
[[nodiscard]] const SkillDef* aspect_skill(int champ, int slot, std::uint8_t picks, bool evolved = false, std::uint8_t talents = 0);
[[nodiscard]] std::uint8_t bot_aspects(int champ);  // a pair that fits the champion's class
[[nodiscard]] Loadout bot_loadout(int champ);       // [final-sim] runes, keystone and aspects by class (server bots, sim_run)
[[nodiscard]] Loadout bot_classic_loadout(int champ);  // [U-699] the old ones by class: a classic rune page and 30 masteries (a mode with only these)
// the picked aspects of `slot` (bits), for texts
[[nodiscard]] std::uint8_t aspects_on_slot(const ChampionDef& c, int slot, std::uint8_t picks);

void fill_builtin_aspects(ChampionDef& c);  // from the built-in table (roster.cpp)
// one key of an aspect: name desc change group ultimate id removed ("" = fine, else the reason)
std::string set_aspect_key(AspectDef& a, std::string_view key, std::string_view value);
// a game version's line aspect.<champion>.<id>.<key> = value (place = new: a new aspect in a free place)
std::string apply_aspect_line(const std::string& champ, const std::string& id, const std::string& key, const std::string& value);
std::string check_all_aspects();  // every champion's aspects ("" = fine)
void aspects_changed();           // the champions changed (version, own champions): the kept skills are made again
[[nodiscard]] unsigned aspects_gen();  // [U-732] changes with every aspects_changed() (the kept talent trees too)
[[nodiscard]] std::string_view keep_text(std::string_view s);  // [U-732] a text set at run time, in a stable home (one copy per text)

struct BuiltinAspects {
    std::string_view champ;
    std::array<AspectDef, kAspectOptions> list;
};
[[nodiscard]] std::span<const BuiltinAspects> builtin_aspect_table();  // aspects_data.cpp

}  // namespace em
