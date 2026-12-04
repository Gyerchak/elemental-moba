// Shop / item browser. See item_browser.hpp.
#include "client/item_browser.hpp"

#include <algorithm>
#include <cctype>
#include <format>
#include <vector>

#include "client/locale.hpp"
#include "client/skill_text.hpp"
#include "core/item_sets.hpp"  // [fin-sections] [U-320]
#include "core/stat_rules.hpp"
#include "game/match/dota_rules.hpp"  // [U-695] dota_item_price
#include "game/world.hpp"

namespace em {

using namespace gfx;

namespace {
const char* kCatNames[] = {"All", "Attack", "Elemental power", "Attack speed", "Health", "Defence", "Elemental defence",
                           "Move speed", "Haste", "Skill size", "Element resist", "Slow resist", "Actives"};
static_assert(std::size(kCatNames) == std::size_t(ItemCategory::Count));
// [U-626] the stat icon of each category ("" for All / Actives)
std::string cat_icon(int c) {
    switch (ItemCategory(c)) {
        case ItemCategory::Attack: return stat_icon(StatKey::Attack);
        case ItemCategory::ElementalPower: return stat_icon(StatKey::ElementalPower);
        case ItemCategory::AttackSpeed: return stat_icon(StatKey::AttackSpeed);
        case ItemCategory::Health: return stat_icon(StatKey::Health);
        case ItemCategory::Defence: return stat_icon(StatKey::Defence);
        case ItemCategory::ElementalDefence: return stat_icon(StatKey::ElementalDefence);
        case ItemCategory::MoveSpeed: return stat_icon(StatKey::MoveSpeed);
        case ItemCategory::Haste: return stat_icon(StatKey::Haste);
        case ItemCategory::SkillSize: return stat_icon(StatKey::SkillRadius);
        case ItemCategory::ElementResist: return stat_icon(StatIcon::ResistFire);
        case ItemCategory::SlowResist: return stat_icon(StatKey::SlowResist);
        default: return {};
    }
}

bool in_category(const ItemDef& d, ItemCategory c) {
    switch (c) {
        case ItemCategory::All: return true;
        case ItemCategory::Attack: return d.attack > 0;
        case ItemCategory::ElementalPower: return d.elemental_power > 0 || d.elemental_penetration > 0;
        case ItemCategory::AttackSpeed: return d.attack_speed > 0;
        case ItemCategory::Health: return d.health > 0;
        case ItemCategory::Defence: return d.defence > 0;
        case ItemCategory::ElementalDefence: return d.elemental_defence > 0;
        case ItemCategory::MoveSpeed: return d.move_speed > 0 || d.move_speed_pct > 0;
        case ItemCategory::Haste: return d.elemental_haste > 0 || d.non_elemental_haste > 0 || d.cast_speed > 0;
        case ItemCategory::SkillSize: return d.skill_range || d.skill_width || d.skill_length || d.skill_radius || d.skill_speed;
        case ItemCategory::ElementResist: return d.resist_fire || d.resist_water || d.resist_air || d.resist_earth;
        case ItemCategory::SlowResist: return d.slow_resist || d.slow_resist_ice || d.tenacity;
        case ItemCategory::Actives: return d.active != ItemActive::None || d.unique;
        case ItemCategory::Count: break;
    }
    return false;
}
std::string lower(std::string_view s) { return fold(s); }  // [fin-lang] Polish letters and diacritics too
}  // namespace

// [fin-sections] [U-320] what a set gives, as one short text ("+5% attack, +150 health")
static std::string item_set_bonus_text(const ItemSetRule& r) {
    std::string out;
    for (const ItemDef::More& b : r.bonus) {
        if (b.key == StatKey::Count) continue;
        std::string nm(kStatKeyNames[int(b.key)]);
        std::ranges::replace(nm, '_', ' ');
        const bool pct = b.pct || stat_is_pct(b.key);
        out += std::format("{}{}{:+g}{} {}", out.empty() ? "" : ", ", stat_icon(b.key), b.value / 100.0, pct ? "%" : "", tr(nm));
    }
    return out;
}

std::vector<std::string> item_lines(const ItemDef& d) {
    std::vector<std::string> L;
    // [U-626] icon: the stat's icon, left of the value
    auto add = [&](auto icon, std::int32_t v, std::string_view what, std::string_view stack, bool pct = false, StatKey k = StatKey::Count) {
        if (!v || (k != StatKey::Count && !allows(k))) return;  // [U-591] a stat not allowed here is not shown
        L.push_back(std::format("{}{:+}{} {}   ({})", stat_icon(icon), v / 100, pct ? "%" : "", tr(what), tr(stacking_text(stack))));
    };
    add(StatKey::Health, d.health, "health", "health");
    add(StatKey::Attack, d.attack, "attack", "attack");
    add(StatKey::ElementalPower, d.elemental_power, "elemental power", "");
    add(StatKey::AttackSpeed, d.attack_speed, "attack speed", "attack speed", true);
    add(StatKey::Defence, d.defence, "defence", "defence");
    add(StatKey::ElementalDefence, d.elemental_defence, "elemental defence", "elemental defence");
    add(StatKey::MoveSpeed, d.move_speed, "move speed", "move speed");
    add(StatKey::MoveSpeedPct, d.move_speed_pct, "move speed", "move speed %", true);
    add(StatIcon::WallDamage, d.wall_damage, "damage to walls", "", true);  // [U-288]
    add(StatIcon::WallDamageStone, d.wall_damage_stone, "damage to stone walls", "", true);
    add(StatIcon::WallDamageIce, d.wall_damage_ice, "damage to ice walls", "", true);
    add(StatIcon::WallDamageMetal, d.wall_damage_metal, "damage to metal walls", "", true);
    add(StatKey::ElementalHaste, d.elemental_haste, "elemental haste", "haste");
    add(StatKey::NonElementalHaste, d.non_elemental_haste, "non-elemental haste", "haste");
    add(StatKey::CastSpeed, d.cast_speed, "cast speed", "cast speed");
    add(StatKey::SkillRange, d.skill_range, "skill range", "");
    add(StatKey::SkillSpeed, d.skill_speed, "skill speed", "");
    add(StatKey::SkillWidth, d.skill_width, "skill width", "");
    add(StatKey::SkillLength, d.skill_length, "skill length", "");
    add(StatKey::SkillRadius, d.skill_radius, "skill radius", "");
    add(StatKey::ElementalPenetration, d.elemental_penetration, "elemental penetration", "penetration", true);
    add(StatKey::Lethality, d.elemental_lethality, "elemental lethality", "penetration");
    add(StatKey::Tenacity, d.tenacity, "tenacity", "tenacity", true);
    add(StatKey::CcAmplify, d.cc_amplify, "crowd-control duration", "", true);
    add(StatKey::ModelSize, d.model_size, "model size (bigger hitbox)", "model size", true);
    add(StatKey::SlowResist, d.slow_resist, "resistance to non-ice slows", "slow resist", true);
    add(StatIcon::SlowResistIce, d.slow_resist_ice, "resistance to ice slows", "slow resist", true);
    if (d.resist_fire) L.push_back(std::format("{}−{}% {}", stat_icon(StatIcon::ResistFire), d.resist_fire / 100, tr("fire damage taken")));
    if (d.resist_water) L.push_back(std::format("{}−{}% {}", stat_icon(StatIcon::ResistWater), d.resist_water / 100, tr("water damage taken")));
    if (d.resist_air) L.push_back(std::format("{}−{}% {}", stat_icon(StatIcon::ResistAir), d.resist_air / 100, tr("air damage taken")));
    if (d.resist_earth) L.push_back(std::format("{}−{}% {}", stat_icon(StatIcon::ResistEarth), d.resist_earth / 100, tr("earth damage taken")));
    if (d.unit_collision) L.push_back(tr("Your body blocks other units (unit collision)."));
    if (d.active == ItemActive::LotusTile) L.push_back(tr("Active: +40 cast speed for 5 s. Cooldown 60 s."));
    if (d.active == ItemActive::SpiritFlask)
        L.push_back(tr("Active: 60 s strong healing + you cannot die; if you would, 3 s down, then 5 × 5 % max HP. Cooldown 6 min."));
    // [U-416..U-482] the newer numbers: vamp, crits, powers, on-hit, ANY stat by name (flat or +%)
    add(StatKey::Lifesteal, d.lifesteal, "lifesteal", "", true, StatKey::Lifesteal);
    add(StatKey::Omnivamp, d.omnivamp, "omnivamp", "", true, StatKey::Omnivamp);
    add(StatKey::Spellvamp, d.spellvamp, "spellvamp", "", true, StatKey::Spellvamp);
    add(StatKey::GrievousOnHit, d.grievous_on_hit, "grievous wounds on hit (less healing)", "", true, StatKey::GrievousOnHit);
    add(StatKey::CritChance, d.crit_chance, "crit chance (champions that crit)", "", true, StatKey::CritChance);
    add(StatKey::CritDamage, d.crit_damage, "crit damage", "", true, StatKey::CritDamage);
    add(StatKey::ArcanePower, d.arcane_power, "arcane skill damage", "", true);
    add(StatKey::MartialPower, d.martial_power, "martial skill damage", "", true);
    add(StatKey::SkillAmp, d.skill_amp, "skill damage (all)", "", true);
    add(StatKey::OnHitDamage, d.on_hit_dmg, "on-hit damage", "", false, StatKey::OnHitDamage);
    add(StatKey::OnHitMaxHp, d.on_hit_max_hp, "on-hit % of the target's max HP", "", true, StatKey::OnHitMaxHp);
    for (const ItemDef::More& m : d.more) {
        if (m.key == StatKey::Count || !allows(m.key)) continue;  // ([U-591])
        std::string nm(kStatKeyNames[int(m.key)]);
        std::ranges::replace(nm, '_', ' ');
        L.push_back(m.pct ? std::format("{}+{:g}% {}", stat_icon(m.key), m.value / 100.0, nm) : std::format("{}{:+g} {}", stat_icon(m.key), m.value / 100.0, nm));
    }
    if (d.stack != StackRule{}) L.push_back(stack_line(d.stack, d.use_shield ? int(StatusKind::Shield) : d.use_haste ? int(StatusKind::Haste) : kStackStat));  // [U-739]
    if (d.scepter) L.push_back(tr("Upgrades your ultimate: +30% damage, -20% cooldown, +15% size."));
    if (d.scepter && allows(Mech::Scepter)) L.push_back(tr("Some ultimates also turn into another skill, or one is added (see the skill)."));  // [fin-sections] [U-657]
    if (d.for_range) L.push_back(stat_icon(StatIcon::AttackRange) + tr(d.for_range == 1 ? "Its stats count only for melee champions." : "Its stats count only for ranged champions."));  // [U-614]
    if (d.quiet_ms > 0) L.push_back(trf("Its stats count only while {}.", not_been_text(Quiet(d.quiet_event), d.quiet_ms, false)));  // [U-740]
    if (d.true_sight) L.push_back(std::format("{}{} {}", stat_icon(StatIcon::TrueSight), tr("True sight: sees invisible enemies within"), d.true_sight));
    if (d.active == ItemActive::Shadow) L.push_back(tr("Active: invisible for 10 s, +20% speed (attacking or casting ends it). Cooldown 25 s."));
    // [U-614] worker dota: the Dota-like / Smite-like actives, auras, used-up items
    const std::string cd = d.active_cd_ms > 1'000 ? " " + trf("Cooldown {} s.", d.active_cd_ms / 1'000) : std::string();
    if (d.active == ItemActive::SpellImmunity)
        L.push_back(tr("Active: immune to magic damage, enemy debuffs and enemy targeted skills for 10 s; 1 s shorter each use (at least 5 s).") + cd);
    if (d.active == ItemActive::Ward && !d.ward) L.push_back(stat_icon(StatIcon::TrueSight) + tr("Use: places a hidden watcher (within 600) that sees 1400 around for 6 min."));  // ([sec-vision] its own ward: info)
    if (d.level_req) L.push_back(trf("Sold from champion level {}.", d.level_req));  // [sec-vision] [U-688]
    if (d.eras && !(d.eras & era_bit(WardEra::Current))) L.push_back(stat_icon(StatIcon::TrueSight) + tr("A ward item of an older League era (rule value ward_era)."));  // [sec-vision] [U-693]
    if (d.active == ItemActive::SentryWard)
        L.push_back(stat_icon(StatIcon::TrueSight) + tr("Use: places a hidden watcher (within 600) that sees invisible enemies within 900 for 7 min."));
    if (d.active == ItemActive::Reveal) L.push_back(stat_icon(StatIcon::TrueSight) + tr("Use: invisible enemies within 1050 are shown for 12 s."));
    if (d.active == ItemActive::Cleanse) L.push_back(tr("Active: removes every crowd control, then none can land for 2 s.") + cd);
    if (d.active == ItemActive::Sprint) L.push_back(stat_icon(StatKey::MoveSpeed) + tr("Active: +40% move speed for 5 s.") + cd);
    if (d.consumed) L.push_back(tr("Used up when used."));
    if (d.aura) L.push_back(trf("Aura: its other stats also go to allied champions within {}.", d.aura));
    if (d.active == ItemActive::Stasis && allows(Mech::Stasis))  // [U-589]
        L.push_back(trf("Active: you become a golden statue for 2.5 s: nothing can target or hurt you, you cannot act. Cooldown {} s.", d.active_cd_ms / 1000));
    if (!d.info.empty() && (d.mech >= std::uint8_t(Mech::Count) || allows(Mech(d.mech)))) L.push_back(tr(d.info) + (d.active == ItemActive::Use ? cd : std::string()));  // [U-656]
    if (allows(Mech::OnAttack)) {  // [U-694] League section: which of its autoattack effects fire as the attack leaves, which need it to land
        const bool counted = item_more(d, StatKey::DoubleHit) || item_more(d, StatKey::ChainDamage);  // (counted on-attack, dealt on-hit)
        if (d.bolts || d.stack_on == 5 || d.phantom_every || counted)
            L.push_back(tr("On-attack: when an autoattack leaves (melee: its windup ends; ranged: the shot flies), even if it misses or is dodged."));
        if (d.on_hit_dmg || d.on_hit_max_hp || d.on_hit_cur_hp || d.on_hit_slow || d.on_hit_shred || d.grievous_on_hit || d.blade_dmg || d.blade_atk || d.blade_ap ||
            d.vs_minion || d.vs_monster || d.monster_burn || d.stack_on == 1 || d.phantom_every || counted)
            L.push_back(tr("On-hit: only when the autoattack lands (a miss, a blind or a dodge: nothing)."));
    }
    if (!d.upgrade.empty() && allows(Mech::Forging)) L.push_back(trf("A forging skill turns it into its masterwork: {}", tr(d.upgrade)));  // [U-614]
    if (d.masterwork) L.push_back(tr("Masterwork: never sold, only forged."));
    // [U-656][U-657] the Dota-like items: where sold, charges, drops, the active, the passive (dota.cpp)
    if (d.secret && allows(Mech::SecretShop)) L.push_back(tr("Sold only at a secret shop."));
    if (d.charges) L.push_back(trf("Charges: {} (more of it stack in one slot).", d.charges));
    if (d.drop == 1) L.push_back(tr("Cannot be dropped."));
    if (d.drop == 2 && allows(Mech::ItemDropping)) L.push_back(tr("Falls to the ground where its carrier dies: anyone may take it."));
    const auto s1000 = [](std::int32_t ms) { return std::format("{:g}", ms / 1000.0); };
    switch (d.active) {
        case ItemActive::Skill:
            if (const SkillDef* k = item_skill(d.skill)) L.push_back(std::format("{}: {}{}", tr("Active"), tr(k->desc), cd));
            break;
        case ItemActive::Teleport: L.push_back(trf(d.pv ? "Active: after {} s you appear at the own building or ally nearest the cursor." : "Active: after {} s you appear at the own building nearest the cursor.", s1000(d.pms)) + cd); break;
        case ItemActive::EatTree: L.push_back(trf("Use on a tree: +{} HP a second for {} s (on an ally: gives them one).", d.pv, s1000(d.pms))); break;
        case ItemActive::CutTree: L.push_back(tr("Use on a tree or a ward: it breaks.") + cd); break;
        case ItemActive::Refresh: L.push_back(tr("Active: every skill and every other item is ready again.") + cd); break;
        case ItemActive::Midas: L.push_back(trf("Active: a minion or monster dies; you get {} gold and {} XP.", d.pv, d.pv2) + cd); break;
        case ItemActive::Bottle: L.push_back(trf("Use: +{} HP and +{} mana over {} s (refills at the fountain); on a rune: keeps it for later.", d.pv, d.pv2, s1000(d.pms))); break;
        case ItemActive::Wand: L.push_back(trf("Active: +{} HP and +{} mana per charge.", d.pv, d.pv2) + cd); break;
        case ItemActive::Toggle:
            L.push_back(d.pv >= 2 ? tr("Active: switches which of its bonuses counts.") : trf("Active: on / off; while on, its first bonus counts and you lose {} HP a second.", d.pv2));
            break;
        case ItemActive::Consume: L.push_back(d.pv ? trf("Use: used up for good, {}% of its stats stay (or give it to an ally).", d.pv) : tr("Use: used up for good, its stats stay (or give it to an ally).")); break;
        case ItemActive::Drink:  // (only what it gives; who and what stops it on a line of its own: the panel is narrow)
            if (d.pv < 0) {
                L.push_back(trf("Active: pay {} HP for {} mana.", -d.pv, d.pv2) + cd);
                break;
            }
            if (d.pv > 0 && d.pv2 > 0) L.push_back(d.pms ? trf("Use: +{} HP and +{} mana over {} s.", d.pv, d.pv2, s1000(d.pms)) : trf("Use: +{} HP and +{} mana at once.", d.pv, d.pv2));
            else if (d.pv > 0) L.push_back(d.pms ? trf("Use: +{} HP over {} s.", d.pv, s1000(d.pms)) : trf("Use: +{} HP at once.", d.pv));
            else L.push_back(d.pms ? trf("Use: +{} mana over {} s.", d.pv2, s1000(d.pms)) : trf("Use: +{} mana at once.", d.pv2));
            L.push_back(d.pms ? tr("You or an ally; a champion's hit stops it.") : tr("You or an ally."));
            break;
        case ItemActive::Smoke: L.push_back(trf("Use: allies within {} are hidden for {} s, until an enemy champion comes near.", d.prange, s1000(d.pms))); break;
        case ItemActive::Reflect: L.push_back(trf("Active: for {} s, {}% of the damage champions deal to you goes back to them.", s1000(d.pms), d.pv2) + cd); break;
        default: break;
    }
    if (d.passive != ItemPassive::None && allows(Mech::ItemRules)) {
        const std::int32_t pv = d.pv, pv2 = d.pv2, rg = d.prange;
        std::string p;
        switch (d.passive) {
            case ItemPassive::Cleave: p = trf("Passive: melee autoattacks also hit enemies within {} of the target for {}%.", rg, pv); break;
            case ItemPassive::ArmorCut: p = trf("Passive: autoattacks take {} defence for {} s.", pv, s1000(d.pms)); break;
            case ItemPassive::SlowOnHit:
                p = pv2 ? trf("Passive: autoattacks slow by {}% and poison for {} a second, for {} s.", pv, pv2, s1000(d.pms)) : trf("Passive: autoattacks slow by {}% for {} s.", pv, s1000(d.pms));
                break;
            case ItemPassive::BurnAura: p = trf("Passive: enemies within {} take {} damage a second.", rg, pv); break;
            case ItemPassive::ProcDamage: p = trf("Passive: {}% chance on hit: +{} magic damage.", pv2, pv); break;
            case ItemPassive::SpellBlock: p = trf("Passive: blocks one enemy skill, ready again {} s later.", s1000(d.pms)); break;
            case ItemPassive::DamageReturn: p = trf("Passive: {}% of the damage champions deal to you goes back to them.", pv); break;
            case ItemPassive::MaxHpRegen: p = trf("Passive: regenerates {}% of max HP a second ({} s after damage from champions).", std::format("{:g}", pv / 100.0), s1000(d.pms)); break;
            case ItemPassive::EnemyArmorAura: p = trf("Passive: enemies within {} lose {} defence.", rg, pv); break;
            case ItemPassive::MinionDamage: p = trf("Passive: +{}% autoattack damage to minions and monsters (ranged {}%).", pv, pv2); break;
            case ItemPassive::WandCharges: p = trf("Passive: a charge (up to {}) when an enemy champion casts near you.", pv); break;
            case ItemPassive::KillCharges: p = trf("Passive: a charge (up to {}) when an enemy champion dies near you; the active uses one.", pv); break;
            case ItemPassive::BarrierCharges: p = trf("Passive: a charge every {} s (up to {}); a champion's hit turns them into a {} shield each.", s1000(d.pms), pv, pv2); break;
            case ItemPassive::AutoShield: p = trf("Passive: falling under {}% HP by a champion's hit: no damage for {} s, crowd control off (again 90 s later).", pv2, s1000(d.pms)); break;
            case ItemPassive::ExtraShots: p = trf("Passive: ranged autoattacks: {}% chance to hit 2 more enemies within {} for {}%.", pv2, rg, pv); break;
            case ItemPassive::PoisonMaxHp: p = trf("Passive: autoattacks poison for {}% of max HP a second, {} s.", std::format("{:g}", pv / 100.0), s1000(d.pms)); break;
            case ItemPassive::RegenCutAura: p = trf("Passive: enemies within {} regenerate {}% less.", rg, pv); break;
            default: break;
        }
        if (!p.empty()) L.push_back(p + " " + tr("(Two of one kind: only the strongest works.)"));
    }
    if (d.feature) L.push_back(tr("Only in matches with its feature switched on."));
    if (!d.mod.empty()) L.push_back(std::format("{} '{}'", tr("Mod item: only in game versions with the mod"), d.mod));
    if (d.limit == BuyLimit::One || d.unique) L.push_back(tr("Limit: only one."));
    if (d.limit == BuyLimit::OnePerGroup) L.push_back(tr("Limit: one item of this kind (e.g. one pair of boots)."));
    if (d.mythic) L.push_back(tr("Mythic: you can carry only one mythic item."));  // [fin-sections] [U-321]
    for (const ItemSetRule& r : kItemSets)  // [fin-sections] [U-320] the sets it belongs to and what they give
        if (in_item_set(r, d)) L.push_back(trf("Set \"{}\": {} different items of it give {}", tr(r.name), r.need, item_set_bonus_text(r)));
    return L;
}

