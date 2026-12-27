// Readable skill / champion numbers. See skill_text.hpp.
#include "client/skill_text.hpp"
#include "game/match/pipeline.hpp"  // [U-698] tooltip.stats

#include <algorithm>
#include <array>
#include <format>

#include "client/draw.hpp"
#include "client/locale.hpp"
#include "client/modifiers.hpp"
#include "client/resources.hpp"
#include "core/channel_rules.hpp"
#include "game/match/game_rules.hpp"
#include "game/reference/interactions.hpp"
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]
#include "game/champions/talents.hpp"  // [U-732]
#include "game/champions/custom.hpp"  // [avl-b5] [U-719] late_ally_name

namespace em {

namespace {
const char* kind_name(SkillKind k) {
    switch (k) {
        case SkillKind::None: return "nothing";
        case SkillKind::Bolt: return "projectile";
        case SkillKind::Wave: return "wave (pierces)";
        case SkillKind::Burst: return "blast at a point";
        case SkillKind::Field: return "zone that stays";
        case SkillKind::Cone: return "cone";
        case SkillKind::Dash: return "dash";
        case SkillKind::Wall: return "wall";
        case SkillKind::Pillar: return "raise the ground";
        case SkillKind::Tornado: return "moving tornado";
        case SkillKind::Shield: return "shield";
        case SkillKind::Heal: return "heal";
        case SkillKind::Haste: return "speed up";
        case SkillKind::Transform: return "transform";
        case SkillKind::Blink: return "blink";
        case SkillKind::Lantern: return "hanging light";
        case SkillKind::WindSense: return "sense skills";
        case SkillKind::Flight: return "lift";
        case SkillKind::SelfFreeze: return "freeze yourself";
        case SkillKind::Bloodbend: return "control a target";
        case SkillKind::Boulder: return "raise + push a boulder";
        case SkillKind::Passive: return "passive";
        case SkillKind::WaterSpout: return "ride water";
        case SkillKind::IcePath: return "freeze water";
        case SkillKind::Redirect: return "redirect lightning";
        case SkillKind::AvatarState: return "Avatar State";
        case SkillKind::MagicStance: return "magic stance";
        case SkillKind::StonePush: return "push a lifted stone";
        case SkillKind::MoveWater: return "move water";
    }
    return "?";
}
}  // namespace

std::string not_been_text(Quiet e, std::int64_t ms, bool target) {  // [U-740]
    static constexpr const char* kDone[] = {"fought", "taken damage", "damaged an enemy", "autoattacked", "been crowd-controlled", "cast a skill",
                                            "walked", "used an item", "been healed", "been hit by water", "been hit by earth", "been hit by fire",
                                            "been hit by air"};
    static_assert(std::size(kDone) == std::size_t(Quiet::Count));
    return trf(target ? "the target has not {} for {} s" : "you have not {} for {} s", tr(kDone[std::min<std::size_t>(std::size_t(e), std::size(kDone) - 1)]),
               double(ms) / 1'000);
}

// [U-602] one condition row in words: "If the target faces you: Stun instead"
std::string cond_line(const SkillDef::Cond& c) {
    static constexpr const char* kKeys[] = {"P", "Q", "W", "E", "R", "T", "Y", "G", "H"};  // (F / G show as G / H)
    const int v = c.value;
    std::string when;
    switch (CondIf(c.what)) {
        case CondIf::Status: when = trf("the target has {}", tr(status_name(v))); break;
        case CondIf::Mark: when = v ? trf("the target has your mark {}", v) : tr("the target has a mark of yours"); break;
        case CondIf::HitBy: when = v == 0 ? tr("your skill hit the target in the last 4 s") : v == 9 ? tr("your autoattack hit the target in the last 4 s")
                                                                                              : trf("your {} hit the target in the last 4 s", kKeys[std::clamp(v, 1, 8)]); break;
        case CondIf::Hits: when = trf("the target took {} of your hits in the last 4 s", v); break;
        case CondIf::Facing: when = tr("the target faces you"); break;
        case CondIf::Element: when = trf("the target is a {} champion", tr(element_name(Element(std::clamp(v, 0, 4))))); break;
        case CondIf::Role: when = trf("the target is a {}", tr(role_name(Role(std::clamp(v, 0, 5))))); break;
        case CondIf::Group: when = trf("the target is a {}", tr(kChampGroupNames[std::size_t(std::clamp(v, 0, 15))])); break;
        case CondIf::UnitIs: when = tr("the target is one of the chosen unit kinds"); break;
        case CondIf::Ranged: when = tr("the target is ranged"); break;
        case CondIf::Ally:  // ([avl-b5] [U-719] by its name; [U-769] always)
            when = trf("{} is near you", v < 0 ? tr(late_ally_name(v)) : std::string("?"));
            break;
        case CondIf::AllyElement: when = trf("an ally {} champion is near you", tr(element_name(Element(std::clamp(v, 0, 4))))); break;
        case CondIf::AllyRole: when = trf("an ally {} is near you", tr(role_name(Role(std::clamp(v, 0, 5))))); break;
        case CondIf::Sky: {
            static constexpr const char* kSky[] = {"it is day", "it is night", "it is full moon", "it is new moon", "the sun is eclipsed", "the comet burns", "the planets align"};
            when = tr(kSky[std::clamp(v, 0, 6)]);
            break;
        }
        case CondIf::Level: when = trf("you are level {} or more", v); break;
        case CondIf::TargetLevel: when = trf("the target is level {} or more", v); break;
        case CondIf::HpBelow: when = trf("the target is under {}% health", v); break;
        case CondIf::HpAbove: when = trf("the target is over {}% health", v); break;
        case CondIf::MyHpBelow: when = trf("you are under {}% health", v); break;
        case CondIf::Isolated: when = tr("the target is alone (no unit of its team close by)"); break;
        case CondIf::Grouped: when = trf("the target has {} or more of its team close by", v > 0 ? v : 2); break;
        case CondIf::Farther: when = trf("the target is farther than {}", v); break;
        case CondIf::OnGround: when = tr("the target stands on your marked ground"); break;
        case CondIf::MeOnGround: when = tr("you stand on your marked ground"); break;
        case CondIf::OverGround: when = tr("it goes over your marked ground"); break;
        case CondIf::InField: when = tr("the target is inside your field"); break;
        case CondIf::Alone: when = tr("the skill reaches only this one enemy"); break;  // [U-614]
        case CondIf::Random:  // [U-614] Dota-like random effects
            if (!allows(Mech::RandomRolls)) return {};
            when = trf("the random roll picks it (weight {})", std::max(1, v));
            break;
        case CondIf::Takedown:  // [U-594] League section
            if (!allows(Mech::Takedowns)) return {};
            when = trf("you took down an enemy champion in the last {} s", (v > 0 ? v : 10'000) / 1'000);
            break;
        case CondIf::Kill:
            if (!allows(Mech::Takedowns)) return {};
            when = trf("you killed an enemy champion in the last {} s", (v > 0 ? v : 10'000) / 1'000);
            break;
        case CondIf::AllyUnit:  // [U-614] League section
            if (!allows(Mech::AllyTargets)) return {};
            when = tr("the target is an ally");
            break;
        case CondIf::Vital: when = tr("you hit it from the side of your vital on it"); break;  // [fin-kits]
        case CondIf::MySummon: when = tr("it is a summon of yours"); break;
        case CondIf::MyForm: when = tr("your own form is on (a transformation, a magic stance, the Avatar State)"); break;  // [avl-b5] [U-719]
        case CondIf::Fighting: when = trf("you fought in the last {} s", (v > 0 ? v : 5'000) / 1'000); break;  // [avl-b6] [U-719]
        case CondIf::NotBeen: case CondIf::MeNotBeen: when = not_been_text(quiet_event(v), quiet_ms(v), CondIf(c.what) == CondIf::NotBeen); break;  // [U-740]
        default: return {};
    }
    const int a = c.amount;
    std::string what;
    switch (CondDo(c.then)) {
        case CondDo::Damage: what = trf("{:+}% damage", a); break;
        case CondDo::Cc: what = (a & 255) < int(StatusKind::Count) ? trf("{} instead", tr(status_name(a & 255))) : tr("no crowd control"); break;
        case CondDo::CcTime: what = trf("{:+}% crowd-control time", a); break;
        case CondDo::Knock: what = trf("{:+} knock back", a); break;
        case CondDo::CdReset: what = tr("cooldown reset"); break;
        case CondDo::Kind: what = trf("it becomes a {}", tr(kind_name(SkillKind(std::clamp(a, 0, int(SkillKind::MoveWater)))))); break;
        case CondDo::Skill: what = trf("casts {} instead", kKeys[std::clamp(a, 1, 8)]); break;
        case CondDo::DashTo: what = tr("the dash goes to it"); break;
        case CondDo::Recast: what = tr("only then it can be cast again"); break;
        case CondDo::Refuse: what = tr("it cannot be cast"); break;
        case CondDo::Copies: what = trf("{} more", a); break;
        case CondDo::Speed: what = trf("{:+}% speed", a); break;
        case CondDo::Size: what = trf("{:+}% size", a); break;
        case CondDo::Throw: what = trf("it is thrown up to {} toward the point", a > 0 ? a : 500); break;  // [fin-kits]
        default: return {};
    }
    return trf(c.negate ? "Unless {}: {}" : "If {}: {}", when, what);
}

std::string scale_line(const SkillDef& d) {  // [U-607]
    if (!d.scale_by || d.scale_by >= std::size(kScaleNames)) return {};
    static constexpr const char* kPer[] = {"", "per 10% of the moon", "per 10% of the sun's height", "per hit you landed on the target in the last 4 s",
                                           "per level above 1", "per mark of yours on the target", "per 1% of the target's missing health", "per 1% of your missing health",
                                           "per 0.1 s it waited", "per pickup of yours taken"};  // ([fin-kits] the last two)
    static_assert(std::size(kPer) == std::size(kScaleNames));
    return trf("{:+g}% damage {} (at most {}%)", d.scale_pm / 10.0, tr(kPer[d.scale_by]), d.scale_max);
}

std::string stack_line(const StackRule& own, int kind) {  // [U-739]
    const StackRule r = stack_over(own, stack_of(std::clamp(kind, 0, kStackKinds - 1)));
    std::string out = trf("Stacking: same source {}, other sources {}", tr(kStackWords[std::size_t(r.same)]), tr(kStackWords[std::size_t(r.other)]));
    if ((r.same == Stack::Add || r.other == Stack::Add) && r.max) out += trf(" (at most {} stacks)", r.max);
    if (r.by == kStackByThing) out += tr(", one source = the skill or item");
    return out;
}
std::string stack_line(const SkillDef& d) {  // [U-739] its main effect: its crowd control, else its own status, its stat changes, its area
    const bool stats = std::ranges::any_of(d.stat_changes, [](const SkillDef::StatChange& c) { return c.key != StatKey::Count; });
    const int kind = d.cc != StatusKind::Count ? int(d.cc) : d.self_cc != StatusKind::Count ? int(d.self_cc) : stats ? kStackStat
                   : d.kind == SkillKind::Field ? kStackArea : -1;
    return kind < 0 ? std::string() : stack_line(d.stack, kind);
}

std::string scaling_text(const SkillDef& d) {  // [U-626]
    std::string out;
    auto add = [&](double pct, const std::string& what) {
        if (pct != 0) out += std::format("{}{:+g}% {}", out.empty() ? "" : " ", pct, what);
    };
    // [U-698] the stats the version (any level) lets the tooltips show: tooltip.stats (match/pipeline.hpp)
    auto shows = [](std::string_view k) { return list_has(GK::TooltipStats, k); };
    if (shows("elemental_power")) add(d.ep, stat_icon(StatKey::ElementalPower));
    if (shows("attack")) add(d.ad, stat_icon(StatKey::Attack));
    if (shows("bonus_attack")) add(d.bonus_ad, trf("bonus {}", stat_icon(StatKey::Attack)));
    if (shows("ability_power") && allows(StatKey::AbilityPower)) add(d.ap, stat_icon(StatKey::AbilityPower));  // ([U-591] LoL only where allowed)
    if (shows("health")) {
        add(d.pct_current_hp / 100.0, stat_icon(StatKey::Health) + tr("target's current health"));
        add(d.pct_max_hp / 100.0, stat_icon(StatKey::Health) + tr("target's max health"));
        add(d.pct_missing_hp / 100.0, stat_icon(StatKey::Health) + tr("target's missing health"));
    }
    return out;
}

// [U-658] lava hurts everyone it touches (World::lava_hurts_own): the skills that hit, by the rule lava_friendly_pct
std::string lava_line(const SkillDef& s, int champ) {
    static constexpr SkillKind kHits[] = {SkillKind::Bolt, SkillKind::Wave, SkillKind::Burst, SkillKind::Field,
                                          SkillKind::Cone, SkillKind::Dash, SkillKind::Tornado, SkillKind::Boulder};
    if (s.sub != SubElement::Lava || s.ally || std::ranges::find(kHits, s.kind) == std::end(kHits)) return {};
    const std::int32_t pct = rule_value(RuleKey::LavaFriendly, champ) / 100;
    return pct <= 0 ? std::string() : pct >= 100 ? tr("Lava hurts you and your allies too") : trf("Lava hurts you and your allies too ({}% of its damage)", pct);
}

// [U-672] combustion backfires (World::step_backfires): a damaging skill of combustion, by the rule combustion_backfire_pct
std::string backfire_line(const SkillDef& s, int champ) {
    if (s.sub != SubElement::Combustion || s.ally || s.cast_ms <= 0 || (s.dmg <= 0 && s.dmg_rank <= 0 && s.ep <= 0 && s.ad <= 0 && s.bonus_ad <= 0)) return {};
    if (s.interrupt && !(s.interrupt & kIntBackfire)) return {};  // (its cast is not broken by any of those)
    const std::int32_t pct = rule_value(RuleKey::CombustionBackfire, champ) / 100;
    return pct <= 0 ? std::string()
           : pct >= 100 ? tr("Combustion backfires on you and your allies when a stun, knock-up, silence or displacement breaks the cast")
                        : trf("Combustion backfires on you and your allies when a stun, knock-up, silence or displacement breaks the cast ({}% of its damage)", pct);
}

std::vector<std::string> skill_lines(const SkillDef& s) {
    std::vector<std::string> L;
    L.push_back(std::format("{} — {} ({}){}", tr(s.name), s.summoner ? tr("summoner spell") : tr(kind_name(s.kind)), tr(element_name(base_element(s.sub))),  // ([fin-sections] summoner spells)
                            s.ultimate ? "  · " + tr("ULTIMATE") : ""));
    if (!s.desc.empty()) L.push_back(tr(s.desc));
    // [U-291] its own passive, cast stages, rank rule
    if (!s.passive_desc.empty()) L.push_back(std::format("{}: {}", tr("Passive"), tr(s.passive_desc)));
    if (s.casts > 1) L.push_back(std::format("{} {} {:.1f} s", s.casts, tr("casts, the next within"), s.recast_ms / 1000.0));
    if (s.kind != SkillKind::Passive) {
        const int step = s.rank_step ? s.rank_step : 6;
        if (s.rank_limit)
            L.push_back(std::format("{} {} · {} {} · {} {}", tr("Max rank"), s.rank_limit, tr("Unlocks at level"),
                                    s.unlock_level ? s.unlock_level : s.ultimate ? 6 : 1, tr("a new rank every"), step));
        else if (s.ultimate) L.push_back(std::format("{} {}, {} {}", tr("Unlocks at level"), s.unlock_level ? s.unlock_level : 6, tr("a new rank every"), step));
        else L.push_back(std::format("{} {} {} {}, +1 {} {} {}", tr("Max rank"), s.rank_cap ? s.rank_cap : 2, tr("before level"), step, tr("every"), step, tr("levels")));
    }
    if (s.dmg || s.dmg_rank || s.ep || s.ad || s.bonus_ad) {
        std::string f = std::format("{} = {}", tr("Damage"), s.dmg);
        if (s.dmg_rank) f += std::format(" + {} × ({} − 1)", s.dmg_rank, tr("rank"));
        if (s.ep) f += std::format(" + {}% {}{}", s.ep, stat_icon(StatKey::ElementalPower), tr("elemental power"));  // [U-626] with the icons
        if (s.ad) f += std::format(" + {}% {}{}", s.ad, stat_icon(StatKey::Attack), tr("attack"));
        if (s.bonus_ad) f += std::format(" + {}% {}{}", s.bonus_ad, stat_icon(StatKey::Attack), tr("bonus attack"));
        L.push_back(f + std::format("   × {}", tr("sky power %")));
    }
    L.push_back(std::format("{} {} ms{}   {} {} ms", tr("Cooldown"), s.cd_ms, s.cd_rank ? std::format(" ({:+} {})", s.cd_rank, tr("per rank")) : "",
                            tr("cast time"), s.cast_ms));
    if (s.cost) L.push_back(std::format("{} {}", tr("Cost"), s.cost));
    std::string geo;
    if (s.range) geo += std::format("{} {}  ", tr("range"), s.range);
    if (s.width) geo += std::format("{} {}  ", tr("width"), s.width);
    if (s.radius) geo += std::format("{} {}  ", tr("radius"), s.radius);
    if (s.speed) geo += std::format("{} {}  ", tr("speed"), s.speed);
    if (!geo.empty()) L.push_back(geo);
    if (s.dur_ms) L.push_back(std::format("{} {} ms   {} {} ms", tr("lasts"), s.dur_ms, tr("ticks every"), s.tick_ms));
    if (s.delay_ms) L.push_back(std::format("{} {} ms", tr("delay"), s.delay_ms));
    if (s.cc == StatusKind::Bleed)  // [fin-bending] [U-614]
        L.push_back(trf("Bleeding {} s: {} physical damage a second, more hits stack it up to {} times", s.cc_ms / 1000.0, s.cc_val / 100, kBleedStacks));
    else if (s.cc != StatusKind::Count) L.push_back(std::format("{} {} ms{}", tr(status_name(int(s.cc))), s.cc_ms, s.cc_val ? std::format(" ({})", s.cc_val) : ""));
    if (s.knock) L.push_back(std::format("{} {}", tr("knock back"), s.knock));
    if (s.casts > 1) L.push_back(std::format("{} {} / {} ms", tr("recasts"), s.casts, s.recast_ms));
    if (s.pierce) L.push_back(tr("pierces"));
    if (s.group) L.push_back(tr("group bending: allies of the same element can feed it"));
    if (s.targeted) L.push_back(tr("targeted (point and click)"));
    if (s.sweet_pct) L.push_back(std::format("{} +{}%", tr("sweet spot"), s.sweet_pct));
    if (!s.turns_caster) L.push_back(tr("cast without turning"));
    if (s.through_walls) L.push_back(tr("goes through walls"));
    if (s.aim == Aim::Facing) L.push_back(tr("aims where the champion looks"));
    if (s.melee) L.push_back(tr("melee: can't reach units in the air"));
    if (s.ground) L.push_back(tr("ground skill: can't reach units in the air"));
    if (s.reach_height >= 0) L.push_back(std::format("{} {}", tr("reaches height"), s.reach_height));
    if (std::string ln = lava_line(s); !ln.empty()) L.push_back(ln);  // [U-658]
    if (std::string ln = backfire_line(s); !ln.empty()) L.push_back(ln);  // [U-672]
    for (const SkillDef::Cond& c : s.conds)  // [U-602]
        if (std::string ln = c.what ? cond_line(c) : std::string(); !ln.empty()) L.push_back(ln);
    if (std::string ln = scale_line(s); !ln.empty()) L.push_back(ln);  // [U-607]
    if (s.ground_mark && s.ground_ms) L.push_back(trf("Marks the ground for {} s (mark {})", std::format("{:.1f}", s.ground_ms / 1000.0), s.ground_mark));  // [U-603]
    if (s.passengers)  // [avl-b6] [U-719] E5
        L.push_back(trf("Takes up to {} ally champions within {} along: {}", s.passengers, s.passenger_range > 0 ? s.passenger_range : kPassengerReach,
                        tr(s.passenger_cast == 2 ? "they cast and attack" : s.passenger_cast == 1 ? "they cast" : "they only ride")));
    if (s.momentum_ms > 0)  // [avl-b6] [U-719]
        L.push_back(trf("Momentum: up to +{}% speed after {} s of running straight", s.momentum_pct, std::format("{:g}", s.momentum_ms / 1000.0)));
    L.push_back(std::format("{}: {}", tr("moving while casting"),
                            s.move == CastMove::Free ? tr("free") : s.move == CastMove::Slowed ? tr("slowed") : tr("rooted")));
    return L;
}

// [U-640][U-641] what a skill combines with (the tooltip)
std::vector<std::string> mix_lines(const SkillDef& d, const ChampionDef* c, int slot) {
    std::vector<std::string> L;
    for (const MixMatch& m : mix_partners(d, c, slot)) {
        std::string with;
        for (const MixPart& p : m.with) with += (with.empty() ? "" : " + ") + mix_part_text(p);
        const ChampionDef::Combo* own = m.combo >= 0 && c ? &c->combos[std::size_t(m.combo)] : nullptr;
        std::string what = mix_rule_name(*m.rule, own ? &own->skill : nullptr) + " (" + mix_level_text(m.rule->level);
        if (own && own->skill.kind != SkillKind::None) what += ", " + tr(m.rule->outcome == 1 ? "its own skill replaces them" : "its own skill appears");
        if (m.rule->who == kMixOwn) what += ", " + tr("own skills: Avatar only");
        L.push_back(trf("  + {} → {}", with, what + ")"));
    }
    if (!L.empty()) L.insert(L.begin(), tr("Combines with (own / ally skills that meet):"));
    return L;
}

std::vector<std::string> champion_lines(const ChampionDef& c) {
    std::vector<std::string> L;
    // [U-626] each row starts with its stat's icon
    auto stat = [&](StatKey k, std::string_view n, std::int32_t base, std::int32_t lvl, std::int32_t div = 100) {
        L.push_back(lvl ? std::format("{}{:<22} {:>7.2f}  (+{:.2f} {})", stat_icon(k), tr(n), base / double(div), lvl / double(div), tr("per level"))
                        : std::format("{}{:<22} {:>7.2f}", stat_icon(k), tr(n), base / double(div)));
    };
    // [U-698] the numbers of the stat systems on now (ours alone: the champion's own), and which systems they follow
    const StatProfile b = stat_profile(c);
    if (const std::uint8_t sys = active_stat_systems(); sys != 1) {
        std::string names;
        for (int k = 0; k < int(StatSystem::Count); ++k)
            if ((sys >> k) & 1) names += (names.empty() ? "" : " + ") + tr(kStatSystemTitles[k]);
        L.push_back(trf("Stat system: {}", names));
    }
    stat(StatKey::Health, "Health", b.hp, b.hp_lvl);
    stat(StatKey::Attack, "Attack", b.attack, b.attack_lvl);
    stat(StatKey::ElementalPower, "Elemental power", 0, b.ep_lvl);
    stat(StatKey::Defence, "Defence", b.def, b.def_lvl);
    stat(StatKey::ElementalDefence, "Elemental defence", b.edef, b.edef_lvl);
    L.push_back(std::format("{}{:<22} {:>7.2f}  (+{:.2f}% {})", stat_icon(StatKey::AttackSpeed), tr("Attack speed"), b.as / 100.0, b.as_lvl / 100.0, tr("per level")));
    stat(StatKey::MoveSpeed, "Move speed", b.ms, 0);
    L.push_back(std::format("{}{:<22} {:>7}  ({})", stat_icon(StatIcon::AttackRange), tr("Attack range"), b.attack_range, tr("edge to edge")));
    if (b.attr && allows(StatKey::Strength)) {  // [U-698] the Dota-like attributes (only where they work)
        static constexpr const char* kAttr[] = {"", "Strength", "Agility", "Intelligence", "Universal"};
        L.push_back(trf("Attributes: {} {:.0f} (+{:.1f}), {} {:.0f} (+{:.1f}), {} {:.0f} (+{:.1f}); primary {}", tr("Strength"), b.str / 100.0, b.str_lvl / 100.0,
                        tr("Agility"), b.agi / 100.0, b.agi_lvl / 100.0, tr("Intelligence"), b.intel / 100.0, b.int_lvl / 100.0, tr(kAttr[std::min<int>(b.attr, 4)])));
    }
    if (c.res_max) L.push_back(std::format("{:<22} {:>7}  (+{:.1f}/s)", tr("Resource"), c.res_max / 100, c.res_regen / 100.0));
    L.push_back(std::format("{}: {}{}", tr("Autoattack"), c.range == Range::Ranged ? tr("ranged") : tr("melee"),
                            c.range == Range::Ranged && c.auto_projectile ? std::format(", {}", tr("projectile")) : ""));
    if (c.autos.move_while_attacking) L.push_back(tr("attacks while moving"));
    for (int m = 0; m < std::max<int>(1, c.modes); ++m) {  // [U-614] coreB: every autoattack mode
        const AutoAttackDef& a = m == 0 ? c.autos : c.auto_modes[std::size_t(m - 1)];
        std::string t;
        if (a.hits > 1 || a.hit_pct != 100) t += std::format(" {} × {}%", a.hits, a.hit_pct);
        if (a.sub != 255) t += std::format(" {}", tr(element_name(base_element(SubElement(a.sub)))));
        if (a.sub2 != 255 && a.sub2_pct > 0) t += std::format(" + {}% {}", a.sub2_pct, tr(element_name(base_element(SubElement(a.sub2)))));
        if (a.pellets) t += std::format(" {} {}", a.pellets, tr("pellets"));
        if (a.land_ms) t += std::format(" {} {:.1f} s", tr("lands after"), a.land_ms / 1000.0);
        if (a.range_add || a.range_pct) t += std::format(" {}{} {:+} / {:+}%", stat_icon(StatIcon::AttackRange), tr("range"), a.range_add, a.range_pct);  // ([U-626])
        if (a.ammo) t += std::format(" {} {}", tr("ammo"), a.ammo);
        if (a.prog[0] > 0 && allows(Mech::AttackProgression)) {  // [U-614] Smite-like progression: 100 / 100 / 200 %
            std::string chain;
            for (const std::int16_t p : a.prog) {
                if (p <= 0) break;
                chain += (chain.empty() ? "" : " / ") + std::to_string(p);
            }
            t += std::format(" {} {}%", tr("progression"), chain);
        }
        if (!t.empty() || c.modes > 1) L.push_back(c.modes > 1 ? std::format("{} {} {}:{}", tr("Autoattack"), tr("mode"), m + 1, t) : tr("Autoattack") + ":" + t);
    }
    if (c.stance) L.push_back(tr("Stance (Space): fists ↔ knives; the knives are ranged, attack 80 %"));  // [fin-ui][U-325] its own stance (not a magic one)
    L.push_back(std::format("{}: {}   {}: {}", tr("Class"), tr(role_name(c.role)), tr("Scales with"), c.mage ? tr("elemental power") : tr("attack")));
    return L;
}

namespace {
// [U-483] any stat: its label = the StatKey name with spaces
std::string stat_label(StatKey k) {
    std::string s = k < StatKey::Count ? kStatKeyNames[int(k)] : "?";
    for (char& c : s) c = c == '_' ? ' ' : c;
    return s;
}
std::string fmt_value(StatKey k, std::int32_t v, bool pct) {
    const std::string num = v % 100 == 0 ? std::format("{:+d}", v / 100) : std::format("{:+.1f}", v / 100.0);
    return num + (pct || stat_is_pct(k) ? "%" : "");
}
}  // namespace

std::string fmt_mod(const StatMod& m, int mult) {  // [U-626] its icon left of the value
    return std::format("{}{} {}", stat_icon(m.key), fmt_value(m.key, m.value * mult, m.pct), m.pct ? trf("of {}", tr(stat_label(m.key))) : tr(stat_label(m.key)));  // ([U-636] "of" in the language)
}

// [U-626]
std::string stat_icon(StatKey k) { return k < StatKey::Count ? gfx::icon_tag(std::format("icons/stats/{}.png", kStatKeyNames[int(k)])) : std::string(); }
std::string stat_icon(StatIcon k) {
    const std::size_t i = std::size_t(k) - std::size_t(StatKey::Count);
    return i < std::size(kStatIconExtras) ? gfx::icon_tag(std::format("icons/stats/{}.png", kStatIconExtras[i])) : std::string();
}
std::string loadout_icon(std::string_view folder, std::string_view name, StatKey fallback) {
    return gfx::icon_tag(std::format("icons/{}/{}.png", folder, Resources::slug(name)),
                         fallback < StatKey::Count ? std::format("icons/stats/{}.png", kStatKeyNames[int(fallback)]) : std::string());
}

std::vector<std::string> loadout_stat_lines(const Loadout& lo) {
    std::array<std::int32_t, std::size_t(StatKey::Count) * 2> sum{};  // [U-483] flat + "% of" per stat
    for_each_mod(lo, [&](ModSource, const StatMod& m) {
        if (m.key < StatKey::Count) sum[std::size_t(m.key) * 2 + (m.pct ? 1 : 0)] += m.value;
    });
    std::vector<std::string> out;
    for (std::size_t k = 0; k < sum.size(); ++k)
        if (sum[k]) out.push_back(fmt_mod({StatKey(k / 2), sum[k], (k & 1) != 0}));
    return out;
}

// ---------------------------------------------------------------- [U-680] [fin-aspects] aspects in words
std::string aspects_text(int champ, std::uint8_t picks) {
    if (champ < 0 || champ >= int(champions().size())) return tr("none");
    const ChampionDef& c = champions()[std::size_t(champ)];
    std::string out;
    for (int i = 0; i < kAspectOptions; ++i)
        if ((picks >> i) & 1 && !c.aspects[std::size_t(i)].name.empty()) {
            const int sl = aspect_slot(c.aspects[std::size_t(i)]);
            out += std::format("{}{} ({})", out.empty() ? "" : ", ", tr(c.aspects[std::size_t(i)].name), sl >= 0 ? "PQWERTYGH"[sl] : '?');
        }
    return out.empty() ? tr("none") : out;
}

// the lines of the skill that differ: a pair of changed lines shows only the words that changed ("radius 220 → 286")
std::vector<std::string> talent_lines(const ChampionDef& c, const TalentDef& t) {  // [U-732]
    std::vector<std::string> out;
    if (!t.name.empty()) out.push_back(tr(t.name));
    if (t.stat.key != StatKey::Count) out.push_back(fmt_mod({t.stat.key, t.stat.base, t.stat.pct}));
    if (const int sl = talent_slot(t); sl >= 0 && champion_skill(c, sl)) {
        const SkillDef& base = *champion_skill(c, sl);
        const std::string_view one[] = {t.change};
        const std::size_t had = out.size();
        for (const std::string& l : skill_change_lines(base, aspect_applied(c, sl, 0, nullptr, nullptr, one))) out.push_back(trf("{}: {}", tr(base.name), l));
        if (out.size() == had) out.push_back(trf("{}: {}", tr(base.name), t.change));  // (a change the skill text does not show, e.g. charges: its lines)
    }
    return out;
}

std::vector<std::string> skill_change_lines(const SkillDef& before, const SkillDef& after) {
    std::vector<std::string> a = skill_lines(before), b = skill_lines(after);
    // (the title line: a passive's element given only for its proc damage is no change worth a line) …
    a.erase(a.begin()), b.erase(b.begin());
    // … and what the skill lines do not show: a passive's trigger and the stats it gives
    auto extra = [](const SkillDef& d, std::vector<std::string>& L) {
        if (d.proc >= 1 && d.proc <= 4) {
            static constexpr const char* kWhen[] = {"", "your next autoattack hit", "your next skill hit", "by itself", "falling under {}% health"};
            std::string what;
            auto add = [&](const std::string& part) { what += (what.empty() ? "" : ", ") + part; };
            if (d.proc_dmg) add(trf("+{} damage", d.proc_dmg / 100));
            if (d.proc_cc != StatusKind::Count && d.proc_cc_ms) add(std::format("{} {:g} s", tr(status_name(int(d.proc_cc))), d.proc_cc_ms / 1000.0));
            if (d.proc_shield) add(trf("a shield of {}", d.proc_shield / 100));
            if (d.proc_heal_max_hp) add(trf("heals {}% of max health", std::format("{:g}", d.proc_heal_max_hp / 100.0)));
            if (d.proc_heal_ally && d.radius > 0)  // [avl-b6] [U-719] with a radius: every ally champion in it
                add(trf("heals every ally champion within {} by {}% of its max health", d.radius, std::format("{:g}", d.proc_heal_ally / 100.0)));
            else if (d.proc_heal_ally) add(trf("heals the nearest ally champion {}% of its max health", std::format("{:g}", d.proc_heal_ally / 100.0)));  // [U-719]
            if (d.proc_shield_ally && d.radius > 0) add(trf("a shield of {} on every ally champion within {}", d.proc_shield_ally / 100, d.radius));  // [avl-b6]
            else if (d.proc_shield_ally) add(trf("a shield of {} on the nearest ally champion", d.proc_shield_ally / 100));  // [avl-b5] [U-719]
            const std::string when = d.proc == 4 ? trf(kWhen[4], d.proc_hp_pct) : tr(kWhen[d.proc]);
            L.push_back(trf("Every {} s, {}: {}", std::format("{:g}", d.proc_cd_ms / 1000.0), when, what));
        }
        for (const SkillDef::Learned& l : d.learned)
            if (l.key != StatKey::Count) L.push_back(trf("While learned: {}", fmt_mod(StatMod{l.key, l.base, l.pct})));
    };
    extra(before, a), extra(after, b);
    std::vector<std::string> out;
    auto words = [](const std::string& s) {
        std::vector<std::string> w;
        std::string cur;
        for (char ch : s + " ")
            if (ch == ' ') {
                if (!cur.empty()) w.push_back(cur);
                cur.clear();
            } else {
                cur += ch;
            }
        return w;
    };
    auto join = [](const std::vector<std::string>& w, std::size_t from, std::size_t to) {
        std::string s;
        for (std::size_t i = from; i < to; ++i) s += (s.empty() ? "" : " ") + w[i];
        return s;
    };
    // the longest common sequence of lines; between two kept lines the dropped and the new ones are paired up
    const std::size_t n = a.size(), m = b.size();
    std::vector<std::vector<int>> L(n + 1, std::vector<int>(m + 1, 0));
    for (std::size_t i = n; i-- > 0;)
        for (std::size_t j = m; j-- > 0;) L[i][j] = a[i] == b[j] ? L[i + 1][j + 1] + 1 : std::max(L[i + 1][j], L[i][j + 1]);
    std::vector<std::string> gone, came;
    auto flush = [&] {
        for (std::size_t k = 0; k < std::max(gone.size(), came.size()); ++k) {
            if (k >= came.size()) out.push_back(trf("no longer: {}", gone[k]));
            else if (k >= gone.size()) out.push_back("+ " + came[k]);
            else {
                const auto x = words(gone[k]), y = words(came[k]);
                std::size_t pre = 0, suf = 0;
                while (pre < x.size() && pre < y.size() && x[pre] == y[pre]) ++pre;
                while (suf < x.size() - pre && suf < y.size() - pre && x[x.size() - 1 - suf] == y[y.size() - 1 - suf]) ++suf;
                std::string head = join(y, 0, pre), tail = join(y, y.size() - suf, y.size());
                out.push_back(std::format("{}{}{} → {}{}{}", head, head.empty() ? "" : " ", join(x, pre, x.size() - suf), join(y, pre, y.size() - suf),
                                          tail.empty() ? "" : " ", tail));
            }
        }
        gone.clear(), came.clear();
    };
    std::size_t i = 0, j = 0;
    while (i < n || j < m) {
        if (i < n && j < m && a[i] == b[j]) flush(), ++i, ++j;
        else if (j < m && (i == n || L[i][j + 1] >= L[i + 1][j])) came.push_back(b[j++]);
        else gone.push_back(a[i++]);
    }
    flush();
    return out;
}

// an aspect's tooltip: its name, the skill it changes, what it does in words, how it goes with the others, the numbers that change
std::vector<std::string> aspect_tip_lines(const ChampionDef& c, int i, float width) {
    const AspectDef& a = c.aspects[std::size_t(i)];
    const int sl = aspect_slot(a);
    const SkillDef* base = champion_skill(c, sl);
    if (a.name.empty() || !base) return {};
    std::vector<std::string> L{std::string(tr(a.name)),
                               trf("Changes {} [{}]{}", tr(base->name), "PQWERTYGH"[sl], sl == int(Slot::P) ? " · " + tr("the passive") : a.ultimate ? " · " + tr("ULTIMATE") : "")};
    for (const std::string& l : gfx::wrap_lines(tr(a.desc), width)) L.push_back(l);
    std::string excl;
    for (int j = 0; j < kAspectOptions; ++j)
        if (aspects_exclude(c, i, j)) excl += (excl.empty() ? "" : ", ") + tr(c.aspects[std::size_t(j)].name);
    for (const std::string& l : gfx::wrap_lines(excl.empty() ? tr("Stacks: it works together with any other aspect.") : trf("Only one of: {} (they exclude each other).", excl), width))
        L.push_back(l);
    for (const std::string& ch : skill_change_lines(*base, aspect_applied(c, sl, std::uint8_t(1u << i))))
        for (const std::string& l : gfx::wrap_lines(ch, width)) L.push_back(l);
    return L;
}

}  // namespace em
