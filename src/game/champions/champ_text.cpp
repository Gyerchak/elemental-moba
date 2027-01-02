// [U-769] A champion as the text of its .champ file: every setting under its key, the inverse of custom.cpp's parser (the words of the
// enums: champ_names.hpp). Used to write a champion out in full, so its file needs no base (dump_content --flatten / --export), and for
// the resolved dump (dump_content --resolved). A new SkillDef / ChampionDef field gets its line here next to its key in the parser.
#include <algorithm>
#include <format>
#include <string>
#include <utility>
#include <vector>

#include "core/combos.hpp"
#include "core/stat_rules.hpp"
#include "game/champions/champ_names.hpp"
#include "game/champions/custom.hpp"
#include "game/champions/stat_systems.hpp"
#include "game/match/game_rules.hpp"
#include "game/world.hpp"  // (kMobNameList: the summon looks)

namespace em {

using namespace champ_names;

namespace {
using Lines = std::vector<ChampLine>;

// a whole number as the file writes it: "-3" alone would mean "3 less" ([U-482]), so a negative one gets "="
std::string whole(std::int64_t v) { return std::format("{}{}", v < 0 ? "=" : "", v); }
// hundredths as points: 54000 → 540, 280 → 2.8 (sign: without the "=", inside a longer value)
std::string points(std::int64_t v, bool sign = true) {
    return std::format("{}{}", v < 0 && sign ? "=" : "", v % 100 ? std::format("{}", double(v) / 100.0) : std::to_string(v / 100));
}
template <std::size_t N>
std::string word(const std::string_view (&names)[N], std::size_t v) { return v < N ? std::string(names[v]) : whole(std::int64_t(v)); }
std::string status(StatusKind k) { return k == StatusKind::Mute ? "ChiBlock" : word(kStatuses, std::size_t(k)); }  // ([U-474]; Count = None)
std::string stat_name(StatKey k) { return k == StatKey::Count ? "none" : std::string(kStatKeyNames[std::size_t(k)]); }
template <class Names>
std::string bits(const Names& names, std::uint32_t v) {  // the names of the set bits
    std::string out;
    for (std::size_t i = 0; i < std::size(names); ++i)
        if ((v >> i) & 1) out += (out.empty() ? "" : " ") + std::string(names[i]);
    return out;
}
template <class A>
std::string list(const A& a) {
    std::string out;
    for (const auto x : a) out += (out.empty() ? "" : " ") + std::to_string(std::int64_t(x));
    return out;
}
std::string hit_key(const SkillDef::HitKey& k) { return std::format("{} {} {} {} {}", int(k.at), k.size, k.len, k.rot, k.fwd); }
std::string colour(std::uint32_t c) { return std::format("{:06x}", c); }
std::string pct_stat(std::int32_t v, bool pct) { return points(v, false) + (pct ? "%" : ""); }

// a look (vis.<key>), only the keys in `on` (kLook… bits)
void look(Lines& o, const std::string& pre, const SkillDef::Visual& v, std::uint16_t on) {
    const auto put = [&](std::uint16_t bit, const char* key, std::string text) {
        if (on & bit) o.push_back({pre + key, std::move(text)});
    };
    put(kLookColour, "colour", colour(v.colour)), put(kLookFill, "fill", whole(v.fill)), put(kLookGlow, "glow", whole(v.glow)), put(kLookTrail, "trail", whole(v.trail));
    put(kLookFlash, "flash", whole(v.flash)), put(kLookParticles, "particles", whole(v.particles)), put(kLookMarkMs, "mark_ms", whole(v.mark_ms));
    put(kLookSize, "size", whole(v.size_pct)), put(kLookSheet, "sheet", std::string(v.sheet)), put(kLookFrames, "frames", whole(v.frames));
    put(kLookFps, "fps", whole(v.fps)), put(kLookMode, "mode", whole(v.mode));
}

void autos_fields(Lines& o, const std::string& pre, const AutoAttackDef& a) {
    const auto n = [&](const char* key, std::int64_t v) { o.push_back({pre + key, whole(v)}); };
    const auto sub = [](std::uint8_t s) { return s == 255 ? std::string("Usual") : word(kSubs, s); };
    n("hits", a.hits), n("hit_pct", a.hit_pct), n("hit_gap_ms", a.hit_gap_ms), n("period_pct", a.period_pct);
    o.push_back({pre + "shape", word(kShapes, std::size_t(a.shape))}), o.push_back({pre + "sub", sub(a.sub)}), o.push_back({pre + "sub2", sub(a.sub2)});
    n("sub2_pct", a.sub2_pct), n("move_while_attacking", a.move_while_attacking), n("splash_radius", a.splash_radius), n("splash_pct", a.splash_pct);
    n("line_length", a.line_length), n("line_width", a.line_width), n("chain_count", a.chain_count), n("chain_range", a.chain_range), n("chain_pct", a.chain_pct);
    n("hits_walls", a.hits_walls), n("wall_pct", a.wall_pct), n("hits_bushes", a.hits_bushes), n("from_water", a.from_water), n("pellets", a.pellets);
    n("spread", a.spread), n("land_ms", a.land_ms), n("land_radius", a.land_radius), n("range_add", a.range_add), n("range_pct", a.range_pct), n("ammo", a.ammo);
    for (std::size_t i = 0; i < a.prog.size(); ++i) n(std::format("prog{}", i + 1).c_str(), a.prog[i]);
    n("prog_reset_ms", a.prog_reset_ms), n("windup_pct", a.windup_pct);
}
}  // namespace

std::vector<ChampLine> skill_fields(const SkillDef& d) {
    Lines o;
    o.reserve(400);
    const auto t = [&](const char* key, std::string v) { o.push_back({key, std::move(v)}); };
    const auto n = [&](const char* key, std::int64_t v) { o.push_back({key, whole(v)}); };
    // ---- what it is
    t("name", std::string(d.name)), t("desc", std::string(d.desc)), t("passive_desc", std::string(d.passive_desc));
    t("kind", word(kKinds, std::size_t(d.kind))), t("sub", word(kSubs, std::size_t(d.sub))), t("passive", word(kPassives, std::size_t(d.passive)));
    n("ultimate", d.ultimate), n("unlock_level", d.unlock_level), n("rank_step", d.rank_step), n("rank_cap", d.rank_cap);
    n("rank_limit", d.rank_limit);
    if (d.innate != Innate::None && std::size_t(d.innate) < kInnateNames.size())
        t("innate", std::string(kInnateNames[std::size_t(d.innate)]));
    for (std::size_t i=0; i<d.exact_cost.size(); ++i) {
        if (d.exact_cost[i] >= 0) o.push_back({std::format("cost_rank{}",i+1), whole(d.exact_cost[i])});
        if (d.exact_dmg[i] >= 0) o.push_back({std::format("dmg_rank{}",i+1), whole(d.exact_dmg[i])});
        if (d.exact_cd[i] >= 0) o.push_back({std::format("cd_rank{}",i+1), whole(d.exact_cd[i])});
        if (d.exact_ad_bp[i] >= 0) o.push_back({std::format("ad_rank{}_bp",i+1), whole(d.exact_ad_bp[i])});
        if (d.exact_bonus_ad_bp[i] >= 0) o.push_back({std::format("bonus_ad_rank{}_bp",i+1), whole(d.exact_bonus_ad_bp[i])});
        if (d.exact_ap_bp[i] >= 0) o.push_back({std::format("ap_rank{}_bp",i+1), whole(d.exact_ap_bp[i])});
    }
    if (d.caster.hp) n("caster_hp_bp", d.caster.hp);
    if (d.caster.bonus_hp) n("caster_bonus_hp_bp", d.caster.bonus_hp);
    if (d.caster.armour) n("caster_armour_bp", d.caster.armour);
    if (d.caster.bonus_armour) n("caster_bonus_armour_bp", d.caster.bonus_armour);
    if (d.caster.mr) n("caster_mr_bp", d.caster.mr);
    if (d.caster.bonus_mr) n("caster_bonus_mr_bp", d.caster.bonus_mr);
    if (d.caster.hp_rank) n("caster_hp_rank_bp", d.caster.hp_rank);
    if (d.caster.bonus_hp_rank) n("caster_bonus_hp_rank_bp", d.caster.bonus_hp_rank);
    if (d.recovery_field) n("recovery_field", d.recovery_field);
    if (d.charge_haste) n("charge_haste", d.charge_haste);
    if (d.empower_refresh_on_use) n("empower_refresh_on_use", d.empower_refresh_on_use);
    if (d.cooldown_from_first) n("cooldown_from_first", d.cooldown_from_first);
    if (d.charge_ms_rank) n("charge_ms_rank", d.charge_ms_rank);
    if (d.charges_rank) n("charges_rank", d.charges_rank);
    if (d.hp_cost) n("hp_cost", d.hp_cost);
    if (d.hp_cost_rank) n("hp_cost_rank", d.hp_cost_rank);
    if (d.hp_cost_max_pct) n("hp_cost_max_pct", d.hp_cost_max_pct);
    if (d.hp_cost_current_pct) n("hp_cost_current_pct", d.hp_cost_current_pct);
    if (d.hp_cost_ad) n("hp_cost_ad", d.hp_cost_ad);
    if (d.hp_min_pct) n("hp_min_pct", d.hp_min_pct);
    // ---- numbers
    n("dmg", d.dmg), n("dmg_rank", d.dmg_rank), n("ep", d.ep), n("ad", d.ad), n("bonus_ad", d.bonus_ad), n("ap", d.ap);
    t("dmg_type", word(kDmgTypes, d.dmg_type)), n("true_pct", d.true_pct), n("pct_current_hp", d.pct_current_hp), n("pct_max_hp", d.pct_max_hp);
    n("pct_max_hp_rank", d.pct_max_hp_rank), n("pct_max_hp_mob_cap", d.pct_max_hp_mob_cap);
    n("flip_ms", d.flip_ms), n("ground_root_ms", d.ground_root_ms), n("ground_root_ms_rank", d.ground_root_ms_rank);
    n("pct_missing_hp", d.pct_missing_hp), n("range", d.range), n("width", d.width), n("speed", d.speed), n("radius", d.radius), n("cast_ms", d.cast_ms);
    n("cd_ms", d.cd_ms), n("cd_rank", d.cd_rank), n("cost", d.cost), n("cost_first", d.cost_first), n("dur_ms", d.dur_ms), n("delay_ms", d.delay_ms);
    n("tick_ms", d.tick_ms);
    n("range_rank", d.range_rank), n("width_rank", d.width_rank), n("radius_rank", d.radius_rank), n("dur_ms_rank", d.dur_ms_rank), n("cost_rank", d.cost_rank);
    n("casts", d.casts), n("recast_ms", d.recast_ms), n("charges", d.charges), n("charge_ms", d.charge_ms), n("charge_gap_ms", d.charge_gap_ms), n("charge_on", d.charge_on);
    n("charge_up_ms", d.charge_up_ms), n("charge_range_pct", d.charge_range_pct), n("charge_dmg_pct", d.charge_dmg_pct), n("charge_cc_full", d.charge_cc_full);
    // ---- the shape
    t("geo", word(kGeos, std::size_t(d.geo))), n("inner", d.inner), n("sweet_pct", d.sweet_pct), t("sweet_zone", word(kZones, std::size_t(d.sweet_zone)));
    n("sweet_size", d.sweet_size), n("sweet_from", d.sweet_from), n("reach_height", d.reach_height);
    if (d.npoly) {
        std::string p;
        for (std::size_t i = 0; i + 1 < d.npoly; i += 2) p += std::format("{}{},{}", i ? " " : "", int(d.poly[i]), int(d.poly[i + 1]));
        t("poly", p);
    }
    for (std::size_t i = 0; i < d.nkeys && i < d.keys.size(); ++i) t(std::format("key{}", i + 1).c_str(), hit_key(d.keys[i]));
    for (std::size_t i = 0; i < d.look_nkeys && i < d.look_keys.size(); ++i) t(std::format("look.key{}", i + 1).c_str(), hit_key(d.look_keys[i]));
    n("key_count", d.nkeys), n("look.key_count", d.look_nkeys), n("key_loop_ms", d.key_loop_ms);
    // ---- aiming and casting
    n("targeted", d.targeted), n("ally", d.ally), t("aim", d.aim == Aim::Facing ? "Facing" : "Cursor"), n("turns_caster", d.turns_caster);
    t("move", d.move == CastMove::Free ? "Free" : d.move == CastMove::Slowed ? "Slowed" : "Rooted"), n("free_cast", d.free_cast), n("interrupt", d.interrupt);
    n("melee", d.melee), n("ground", d.ground), n("sensed_target", d.sensed_target), n("aa_reset", d.aa_reset), n("keep_windup", d.keep_windup), n("field_silence", d.field_silence), n("arcane", d.arcane), n("group", d.group);
    n("source_first", d.source_first), n("air_use", d.air_use), n("full_moon_only", d.full_moon_only), n("self_root_ms", d.self_root_ms);
    t("needs", bits(kNeedNames, d.needs)), n("needs_range", d.needs_range);
    t("target_side", d.target_side < 0 ? "auto" : d.target_side == 0 ? "enemy" : d.target_side == 1 ? "ally" : d.target_side == 2 ? "both" : "self");
    // ---- what it passes and hits
    n("pierce", d.pierce), n("through_walls", d.through_walls), t("hits", bits(kUnitCats, d.hits)), n("stop_on", d.stop_on), n("pass_on_kill", d.pass_on_kill);
    n("pass_units", d.pass_units), n("burrow", d.burrow), t("dash_units", d.dash_units < 0 ? "Usual" : bits(kUnitCats, std::uint32_t(d.dash_units)));
    t("dash_terrain", d.dash_terrain < 0 ? "Usual" : bits(kCollLayers, std::uint32_t(d.dash_terrain))), n("teleport", d.teleport), n("pass_walls", d.pass_walls);
    n("phase_ms", d.phase_ms), n("wall_hit_pct", d.wall_hit_pct);
    // ---- crowd control, pushes and pulls
    t("cc", status(d.cc)), n("cc_ms", d.cc_ms), n("cc_val", d.cc_val), n("cc_ms_rank", d.cc_ms_rank), n("cc_val_rank", d.cc_val_rank), n("cc_sweet_only", d.cc_sweet_only);
    t("cc2", status(d.cc2)), n("cc2_ms", d.cc2_ms), n("cc_groups", d.cc_groups), t("self_cc", status(d.self_cc)), n("self_cc_ms", d.self_cc_ms), n("self_cc_val", d.self_cc_val);
    if (d.ally_mobility_shield) n("ally_mobility_shield", d.ally_mobility_shield);
    if (d.ally_shield_amp_pct) n("ally_shield_amp_pct", d.ally_shield_amp_pct);
    if (d.ally_shield_threshold_pct) n("ally_shield_threshold_pct", d.ally_shield_threshold_pct);
    if (d.ally_hit_charges) n("ally_hit_charges", d.ally_hit_charges);
    if (d.ally_hit_slow_ap) n("ally_hit_slow_ap", d.ally_hit_slow_ap);
    if (d.ball_defence) n("ball_defence", d.ball_defence);
    t("ally_cc", status(d.ally_cc)), n("ally_cc_ms", d.ally_cc_ms), n("ally_cc_val", d.ally_cc_val), n("knock", d.knock), n("knock_rank", d.knock_rank), n("knock_from", d.knock_from);
    n("dispel", d.dispel), n("tether_ms", d.tether_ms), n("tether_radius", d.tether_radius), n("pull", d.pull), n("pull_to", d.pull_to), n("grapple", d.grapple);
    if (d.tether_follow) n("tether_follow", 1);
    if (d.tether_pulses) n("tether_pulses", d.tether_pulses);
    if (d.cc2_ms_rank) n("cc2_ms_rank", d.cc2_ms_rank);
    n("grapple_speed", d.grapple_speed), n("pin_range", d.pin_range), t("wall_cc", status(d.wall_cc)), n("wall_cc_ms", d.wall_cc_ms), n("wall_dmg_pct", d.wall_dmg_pct);
    n("carry_ms", d.carry_ms), n("kick", d.kick), n("kick_pct", d.kick_pct), n("kick_up_ms", d.kick_up_ms), n("kick_bodies", d.kick_bodies), n("base_dirs", d.base_dirs);
    n("sleep_delay_ms", d.sleep_delay_ms), n("drowsy_slow", d.drowsy_slow), n("shield_break", d.shield_break);
    t("same_source", kStackNames[std::size_t(d.stack.same)]), t("other_source", kStackNames[std::size_t(d.stack.other)]), n("max_stacks", d.stack.max);
    t("source_is", kStackByNames[d.stack.by]), t("values", kCombineNames[std::size_t(d.stack.combine)]);
    // ---- stats: changes for a time, while learned, permanent stacks
    for (std::size_t i = 0; i < d.stat_changes.size(); ++i)
        if (const SkillDef::StatChange& c = d.stat_changes[i]; c.key != StatKey::Count)
            t(std::format("stat{}", i + 1).c_str(), std::format("{} {} {} {}{}", stat_name(c.key), pct_stat(c.value, c.pct), c.ms, c.how == 1 ? "self" : c.how == 2 ? "steal" : "hit",
                                                                 c.stacks != 1 ? std::format(" x{}", int(c.stacks)) : std::string()));
    for (const SkillDef::Learned& l : d.learned)
        if (l.key != StatKey::Count) {
            t(("learned." + stat_name(l.key)).c_str(), l.pct ? pct_stat(l.base, true) : whole(l.base));
            if (l.per_rank) t(("learned_rank." + stat_name(l.key)).c_str(), l.pct ? pct_stat(l.per_rank, true) : whole(l.per_rank));
        }
    t("stack", std::format("{} {}", stat_name(d.stack_key), points(d.stack_value, false))), n("stack_size", d.stack_size), n("aura", d.aura);
    t("item_stat", std::format("{} {}", stat_name(d.item_stat), points(d.item_stat_value, false)));
    // ---- conditions, scaling, marks
    for (std::size_t i = 0; i < d.conds.size(); ++i) {
        const std::string row = cond_row_text(d.conds[i]);
        t(std::format("if{}", i + 1).c_str(), row.empty() ? "none" : row);
    }
    t("scale", d.scale_by ? scale_text(d) : std::string("none"));
    n("ground_mark", d.ground_mark), n("ground_ms", d.ground_ms), n("ground_ms_rank", d.ground_ms_rank), n("ground_radius", d.ground_radius);
    n("mark", d.mark), n("mark_use", d.mark_use), n("mark_ms", d.mark_ms), n("mark_dmg_pct", d.mark_dmg_pct), n("mark_trigger", d.mark_trigger), n("mark_pop", d.mark_pop);
    n("mark_pop_lvl", d.mark_pop_lvl), n("mark_pop_hp", d.mark_pop_hp), n("mark_pop_heal", d.mark_pop_heal), n("mark_sides", d.mark_sides);
    n("chance1", d.chances[0].pct), n("chance1_on", d.chances[0].on), n("chance2", d.chances[1].pct), n("chance2_on", d.chances[1].on), n("chance_off", d.chance_off);
    n("unavoidable", d.unavoidable), n("unavoidable_cc", d.unavoidable_cc), n("crit", d.crit), n("crit_pct", d.crit_pct);
    // ---- cooldowns
    n("cd_reset_if", d.cd_reset_if), n("cd_reset_pct", d.cd_reset_pct), n("cd_reset_ms", d.cd_reset_ms), n("cd_reset_slots", d.cd_reset_slots);
    n("duelist_era", d.duelist_era);
    if (d.terrain_blade) n("terrain_blade", 1);
    if (d.empower_skill) n("empower_skill", 1);
    n("cd_reset_floor_ms", d.cd_reset_floor_ms), n("cd_reset_window_ms", d.cd_reset_window_ms), n("lock_ms", d.lock_ms), n("lock_slots", d.lock_slots), t("lvl_at", list(d.lvl_at)), t("lvl_cd_ms", list(d.lvl_cd_ms));
    t("lvl_revive_hp", list(d.lvl_revive_hp));
    // ---- cast stages, parts
    for (std::size_t i = 0; i < d.stages.size(); ++i) {
        const SkillDef::CastStage& s = d.stages[i];
        const std::string pre = std::format("stage{}.", i + 1);
        const auto sn = [&](const char* key, std::int64_t v) { o.push_back({pre + key, whole(v)}); };
        o.push_back({pre + "kind", word(kKinds, std::size_t(s.kind))}), o.push_back({pre + "geo", word(kGeos, std::size_t(s.geo))});
        o.push_back({pre + "sweet_zone", word(kZones, std::size_t(s.sweet_zone))});
        sn("range", s.range), sn("width", s.width), sn("radius", s.radius), sn("dmg_pct", s.dmg_pct), sn("sweet_pct", s.sweet_pct), sn("inner", s.inner), sn("sweet_size", s.sweet_size);
        if (s.cc != StatusKind::Count) o.push_back({pre + "cc", status(s.cc)});
        sn("cc_ms", s.cc_ms);
        if (s.cost >= 0) sn("cost", s.cost);
        look(o, pre + "vis.", d.stage_vis[i], d.stage_vis_set[i]);
    }
    if (d.part_key) t("key", std::string(1, kKeyLetters[std::size_t(d.part_key - 1)]));
    if (d.part_key) n("at_ms", d.part_at_ms), t("from", d.part_from == 3 ? "direction" : d.part_from == 2 ? "volley" : d.part_from ? "aim" : "caster");
    // ---- the look
    look(o, "vis.", d.vis, 0xffff);
    t("popup", word(kPopupNames, d.popup)), n("light", d.light), n("light_ms", d.light_ms), n("heat", d.heat), n("sweet_heat", d.sweet_heat);
    // ---- autoattacks and passives that go off
    n("proc", d.proc), n("proc_cd_ms", d.proc_cd_ms), n("proc_dmg", d.proc_dmg), n("proc_pct_max_hp", d.proc_pct_max_hp), n("proc_heal_pct", d.proc_heal_pct);
    n("proc_pct_max_hp_rank", d.proc_pct_max_hp_rank);
    n("proc_dmg_growth", d.proc_dmg_growth);
    n("proc_ad_pct", d.proc_ad_pct);
    n("proc_ad_growth", d.proc_ad_growth);
    n("proc_bonus_ad_pct", d.proc_bonus_ad_pct);
    n("proc_ap_pct", d.proc_ap_pct);
    n("proc_hp_growth_bp", d.proc_hp_growth_bp);
    n("proc_hp_ap_bp", d.proc_hp_ap_bp);
    n("proc_current_hp_bp", d.proc_current_hp_bp);
    n("proc_nonchamp_cap", d.proc_nonchamp_cap);
    n("proc_minion_pct", d.proc_minion_pct);
    n("proc_monster_pct", d.proc_monster_pct);
    n("proc_tower_pct", d.proc_tower_pct);
    n("proc_new_target", d.proc_new_target);
    n("proc_behind", d.proc_behind);
    n("proc_per_target", d.proc_per_target);
    n("proc_cc_growth_ms", d.proc_cc_growth_ms);
    n("proc_heal_below", d.proc_heal_below);
    n("proc_heal_low_pct", d.proc_heal_low_pct);
    n("proc_heal_low_below", d.proc_heal_low_below);
    n("proc_heal_hp_growth_bp", d.proc_heal_hp_growth_bp);
    n("proc_shield_growth100", d.proc_shield_growth100);
    n("proc_shield_ap_pct", d.proc_shield_ap_pct);
    n("proc_shield_hp_pct", d.proc_shield_hp_pct);
    n("proc_shield_bonus_hp_pct", d.proc_shield_bonus_hp_pct);
    n("proc_shield_mana_pct", d.proc_shield_mana_pct);
    n("proc_shield_ms", d.proc_shield_ms);
    n("proc_dot", d.proc_dot), n("proc_dot_rank", d.proc_dot_rank);
    n("proc_dot_bonus_ad_bp", d.proc_dot_bonus_ad_bp), n("proc_dot_ap_bp", d.proc_dot_ap_bp);
    if (d.ad_rank) n("ad_rank", d.ad_rank);
    if (d.bonus_ad_rank) n("bonus_ad_rank", d.bonus_ad_rank);
    if (d.ap_rank) n("ap_rank", d.ap_rank);
    if (d.self_stat1_rank) n("self_stat1_rank", d.self_stat1_rank);
    if (d.self_stat2_rank) n("self_stat2_rank", d.self_stat2_rank);
    if (d.self_stat1_ms_rank) n("self_stat1_ms_rank", d.self_stat1_ms_rank);
    if (d.attack_range_growth) n("attack_range_growth", d.attack_range_growth);
    if (d.range_growth) n("range_growth", d.range_growth);
    if (d.bonus_hp_per_ad) n("bonus_hp_per_ad", d.bonus_hp_per_ad);
    if (d.defences_to_ad_pct) n("defences_to_ad_pct", d.defences_to_ad_pct);
    if (d.bonus_hp_per_ap) n("bonus_hp_per_ap", d.bonus_hp_per_ap);
    if (d.ap_to_hp_pct) n("ap_to_hp_pct", d.ap_to_hp_pct);
    if (d.crit_multiplier) n("crit_multiplier", d.crit_multiplier);
    if (d.excess_crit_ad_pct) n("excess_crit_ad_pct", d.excess_crit_ad_pct);
    if (d.proc_mana_base100) n("proc_mana_base100", d.proc_mana_base100);
    if (d.proc_mana_growth100) n("proc_mana_growth100", d.proc_mana_growth100);
    if (d.proc_mana_champion_pct) n("proc_mana_champion_pct", d.proc_mana_champion_pct);
    if (d.proc_also) n("proc_also", d.proc_also);
    if (d.proc_target_below) n("proc_target_below", d.proc_target_below);
    if (d.proc_skill_damage_only) n("proc_skill_damage_only", d.proc_skill_damage_only);
    if (d.proc_champion_stack) n("proc_champion_stack", d.proc_champion_stack);
    if (d.speed_amp_pct) n("speed_amp_pct", d.speed_amp_pct);
    if (d.speed_amp_growth) n("speed_amp_growth", d.speed_amp_growth);
    if (d.tower_haste_pct) n("tower_haste_pct", d.tower_haste_pct);
    if (d.speed_ad_pct) n("speed_ad_pct", d.speed_ad_pct);
    if (d.speed_ad_growth) n("speed_ad_growth", d.speed_ad_growth);
    if (d.missing_as_bp) n("missing_as_bp", d.missing_as_bp);
    if (d.missing_as_growth_bp) n("missing_as_growth_bp", d.missing_as_growth_bp);
    if (d.missing_ls_bp) n("missing_ls_bp", d.missing_ls_bp);
    if (d.missing_ls_growth_bp) n("missing_ls_growth_bp", d.missing_ls_growth_bp);
    if (d.near_death_heal_bp) n("near_death_heal_bp", d.near_death_heal_bp);
    if (d.near_death_growth_bp) n("near_death_growth_bp", d.near_death_growth_bp);
    if (d.shared_xp_refund_pct) n("shared_xp_refund_pct", d.shared_xp_refund_pct);
    if (d.kill_gold_die) n("kill_gold_die", d.kill_gold_die);
    if (d.kill_skill_mana) n("kill_skill_mana", d.kill_skill_mana);
    if (d.kill_skill_mana_growth) n("kill_skill_mana_growth", d.kill_skill_mana_growth);
    if (d.kill_mana_once) n("kill_mana_once", d.kill_mana_once);
    if (d.kill_mana_once_rank) n("kill_mana_once_rank", d.kill_mana_once_rank);
    if (d.hit_stack_epic_pct) n("hit_stack_epic_pct", d.hit_stack_epic_pct);
    if (d.slow_per_100_ap) n("slow_per_100_ap", d.slow_per_100_ap);
    if (d.practice_slot) n("practice_slot", d.practice_slot);
    if (d.practice_ratio) n("practice_ratio", d.practice_ratio);
    if (d.practice_crit_ratio) n("practice_crit_ratio", d.practice_crit_ratio);
    if (d.proc_champion_only) n("proc_champion_only", d.proc_champion_only);
    if (d.proc_skill_slot) n("proc_skill_slot", d.proc_skill_slot);
    if (d.proc_cd_reduction) n("proc_cd_reduction", d.proc_cd_reduction);
    if (d.proc_heal_growth100) n("proc_heal_growth100", d.proc_heal_growth100);
    if (d.proc_attached_heal) n("proc_attached_heal", d.proc_attached_heal);
    if (d.proc_speed) n("proc_speed", d.proc_speed);
    if (d.proc_speed_growth) n("proc_speed_growth", d.proc_speed_growth);
    if (d.proc_speed_decay_ms) n("proc_speed_decay_ms", d.proc_speed_decay_ms);
    if (d.proc_dot_total) n("proc_dot_total", d.proc_dot_total);
    if (d.proc_dot_growth) n("proc_dot_growth", d.proc_dot_growth);
    if (d.proc_dot_hp_bp) n("proc_dot_hp_bp", d.proc_dot_hp_bp);
    if (d.proc_dot_hp_ap_bp) n("proc_dot_hp_ap_bp", d.proc_dot_hp_ap_bp);
    if (d.proc_dot_camp_cap) n("proc_dot_camp_cap", d.proc_dot_camp_cap);
    if (d.proc_dot_camp_growth) n("proc_dot_camp_growth", d.proc_dot_camp_growth);
    if (d.proc_dot_tower_pct) n("proc_dot_tower_pct", d.proc_dot_tower_pct);
    if (d.proc_dot_stack_pct) n("proc_dot_stack_pct", d.proc_dot_stack_pct);
    if (d.proc_dot_stack_max) n("proc_dot_stack_max", d.proc_dot_stack_max);
    if (d.proc_dot_heal_pct) n("proc_dot_heal_pct", d.proc_dot_heal_pct);
    if (d.proc_dot_death_heal_pct) n("proc_dot_death_heal_pct", d.proc_dot_death_heal_pct);
    if (d.pass_champion_ms) n("pass_champion_ms", d.pass_champion_ms);
    if (d.travel_charge_units) n("travel_charge_units", d.travel_charge_units);
    if (d.charge_cast_slot) n("charge_cast_slot", d.charge_cast_slot);
    if (d.charge_per_cast) n("charge_per_cast", d.charge_per_cast);
    if (d.charge_auto_cost) n("charge_auto_cost", d.charge_auto_cost);
    if (d.cooldown_attack_period) n("cooldown_attack_period", d.cooldown_attack_period);
    if (d.dash_landing) n("dash_landing", d.dash_landing);
    if (d.snapback_ms) n("snapback_ms", d.snapback_ms);
    if (d.snapback_delay_ms) n("snapback_delay_ms", d.snapback_delay_ms);
    if (d.snapback_queue_ms) n("snapback_queue_ms", d.snapback_queue_ms);
    if (d.minion_bonus) n("minion_bonus", d.minion_bonus);
    if (d.minion_bonus_growth) n("minion_bonus_growth", d.minion_bonus_growth);
    if (d.kill_mana_pct) n("kill_mana_pct", d.kill_mana_pct);
    if (d.infection_ms) n("infection_ms", d.infection_ms);
    if (d.infection_amp_pct) n("infection_amp_pct", d.infection_amp_pct);
    if (d.infection_heal_pct) n("infection_heal_pct", d.infection_heal_pct);
    if (d.infection_extra_pct) n("infection_extra_pct", d.infection_extra_pct);
    if (d.decoy_arm_ms) n("decoy_arm_ms", d.decoy_arm_ms);
    if (d.decoy_every) n("decoy_every", d.decoy_every);
    if (d.decoy_monster) n("decoy_monster", d.decoy_monster);
    if (d.decoy_haste_bp) n("decoy_haste_bp", d.decoy_haste_bp);
    if (d.decoy_haste_rank_bp) n("decoy_haste_rank_bp", d.decoy_haste_rank_bp);
    if (d.decoy_haste_ms) n("decoy_haste_ms", d.decoy_haste_ms);
    if (d.copy_hit.base) n("copy_dmg", d.copy_hit.base);
    if (d.copy_hit.per_rank) n("copy_dmg_rank", d.copy_hit.per_rank);
    if (d.copy_hit.ap) n("copy_ap", d.copy_hit.ap);
    if (d.follow_hit.base) n("follow_dmg", d.follow_hit.base);
    if (d.follow_hit.per_rank) n("follow_dmg_rank", d.follow_hit.per_rank);
    if (d.follow_hit.ap) n("follow_ap", d.follow_hit.ap);
    if (d.copy_follow_hit.base) n("copy_follow_dmg", d.copy_follow_hit.base);
    if (d.copy_follow_hit.per_rank) n("copy_follow_dmg_rank", d.copy_follow_hit.per_rank);
    if (d.copy_follow_hit.ap) n("copy_follow_ap", d.copy_follow_hit.ap);
    if (d.dash_target_only) n("dash_target_only", d.dash_target_only);
    if (d.dash_pursuit) n("dash_pursuit", d.dash_pursuit);
    if (d.mark_recast_protection) n("mark_recast_protection", d.mark_recast_protection);
    if (d.hit_stack_max) n("hit_stack_max", d.hit_stack_max);
    if (d.hit_stack_ms) n("hit_stack_ms", d.hit_stack_ms);
    if (d.hit_stack_apply) n("hit_stack_apply", d.hit_stack_apply);
    if (d.hit_stack_spend) n("hit_stack_spend", d.hit_stack_spend);
    if (d.hit_stack_consume) n("hit_stack_consume", d.hit_stack_consume);
    if (d.hit_stack_skip_first) n("hit_stack_skip_first", d.hit_stack_skip_first);
    if (d.hit_stack_damage) n("hit_stack_damage", d.hit_stack_damage);
    if (d.hit_stack_rank) n("hit_stack_rank", d.hit_stack_rank);
    if (d.hit_stack_ad_bp) n("hit_stack_ad_bp", d.hit_stack_ad_bp);
    if (d.hit_stack_ad_rank_bp) n("hit_stack_ad_rank_bp", d.hit_stack_ad_rank_bp);
    if (d.hit_stack_bonus_ad_bp) n("hit_stack_bonus_ad_bp", d.hit_stack_bonus_ad_bp);
    if (d.hit_stack_ap_bp) n("hit_stack_ap_bp", d.hit_stack_ap_bp);
    if (d.hit_stack_magic_ap_bp) n("hit_stack_magic_ap_bp", d.hit_stack_magic_ap_bp);
    if (d.hit_stack_hp_bp) n("hit_stack_hp_bp", d.hit_stack_hp_bp);
    if (d.hit_stack_hp_rank_bp) n("hit_stack_hp_rank_bp", d.hit_stack_hp_rank_bp);
    if (d.hit_stack_hp_ap_bp) n("hit_stack_hp_ap_bp", d.hit_stack_hp_ap_bp);
    if (d.hit_refund_ms) n("hit_refund_ms", d.hit_refund_ms);
    if (d.hit_magic_hp_bp) n("hit_magic_hp_bp", d.hit_magic_hp_bp);
    if (d.hit_magic_hp_bonus_ad_bp) n("hit_magic_hp_bonus_ad_bp", d.hit_magic_hp_bonus_ad_bp);
    if (d.hit_magic_min) n("hit_magic_min", d.hit_magic_min);
    if (d.hit_magic_cap) n("hit_magic_cap", d.hit_magic_cap);
    if (d.kill_attack_power_pct) n("kill_attack_power_pct", d.kill_attack_power_pct);
    if (d.stealth_delay_ms) n("stealth_delay_ms", d.stealth_delay_ms);
    if (d.stealth_growth_ms) n("stealth_growth_ms", d.stealth_growth_ms);
    if (d.proc_heal_base) n("proc_heal_base", d.proc_heal_base);
    if (d.proc_heal_growth) n("proc_heal_growth", d.proc_heal_growth);
    if (d.proc_heal_ap) n("proc_heal_ap", d.proc_heal_ap);
    if (d.mana_pct_per_100_ap) n("mana_pct_per_100_ap", d.mana_pct_per_100_ap);
    if (d.fixed_recast_gap_ms) n("fixed_recast_gap_ms", d.fixed_recast_gap_ms);
    if (d.parts_on_recast) n("parts_on_recast", d.parts_on_recast);
    if (d.part_targets) n("part_targets", d.part_targets);
    if (d.impact_field) n("impact_field", d.impact_field);
    if (d.volley_per_rank) n("volley_per_rank", d.volley_per_rank);
    if (d.lob_ms) n("lob_ms", d.lob_ms);
    if (d.impact_radius) n("impact_radius", d.impact_radius);
    if (d.impact_cc_delay_ms) n("impact_cc_delay_ms", d.impact_cc_delay_ms);
    if (d.impact_hit_only) n("impact_hit_only", d.impact_hit_only);
    if (d.impact_champions) n("impact_champions", d.impact_champions);
    if (d.impact_primary_cc) n("impact_primary_cc", d.impact_primary_cc);
    if (d.impact_sight) n("impact_sight", d.impact_sight);
    if (d.impact_sight_ms) n("impact_sight_ms", d.impact_sight_ms);
    if (d.damage_block) n("damage_block", d.damage_block);
    if (d.monster_block) n("monster_block", d.monster_block);
    if (d.damage_block_ap) n("damage_block_ap", d.damage_block_ap);
    if (d.fuse_attach) n("fuse_attach", d.fuse_attach);
    if (d.path_sight_step) n("path_sight_step", d.path_sight_step);
    if (d.path_sight_ms) n("path_sight_ms", d.path_sight_ms);
    for (std::size_t i=0; i<d.fuse_tiers.size(); ++i) {
        const auto& tier = d.fuse_tiers[i];
        if (tier.distance) o.push_back({std::format("fuse_tier{}", i+1),
            std::format("{} {} {} {} {}", tier.distance,tier.radius,tier.damage_pct,tier.knock,tier.slow)});
    }
    if (d.return_missing_pct != 0) n("return_missing_pct", d.return_missing_pct);
    if (d.return_minion_pct != 100) n("return_minion_pct", d.return_minion_pct);
    if (d.repeat_shot_pct != 100) n("repeat_shot_pct", d.repeat_shot_pct);
    if (d.repeat_minion_pct != 100) n("repeat_minion_pct", d.repeat_minion_pct);
    if (d.recall_marks) n("recall_marks", d.recall_marks);
    if (d.return_speed) n("return_speed", d.return_speed);
    if (d.mark_arm_ms) n("mark_arm_ms", d.mark_arm_ms);
    if (d.mark_slow_ms) n("mark_slow_ms", d.mark_slow_ms);
    if (d.mark_stat_rank) n("mark_stat_rank", d.mark_stat_rank);
    if (d.mark_monster_ms) n("mark_monster_ms", d.mark_monster_ms);
    if (d.slow_step_ms) n("slow_step_ms", d.slow_step_ms);
    if (d.slow_step) n("slow_step", d.slow_step);
    if (d.slow_step_rank) n("slow_step_rank", d.slow_step_rank);
    if (d.slow_attack_pct) n("slow_attack_pct", d.slow_attack_pct);
    if (d.companion_ally_ms) n("companion_ally_ms", d.companion_ally_ms);
    if (d.companion_enemy_ms) n("companion_enemy_ms", d.companion_enemy_ms);
    if (d.companion_shot) n("companion_shot", d.companion_shot);
    if (d.ally_cc_ms_rank) n("ally_cc_ms_rank", d.ally_cc_ms_rank);
    if (d.ally_attack_bp) n("ally_attack_bp", d.ally_attack_bp);
    if (d.ally_attack_rank_bp) n("ally_attack_rank_bp", d.ally_attack_rank_bp);
    if (d.ally_haste_ap) n("ally_haste_ap", d.ally_haste_ap);
    if (d.mark_haste) n("mark_haste", d.mark_haste);
    if (d.mark_haste_rank) n("mark_haste_rank", d.mark_haste_rank);
    if (d.mark_haste_ms) n("mark_haste_ms", d.mark_haste_ms);
    if (d.hit_limit) n("hit_limit", d.hit_limit);
    if (d.shield_pass) n("shield_pass", d.shield_pass);
    if (d.wave_behind) n("wave_behind", d.wave_behind);
    if (d.wave_catch) n("wave_catch", d.wave_catch);
    if (d.wave_wall_ms) n("wave_wall_ms", d.wave_wall_ms);
    if (d.wave_sight) n("wave_sight", d.wave_sight);
    if (d.wave_heal) n("wave_heal", d.wave_heal);
    if (d.wave_heal_rank) n("wave_heal_rank", d.wave_heal_rank);
    if (d.wave_heal_bonus_ad) n("wave_heal_bonus_ad", d.wave_heal_bonus_ad);
    if (d.wave_heal_ap) n("wave_heal_ap", d.wave_heal_ap);
    if (d.wave_minion_pct) n("wave_minion_pct", d.wave_minion_pct);
    if (d.stack_mark_ms) n("stack_mark_ms", d.stack_mark_ms);
    if (d.stack_lock_ms) n("stack_lock_ms", d.stack_lock_ms);
    if (d.shield_per_stack) n("shield_per_stack", d.shield_per_stack);
    if (d.area_shield) n("area_shield", d.area_shield);
    if (d.area_shield_rank) n("area_shield_rank", d.area_shield_rank);
    if (d.area_shield_ap) n("area_shield_ap", d.area_shield_ap);
    if (d.area_shield_hp_bp) n("area_shield_hp_bp", d.area_shield_hp_bp);
    if (d.area_shield_ms) n("area_shield_ms", d.area_shield_ms);
    if (d.area_entry_ms) n("area_entry_ms", d.area_entry_ms);
    if (d.area_slow_pct) n("area_slow_pct", d.area_slow_pct);
    if (d.area_hidden_ms) n("area_hidden_ms", d.area_hidden_ms);
    if (d.area_sight_delay_ms) n("area_sight_delay_ms", d.area_sight_delay_ms);
    if (d.direct_hit) n("direct_hit", d.direct_hit);
    if (d.field_once) n("field_once", d.field_once);
    if (d.trap_trigger_radius) n("trap_trigger_radius", d.trap_trigger_radius);
    if (d.lob_speed) n("lob_speed", d.lob_speed);
    if (d.recoil_distance) n("recoil_distance", d.recoil_distance);
    if (d.recoil_speed) n("recoil_speed", d.recoil_speed);
    if (d.accelerate_at) n("accelerate_at", d.accelerate_at);
    if (d.accelerate_speed) n("accelerate_speed", d.accelerate_speed);
    if (d.accelerate_width) n("accelerate_width", d.accelerate_width);
    if (d.part_follow_target) n("part_follow_target", d.part_follow_target);
    if (d.beam_length) n("beam_length", d.beam_length);
    if (d.volley_rounds) n("volley_rounds", d.volley_rounds);
    if (d.volley_crit) n("volley_crit", d.volley_crit);
    if (d.volley_cancel_ms) n("volley_cancel_ms", d.volley_cancel_ms);
    if (d.extra_shot_ms) n("extra_shot_ms", d.extra_shot_ms);
    if (d.extra_shot_refund_ms) n("extra_shot_refund_ms", d.extra_shot_refund_ms);
    if (d.extra_shot_champ_ms) n("extra_shot_champ_ms", d.extra_shot_champ_ms);
    if (d.part_after_dash) n("part_after_dash", 1);
    if (d.part_round_robin) n("part_round_robin", d.part_round_robin);
    n("proc_heal_max_hp", d.proc_heal_max_hp), n("proc_heal_ally", d.proc_heal_ally), n("proc_shield_ally", d.proc_shield_ally), n("proc_hp_pct", d.proc_hp_pct);
    n("proc_shield", d.proc_shield), t("proc_cc", status(d.proc_cc)), n("proc_cc_ms", d.proc_cc_ms), n("proc_every", d.proc_every), n("proc_counts", d.proc_counts);
    n("proc_window_ms", d.proc_window_ms), n("proc_same_target", d.proc_same_target), n("proc_ready_range", d.proc_ready_range), n("attack_bolts", d.attack_bolts);
    n("applies_on_attack", d.applies_on_attack), n("on_attack_pct", d.on_attack_pct), n("auto_mode", d.auto_mode), n("auto_mode_ms", d.auto_mode_ms);
    n("empower_hits", d.empower_hits), n("empower_pct", d.empower_pct), n("empower_dmg", d.empower_dmg), n("empower_ms", d.empower_ms), n("empower_range", d.empower_range);
    n("empower_cc", d.empower_cc), n("empower_max", d.empower_max), n("empower_heal", d.empower_heal), n("empower_crit", d.empower_crit), n("monster_pct", d.monster_pct);
    n("empower_skills", d.empower_skills), n("empower_skill_pct", d.empower_skill_pct), n("empower_skill_size", d.empower_skill_size), n("empower_skill_ms", d.empower_skill_ms);
    n("empower_slots", d.empower_slots), n("echo_pct", d.echo_pct), n("echo_ms", d.echo_ms), n("echo_pop", d.echo_pop);
    n("champ_stacks", d.champ_stacks), n("champ_stack_ms", d.champ_stack_ms), t("champ_stack_key", stat_name(d.champ_stack_key)), n("champ_stack_lo", d.champ_stack_lo);
    n("champ_stack_hi", d.champ_stack_hi), n("champ_stack_double", d.champ_stack_double), n("style_max", d.style_max), n("style_ms", d.style_ms), n("style_pct", d.style_pct);
    n("style_need", d.style_need), n("momentum_ms", d.momentum_ms), n("momentum_pct", d.momentum_pct);
    // ---- health: healing, shields, reviving, executions
    n("buff_attack_pct", d.buff_attack_pct), n("buff_heal_pct", d.buff_heal_pct), n("size_bonus", d.size_bonus), n("drain_pct", d.drain_pct), n("heal_taken_pct", d.heal_taken_pct);
    n("heal_champ", d.heal_champ), n("heal_champ_ad", d.heal_champ_ad), n("untargetable_ms", d.untargetable_ms), n("immune_ms", d.immune_ms), n("immune_less_ms", d.immune_less_ms);
    n("immune_min_ms", d.immune_min_ms), n("bailout_ms", d.bailout_ms), n("revive", d.revive), n("revive_ms", d.revive_ms), n("revive_hp_pct", d.revive_hp_pct);
    n("revive_stacks", d.revive_stacks), n("grit_pct", d.grit_pct), n("grit_use", d.grit_use), n("guard_pct", d.guard_pct), n("guard_range", d.guard_range), n("absorb_pct", d.absorb_pct);
    n("execute_pct", d.execute_pct), n("execute_sweet", d.execute_sweet), n("brittle_pct", d.brittle_pct), n("avenge", d.avenge), n("seek_pct", d.seek_pct);
    n("seek_haste", d.seek_haste), n("seek_who", d.seek_who);
    // ---- fields, zones, walls, terrain
    n("zone", d.zone), n("follow", d.follow), n("twist", d.twist), n("twist_in", d.twist_in), n("trail_ms", d.trail_ms), n("no_dash", d.no_dash), n("shroud", d.shroud);
    n("quench", d.quench), n("bush_ms", d.bush_ms), n("cuts_bushes", d.cuts_bushes), n("trap_ms", d.trap_ms), n("trap_hidden", d.trap_hidden), n("trap_arm_ms", d.trap_arm_ms);
    n("trap_hits", d.trap_hits), n("trap_limit", d.trap_limit), n("portal", d.portal), n("wall_thick", d.wall_thick), n("wall_level", d.wall_level), n("wall_hp", d.wall_hp);
    n("wall_hp_rank", d.wall_hp_rank), n("wall_segs", d.wall_segs), n("barrier", d.barrier), n("barrier_blocks", d.barrier_blocks), n("barrier_elems", d.barrier_elems);
    n("dent", d.dent), n("surf", d.surf), n("lift_beside", d.lift_beside), n("bend_strength", d.bend_strength), n("snow_bend", d.snow_bend), n("env_bend", d.env_bend);
    n("destroys_trees", d.destroys_trees), n("burns_ground", d.burns_ground), n("ground_elem", d.ground_elem), n("ground_elem_ms", d.ground_elem_ms);
    // ---- projectiles: steered and drawn, splitting, bouncing, returning, things on the ground
    n("control", d.control), n("steer_turn", d.steer_turn), n("draw_speed", d.draw_speed), n("draw_cap", d.draw_cap), n("draw_ms", d.draw_ms), n("pop_recast", d.pop_recast);
    n("split", d.split), n("split_deg", d.split_deg), n("split_pct", d.split_pct), n("split_range", d.split_range), n("bounce", d.bounce), n("bounce_range", d.bounce_range);
    n("returns", d.returns), n("return_true", d.return_true), n("return_pct", d.return_pct), n("turn_pull", d.turn_pull), t("turn_cc", status(d.turn_cc)), n("turn_cc_ms", d.turn_cc_ms);
    n("drop_ms", d.drop_ms), n("drop_refund_ms", d.drop_refund_ms), n("drop_radius", d.drop_radius), n("drop_solid", d.drop_solid), n("drop_pick", d.drop_pick), n("collects", d.collects);
    n("drop_fly_ms", d.drop_fly_ms), n("drop_ahead", d.drop_ahead), t("drop_buff", status(d.drop_buff)), n("drop_buff_ms", d.drop_buff_ms), n("drop_buff_val", d.drop_buff_val);
    n("drop_heal_pct", d.drop_heal_pct), n("recall_drops", d.recall_drops), n("grant_ms", d.grant_ms), n("pickup_ms", d.pickup_ms), n("pickup_at", d.pickup_at), n("pickup_max", d.pickup_max);
    // ---- moving: the walked path, leaps, vanishing, attaching, teleports, passengers
    n("path_ms", d.path_ms), n("path_use", d.path_use), n("leap_ms", d.leap_ms), n("leap_dr", d.leap_dr), n("vanish_ms", d.vanish_ms), n("vanish_range", d.vanish_range);
    n("enter", d.enter), n("attach", d.attach), n("attach_range", d.attach_range), n("attach_share", d.attach_share), n("team_radius", d.team_radius);
    n("passengers", d.passengers), n("passenger_cast", d.passenger_cast), n("passenger_range", d.passenger_range), n("giant", d.giant);
    // ---- summons and the ball
    n("summon", d.summon);
    {
        const auto* at = std::ranges::find(kMobNameList, d.summon_look < std::size(kMobNameList) ? std::string_view(kMobNameList[d.summon_look]) : std::string_view());
        const bool named = d.summon_look > 0 && at != std::end(kMobNameList) && at - std::begin(kMobNameList) == d.summon_look;
        t("summon_look", named ? std::string(*at) : whole(d.summon_look));
    }
    n("summon_ms", d.summon_ms), n("summon_hp", d.summon_hp), n("summon_atk", d.summon_atk), n("summon_pct", d.summon_pct), n("clone", d.clone), n("ward", d.ward);
    n("summon_ai", d.summon_ai), n("summon_reach", d.summon_reach), n("summon_every_ms", d.summon_every_ms), n("summon_move", d.summon_move), n("summon_elem", d.summon_elem);
    n("ball", d.ball), n("puppet", d.puppet);
    // ---- seeing and hiding
    n("true_sight", d.true_sight), n("true_sight_ms", d.true_sight_ms), n("true_sight_sees", d.true_sight_sees), n("reveal_ms", d.reveal_ms), n("reveal_all_ms", d.reveal_all_ms);
    t("stealth", d.stealth == 1 ? "invisible" : d.stealth == 2 ? "camouflage" : "none"), n("stealth_ms", d.stealth_ms), n("stealth_wait_ms", d.stealth_wait_ms);
    n("stealth_rules", d.stealth_rules), n("stealth_leap", d.stealth_leap), n("camo_r", d.camo_r), n("veil", d.veil), n("veil_haste", d.veil_haste), n("disguise_ms", d.disguise_ms);
    n("project_ms", d.project_ms), n("project_sight", d.project_sight);
    // ---- bending of others, stolen and borrowed skills, gold and upgrades, sections
    n("elem_all", d.elem_all), n("elem_all_pct", d.elem_all_pct), n("copy_elem_ms", d.copy_elem_ms), n("bend_loss_ms", d.bend_loss_ms), n("restore_bending", d.restore_bending);
    n("comet", d.comet), n("steal", d.steal), n("steal_to", d.steal_to), n("steal_ms", d.steal_ms), n("steal_once", d.steal_once), n("borrow", d.borrow), n("borrow_ms", d.borrow_ms);
    n("borrow_pct", d.borrow_pct), n("devour", d.devour), n("devour_ms", d.devour_ms), n("roll_lo", d.roll_lo), n("roll_hi", d.roll_hi), n("roll_cc", d.roll_cc);
    n("multicast_pct", d.multicast_pct), n("multicast_max", d.multicast_max), n("mana_burn", d.mana_burn), n("mana_burn_pct", d.mana_burn_pct), n("cycle_ms", d.cycle_ms);
    n("forge", d.forge), n("forge_anywhere", d.forge_anywhere), n("coins_on_kill", d.coins_on_kill), n("upgrade_cost", d.upgrade_cost), n("upgrade_max", d.upgrade_max);
    n("upgrade_pct", d.upgrade_pct), n("upgrade_cd_pct", d.upgrade_cd_pct), n("gold_give", d.gold_give), n("gold_own", d.gold_own), n("xp_on_hit", d.xp_on_hit);
    n("scepter_dmg_pct", d.scepter_dmg_pct), n("scepter_cd_pct", d.scepter_cd_pct), t("scepter_skill", std::string(d.scepter_skill)), n("scepter_add", d.scepter_add);
    n("shard", d.shard), n("shard_dmg_pct", d.shard_dmg_pct), n("shard_cd_pct", d.shard_cd_pct);
    if (d.evolve_level) t("evolve", std::format("{} {}", d.chakra ? "chakra" : "level", int(d.evolve_level)));
    else if (d.evolve_stat != StatKey::Count)
        t("evolve", std::format("{} {}", stat_name(d.evolve_stat), points(d.evolve_at - (d.evolve_stat == StatKey::AttackSpeed ? 10'000 : 0), false)));
    return o;
}

std::vector<std::pair<std::string, const SkillDef*>> champion_skill_slots(const ChampionDef& c) {
    std::vector<std::pair<std::string, const SkillDef*>> out = {{"p", &c.p}, {"w", &c.w}, {"e", &c.e}, {"r", &c.r}, {"t", &c.t}, {"y", &c.y}, {"q", &c.q_own}, {"f", &c.f_own}, {"g", &c.g_own}};
    for (std::size_t i = 0; i < c.combos.size(); ++i) out.push_back({std::format("combo{}", i + 1), &c.combos[i].skill});
    for (std::size_t i = 0; i < c.form.size(); ++i) out.push_back({std::format("form.{}", "qwer"[i]), &c.form[i]});
    for (std::size_t i = 0; i < c.evolved.size(); ++i) out.push_back({std::format("evolved.{}", "qwer"[i]), &c.evolved[i]});
    for (std::size_t step = 2; step <= 3; ++step)
        for (std::size_t i = 0; i < c.evolved.size(); ++i) out.push_back({std::format("evolved{}.{}", step, "qwer"[i]), &c.evolved_more[i * 2 + step - 2]});
    for (std::size_t i = 0; i < c.parts.size(); ++i) out.push_back({std::format("part{}", i + 1), &c.parts[i]});
    return out;
}

std::string skill_line_key(std::string_view slot, std::string_view field) {
    const bool rank_rule = field == "ultimate" || field == "unlock_level" || field == "rank_step" || field == "rank_cap" || field == "rank_limit";
    return std::format("{}{}{}", slot, rank_rule && slot.size() == 1 && std::string_view("pwerty").contains(slot[0]) ? "_" : ".", field);
}

std::vector<ChampLine> champion_fields(const ChampionDef& c) {
    Lines o;
    const auto t = [&](std::string key, std::string v) { o.push_back({std::move(key), std::move(v)}); };
    const auto n = [&](std::string key, std::int64_t v) { o.push_back({std::move(key), whole(v)}); };
    const auto p = [&](std::string key, std::int64_t v) { o.push_back({std::move(key), points(v)}); };
    if (c.league_kit) t("kit.rules", "league");
    t("name", std::string(c.name));
    t("element", word(kElements, std::size_t(c.element))), t("sub", word(kSubs, std::size_t(c.sub))), t("role", word(kRoles, std::size_t(c.role)));
    t("groups", bits(kChampGroupNames, c.groups)), n("mage", c.mage), n("avatar", c.avatar), n("dark", c.dark), n("unique_group", c.unique_group);
    n("spirit_return", c.spirit_return), t("colour", colour(c.colour));
    t("range", c.range == Range::Ranged ? "Ranged" : "Melee"), t("resource", word(kResources, std::size_t(c.resource)));
    // ---- base stats
    p("hp", c.hp), p("hp_per_level", c.hp_lvl), p("attack", c.attack), p("attack_per_level", c.attack_lvl), p("ep_per_level", c.ep_lvl), p("defence", c.def);
    p("defence_per_level", c.def_lvl), p("elemental_defence", c.edef), p("elemental_defence_per_level", c.edef_lvl), n("attack_speed", c.as), p("attack_speed_per_level", c.as_lvl);
    p("move_speed", c.ms), n("attack_range", c.attack_range), p("resource_max", c.res_max), p("resource_regen", c.res_regen);
    if (c.stat_curve) n("stat_curve", c.stat_curve);
    if (c.base_hp_regen >= 0) p("hp_regen", c.base_hp_regen);
    if (c.hp_regen_lvl) p("hp_regen_per_level", c.hp_regen_lvl);
    if (c.res_max_lvl) p("resource_max_per_level", c.res_max_lvl);
    if (c.res_regen_lvl) p("resource_regen_per_level", c.res_regen_lvl);
    n("crits", c.crits), n("stance", c.stance), t("attr", word(kAttrs, c.attr)), p("strength", c.str), p("strength_per_level", c.str_lvl), p("agility", c.agi);
    p("agility_per_level", c.agi_lvl), p("intelligence", c.intel), p("intelligence_per_level", c.int_lvl);
    for (std::size_t s = 0; s < c.sys_stats.size(); ++s)  // [U-698] league.hp …
        for (std::size_t k = 0; k < c.sys_stats[s].size(); ++k)
            if (const std::int32_t v = c.sys_stats[s][k]; v != kProfileUnset)
                t(std::format("{}.{}", kStatSystemKeys[s], kProfileKeys[k]), kProfileScale[k] == 100 ? points(v) : whole(v));
    for (const auto& [key, v] : rule_value_lines(c.rules)) t("rule." + key, v.starts_with('-') ? "=" + v : v);
    // ---- the body and how it looks
    const auto* body = std::ranges::find_if(kBodyDefs, [&](const BodyDef* b) {
        return b == c.body || (b->n == c.body->n && std::ranges::equal(b->parts, c.body->parts, [](const BodyPart& x, const BodyPart& y) {
                                   return x.fwd == y.fwd && x.side == y.side && x.r == y.r && x.swing == y.swing;
                               }));
    });
    if (body != std::end(kBodyDefs)) t("body", std::string(kBodies[std::size_t(body - std::begin(kBodyDefs))]));
    else
        for (std::size_t i = 0; i < c.body->n; ++i) {
            const BodyPart& b = c.body->parts[i];
            t(std::format("body.part{}", i + 1), std::format("{} {} {} {}", b.fwd, b.side, b.r, b.swing));
        }
    n("model_size", c.model_size / 100), n("hitbox_size", c.hitbox_pct), n("collision_size", c.collision_pct), n("model_scale", c.model_scale);
    // ---- autoattacks
    t("auto_look", word(kAutoLookNames, c.auto_look)), n("auto_heat", c.auto_heat), n("auto_projectile", c.auto_projectile);
    autos_fields(o, "autos.", c.autos);
    for (int m = 2; m <= c.modes; ++m) autos_fields(o, std::format("autos{}.", m), c.auto_modes[std::size_t(m - 2)]);
    // ---- its own resource bar, second form, currency, XP
    p("own.per_cast", c.own.per_cast), p("own.per_auto", c.own.per_auto), p("own.per_skill_hit", c.own.per_skill_hit), p("own.per_takedown", c.own.per_takedown);
    p("own.decay", c.own.decay), n("own.decay_ms", c.own.decay_ms), n("own.at_full", c.own.at_full), n("own.full_pct", c.own.full_pct), n("own.full_ms", c.own.full_ms);
    n("own.high_from", c.own.high_from), n("own.high_pct", c.own.high_pct);
    n("form.size", c.form_size / 100), t("form.look", std::string(c.form_look));
    std::string fs;
    for (const SkillDef::Learned& l : c.form_stats)
        if (l.key != StatKey::Count) fs += std::format("{}{} {}", fs.empty() ? "" : " ", stat_name(l.key), pct_stat(l.base, l.pct));
    t("form.stats", fs);
    n("coin_last_hit", c.coin_last_hit), n("coin_takedown", c.coin_takedown), t("coin_name", std::string(c.coin_name)), n("xp_pct", c.xp_pct), n("xp_keep_pct", c.xp_keep_pct);
    // ---- what its loadout offers
    for (std::size_t i = 0; i < c.q_pool.size(); ++i)
        if (!c.q_pool[i].empty()) t(std::format("q{}", i + 1), std::string(c.q_pool[i]));
    t("innate", std::string(1, kKeyLetters[c.innate])), t("awaken_element", word(kElements, std::size_t(c.awaken_element)));
    for (std::size_t i = 0; i < c.awaken_skills.size(); ++i) t(std::format("awaken.{}", "qwer"[i]), std::string(c.awaken_skills[i]));
    for (std::size_t i = 0; i < c.combos.size(); ++i) {  // [U-579][U-640] (the skill of each one: champion_skill_slots)
        const ChampionDef::Combo& cb = c.combos[i];
        const std::string pre = std::format("combo{}.", i + 1);
        std::string keys, meet;
        for (const std::uint8_t k : cb.keys)
            if (k) keys += (keys.empty() ? "" : " ") + std::string(1, kKeyLetters[k]);
        for (const MixPart& m : cb.meet.parts) {
            if (m.by == MixBy::None) continue;
            const std::string v = m.by == MixBy::Element ? word(kElements, m.value) : m.by == MixBy::Sub ? word(kSubs, m.value) : m.by == MixBy::Kind ? word(kKinds, m.value)
                                : m.by == MixBy::Key ? std::string(1, kKeyLetters[m.value]) : std::string(m.skill);
            meet += std::format("{}{} {}", meet.empty() ? "" : " + ", kMixByNames[std::size_t(m.by)], v);
        }
        if (!keys.empty()) t(pre + "keys", keys);
        if (!meet.empty()) t(pre + "meet", meet);
        n(pre + "window_ms", cb.window_ms), n(pre + "any_order", cb.any_order), t(pre + "who", cb.meet.who == kMixAlly ? "ally" : cb.meet.who == kMixOwn ? "own" : "both");
        t(pre + "level", std::string(kMixLevelNames[std::size_t(cb.meet.level)])), t(pre + "outcome", cb.meet.outcome ? "replaces" : "appears");
        t(pre + "label", std::string(cb.meet.name)), t(pre + "effect", std::string(kMixFxNames[std::size_t(cb.meet.fx)]));
    }
    for (std::size_t tier = 0; tier < c.talents.size(); ++tier)  // [U-732] its own ones (an empty place: the made one)
        for (std::size_t sd = 0; sd < 2; ++sd) {
            const TalentDef& tl = c.talents[tier][sd];
            const std::string pre = std::format("talent{}.{}.", tier + 1, sd ? "right" : "left");
            if (tl.stat.key != StatKey::Count) t(pre + stat_name(tl.stat.key), tl.stat.pct ? pct_stat(tl.stat.base, true) : whole(tl.stat.base));
            if (!tl.change.empty()) t(pre + "change", std::string(tl.change));
            if (!tl.name.empty()) t(pre + "name", std::string(tl.name));
        }
    for (std::size_t i = 0; i < c.aspects.size(); ++i) {  // [U-680]
        const AspectDef& a = c.aspects[i];
        if (a.name.empty()) continue;
        const std::string pre = std::format("aspect{}.", i + 1);
        t(pre + "name", std::string(a.name));
        if (!a.id.empty()) t(pre + "id", std::string(a.id));
        t(pre + "desc", std::string(a.desc)), t(pre + "change", std::string(a.change)), n(pre + "group", a.group), n(pre + "ultimate", a.ultimate);
    }
    return o;
}

std::vector<ChampLine> champ_file_lines(const ChampionDef& c) {
    Lines o = champion_fields(c);
    for (const auto& [slot, sk] : champion_skill_slots(c))
        for (auto& [field, v] : skill_fields(*sk)) o.push_back({skill_line_key(slot, field), std::move(v)});
    return o;
}

}  // namespace em