namespace {
std::function<SDL_Texture*(int)> g_item_icon;
}
void set_item_icon_source(std::function<SDL_Texture*(int)> f) { g_item_icon = std::move(f); }

void draw_item_icon(SDL_Renderer* r, int item, float x, float y, float s) {
    if (item < 0 || item >= int(kItems.size())) return;
    const ItemDef& d = kItems[std::size_t(item)];
    if (SDL_Texture* t = g_item_icon ? g_item_icon(item) : nullptr) {  // [U-257]
        const SDL_FRect dst{x, y, s, s};
        SDL_RenderTexture(r, t, nullptr, &dst);
        if (d.active != ItemActive::None) fill_rect(r, x + s - 9, y + 3, 6, 6, {255, 230, 90, 255});
        rect(r, x, y, s, s, item_tier(d) == ItemTier::Mythic ? Rgba{255, 110, 60} : item_tier(d) == ItemTier::Legendary ? Rgba{255, 200, 90} : item_tier(d) == ItemTier::Epic ? Rgba{190, 120, 255} : Rgba{200, 190, 150});  // ([fin-sections] [U-321] mythic)
        return;
    }
    Rgba c{120, 120, 130, 255};
    if (d.elemental_power) c = {150, 90, 230, 255};
    if (d.attack) c = {230, 120, 60, 255};
    if (d.health || d.defence) c = {80, 170, 90, 255};
    if (d.elemental_defence) c = {70, 140, 220, 255};
    if (d.move_speed || d.move_speed_pct) c = {230, 220, 120, 255};
    if (d.resist_fire || d.resist_water || d.resist_air || d.resist_earth) c = {90, 200, 200, 255};
    fill_rect(r, x, y, s, s, mixc(c, {0, 0, 0, 255}, 55));
    fill_rect(r, x + 3, y + 3, s - 6, s - 6, mixc(c, {0, 0, 0, 255}, 15));
    std::string ini;
    for (std::size_t i = 0; i < d.name.size() && ini.size() < 2; ++i)
        if (i == 0 || d.name[i - 1] == ' ') ini += d.name[i];
    const float sc = s >= 44 ? 2.f : 1.f;
    text(r, x + s / 2 - text_w(ini, sc) / 2, y + s / 2 - 4 * sc, ini, {255, 255, 255}, sc);
    if (d.active != ItemActive::None) fill_rect(r, x + s - 9, y + 3, 6, 6, {255, 230, 90, 255});
    rect(r, x, y, s, s, {200, 190, 150});
}

