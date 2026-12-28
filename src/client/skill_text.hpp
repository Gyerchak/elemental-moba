#pragma once
// [U-168][U-187] Every number of a skill / champion as readable lines — used by the HUD tooltips
// and the champion wiki screen, so both always show the same.
#include <string>
#include <vector>

#include "client/locale.hpp"
#include "game/content.hpp"
#include "game/loadout/loadout.hpp"

namespace em {

std::string combat_description(std::string_view source);
std::string skill_description(const SkillDef& s);
void skill_payment_lines(std::vector<std::string>& lines, const SkillDef& s, int rank);
std::string skill_effect_name(const SkillDef& s);
std::vector<std::string> skill_lines(const SkillDef& s);      // all fields that are not default, + the damage formula
std::string cond_line(const SkillDef::Cond& c);               // [U-602] one "if … then …" row in words ("" = none)
std::string not_been_text(Quiet e, std::int64_t ms, bool target);  // [U-740] "you have not taken damage for 4 s" (target: "the target has not …")
std::string scale_line(const SkillDef& s);                    // [U-607] its scaling in words ("" = none)
std::string stack_line(const StackRule& own, int kind);      // [U-739] a stacking rule over the table of `kind` (a StatusKind, kStackStat …), one line
std::string stack_line(const SkillDef& s);                    // [U-739] how what it puts on a unit stacks, one line ("" = it puts nothing)
std::string scaling_text(const SkillDef& s);                  // [U-626] its damage ratios with the stats' icons ("+60% ⟨EP⟩ +40% ⟨ATK⟩")
std::string lava_line(const SkillDef& s, int champ = -1);     // [U-658] a lava skill's downside: it hurts you and allies ("" = none)
std::string backfire_line(const SkillDef& s, int champ = -1);  // [U-672] a combustion skill's downside: a stun / knock-up / silence / displacement while casting blows it up on you ("" = none)
std::vector<std::string> champion_lines(const ChampionDef& c); // base stats, growth per level, autoattack, body
// [U-640][U-641] combined abilities in words (translated): a part ("Fire", "key W", "any Tornado", a skill's name), a level
// ("strong: +20% per ability"), a rule's name (inline: the champion maker uses them too), and what a skill combines with (its
// key on champion c: slot, −1 none)
inline std::string mix_part_text(const MixPart& p) {
    static constexpr const char* kKeyNames[] = {"P", "Q", "W", "E", "R", "T", "Y", "G", "H"};  // (F / G show as G / H)
    switch (p.by) {
        case MixBy::Element: return p.value < 4 ? tr(element_name(Element(p.value))) : "?";
        case MixBy::Sub: return p.value < std::size(kSubElementNames) ? tr(kSubElementNames[p.value]) : "?";
        case MixBy::Kind: return trf("any {}", p.value < std::size(kSkillKindNames) ? kSkillKindNames[p.value] : std::string_view("?"));
        case MixBy::Skill: return tr(p.skill);
        case MixBy::Key: return trf("key {}", p.value < std::size(kKeyNames) ? kKeyNames[p.value] : "?");
        case MixBy::None: break;
    }
    return "-";
}
inline std::string mix_level_text(MixLevel l) {
    return l == MixLevel::Minimal ? tr("minimal: only the effect") : trf("{}: +{}% per ability", tr(kMixLevelNames[std::size_t(l)]), kMixLevelPct[std::size_t(l)]);
}
inline std::string mix_rule_name(const MixRule& r, const SkillDef* outcome) { return tr(!r.name.empty() || !outcome ? r.name : outcome->name); }
std::vector<std::string> mix_lines(const SkillDef& d, const ChampionDef* c, int slot);
// [U-483][U-586] one stat bonus as text ("+12 Attack", "+5% of Health"); mult = how many pieces / ranks
std::string fmt_mod(const StatMod& m, int mult = 1);
// [U-586] what a whole loadout gives, summed per stat (setup editor, loading screen, the match)
std::vector<std::string> loadout_stat_lines(const Loadout& lo);
// [U-680] [fin-aspects] aspects in words: the picked ones of a champion ("Wildfire Ring (W), Inner Spark (P)", "none"); what a
// changed skill differs in, one line each ("radius 220 → 286"), from the skill's own lines; an aspect's tooltip
std::string aspects_text(int champ, std::uint8_t picks);
std::vector<std::string> skill_change_lines(const SkillDef& before, const SkillDef& after);
std::vector<std::string> aspect_tip_lines(const ChampionDef& c, int i, float width);
// [U-732] a talent in words: its name, its stat ("+20 Attack") and its skill change ("Air Slash: damage 80 → 96"), one line each
std::vector<std::string> talent_lines(const ChampionDef& c, const TalentDef& t);

// [U-626] every stat has an icon: icons/stats/<name>.png (StatKey names, then the numbers below that are no StatKey).
// tools/art/stat_icons.py draws them all (it reads both lists), a resource pack can replace any of them.
inline constexpr const char* kStatIconExtras[] = {
    "resist_fire", "resist_water", "resist_air", "resist_earth", "wall_damage", "wall_damage_stone", "wall_damage_ice",
    "wall_damage_metal", "slow_resist_ice", "true_sight", "attack_range", "gold", "experience", "minions", "shield",
    "healing", "true_damage", "damage_over_time", "damage_taken", "mitigated"};
enum class StatIcon : std::uint16_t {
    ResistFire = std::uint16_t(StatKey::Count), ResistWater, ResistAir, ResistEarth, WallDamage, WallDamageStone, WallDamageIce,
    WallDamageMetal, SlowResistIce, TrueSight, AttackRange, Gold, Experience, Minions, Shield,
    Healing, TrueDamage, DamageOverTime, DamageTaken, Mitigated, End
};
static_assert(std::size_t(StatIcon::End) - std::size_t(StatKey::Count) == std::size(kStatIconExtras));
// the icon of a stat inside a text line (gfx::icon_tag: text() draws it at text height, left of the value)
std::string stat_icon(StatKey k);
std::string stat_icon(StatIcon k);
// the picture of a loadout thing: icons/<folder>/<name>.png, else the icon of the stat it gives (a pack may lack it,
// a game version may add new ones)
std::string loadout_icon(std::string_view folder, std::string_view name, StatKey fallback);

}  // namespace em