// ---------------------------------------------------------------- [U-547] what an item gives, as numbers, and what that is worth
namespace {
struct ItemStat { const char* name; std::int32_t ItemDef::*field; std::uint16_t icon; };  // [U-626] icon: a StatKey or StatIcon
constexpr std::uint16_t ic(StatKey k) { return std::uint16_t(k); }
constexpr std::uint16_t ic(StatIcon k) { return std::uint16_t(k); }
constexpr ItemStat kItemStats[] = {
    {"health", &ItemDef::health, ic(StatKey::Health)}, {"attack", &ItemDef::attack, ic(StatKey::Attack)}, {"elemental power", &ItemDef::elemental_power, ic(StatKey::ElementalPower)},
    {"defence", &ItemDef::defence, ic(StatKey::Defence)}, {"elemental defence", &ItemDef::elemental_defence, ic(StatKey::ElementalDefence)},
    {"attack speed", &ItemDef::attack_speed, ic(StatKey::AttackSpeed)}, {"move speed", &ItemDef::move_speed, ic(StatKey::MoveSpeed)}, {"move speed %", &ItemDef::move_speed_pct, ic(StatKey::MoveSpeedPct)},
    {"elemental haste", &ItemDef::elemental_haste, ic(StatKey::ElementalHaste)}, {"non-elemental haste", &ItemDef::non_elemental_haste, ic(StatKey::NonElementalHaste)},
    {"cast speed", &ItemDef::cast_speed, ic(StatKey::CastSpeed)}, {"skill speed", &ItemDef::skill_speed, ic(StatKey::SkillSpeed)}, {"skill width", &ItemDef::skill_width, ic(StatKey::SkillWidth)},
    {"skill length", &ItemDef::skill_length, ic(StatKey::SkillLength)}, {"skill range", &ItemDef::skill_range, ic(StatKey::SkillRange)}, {"skill radius", &ItemDef::skill_radius, ic(StatKey::SkillRadius)},
    {"elemental lethality", &ItemDef::elemental_lethality, ic(StatKey::Lethality)}, {"elemental penetration", &ItemDef::elemental_penetration, ic(StatKey::ElementalPenetration)},
    {"tenacity", &ItemDef::tenacity, ic(StatKey::Tenacity)}, {"crowd-control duration", &ItemDef::cc_amplify, ic(StatKey::CcAmplify)},
    {"fire damage taken", &ItemDef::resist_fire, ic(StatIcon::ResistFire)}, {"water damage taken", &ItemDef::resist_water, ic(StatIcon::ResistWater)},
    {"air damage taken", &ItemDef::resist_air, ic(StatIcon::ResistAir)}, {"earth damage taken", &ItemDef::resist_earth, ic(StatIcon::ResistEarth)},
    {"resistance to slows", &ItemDef::slow_resist, ic(StatKey::SlowResist)}, {"damage to walls", &ItemDef::wall_damage, ic(StatIcon::WallDamage)},
    {"lifesteal", &ItemDef::lifesteal, ic(StatKey::Lifesteal)}, {"omnivamp", &ItemDef::omnivamp, ic(StatKey::Omnivamp)}, {"spellvamp", &ItemDef::spellvamp, ic(StatKey::Spellvamp)},
    {"crit chance", &ItemDef::crit_chance, ic(StatKey::CritChance)}, {"crit damage", &ItemDef::crit_damage, ic(StatKey::CritDamage)},
    {"on-hit damage", &ItemDef::on_hit_dmg, ic(StatKey::OnHitDamage)}, {"skill damage (all)", &ItemDef::skill_amp, ic(StatKey::SkillAmp)},
};
// [U-626] the icon of a stat by its name in stats_of ("" = none)
std::string icon_of(const std::string& name) {
    for (const ItemStat& st : kItemStats)
        if (name == st.name) return st.icon < std::uint16_t(StatKey::Count) ? stat_icon(StatKey(st.icon)) : stat_icon(StatIcon(st.icon));
    std::string key = name.ends_with(" %") ? name.substr(0, name.size() - 2) : name;
    std::ranges::replace(key, ' ', '_');
    for (int k = 0; k < int(StatKey::Count); ++k)
        if (key == kStatKeyNames[k]) return stat_icon(StatKey(k));
    return {};
}
struct StatAmount { std::string name; double points; };
[[nodiscard]] std::vector<StatAmount> stats_of(const ItemDef& d) {
    std::vector<StatAmount> out;
    for (const ItemStat& st : kItemStats)
        if (const std::int32_t v = d.*st.field; v > 0) out.push_back({st.name, v / 100.0});
    for (const ItemDef::More& m : d.more)
        if (m.key != StatKey::Count && m.value > 0) {
            std::string n(kStatKeyNames[int(m.key)]);
            std::ranges::replace(n, '_', ' ');
            out.push_back({m.pct ? n + " %" : n, m.value / 100.0});
        }
    return out;
}
// What one point of a stat costs: the cheapest item that gives ONLY that stat sets the price, as in every game with an item shop.
// A stat no such item gives is priced by what is left over in items that give it among stats with a known price.
[[nodiscard]] double stat_price(const std::string& name) {
    static std::vector<std::pair<std::string, double>> prices;
    static std::size_t built_for = 0;
    if (built_for != kItems.size()) {
        built_for = kItems.size();
        prices.clear();
        auto find = [&](const std::string& n) { return std::ranges::find_if(prices, [&](const auto& p) { return p.first == n; }); };
        for (const ItemDef& d : kItems) {
            const auto st = stats_of(d);
            if (st.size() != 1 || d.cost <= 0 || st[0].points <= 0) continue;
            const double each = double(d.cost) / st[0].points;
            if (auto it = find(st[0].name); it == prices.end()) prices.push_back({st[0].name, each});
            else it->second = std::min(it->second, each);
        }
        for (int pass = 0; pass < 2; ++pass)
            for (const ItemDef& d : kItems) {
                const auto st = stats_of(d);
                double known = 0;
                const StatAmount* unknown = nullptr;
                int missing = 0;
                for (const StatAmount& a : st)
                    if (auto it = find(a.name); it != prices.end()) known += it->second * a.points;
                    else unknown = &a, ++missing;
                if (missing == 1 && d.cost > known && unknown->points > 0) prices.push_back({unknown->name, (double(d.cost) - known) / unknown->points});
            }
    }
    const auto it = std::ranges::find_if(prices, [&](const auto& p) { return p.first == name; });
    return it != prices.end() ? it->second : 0.0;
}
[[nodiscard]] bool counts(const std::vector<std::string>& chosen, const std::string& name) { return chosen.empty() || std::ranges::find(chosen, name) != chosen.end(); }
[[nodiscard]] double stat_amount(const ItemDef& d, const std::vector<std::string>& chosen) {
    double sum = 0;
    for (const StatAmount& a : stats_of(d))
        if (counts(chosen, a.name)) sum += chosen.empty() ? a.points * stat_price(a.name) / 30.0 : a.points;  // (all stats together: on one scale)
    return sum;
}
[[nodiscard]] double gold_efficiency(const ItemDef& d, const std::vector<std::string>& chosen) {  // % of the price the chosen stats are worth
    if (d.cost <= 0) return 0;
    double worth = 0;
    for (const StatAmount& a : stats_of(d))
        if (counts(chosen, a.name)) worth += a.points * stat_price(a.name);
    return worth * 100.0 / double(d.cost);
}

// ---------------------------------------------------------------- [U-619] classes (League: Mage, Marksman …) and "Recommended"
// The stats a class cares about (names as in kItemStats). An item belongs to a class when those stats are most of what it gives (by worth).
const std::vector<const char*>& class_stats(int role) {
    static const std::vector<const char*> k[] = {
        {"elemental power", "elemental penetration", "elemental haste", "cast speed", "skill damage (all)", "spellvamp"},                    // Mage
        {"attack", "attack speed", "crit chance", "crit damage", "lifesteal", "on-hit damage"},                                              // Marksman
        {"attack", "health", "non-elemental haste", "omnivamp", "lifesteal"},                                                               // Fighter
        {"health", "defence", "elemental defence", "tenacity", "resistance to slows"},                                                       // Tank
        {"attack", "elemental lethality", "elemental penetration", "move speed", "non-elemental haste"},                                      // Assassin
        {"elemental haste", "health", "elemental defence", "move speed", "skill range"},                                                     // Support
    };
    return k[std::clamp(role, 0, 5)];
}
[[nodiscard]] double class_worth(const ItemDef& d, int role, double& total) {  // worth (gold) of the class's stats / of all stats
    double mine = 0;
    total = 0;
    for (const StatAmount& a : stats_of(d)) {
        const double w = a.points * stat_price(a.name);
        total += w;
        for (const char* n : class_stats(role))
            if (a.name == n) mine += w;
    }
    return mine;
}
[[nodiscard]] bool in_class(const ItemDef& d, int role) {
    double total = 0;
    const double mine = class_worth(d, role, total);
    if (total <= 0) return role == int(Role::Support) && d.active != ItemActive::None;
    return mine * 100 >= total * 55;
}
}  // namespace

std::vector<int> recommended_items(int role, std::uint16_t features, bool classic) {
    std::vector<int> out;
    int boots = -1;
    double boots_worth = -1;
    std::array<std::vector<std::pair<double, int>>, 4> tiers;  // ([fin-sections] [U-321] + mythic)
    for (int i = 0; i < int(kItems.size()); ++i) {
        const ItemDef& d = kItems[std::size_t(i)];
        if ((!classic && d.classic_only) || !item_available(d, features, 0) || d.cost <= 0 || !in_class(d, role)) continue;
        double total = 0;
        const double w = class_worth(d, role, total);
        if (d.group == ItemGroup::Boots) {
            if (w > boots_worth) boots = i, boots_worth = w;
            continue;
        }
        tiers[std::size_t(item_tier(d))].push_back({w, i});
    }
    if (boots >= 0) out.push_back(boots);
    for (auto& t : tiers) {
        std::ranges::stable_sort(t, std::greater<>{}, [](const auto& p) { return p.first; });
        for (std::size_t k = 0; k < t.size() && k < 4; ++k) out.push_back(t[k].second);
    }
    return out;
}

int ItemBrowser::draw(SDL_Renderer* r, Ui& ui, float x, float y, float w, float h, std::string_view action,
                      const std::function<bool(int)>& can, int gold) {
    fill_rect(r, x, y, w, h, {12, 12, 20, 240});
    rect(r, x, y, w, h, {150, 130, 90});
    // left: search + categories
    text_field(r, ui, 70, x + 8, y + 22, 170, search, tr("Search"));
    float cy = y + 60;
    for (int c = 0; c < int(ItemCategory::Count); ++c) {
        if (button(r, ui, x + 8, cy, 170, 22, cat_icon(c) + tr(kCatNames[c]), category == c)) category = c;
        cy += 25;
    }
    // [U-261] tiers: basic → epic → legendary
    cy += 6;
    const char* tiers[] = {"All tiers", "Basic", "Epic", "Legendary", "Mythic"};  // ([fin-sections] [U-321] + mythic)
    for (int t = -1; t < 4; ++t) {
        // [fin-lang] "All tiers" has a row of its own (a long Polish name was cut in half a row)
        if (t == -1) { if (button(r, ui, x + 8, cy, 170, 22, tr(tiers[0]), tier == -1)) tier = -1; }
        else if (button(r, ui, x + 8 + float(t % 2) * 86, cy + float(t / 2 + 1) * 25, 84, 22, tr(tiers[t + 1]), tier == t)) tier = t;
    }
    // top: sorting ("Recommended" is its own button next to the classes [U-619])
    const char* sorts[] = {"Name A–Z", "Price low–high", "Price high–low", "Most stats", "Gold efficiency"};
    // [U-592] room for the gold on the right, measured: "złoto 500" (Polish) lay over the "Stats" button
    const std::string gold_s = gold >= 0 ? std::format("{} {}", tr("gold"), gold) : std::string();
    const float gold_w = gold >= 0 ? text_w(gold_s, 1.5f) + 16 : 0;
    // [fin-lang] the sort buttons share the room by their text widths too (a long Polish name no longer cut)
    float sws[5], ssum = 0;
    for (int s = 0; s < 5; ++s) ssum += sws[s] = text_w(tr(sorts[s])) + 18;
    const float sroom = w - 190 - 5 * 4 - 166 - 8 - gold_w, sk = std::min(1.f, sroom / ssum);
    float sx = x + 190;
    for (int s = 0; s < 5; ++s) {
        const float sw = std::min(134.f, sws[s] * sk + (sk < 1.f ? 0.f : (sroom - ssum) / 5));
        if (button(r, ui, sx, y + 8, sw, 22, tr(sorts[s]), sort == s)) sort = s;
        sx += sw + 4;
    }
    if (button(r, ui, sx, y + 8, 166, 22, fit_text(sort_stats.empty() ? tr("Stats: all") : trf("Stats: {} chosen", sort_stats.size()), 158), choosing_stats)) choosing_stats = !choosing_stats;
    if (gold >= 0) text(r, x + w - gold_w + 4, y + 14, gold_s, {255, 215, 80}, 1.5f);
    // [U-619] League-like row: Recommended + the classes
    sell_slot = -1;
    undo = false;
    const float gx = x + 190, tip_w = 340, gw = w - 200 - tip_w;
    int class_rows = 1;
    {
        const char* names[] = {"Recommended", "All classes", "Mage", "Marksman", "Fighter", "Tank", "Assassin", "Support"};
        // [fin-lang] each button as wide as its text needs ("Reco." / "Assa." were cut): the room is shared by the text widths
        float bws[8], sum = 0;
        for (int b = 0; b < 8; ++b) sum += bws[b] = text_w(tr(names[b])) + 18;
        // too narrow for one row at a readable size (1280 × 720): two rows of four
        const bool two = sum + 7 * 4 > gw * 1.25f;
        class_rows = two ? 2 : 1;
        for (int row = 0; row < class_rows; ++row) {
            const int b0 = two ? row * 4 : 0, b1 = two ? b0 + 4 : 8;
            float rs = 0;
            for (int b = b0; b < b1; ++b) rs += bws[b];
            const float room = gw - float(b1 - b0 - 1) * 4, k = std::min(1.f, room / rs), spare = std::max(0.f, room - rs);
            float bx = gx;
            for (int b = b0; b < b1; ++b) {
                const float bw = bws[b] * k + (k < 1.f ? 0.f : spare / float(b1 - b0));
                const bool on = b == 0 ? recommended_on : (!recommended_on && role == b - 2);
                if (button(r, ui, bx, y + 36 + float(row) * 25, bw, 22, tr(names[b]), on)) {
                    recommended_on = b == 0;
                    if (b >= 1) role = b - 2;
                }
                bx += bw + 4;
            }
        }
        if (recommended_on && !recommended_why.empty()) text(r, gx, y + 62 + float(class_rows - 1) * 25, fit_text(recommended_why, gw), {200, 200, 160});
    }
    const float gy = y + (recommended_on ? 80 : 64) + float(class_rows - 1) * 25, grid_bottom = bag ? y + h - 62 : y + h - 8, gh = grid_bottom - gy;
    // grid
    std::vector<int> list;
    if (recommended_on) {
        for (int i : recommended)
            if ((classic || !kItems[std::size_t(i)].classic_only) && item_available(kItems[std::size_t(i)], features, 0) &&
                (search.empty() || lower(kItems[std::size_t(i)].name).find(lower(search)) != std::string::npos || lower(tr(kItems[std::size_t(i)].name)).find(lower(search)) != std::string::npos))  // [fin-lang] the shown (translated) name too
                list.push_back(i);
    } else {
        for (int i = 0; i < int(kItems.size()); ++i) {
            const ItemDef& d = kItems[std::size_t(i)];
            if ((role >= 0 && !in_class(d, role)) || (!classic && d.classic_only) || !item_available(d, features, 0) || !in_category(d, ItemCategory(category)) ||
                (tier >= 0 && int(item_tier(d)) != tier) || (!search.empty() && lower(d.name).find(lower(search)) == std::string::npos && lower(tr(d.name)).find(lower(search)) == std::string::npos))
                continue;
            list.push_back(i);
        }
    }
    if (!recommended_on && sort == 0) std::ranges::sort(list, {}, [](int i) { return tr(kItems[std::size_t(i)].name); });  // [fin-lang] by the shown name
    if (!recommended_on && sort == 1) std::ranges::sort(list, {}, [](int i) { return kItems[std::size_t(i)].cost; });
    if (!recommended_on && sort == 2) std::ranges::sort(list, std::greater<>{}, [](int i) { return kItems[std::size_t(i)].cost; });
    if (!recommended_on && sort == 3) std::ranges::stable_sort(list, std::greater<>{}, [&](int i) { return stat_amount(kItems[std::size_t(i)], sort_stats); });
    if (!recommended_on && sort == 4) std::ranges::stable_sort(list, std::greater<>{}, [&](int i) { return gold_efficiency(kItems[std::size_t(i)], sort_stats); });
    const int cols = std::max(1, int(gw / 64));
    const float row_h = !recommended_on && sort >= 3 ? 88 : 76;
    const bool in_grid = hover(ui, gx, gy, gw, gh);
    const float rows_h = float((int(list.size()) + cols - 1) / cols) * row_h;
    if (in_grid && !choosing_stats) scroll -= ui.wheel * 60;  // [U-619] the grid scrolls (there are more items than fit)
    if (static bool once = false; !once && SDL_getenv("EM_ITEM_SCROLL")) once = true, scroll = float(std::atof(SDL_getenv("EM_ITEM_SCROLL")));  // [fin-ui] (a test: the grid starts scrolled that far; too far = the maximum)
    scroll = std::clamp(scroll, 0.f, std::max(0.f, rows_h - gh));
    const SDL_Rect clip{int(gx), int(gy), int(gw), int(gh)};
    SDL_SetRenderClipRect(r, &clip);
    for (std::size_t k = 0; k < list.size(); ++k) {
        const int i = list[k];
        const float ix = gx + float(int(k) % cols) * 64, iy = gy - scroll + float(int(k) / cols) * row_h;
        if (iy + row_h < gy || iy > gy + gh) continue;
        draw_item_icon(r, i, ix, iy, 52);
        const int price = dota_item_price(kItems[std::size_t(i)], bag ? plan_buy(*bag, i).price : kItems[std::size_t(i)].cost);  // [U-261] parts I carry count ([U-695] the Dota-like ward prices)
        text(r, ix, iy + 55, std::format("{}", price), gold < 0 || gold >= price ? Rgba{255, 215, 80} : Rgba{150, 120, 80});
        if (!recommended_on && sort == 3) text(r, ix, iy + 67, std::format("{:.0f}", stat_amount(kItems[std::size_t(i)], sort_stats)), {170, 230, 255});  // [U-547]
        if (!recommended_on && sort == 4) text(r, ix, iy + 67, std::format("{:.0f} %", gold_efficiency(kItems[std::size_t(i)], sort_stats)), {170, 230, 255});
        if (selected == i) rect(r, ix - 2, iy - 2, 56, 56, {255, 255, 255});
        if (in_grid && hover(ui, ix, iy, 52, 52) && ui.clicked) {
            selected = i;
            bag_sel = -1;
            ui.clicked = false;
        }
    }
    SDL_SetRenderClipRect(r, nullptr);
    if (choosing_stats) {  // [U-547] the stats that count for both sorts
        std::vector<std::string> names;
        for (const ItemDef& d : kItems)
            for (const StatAmount& a2 : stats_of(d))
                if (std::ranges::find(names, a2.name) == names.end()) names.push_back(a2.name);
        std::ranges::sort(names);
        const float px = gx, py = gy, pw = gw, ph = gh;
        fill_rect(r, px, py, pw, ph, {22, 24, 34, 250});
        rect(r, px, py, pw, ph, {255, 190, 110, 255});
        if (button(r, ui, px + 8, py + 8, 150, 24, tr("All of them"), sort_stats.empty())) sort_stats.clear();
        const int ncol = std::max(1, int((pw - 16) / 200));
        for (std::size_t k = 0; k < names.size(); ++k) {
            const float bx = px + 8 + float(int(k) % ncol) * 200, by = py + 40 + float(int(k) / ncol) * 26;
            const bool on = std::ranges::find(sort_stats, names[k]) != sort_stats.end();
            if (button(r, ui, bx, by, 194, 24, fit_text(icon_of(names[k]) + tr(names[k]), 186), on)) {  // [U-626]
                if (on) std::erase(sort_stats, names[k]);
                else sort_stats.push_back(names[k]);
            }
        }
    }
    if (bag) {  // [U-619] my items: click one, then Sell (70 %); Undo takes back my last buy / sell while I am in the shop
        const float sy = y + h - 56;
        fill_rect(r, gx, sy - 4, gw, 58, {12, 12, 20, 255});
        const float isz = std::min(40.f, (gw - 180) / float(kItemSlots) - 4);
        for (int s = 0; s < kItemSlots; ++s) {
            const float ix = gx + float(s) * (isz + 4);
            const int it = (*bag)[std::size_t(s)];
            rect(r, ix, sy, isz, isz, bag_sel == s ? Rgba{255, 255, 255} : Rgba{70, 70, 90});
            if (it < 0) continue;
            draw_item_icon(r, it, ix + 1, sy + 1, isz - 2);
            if (hover(ui, ix, sy, isz, isz) && ui.clicked) bag_sel = s, selected = it, ui.clicked = false;
        }
        const bool have = bag_sel >= 0 && (*bag)[std::size_t(bag_sel)] >= 0;
        const std::string sl = have ? trf("Sell for {} gold", kItems[std::size_t((*bag)[std::size_t(bag_sel)])].cost * 70 / 100) : std::string(tr("Sell"));
        const float bx = gx + float(kItemSlots) * (isz + 4) + 6, bw = gx + gw - bx;
        if (button(r, ui, bx, sy, bw, 22, fit_text(sl, bw - 8), false, have && in_range)) sell_slot = bag_sel;
        if (button(r, ui, bx, sy + 26, bw, 22, tr("Undo"), false, in_range)) undo = true;
    }
    // tooltip of the CLICKED item, price at the bottom [U-245]
    int result = -1;
    const float tx = x + w - tip_w - 6;
    fill_rect(r, tx, y + 40, tip_w, h - 48, {18, 18, 28, 255});
    if (selected >= 0) {
        const ItemDef& d = kItems[std::size_t(selected)];
        draw_item_icon(r, selected, tx + 8, y + 48, 56);
        text(r, tx + 72, y + 52, tr(d.name), {255, 230, 150}, 1.5f);
        text(r, tx + 72, y + 72, fit_text(trf("Gold efficiency: {:.0f} %", gold_efficiency(d, {})), tip_w - 80), {170, 230, 255});  // [U-547]
        float ly = y + 112;
        for (const std::string& l : item_lines(d)) {
            text(r, tx + 8, ly, fit_text(l, tip_w - 16), {225, 225, 235});
            ly += 14;
        }
        if (bag)  // [fin-sections] [U-320] how far my bag is in each set of this item
            for (const ItemSetRule& sr : kItemSets)
                if (in_item_set(sr, d)) {
                    const int n = item_set_count(sr, *bag);
                    text(r, tx + 8, ly, fit_text(trf("\"{}\": you carry {} of {}", tr(sr.name), n, sr.need), tip_w - 16), n >= sr.need ? Rgba{120, 255, 140} : Rgba{200, 200, 160});
                    ly += 14;
                }
        if (SDL_GetModState() & SDL_KMOD_ALT) {  // [U-520] Alt: the parts in words, with what each one gives
            ly += 4;
            for (std::string_view p : d.from) {
                const int pi = item_index(p);
                if (pi < 0) continue;
                text(r, tx + 8, ly, fit_text(std::format("{} ({})", tr(kItems[std::size_t(pi)].name), kItems[std::size_t(pi)].cost), tip_w - 16), {255, 215, 120});
                ly += 14;
                for (const std::string& l : item_lines(kItems[std::size_t(pi)])) {
                    text(r, tx + 16, ly, fit_text(l, tip_w - 24), {190, 190, 200});
                    ly += 14;
                }
            }
        } else if (has_parts(d)) {
            text(r, tx + 8, ly, tr("hold Alt: what the parts give"), {150, 150, 170});
            ly += 14;
        }
        // [U-261] build path: what it is made of (+ recipe), and what it builds into — click an icon to open it
        ly += 6;
        if (has_parts(d)) {
            text(r, tx + 8, ly, std::format("{} ({} {}):", tr("Built from"), tr("recipe"), recipe_cost(d)), {200, 200, 160});
            ly += 14;
            float px = tx + 8;
            for (std::string_view p : d.from) {
                const int pi = item_index(p);
                if (pi < 0) continue;
                const bool owned = bag && std::ranges::find(*bag, std::int16_t(pi)) != bag->end();
                draw_item_icon(r, pi, px, ly, 36);
                if (owned) rect(r, px - 2, ly - 2, 40, 40, {120, 255, 120});
                text(r, px, ly + 38, std::format("{}", kItems[std::size_t(pi)].cost), {255, 215, 80});
                if (hover(ui, px, ly, 36, 36) && ui.clicked) selected = pi, ui.clicked = false;
                px += 46;
            }
            ly += 54;
        }
        std::vector<int> into;
        for (int k = 0; k < int(kItems.size()); ++k)
            for (std::string_view p : kItems[std::size_t(k)].from)
                if (p == d.name && std::ranges::find(into, k) == into.end()) into.push_back(k);
        if (!into.empty()) {
            text(r, tx + 8, ly, tr("Builds into:"), {200, 200, 160});
            ly += 14;
            float px = tx + 8;
            for (int k : into) {
                if (px + 36 > tx + tip_w) break;
                draw_item_icon(r, k, px, ly, 30);
                if (hover(ui, px, ly, 30, 30) && ui.clicked) selected = k, ui.clicked = false;
                px += 36;
            }
        }
        const int full = dota_item_price(d, d.cost), price = dota_item_price(d, bag ? plan_buy(*bag, selected).price : d.cost);  // ([U-695])
        text(r, tx + 8, y + h - 74, price != full ? std::format("{}: {}  ({} {})", tr("Price"), price, tr("full"), full)
                                                  : std::format("{}: {}", tr("Price"), full), {255, 215, 80}, 2);
        const bool ok = can ? can(selected) : true;
        if (!action.empty() && button(r, ui, tx + 8, y + h - 46, tip_w - 16, 34, action, false, ok)) result = selected;
    } else {
        text(r, tx + 8, y + 52, tr("Click an item to see it."), {170, 170, 190});
    }
    return result;
}

}  // namespace em
