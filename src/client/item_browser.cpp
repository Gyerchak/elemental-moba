// Shop / item browser. See item_browser.hpp.
#include "client/item_browser.hpp"

#include <algorithm>
#include <bit>
#include <cctype>
#include <type_traits>
#include <format>
#include <unordered_map>
#include <vector>

#include "client/locale.hpp"
#include "client/skill_text.hpp"
#include "core/item_sets.hpp"  // [fin-sections] [U-320]
#include "core/stat_rules.hpp"
#include "game/match/dota_rules.hpp"  // [U-695] dota_item_price
#include "game/world.hpp"
#include "game/own_games.hpp"
#include "game/match/game_rules.hpp"

namespace em {

using namespace gfx;

bool held_item_visible(int item) {
    if (item < 0 || std::size_t(item) >= kItems.size()) return false;
    // Resolving a strict entry can walk the entire recipe. Keep the verdict
    // across repeated scoreboard, HUD and shop icons for this catalogue only.
    static std::uint64_t revision = 0;
    static unsigned gen = 0;
    static std::vector<std::int8_t> visible;
    if (revision != item_revision || gen != rules_gen() || visible.size() != kItems.size()) {
        revision = item_revision;
        gen = rules_gen();
        visible.assign(kItems.size(), -1);
    }
    auto& result = visible[std::size_t(item)];
    if (result < 0) {
        const auto& d = kItems[std::size_t(item)];
        result = league_combat() ? league_inventory_item(d) :
            item_allowed(d) && mode_item_allowed(d) && (!d.section || allowed().any_section(d.section)) &&
            !(d.replaced_in && allowed().any_section(d.replaced_in)) &&
            (d.mech >= std::uint8_t(Mech::Count) || allows(Mech(d.mech))) &&
            (d.not_with >= std::uint8_t(Mech::Count) || !allows(Mech(d.not_with)));
    }
    return result != 0;
}

int shop_price(int item) {
    if (item < 0 || std::size_t(item) >= kItems.size()) return 0;
    const auto& d = kItems[std::size_t(item)];
    return dota_item_price(d, d.cost);
}

void ItemBrowser::use_menu_profile() {
    ruleset = match_ruleset();
    classic = classic_rules(ruleset);
    const int own = games::active().version.features;
    features = games::active().enabled() && own >= 0 ? std::uint16_t(own) : default_features(std::max(0, map_index(cur_map().id)), ruleset);
}

namespace {
const char* kCatNames[] = {"All", "Attack", "Elemental power", "Attack speed", "Health", "Defence", "Elemental defence",
                           "Move speed", "Haste", "Skill size", "Element resist", "Slow resist", "Actives"};
static_assert(std::size(kCatNames) == std::size_t(ItemCategory::Count));
StatKey category_stat(int c) {
    switch (ItemCategory(c)) {
        case ItemCategory::Attack: return StatKey::Attack;
        case ItemCategory::ElementalPower: return league_combat() ? StatKey::AbilityPower : StatKey::ElementalPower;
        case ItemCategory::AttackSpeed: return StatKey::AttackSpeed;
        case ItemCategory::Health: return StatKey::Health;
        case ItemCategory::Defence: return StatKey::Defence;
        case ItemCategory::ElementalDefence: return StatKey::ElementalDefence;
        case ItemCategory::MoveSpeed: return StatKey::MoveSpeed;
        case ItemCategory::Haste: return StatKey::Haste;
        case ItemCategory::SkillSize: return StatKey::SkillRadius;
        case ItemCategory::SlowResist: return StatKey::SlowResist;
        default: return StatKey::Count;
    }
}

std::string category_label(int c) {
    const auto k = category_stat(c);
    if (k != StatKey::Count) return stat_icon(k) + " " + tr(combat_stat_name(k, kCatNames[c]));
    return (c == int(ItemCategory::ElementResist) ? stat_icon(StatIcon::ResistFire) + " " : "") + tr(kCatNames[c]);
}

bool in_category(const ItemDef& d, ItemCategory c) {
    const auto has = [&](StatKey key, int base = 0) {
        return allows(key) && (base > 0 || std::ranges::any_of(d.more, [&](const auto& m) { return m.key == key && m.value > 0; }));
    };
    using enum StatKey;
    switch (c) {
        case ItemCategory::All: return true;
        case ItemCategory::Attack: return has(Attack, d.attack);
        case ItemCategory::ElementalPower: return has(AbilityPower) || has(MagicPen) || has(MagicPenPct) ||
            has(ElementalPower, d.elemental_power) || has(ElementalPenetration, d.elemental_penetration);
        case ItemCategory::AttackSpeed: return has(AttackSpeed, d.attack_speed);
        case ItemCategory::Health: return has(Health, d.health);
        case ItemCategory::Defence: return has(Defence, d.defence);
        case ItemCategory::ElementalDefence: return has(ElementalDefence, d.elemental_defence);
        case ItemCategory::MoveSpeed: return has(MoveSpeed, d.move_speed) || has(MoveSpeedPct, d.move_speed_pct);
        case ItemCategory::Haste: return has(Haste) || has(UltimateHaste) || has(BasicHaste) ||
            has(ElementalHaste, d.elemental_haste) || has(NonElementalHaste, d.non_elemental_haste) || has(CastSpeed, d.cast_speed);
        case ItemCategory::SkillSize: return has(SkillRange, d.skill_range) || has(SkillWidth, d.skill_width) ||
            has(SkillLength, d.skill_length) || has(SkillRadius, d.skill_radius) || has(SkillSpeed, d.skill_speed);
        case ItemCategory::ElementResist: return has(ResistFire, d.resist_fire) || has(ResistWater, d.resist_water) ||
            has(ResistAir, d.resist_air) || has(ResistEarth, d.resist_earth);
        case ItemCategory::SlowResist: return has(SlowResist, d.slow_resist) || (!league_combat() && d.slow_resist_ice) || has(Tenacity, d.tenacity);
        case ItemCategory::Actives: return d.active != ItemActive::None || d.unique;
        case ItemCategory::Count: break;
    }
    return false;
}
std::string lower(std::string_view s) { return fold(s); }  // [fin-lang] Polish letters and diacritics too
// [U-745] what the shop needs of every item, worked out once: item_tier and the parts by name were looked up per icon per frame
// (~900 items, each name lookup a walk over all of them)
struct Meta {
    ItemTier tier = ItemTier::Basic;
    bool starter = false;                            // item_starter (League's Starter tier)
    std::array<std::int16_t, kRecipeSlots> parts{-1, -1, -1, -1};
    std::vector<std::int16_t> into;                  // the items it is a part of ("Builds into")
};
const std::vector<Meta>& metas();
}  // namespace

// [fin-sections] [U-320] what a set gives, as one short text ("+5% attack, +150 health")
static std::string item_set_bonus_text(const ItemSetRule& r) {
    std::string out;
    for (const ItemDef::More& b : r.bonus) {
        if (b.key == StatKey::Count || !allows(b.key)) continue;
        std::string nm(kStatKeyNames[int(b.key)]);
        std::ranges::replace(nm, '_', ' ');
        const bool pct = b.pct || stat_is_pct(b.key);
        out += std::format("{}{}{:+g}{} {}", out.empty() ? "" : ", ", stat_icon(b.key), b.value / 100.0, pct ? "%" : "", tr(combat_stat_name(b.key, nm)));
    }
    return out;
}

std::vector<std::string> item_lines(const ItemDef& d) {
    std::vector<std::string> L;
    // [U-626] icon: the stat's icon, left of the value
    if (league_combat() ? !league_inventory_item(d) : !item_allowed(d)) return L;
    auto add = [&](auto icon, std::int32_t v, std::string_view what, std::string_view stack, bool pct = false) {
        if (!v) return;
        if constexpr (std::is_same_v<decltype(icon), StatKey>) {
            if (!allows(icon)) return;
            what = combat_stat_name(icon, what);
        } else if (league_combat()) return;
        const auto tip = league_combat() && stack == "defence" ? tr("Physical damage × 100 / (100 + armor)") :
                         league_combat() && stack == "elemental defence" ? tr("Magic damage × 100 / (100 + magic resistance)") :
                         tr(stacking_text(stack));
        L.push_back(std::format("{}{:+g}{} {}   ({})", stat_icon(icon), v / 100.0, pct ? "%" : "", tr(what), tip));
    };
    add(StatKey::Health, d.health, "health", "health");
    add(StatKey::Attack, d.attack, "attack", "attack");
    add(StatKey::ElementalPower, d.elemental_power, "elemental power", "");
    add(StatKey::AttackSpeed, d.attack_speed, "attack speed", "attack speed", true);
    add(StatKey::Defence, d.defence, "defence", "defence");
    add(StatKey::ElementalDefence, d.elemental_defence, "elemental defence", "elemental defence");
    add(StatKey::MoveSpeed, d.move_speed, "move speed", "move speed");
    add(StatKey::ManaRegen, d.mana_regen_base_pct, "base mana regeneration", "base mana regeneration %", true);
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
    if (allows(StatKey::ResistFire) && d.resist_fire) L.push_back(std::format("{}−{}% {}", stat_icon(StatIcon::ResistFire), d.resist_fire / 100, tr("fire damage taken")));
    if (allows(StatKey::ResistWater) && d.resist_water) L.push_back(std::format("{}−{}% {}", stat_icon(StatIcon::ResistWater), d.resist_water / 100, tr("water damage taken")));
    if (allows(StatKey::ResistAir) && d.resist_air) L.push_back(std::format("{}−{}% {}", stat_icon(StatIcon::ResistAir), d.resist_air / 100, tr("air damage taken")));
    if (allows(StatKey::ResistEarth) && d.resist_earth) L.push_back(std::format("{}−{}% {}", stat_icon(StatIcon::ResistEarth), d.resist_earth / 100, tr("earth damage taken")));
    if (d.unit_collision) L.push_back(tr("Your body blocks other units (unit collision)."));
    if (d.active == ItemActive::LotusTile && allows(StatKey::CastSpeed)) L.push_back(tr("Active: +40 cast speed for 5 s. Cooldown 60 s."));
    if (d.active == ItemActive::SpiritFlask)
        L.push_back(tr("Active: 60 s strong healing + you cannot die; if you would, 3 s down, then 5 × 5 % max HP. Cooldown 6 min."));
    // [U-416..U-482] the newer numbers: vamp, crits, powers, on-hit, ANY stat by name (flat or +%)
    add(StatKey::Lifesteal, d.lifesteal, "lifesteal", "", true);
    add(StatKey::Omnivamp, d.omnivamp, "omnivamp", "", true);
    add(StatKey::Spellvamp, d.spellvamp, "spellvamp", "", true);
    add(StatKey::GrievousOnHit, d.grievous_on_hit, "grievous wounds on hit (less healing)", "", true);
    add(StatKey::CritChance, d.crit_chance, "crit chance (champions that crit)", "", true);
    add(StatKey::CritDamage, d.crit_damage, "crit damage", "", true);
    add(StatKey::ArcanePower, d.arcane_power, "arcane skill damage", "", true);
    add(StatKey::MartialPower, d.martial_power, "martial skill damage", "", true);
    add(StatKey::SkillAmp, d.skill_amp, "skill damage (all)", "", true);
    add(StatKey::OnHitDamage, d.on_hit_dmg, "on-hit damage", "", false);
    add(StatKey::OnHitMaxHp, d.on_hit_max_hp, "on-hit % of the target's max HP", "", true);
    for (const ItemDef::More& m : d.more) {
        if (m.key == StatKey::Count || !allows(m.key)) continue;  // ([U-591])
        std::string nm(kStatKeyNames[int(m.key)]);
        std::ranges::replace(nm, '_', ' ');
        L.push_back(std::format("{}{:+g}{} {}", stat_icon(m.key), m.value / 100.0, m.pct || stat_is_pct(m.key) ? "%" : "",
                                tr(combat_stat_name(m.key, nm))));
    }
    if (d.stack != StackRule{}) L.push_back(stack_line(d.stack, d.use_shield ? int(StatusKind::Shield) : d.use_haste ? int(StatusKind::Haste) : kStackStat));  // [U-739]
    if (d.scepter && allows(Mech::Scepter)) L.push_back(tr("Upgrades your ultimate: +30% damage, -20% cooldown, +15% size."));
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
    if (d.active == ItemActive::BossStrike)
        L.push_back(trf("Active: execute a neutral boss at or below {}% health within {} units.", d.pv, d.prange) + cd);
    if (d.active == ItemActive::Cleanse) L.push_back(tr("Active: removes every crowd control, then none can land for 2 s.") + cd);
    if (d.active == ItemActive::Sprint && allows(StatKey::MoveSpeed)) L.push_back(stat_icon(StatKey::MoveSpeed) + tr("Active: +40% move speed for 5 s.") + cd);
    if (d.consumed) L.push_back(tr("Used up when used."));
    if (d.aura && allows(Mech::Auras) && std::ranges::any_of(d.more, [](const auto& m) { return m.value && m.key != StatKey::Count && allows(m.key); }))
        L.push_back(trf("Aura: its other stats also go to allied champions within {}.", d.aura));
    if (d.active == ItemActive::Stasis && allows(Mech::Stasis))
        L.push_back(tr("Active: enter stasis for 2.5 s.") + cd);
    // Catalogue rows reset inherited descriptions. Use the same base values as
    // World::use_item_data and World::sweep when the author supplied no text.
    if (d.info.empty() && d.active == ItemActive::Use && d.use_enemy_range > 0) {
        L.push_back(trf("Target an enemy champion within {}.", d.use_enemy_range) + cd);
        const auto type = tr(d.use_magic ? "magic damage" : "physical damage");
        if (d.use_drain_pct > 0) {
            L.push_back(trf("Deal {}% of target max health as {} (minimum {:g}).", d.use_drain_pct, type, d.use_damage / 100.0));
            L.push_back(tr("Heal for health lost by the target."));
        } else if (d.use_damage) L.push_back(trf("Deal {:g} {}.", d.use_damage / 100.0, type));
        if (d.use_slow) L.push_back(trf("Slow the target by {}% for {:g} s.", d.use_slow, d.use_ms / 1000.0));
        if (d.use_haste) L.push_back(trf("Gain {}% movement speed for {:g} s.", d.use_haste, d.use_ms / 1000.0));
    } else if (league_combat() && d.info.empty() && d.active == ItemActive::Use) {
        L.push_back((d.use_radius ? trf("Active within {} units.", d.use_radius) : tr("Active on self.")) + cd);
        if (d.use_heal) L.push_back(trf("Restore {:g} health.", d.use_heal / 100.0));
        if (d.use_mana) L.push_back(trf("Restore {:g} resource.", d.use_mana / 100.0));
        if (d.use_shield) L.push_back(trf("Shield for {:g}.", d.use_shield / 100.0));
        if (d.use_haste) L.push_back(trf("+{}% movement speed.", d.use_haste));
        if (d.use_cleanse) L.push_back(tr("Cleanse harmful effects."));
        if (d.use_blink) L.push_back(trf("Blink up to {} units.", d.use_blink));
        for (const auto& m : d.use_stats) {
            if (!m.value || m.key == StatKey::Count || !allows(m.key)) continue;
            std::string name(kStatKeyNames[int(m.key)]);
            std::ranges::replace(name, '_', ' ');
            L.push_back(std::format("{}{:+g}{} {}", stat_icon(m.key), m.value / 100.0,
                                    m.pct || stat_is_pct(m.key) ? "%" : "", tr(combat_stat_name(m.key, name))));
        }
        if (d.use_radius && d.use_damage) L.push_back(trf("Deal {:g} physical damage.", d.use_damage / 100.0));
        if (d.use_radius && d.use_dmg_atk) L.push_back(trf("Physical damage equal to {:g}% of attack damage.", d.use_dmg_atk / 100.0));
        if (d.use_radius && d.use_slow) L.push_back(trf("Slow enemies by {}%.", d.use_slow));
        if (d.use_ms) L.push_back(trf("Duration {:g} s.", d.use_ms / 1000.0));
        if (d.refill) L.push_back(tr("Refills in the shop."));
    }
    if (league_combat() && d.info.empty() && d.active == ItemActive::Sweep && d.sweep_ms && allows(Mech::Wards)) {
        const auto radius = d.sweep_r18 > 0 && d.sweep_r18 != d.sweep_r ? std::format("{}–{}", d.sweep_r, d.sweep_r18) : std::to_string(d.sweep_r);
        L.push_back(trf(d.sweep_point ? "True sight at target for {:g} s. Radius {}." : "True sight around you for {:g} s. Radius {}.",
                        d.sweep_ms / 1000.0, radius) + cd);
        if (d.sweep_point && d.prange) L.push_back(trf("Range {}", d.prange));
        if (d.recharge_ms) L.push_back(trf("Charge every {:g} s.", d.recharge_ms / 1000.0));
    }
    if (league_combat() && d.consumed && d.active != ItemActive::None) L.push_back(tr("Consumed on use."));
    if (!d.info.empty() && (d.mech >= std::uint8_t(Mech::Count) || allows(Mech(d.mech))))
        if (auto info = combat_description(d.info); !info.empty()) L.push_back(info + (d.active == ItemActive::Use ? cd : std::string()));  // [U-656]
    if (allows(Mech::OnAttack)) {  // [U-694] League section: which of its autoattack effects fire as the attack leaves, which need it to land
        const bool counted = item_more(d, StatKey::DoubleHit) || item_more(d, StatKey::ChainDamage);  // (counted on-attack, dealt on-hit)
        if (d.bolts || d.stack_on == 5 || d.phantom_every || counted)
            L.push_back(tr("On-attack: when an autoattack leaves (melee: its windup ends; ranged: the shot flies), even if it misses or is dodged."));
        if (d.on_hit_dmg || d.on_hit_max_hp || d.on_hit_cur_hp || d.on_hit_slow || d.on_hit_shred || d.grievous_on_hit || d.blade_dmg || d.blade_atk || d.blade_ap ||
            d.vs_minion || d.vs_monster || d.monster_burn || d.stack_on == 1 || d.phantom_every || counted)
            L.push_back(tr("On-hit: only when the autoattack lands (a miss, a blind or a dodge: nothing)."));
    }
    if (!d.upgrade.empty() && allows(Mech::Forging) && held_item_visible(item_index(d.upgrade))) L.push_back(trf("A forging skill turns it into its masterwork: {}", tr(d.upgrade)));  // [U-614]
    if (d.masterwork) L.push_back(tr("Masterwork: never sold, only forged."));
    // [U-656][U-657] the Dota-like items: where sold, charges, drops, the active, the passive (dota.cpp)
    if (d.secret && allows(Mech::SecretShop)) L.push_back(tr("Sold only at a secret shop."));
    if (d.charges) L.push_back(trf("Charges: {} (more of it stack in one slot).", d.charges));
    if (d.drop == 1) L.push_back(tr("Cannot be dropped."));
    if (d.drop == 2 && allows(Mech::ItemDropping)) L.push_back(tr("Falls to the ground where its carrier dies: anyone may take it."));
    const auto s1000 = [](std::int32_t ms) { return std::format("{:g}", ms / 1000.0); };
    switch (d.active) {
        case ItemActive::Skill:
            if (const SkillDef* k = item_skill(d.skill)) L.push_back(std::format("{}: {}{}", tr("Active"), skill_description(*k), cd));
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
    if (league_combat()) return L;
    for (const ItemSetRule& r : kItemSets)  // [fin-sections] [U-320] the sets it belongs to and what they give
        if (in_item_set(r, d))
            if (const auto bonus = item_set_bonus_text(r); !bonus.empty()) L.push_back(trf("Set \"{}\": {} different items of it give {}", tr(r.name), r.need, bonus));
    return L;
}

namespace {
std::function<SDL_Texture*(int)> g_item_icon;
}
void set_item_icon_source(std::function<SDL_Texture*(int)> f) { g_item_icon = std::move(f); }

void draw_item_icon(SDL_Renderer* r, int item, float x, float y, float s) {
    if (!held_item_visible(item)) return;
    const ItemDef& d = kItems[std::size_t(item)];
    if (SDL_Texture* t = g_item_icon ? g_item_icon(item) : nullptr) {  // [U-257]
        const SDL_FRect dst{x, y, s, s};
        SDL_RenderTexture(r, t, nullptr, &dst);
        if (d.active != ItemActive::None) fill_rect(r, x + s - 9, y + 3, 6, 6, {255, 230, 90, 255});
        const ItemTier tier = metas()[std::size_t(item)].tier;  // ([U-745] worked out once)
        rect(r, x, y, s, s, tier == ItemTier::Mythic ? Rgba{255, 110, 60} : tier == ItemTier::Legendary ? Rgba{255, 200, 90} : tier == ItemTier::Epic ? Rgba{190, 120, 255} : Rgba{200, 190, 150});  // ([fin-sections] [U-321] mythic)
        return;
    }
    Rgba c{120, 120, 130, 255};
    if (in_category(d, ItemCategory::ElementalPower)) c = {150, 90, 230, 255};
    if (in_category(d, ItemCategory::Attack)) c = {230, 120, 60, 255};
    if (in_category(d, ItemCategory::Health) || in_category(d, ItemCategory::Defence)) c = {80, 170, 90, 255};
    if (in_category(d, ItemCategory::ElementalDefence)) c = {70, 140, 220, 255};
    if (in_category(d, ItemCategory::MoveSpeed)) c = {230, 220, 120, 255};
    if (in_category(d, ItemCategory::ElementResist)) c = {90, 200, 200, 255};
    fill_rect(r, x, y, s, s, mixc(c, {0, 0, 0, 255}, 55));
    fill_rect(r, x + 3, y + 3, s - 6, s - 6, mixc(c, {0, 0, 0, 255}, 15));
    std::string ini;
    const std::string_view display = tr(d.name);
    int letters = 0;
    for (std::size_t i = 0; i < display.size() && letters < 2; ++i)
        if ((i == 0 || display[i - 1] == ' ') && display[i] != ' ') ini += utf8_cut(display.substr(i), 1), ++letters;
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
    {"base mana regeneration %", &ItemDef::mana_regen_base_pct, ic(StatKey::ManaRegen)},
    {"attack speed", &ItemDef::attack_speed, ic(StatKey::AttackSpeed)}, {"move speed", &ItemDef::move_speed, ic(StatKey::MoveSpeed)}, {"move speed %", &ItemDef::move_speed_pct, ic(StatKey::MoveSpeedPct)},
    {"elemental haste", &ItemDef::elemental_haste, ic(StatKey::ElementalHaste)}, {"non-elemental haste", &ItemDef::non_elemental_haste, ic(StatKey::NonElementalHaste)},
    {"cast speed", &ItemDef::cast_speed, ic(StatKey::CastSpeed)}, {"skill speed", &ItemDef::skill_speed, ic(StatKey::SkillSpeed)}, {"skill width", &ItemDef::skill_width, ic(StatKey::SkillWidth)},
    {"skill length", &ItemDef::skill_length, ic(StatKey::SkillLength)}, {"skill range", &ItemDef::skill_range, ic(StatKey::SkillRange)}, {"skill radius", &ItemDef::skill_radius, ic(StatKey::SkillRadius)},
    {"elemental lethality", &ItemDef::elemental_lethality, ic(StatKey::Lethality)}, {"elemental penetration", &ItemDef::elemental_penetration, ic(StatKey::ElementalPenetration)},
    {"tenacity", &ItemDef::tenacity, ic(StatKey::Tenacity)}, {"crowd-control duration", &ItemDef::cc_amplify, ic(StatKey::CcAmplify)},
    {"fire damage taken", &ItemDef::resist_fire, ic(StatKey::ResistFire)}, {"water damage taken", &ItemDef::resist_water, ic(StatKey::ResistWater)},
    {"air damage taken", &ItemDef::resist_air, ic(StatKey::ResistAir)}, {"earth damage taken", &ItemDef::resist_earth, ic(StatKey::ResistEarth)},
    {"resistance to slows", &ItemDef::slow_resist, ic(StatKey::SlowResist)}, {"damage to walls", &ItemDef::wall_damage, ic(StatIcon::WallDamage)},
    {"lifesteal", &ItemDef::lifesteal, ic(StatKey::Lifesteal)}, {"omnivamp", &ItemDef::omnivamp, ic(StatKey::Omnivamp)}, {"spellvamp", &ItemDef::spellvamp, ic(StatKey::Spellvamp)},
    {"crit chance", &ItemDef::crit_chance, ic(StatKey::CritChance)}, {"crit damage", &ItemDef::crit_damage, ic(StatKey::CritDamage)},
    {"grievous wounds on hit", &ItemDef::grievous_on_hit, ic(StatKey::GrievousOnHit)}, {"on-hit max hp", &ItemDef::on_hit_max_hp, ic(StatKey::OnHitMaxHp)},
    {"arcane power", &ItemDef::arcane_power, ic(StatKey::ArcanePower)}, {"martial power", &ItemDef::martial_power, ic(StatKey::MartialPower)},
    {"model size", &ItemDef::model_size, ic(StatKey::ModelSize)}, {"resistance to ice slows", &ItemDef::slow_resist_ice, ic(StatIcon::SlowResistIce)},
    {"on-hit damage", &ItemDef::on_hit_dmg, ic(StatKey::OnHitDamage)}, {"skill damage (all)", &ItemDef::skill_amp, ic(StatKey::SkillAmp)},
};
// Keep stable keys for sorting and role scoring. Localize only the label.
std::string stat_label(const std::string& name) {
    for (const ItemStat& st : kItemStats)
        if (name == st.name) {
            if (st.icon >= std::uint16_t(StatKey::Count)) return stat_icon(StatIcon(st.icon)) + tr(name);
            const auto key = StatKey(st.icon);
            return stat_icon(key) + tr(combat_stat_name(key, name));
        }
    const bool pct = name.ends_with(" %");
    std::string key = pct ? name.substr(0, name.size() - 2) : name;
    std::ranges::replace(key, ' ', '_');
    for (int k = 0; k < int(StatKey::Count); ++k)
        if (key == kStatKeyNames[k]) {
            const auto label = combat_stat_name(StatKey(k), name);
            return stat_icon(StatKey(k)) + tr(label) + ((pct && label != name) || StatKey(k) == StatKey::MagicPenPct ? " %" : "");
        }
    return tr(name);
}
struct StatAmount { std::string name; double points; double worth = 0; };
[[nodiscard]] std::vector<StatAmount> stats_of(const ItemDef& d) {
    std::vector<StatAmount> out;
    for (const ItemStat& st : kItemStats) {
        const auto v = d.*st.field;
        if (v > 0 && (st.icon < ic(StatKey::Count) ? allows(StatKey(st.icon)) : !league_combat()))
            out.push_back({st.name, v / 100.0});
    }
    for (const ItemDef::More& m : d.more)
        if (m.key != StatKey::Count && allows(m.key) && m.value > 0) {
            std::string n(kStatKeyNames[int(m.key)]);
            std::ranges::replace(n, '_', ' ');
            if (m.pct) n += " %";
            const auto i = std::ranges::find(out, n, &StatAmount::name);
            if (i == out.end()) out.push_back({n, m.value / 100.0});
            else i->points += m.value / 100.0;
        }
    return out;
}

// ---------------------------------------------------------------- [U-619] classes (League: Mage, Marksman …) and "Recommended"
// The stats a class cares about (names as in kItemStats). An item belongs to a class when those stats are most of what it gives (by worth).
const std::vector<const char*>& class_stats(int role) {
    static const std::vector<const char*> k[] = {
        {"ability power", "magic pen", "magic pen pct", "haste", "elemental power", "elemental penetration", "elemental haste", "cast speed", "skill damage (all)", "spellvamp"},                    // Mage
        {"attack", "attack speed", "crit chance", "crit damage", "lifesteal", "on-hit damage"},                                              // Marksman
        {"attack", "health", "haste", "non-elemental haste", "omnivamp", "lifesteal"},                                                               // Fighter
        {"health", "defence", "elemental defence", "tenacity", "resistance to slows"},                                                       // Tank
        {"attack", "physical lethality", "physical pen", "haste", "elemental lethality", "elemental penetration", "move speed", "non-elemental haste"},                                      // Assassin
        {"haste", "heal shield power", "elemental haste", "health", "elemental defence", "move speed", "skill range"},                                                     // Support
    };
    return k[std::clamp(role, 0, 5)];
}
// Stat prices, visible filters, recommendations and role scores use the same
// purchasable catalogue. A lobby can change feature bits without editing items.
struct Market {
    std::uint64_t revision = 0;
    unsigned gen = 0;
    std::uint16_t features = 0;
    int ruleset = -1;
    std::uint32_t categories = 0;
    std::vector<std::string> names;
    struct Row {
        bool available = false;
        int cost = 0;
        std::vector<StatAmount> stats;
        std::array<double, 6> scores{};
        unsigned classes = 0;
        double amount(const std::vector<std::string>& chosen, bool efficiency) const {
            double total = 0;
            for (const auto& a : stats)
                if (chosen.empty() || std::ranges::find(chosen, a.name) != chosen.end())
                    total += efficiency ? a.worth : chosen.empty() ? a.worth / 30.0 : a.points;
            if (efficiency) return cost > 0 ? total * 100.0 / cost : 0;
            return total;
        }
    };
    std::vector<Row> rows;
};

const Market& market(std::uint16_t features, std::uint8_t ruleset) {
    static Market table;
    if (table.revision == item_revision && table.gen == rules_gen() && table.features == features && table.ruleset == ruleset) return table;
    table = {};
    table.revision = item_revision;
    table.gen = rules_gen();
    table.features = features;
    table.ruleset = ruleset;
    table.rows.resize(kItems.size());
    std::unordered_map<std::string, double> prices;
    for (std::size_t i = 0; i < kItems.size(); ++i) {
        const auto& d = kItems[i];
        auto& row = table.rows[i];
        if (!item_available(d, features, ruleset)) continue;
        row.available = true;
        row.cost = shop_price(int(i));
        row.stats = stats_of(d);
        for (int c = 1; c < int(ItemCategory::Count); ++c)
            if (in_category(d, ItemCategory(c))) table.categories |= 1u << c;
        for (const auto& stat : row.stats)
            if (std::ranges::find(table.names, stat.name) == table.names.end()) table.names.push_back(stat.name);
        if (row.stats.size() == 1 && row.cost > 0) {
            const auto& a = row.stats.front();
            const double each = row.cost / a.points;
            auto [price, inserted] = prices.try_emplace(a.name, each);
            if (!inserted) price->second = std::min(price->second, each);
        }
    }
    std::ranges::sort(table.names);
    // Infer a missing price only if the other stats all have known prices.
    for (int pass = 0; pass < 2; ++pass)
        for (const auto& row : table.rows) {
            double known = 0;
            const StatAmount* unknown = nullptr;
            int missing = 0;
            for (const auto& a : row.stats)
                if (auto it = prices.find(a.name); it != prices.end()) known += it->second * a.points;
                else unknown = &a, ++missing;
            if (missing == 1 && row.cost > known) prices.emplace(unknown->name, (row.cost - known) / unknown->points);
        }
    for (std::size_t i = 0; i < table.rows.size(); ++i) {
        auto& row = table.rows[i];
        if (!row.available) continue;
        double total = 0;
        for (auto& a : row.stats) {
            a.worth = a.points * prices[a.name];
            total += a.worth;
            for (int role = 0; role < 6; ++role)
                if (std::ranges::find(class_stats(role), a.name) != class_stats(role).end()) row.scores[std::size_t(role)] += a.worth;
        }
        for (int role = 0; role < 6; ++role)
            if (total > 0 ? row.scores[std::size_t(role)] * 100 >= total * 55 :
                role == int(Role::Support) && kItems[i].active != ItemActive::None) row.classes |= 1u << role;
    }
    return table;
}

// [U-745] the cache (see Meta above); built again when the item table changes (another game version, a mod)
const std::vector<Meta>& metas() {
    static std::vector<Meta> m;
    static std::uint64_t revision = 0;
    if (revision == item_revision) return m;
    revision = item_revision;
    m.assign(kItems.size(), Meta{});
    for (std::size_t i = 0; i < kItems.size(); ++i) {
        const ItemDef& d = kItems[i];
        m[i].tier = item_tier(d);
        m[i].starter = item_starter(d);
        for (std::size_t k = 0; k < d.from.size(); ++k) {
            const int part = d.from[k].empty() ? -1 : item_index(d.from[k]);
            if (part < 0) continue;
            m[i].parts[k] = std::int16_t(part);
            std::vector<std::int16_t>& into = m[std::size_t(part)].into;
            if (std::ranges::find(into, std::int16_t(i)) == into.end()) into.push_back(std::int16_t(i));
        }
    }
    return m;
}

// [U-745] what the search looks in (League: names, nicknames, stats and descriptions): the English and the shown name, their initials
// ("bt" finds "Blood Thirster"), every line of its tooltip; folded (no case, no Polish letters). Built once per language and rule set.
const std::string& search_text(int i, std::uint8_t ruleset) {
    static std::vector<std::string> hay;
    static std::string lang;
    static std::uint64_t revision = 0;
    static unsigned gen = 0;
    static int built_rules = -1;
    if (revision != item_revision || lang != loc::current() || built_rules != ruleset || gen != rules_gen()) {
        revision = item_revision;
        lang = loc::current();
        built_rules = ruleset;
        gen = rules_gen();
        hay.assign(kItems.size(), {});
    }
    // Expand descriptions on demand. A search in one class never needs the
    // disabled versions of its items or other classes' exclusive equipment.
    auto& entry = hay[std::size_t(i)];
    if (entry.empty()) {
        const auto initials = [](std::string_view n) {
            std::string s;
            for (std::size_t k = 0; k < n.size(); ++k)
                if (k == 0 || n[k - 1] == ' ') s += utf8_cut(n.substr(k), 1);
            return s;
        };
        const ItemDef& d = kItems[std::size_t(i)];
        std::string s = std::format("{}\n{}\n{}\n{}", d.name, tr(d.name), initials(d.name), initials(tr(d.name)));
        if (d.league_id) s += "\n" + std::to_string(d.league_id);
        for (const std::string& l : item_lines(d)) s += "\n" + l;
        entry = lower(s);
    }
    return entry;
}

// [U-745] the grid's groups in League's order (Starter → Basic → Epic → Legendary; boots and consumables apart)
enum ShopGroup : int { kGStarter, kGConsumable, kGBoots, kGBasic, kGEpic, kGLegendary, kGMythic, kGCount };
int shop_group(int i, std::uint8_t ruleset) {
    const ItemDef& d = kItems[std::size_t(i)];
    if (d.group == ItemGroup::Boots) return kGBoots;
    if (d.consumed || d.group == ItemGroup::Special || (d.charges && !has_parts(d))) return kGConsumable;
    if (metas()[std::size_t(i)].starter && ruleset != std::uint8_t(RuleSet::DotaLike)) return kGStarter;  // (Dota has no starter items)
    return kGBasic + int(metas()[std::size_t(i)].tier);
}
std::string group_name(int g, std::uint8_t ruleset) {
    if (ruleset == std::uint8_t(RuleSet::SmiteLike) && g >= kGBasic && g <= kGLegendary) return trf("Tier {}", g - kGBasic + 1);  // (Smite's names)
    static constexpr const char* kNames[] = {"Starter", "Consumables and trinkets", "Boots", "Basic", "Epic", "Legendary", "Mythic"};
    static_assert(std::size(kNames) == std::size_t(kGCount));
    return tr(kNames[g]);
}

// [U-745] some part `item` lacks can be paid now (World::buy_parts' walk: the parts I carry are counted, a part too dear is opened)
bool part_affordable(const Bag& bag, int item, int gold, const Market& table) {
    std::array<bool, kItemSlots> mine{};
    const auto walk = [&](const auto& self, int it) -> bool {
        for (const std::int16_t p : metas()[std::size_t(it)].parts) {
            if (p < 0 || !table.rows[std::size_t(p)].available) continue;
            bool have = false;
            for (std::size_t s = 0; s < bag.size() && !have; ++s)
                if (!mine[s] && bag[s] == p) mine[s] = have = true;
            if (!have && (gold >= dota_item_price(kItems[std::size_t(p)], plan_buy(bag, p).price) || self(self, p))) return true;
        }
        return false;
    };
    return walk(walk, item);
}

// [U-745] League's lock in place of the price: the item cannot be bought (a limit, a level, a full bag)
void draw_lock(SDL_Renderer* r, float x, float y) {
    rect(r, x + 2, y, 6, 5, {190, 190, 200});
    fill_rect(r, x, y + 4, 10, 7, {190, 190, 200, 255});
    fill_rect(r, x + 4, y + 6, 2, 3, {40, 40, 50, 255});
}
}  // namespace

bool ItemBrowser::available(int item) const {
    return std::size_t(item) < kItems.size() && (classic || !kItems[std::size_t(item)].classic_only) &&
           market(features, ruleset).rows[std::size_t(item)].available;
}

std::vector<int> recommended_items(int role, std::uint16_t features, bool classic, std::uint8_t ruleset) {
    // [U-745] like League's tab: starters, consumables and boots first, then the class's best items of each tier (the grid groups them)
    role = std::clamp(role, 0, 5);
    struct Recommendation {
        std::uint64_t revision = 0;
        unsigned gen = 0;
        std::uint16_t features = 0;
        bool classic = false;
        std::uint8_t ruleset = 0;
        std::vector<int> items;
    };
    static std::array<Recommendation,6> choices;
    auto& choice = choices[std::size_t(role)];
    if (choice.revision == item_revision && choice.gen == rules_gen() && choice.features == features &&
        choice.classic == classic && choice.ruleset == ruleset) return choice.items;
    const auto& table = market(features, ruleset);
    constexpr int kTake[kGCount] = {2, 3, 2, 3, 4, 6, 3};
    std::array<std::vector<std::pair<double, int>>, kGCount> by;
    for (int i = 0; i < int(kItems.size()); ++i) {
        const ItemDef& d = kItems[std::size_t(i)];
        const auto& row = table.rows[std::size_t(i)];
        if ((!classic && d.classic_only) || !row.available || row.cost <= 0) continue;
        const int g = shop_group(i, ruleset);
        if (g != kGConsumable && !(row.classes & (1u << role))) continue;  // (consumables: for every class)
        by[std::size_t(g)].push_back({g == kGConsumable ? -double(row.cost) : row.scores[std::size_t(role)], i});  // (consumables: the cheapest)
    }
    std::vector<int> out;
    for (int g = 0; g < kGCount; ++g) {
        auto& v = by[std::size_t(g)];
        std::ranges::stable_sort(v, std::greater<>{}, [](const auto& p) { return p.first; });
        for (std::size_t k = 0; k < v.size() && k < std::size_t(kTake[g]); ++k) out.push_back(v[k].second);
    }
    choice = {item_revision, rules_gen(), features, classic, ruleset, out};
    return out;
}

void ItemBrowser::step_queue(const Bag& b) {
    if (queued < 0) return;
    if (!available(queued)) { queued = -1; return; }
    const int n = int(std::ranges::count(b, std::int16_t(queued)));
    if (n > queued_have_) queued = -1;  // bought: League empties the queue
    else queued_have_ = n;
}

int ItemBrowser::picked(SDL_Renderer* r, Ui& ui, int item, float x, float y, float s, float width, bool in_pane) {
    // Register every visible icon so directional focus can enter the grid and the recipe.
    const float w = width > 0 ? width : s;
    const bool left = control(r, ui, x, y, w, s);
    if (!left && !(ui.rclicked && in_pane && hover(ui, x, y, w, s))) return 0;
    const std::uint64_t now = SDL_GetTicks();
    const bool buy = ui.rclicked || (click_item_ == item && now - click_ms_ < 400);  // League: a right-click or a double-click buys
    ui.clicked = ui.rclicked = false;
    click_item_ = buy ? -1 : item, click_ms_ = now;
    return buy ? 2 : 1;
}

// [U-745] why the sim would refuse `item` whatever my gold (translated; "" = it would not): the carry limits (bag_limit: one rule with
// World::buy), a level, a masterwork, how many may be carried, no room for it
std::string ItemBrowser::lock_why(int item, const BuyPlan& plan, int place) const {
    const ItemDef& d = kItems[std::size_t(item)];
    if (d.masterwork) return tr("a masterwork is only forged, never sold");
    if (d.level_req && level < d.level_req) return trf("sold from champion level {}", d.level_req);
    if (d.carry_max && charges)
        for (std::size_t s = 0; s < bag->size(); ++s)
            if ((*bag)[s] == item && charges[s] + std::max<int>(1, d.charges) > d.carry_max) return trf("you may carry only {} of these", d.carry_max);
    if (const std::string w = bag_limit(*bag, stash, item, plan.used); !w.empty()) return tr(w);
    if (d.courier) return {};
    if (place == 1) {
        if (!stash.empty() && std::ranges::none_of(stash, [](std::int16_t it) { return it < 0; })) return tr("the stash is full");
    } else if (place == 0) {
        const bool stacks = !has_parts(d) && d.charges && std::ranges::find(*bag, std::int16_t(item)) != bag->end();
        if (!stacks && buy_slot(*bag, d, plan.used) < 0 && !(role_slot && (*bag)[kRoleSlot] < 0))
            return tr(d.group == ItemGroup::Boots ? "the boots slot is taken" : d.group == ItemGroup::Special ? "the special slot is taken" : "inventory full (8 items)");
    }
    return {};
}

ItemBrowser::Act ItemBrowser::act_for(int item, int gold, std::string_view action, const std::function<bool(int)>& can) const {
    Act a;
    if (!available(item)) {
        a.label = tr("Item unavailable"), a.locked = true;
        return a;
    }
    if (!bag) {  // (the menus: the caller's own button)
        a.label = std::string(action);
        a.on = !action.empty() && (!can || can(item));
        return a;
    }
    const ItemDef& d = kItems[std::size_t(item)];
    const BuyPlan plan = plan_buy(*bag, item);
    const int price = dota_item_price(d, plan.price);
    const bool secret = d.secret && allows(Mech::SecretShop);
    std::string_view where;
    int place = buy_place(d, shop_at, &where);  // (one rule with World::buy: the bag, the stash or nowhere)
    if ((shop_at & kShopAtClosed) && !(place < 0 && secret)) place = -1, where = "the shop is closed now";
    if (a.why = lock_why(item, plan, place); !a.why.empty()) {
        a.label = tr("Item unavailable"), a.locked = true;
        return a;
    }
    if (place >= 0 && gold >= price) {
        a.label = tr(place == 1 ? "Buy into the stash" : "Buy"), a.on = true;
        return a;
    }
    const bool recipe = std::ranges::any_of(metas()[std::size_t(item)].parts, [&](int p) { return available(p); });
    if (place >= 0 && recipe && part_affordable(*bag, item, gold, market(features, ruleset))) {
        a.label = tr("Buy parts"), a.why = tr("Buys the parts you can pay for, dearest first."), a.on = a.parts = true;
        return a;
    }
    a.why = tr(place < 0 ? where : "not enough gold");
    if (!recipe) {
        a.label = tr(place >= 0 ? "Not enough gold" : (shop_at & kShopAtClosed) ? "Shop closed" : secret ? "Only at a secret shop" : "Too far from the shop");
        return a;
    }
    a.label = tr(queued == item ? "Item queued" : queued >= 0 ? "Replace queued item" : "Queue item");  // League's Item Queue (the HUD shows it)
    a.on = a.queue = queued != item;
    return a;
}

int ItemBrowser::act(int item, int gold, std::string_view action, const std::function<bool(int)>& can) {
    const Act a = act_for(item, gold, action, can);
    if (!a.on) return -1;
    if (bag && (a.queue || a.parts)) queued = item, queued_have_ = int(std::ranges::count(*bag, std::int16_t(item)));  // (League: buying the parts queues it too)
    if (a.queue) return -1;
    buy_parts = a.parts;
    return item;
}

int ItemBrowser::draw(SDL_Renderer* r, Ui& ui, float x, float y, float w, float h, std::string_view action,
                      const std::function<bool(int)>& can, int gold) {
    // [U-776] Keep the search, filters, item grid and recipe independent of one another.
    const bool grove = games::active().enabled() && games::active().game.editions;
    const auto ink = grove ? hex(0x100f1c, 253) : hex(0x0c1620, 251);
    const auto surface = grove ? hex(0x242136) : hex(0x162530);
    const auto edge = grove ? hex(0x655574) : hex(0x3b5765);
    const auto amber = grove ? hex(0xe7c898) : hex(0xf0c27a);
    const auto mint = grove ? hex(0x81ebce) : hex(0x65d0b6);
    const auto muted = grove ? hex(0xbcb2d3) : hex(0xa2b9c5);
    constexpr Rgba ivory{244, 239, 222};
    const auto accent = grove ? hex(0xb49ae8) : mint;
    fill_rect(r, x, y, w, h, ink);
    rect(r, x, y, w, h, edge);
    fill_rect(r, x+1, y+1, w-2, 2, accent);
    sell_slot = -1, undo = false, buy_parts = false, buy_now_ = -1;
    const bool match = bag != nullptr;
    const std::vector<Meta>& M = metas();
    const auto& table = market(features, ruleset);
    const auto avail = [&](int i) {
        return i >= 0 && std::size_t(i) < table.rows.size() && table.rows[std::size_t(i)].available && (classic || !kItems[std::size_t(i)].classic_only);
    };
    const auto can_inspect = [&](int i) {
        return avail(i) || (match && held_item_visible(i) &&
            (std::ranges::find(*bag, i) != bag->end() || std::ranges::find(stash, i) != stash.end()));
    };
    if (!can_inspect(selected)) selected = tree_root = -1, details_open_ = false;
    if (!can_inspect(tree_root)) tree_root = selected;
    if (!avail(queued)) queued = -1;
    if (match && (std::size_t(bag_sel) >= bag->size() || !held_item_visible((*bag)[std::size_t(bag_sel)]))) bag_sel = -1;
    cats &= table.categories;
    std::erase_if(sort_stats, [&](const auto& name) { return !std::ranges::binary_search(table.names, name); });
    const bool narrow = w < 820, single = w < 520;
    int hovered = -1;
    if (focus_search) ui.focus = kSearchId, focus_search = false, filters_open_ = details_open_ = false;
    const float side = narrow ? 0.f : std::clamp(w * .185f, 160.f, 194.f);
    const float tip_w = single ? w-16 : std::clamp(w * .32f, narrow ? 230.f : 280.f, 352.f);
    const float gx = x+side+10, gw = w-side-20-(single ? 0.f : tip_w+10);
    const float tx = x+w-tip_w-8, ty = y+42+(match && single ? 34 : 0);
    const float fx = narrow ? gx : x+8, fw = narrow ? gw : side-8;
    const auto scroll_bar = [&](float right, float top, float height, float total, float offset) {
        if (height <= 0 || total <= height) return;
        const float bar = std::min(height, std::max(14.f, height*height/total));
        fill_rect(r, right-3, top, 3, height, edge);
        fill_rect(r, right-3, top+(height-bar)*offset/(total-height), 3, bar, mint);
    };
    const std::string gold_s = gold >= 0 ? stat_icon(StatIcon::Gold) + " " + std::to_string(gold) : std::string();
    const float gold_w = gold >= 0 ? std::min(tip_w, text_w(gold_s, 1.3f)+18) : 0;
    if (gold >= 0) text_fit(r, x+w-gold_w, y+12, gold_s, gold_w-6, amber, 1.3f);
    if (recommended.empty()) recommended_on = false;
    if (narrow) {
        const float total = (single ? w-16-gold_w : gw);
        const int tabs = (recommended.empty() ? 2 : 3) + int(single);
        const float tw = (total+4) / float(tabs);
        float bx = gx;
        const auto tab = [&](const std::string& label, bool active) {
            const bool hit = button(r, ui, bx, y+8, tw-4, 24, label, active);
            bx += tw;
            return hit;
        };
        const bool browsing = !filters_open_ && !(single && details_open_);
        if (!recommended.empty() && tab(tr("Recommended"), browsing && recommended_on))
            filters_open_ = details_open_ = false, recommended_on = true;
        if (tab(tr("All items"), browsing && !recommended_on)) filters_open_ = details_open_ = recommended_on = false;
        if (tab(tr("Filters"), filters_open_)) filters_open_ = !filters_open_, details_open_ = recommended_on = false;
        if (single && tab(tr("Details"), details_open_)) details_open_ = !details_open_, filters_open_ = false;
    } else if (!recommended.empty()) {
        const float tw = (gw-4)/2;
        if (button(r, ui, gx, y+8, tw, 26, tr("Recommended"), recommended_on)) recommended_on = true;
        if (button(r, ui, gx+tw+4, y+8, tw, 26, tr("All items"), !recommended_on)) recommended_on = false;
        fill_rect(r, recommended_on ? gx : gx+tw+4, y+32, tw, 2, accent);
    }
    if (recommended_on) choosing_stats = false;
    const float search_y = y + (narrow ? 52 : 20);
    if (ui.focus == kSearchId && ((ui.clicked && !hover(ui, fx, search_y, fw, 28)) || (single && details_open_))) ui.focus = -1;
    const bool searching = !single || !details_open_;
    const bool clear_search = searching && !search.empty();
    const bool enter = searching && text_field(r, ui, kSearchId, fx, search_y, fw-(clear_search ? 28 : 0), search, tr(match ? "Search (Ctrl+L)" : "Search"));
    if (clear_search && button(r, ui, fx+fw-25, search_y, 25, 28, "X")) search.clear(), ui.focus = kSearchId;
    const bool query_changed = ui.focus == kSearchId && !search.empty() && search != catalogue_.search;
    if (query_changed) {
        // A search started in recommendations should find items outside the suggested class.
        if (recommended_on) role = tier = group_ = -1, cats = 0;
        recommended_on = choosing_stats = filters_open_ = false;
    }
    const bool show_detail = !single || details_open_;
    const bool show_filters = !narrow || filters_open_;
    const bool show_grid = !narrow || (!filters_open_ && !(single && details_open_));
    const auto reset_filters = [&] {
        cats = 0;
        role = tier = group_ = -1;
        search.clear();
        scroll = filter_scroll_ = 0;
    };

    // At small widths filters occupy the grid while the recipe stays usable. Each list scrolls in its own bounds.
    float fy = search_y + 36;
    if (match && show_filters && h >= 300) {
        auto& shelf = shelf_;
        if (shelf.revision != item_revision || shelf.rules != rules_gen() || shelf.features != features || shelf.classic != classic || shelf.ruleset != ruleset) {
            shelf = {};
            shelf.revision = item_revision;
            shelf.rules = rules_gen();
            shelf.features = features;
            shelf.ruleset = ruleset;
            shelf.classic = classic;
            for (int i = 0; i < int(kItems.size()); ++i) {
                const int g = shop_group(i, ruleset);
                if ((g == kGConsumable || g == kGBoots) && avail(i))
                    shelf.rows[std::size_t(g-kGConsumable)].push_back(i);
            }
            for (auto& items : shelf.rows)
                std::ranges::stable_sort(items, {}, [](int i) { return shop_price(i); });
        }
        const int rows = int(!shelf.rows[0].empty()) + int(!shelf.rows[1].empty());
        if (rows > 0) {
            const float shelf_h = 26 + 61.f*float(rows);
            const bool expanded = pinned_ || hover(ui, fx, fy, fw, 24) ||
                                  (shelf_open_ && hover(ui, fx, fy, fw, shelf_h));
            shelf_open_ = expanded;
            fill_rect(r, fx, fy, fw, expanded ? shelf_h : 24, surface);
            text_fit(r, fx+6, fy+7, tr("Quick buy"), fw-78, amber, 1.1f);
            if (button(r, ui, fx+fw-68, fy+1, 67, 21, tr(pinned_ ? "Unpin" : "Pin"), pinned_)) pinned_ = !pinned_;
            fy += 26;
            if (expanded) for (std::size_t row = 0; row < shelf.rows.size(); ++row) {
                const auto& items = shelf.rows[row];
                if (items.empty()) continue;
                const int cols = std::max(1, int((fw-6)/37));
                const int pages = (int(items.size())+cols-1)/cols;
                auto& page = shelf.pages[row];
                page = std::clamp(page, 0, pages-1);
                text_fit(r, fx+6, fy+4, tr(row ? "Boots" : "Consumables"), fw-65, muted);
                if (pages > 1) {
                    if (button(r, ui, fx+fw-54, fy, 24, 17, "<")) page = (page+pages-1)%pages;
                    if (button(r, ui, fx+fw-27, fy, 24, 17, ">")) page = (page+1)%pages;
                }
                for (int col = 0; col < cols && page*cols+col < int(items.size()); ++col) {
                    const int i = items[std::size_t(page*cols+col)];
                    const float px = fx+3+(float(col)+.5f)*(fw-6)/float(cols)-17, py = fy+20;
                    const bool hot = hover(ui, px, py, 34, 34);
                    draw_item_icon(r, i, px, py, 34);
                    const int price = dota_item_price(kItems[std::size_t(i)], plan_buy(*bag, i).price);
                    if (gold < price) fill_rect(r, px, py, 34, 34, {0, 0, 0, 96});
                    if (hot || selected == i) rect(r, px-1, py-1, 36, 36, hot ? ivory : amber);
                    if (hot) hovered = i;
                    if (const int p = picked(r, ui, i, px, py, 34)) {
                        selected = tree_root = i, bag_sel = -1, into_open_ = false;
                        if (single) details_open_ = true, filters_open_ = false;
                        if (p == 2) buy_now_ = i;
                    }
                }
                fy += 61;
            }
            fy += 4;
        }
    }
    const float fh = std::max(1.f, y+h-fy-8);
    const float filter_height = 22.f * (float(std::popcount(table.categories)) + 6) + (narrow ? 8*26.f+12 : 4.f);
    if (show_filters) {
        if (hover(ui, fx, fy, fw, fh)) filter_scroll_ -= ui.wheel*48;
        filter_scroll_ = std::clamp(filter_scroll_, 0.f, std::max(0.f, filter_height-fh));
        const SDL_Rect left_clip{int(fx), int(fy), int(fw), int(fh)};
        SDL_SetRenderClipRect(r, &left_clip);
    }
    float cy = fy-filter_scroll_;
    const float filter_w = fw-(filter_height > fh ? 7.f : 0.f);
    constexpr const char* sorts[] = {"By tier", "Name A–Z", "Price low–high", "Price high–low", "Most stats", "Gold efficiency"};
    const std::string stats = sort_stats.empty() ? tr("Stats: all") : trf("Stats: {} chosen", sort_stats.size());
    const auto controls = [&](bool sorting, float bx, float by, float room, int cols) {
        constexpr const char* names[] = {"All classes", "Fighter", "Marksman", "Assassin", "Mage", "Tank", "Support"};
        constexpr int roles[] = {-1, int(Role::Fighter), int(Role::Marksman), int(Role::Assassin), int(Role::Mage), int(Role::Tank), int(Role::Support)};
        const int count = sorting ? 8 : 7;
        for (int first = 0; first < count; first += cols) {
            const int last = std::min(count, first + cols);
            const auto label = [&](int k) -> std::string {
                if (!sorting) return tr(names[k]);
                return k < 6 ? tr(sorts[k]) : k == 6 ? stats : tr("Reverse order");
            };
            float need = 0;
            for (int k = first; k < last; ++k) need += text_w(label(k))+24;
            float xx = bx;
            for (int k = first; k < last; ++k) {
                const float bw = (room - float(last-first-1)*4) * (text_w(label(k))+24) / need;
                const bool on = !sorting ? role == roles[k] : k == 6 ? choosing_stats : k == 7 ? reverse : sort == k;
                if (button(r, ui, xx, by, bw, 23, label(k), on)) {
                    if (!sorting) role = roles[k];
                    else if (k == 6) {
                        choosing_stats = !choosing_stats;
                        filters_open_ = false;
                    } else if (k == 7) reverse = !reverse;
                    else sort = k;
                }
                xx += bw+4;
            }
            by += 26;
        }
        return by;
    };
    if (show_filters) {
        if (narrow) {
            cy = controls(true, fx, cy, filter_w, 2)+4;
            cy = controls(false, fx, cy, filter_w, 2)+4;
        }
        // Utility categories span classes. A second click returns to the complete catalogue.
        const bool starters = ruleset != std::uint8_t(RuleSet::DotaLike);
        if (!starters && group_ == kGStarter) group_ = -1;
        const auto group_button = [&](int group, float x0, float width, const std::string& label) {
            if (button(r, ui, x0, cy, width, 20, label, group_ == group && !recommended_on)) {
                group_ = group_ == group && !recommended_on ? -1 : group;
                role = tier = -1;
                recommended_on = false;
            }
        };
        const float half_w = (filter_w-4)/2;
        if (starters) group_button(kGStarter, fx, half_w, tr("Starter"));
        group_button(kGBoots, starters ? fx+half_w+4 : fx, starters ? half_w : filter_w, tr("Boots"));
        cy += 22;
        group_button(kGConsumable, fx, filter_w, tr("Consumables and trinkets"));
        cy += 22;
        for (int c = 1; c < int(ItemCategory::Count); ++c) {
            const std::uint32_t bit = 1u << c;
            if (!(table.categories & bit)) continue;
            const bool checked = !recommended_on && (cats & bit) != 0;
            const bool hot = hover(ui, fx, fy, fw, fh) && hover(ui, fx, cy, filter_w, 20);
            fill_rect(r, fx, cy, filter_w, 20, checked ? mixc(surface, accent, 24) : hot ? mixc(surface, edge, 54) : surface);
            if (checked) fill_rect(r, fx, cy, 3, 20, accent);
            text_fit(r, fx+7, cy+5, category_label(c), filter_w-14, checked ? ivory : muted, 1.08f);
            if (control(r, ui, fx, cy, filter_w, 20)) cats ^= bit, recommended_on = false;
            cy += 22;
        }
        if (button(r, ui, fx, cy, filter_w, 20, tr("Clear filters"), false, cats != 0 || tier >= 0 || group_ >= 0 || role >= 0 || !search.empty())) reset_filters(), recommended_on = false;
        cy += 26;
        if (button(r, ui, fx, cy, filter_w, 20, tr("All tiers"), tier == -1 && group_ < 0 && !recommended_on)) tier = group_ = -1, recommended_on = false;
        for (int t = 0; t < 4; ++t) {
            const float tw = (filter_w+4)/2;
            if (button(r, ui, fx + float(t%2)*tw, cy + float(t/2+1)*22, tw-4, 20, group_name(kGBasic+t, ruleset), tier == t && !recommended_on)) tier = t, group_ = -1, recommended_on = false;
        }
        SDL_SetRenderClipRect(r, nullptr);
        scroll_bar(fx+fw, fy, fh, filter_height, filter_scroll_);
    }
    float gy = narrow ? fy : ty;
    if (recommended_on) {
        if (!recommended_why.empty() && show_grid) {
            text_fit(r, gx+4, gy+3, recommended_why, gw-8, amber, 1.1f);
            gy += 24;
        }
    } else if (!narrow) {
        if (recommended.empty() && !match) {
            controls(true, gx, y+8, w-side-20-gold_w, 8);
        } else {
            gy = controls(true, gx, gy, gw, gw < 580 ? 4 : 8);
        }
        gy = controls(false, gx, gy, gw, gw < 476 ? 4 : 7)+4;
    }
    const bool has_stash = match && std::ranges::any_of(stash, [](std::int16_t it) { return it >= 0; });
    const float strip_h = match ? 62.f + (has_stash ? 26.f : 0.f) : 8.f;
    const float gh = std::max(1.f, y + h - strip_h - gy);
    // the grid
    const bool grouped = recommended_on ? !recommended_build : sort == 0;  // ([U-745] my own build keeps its order)
    auto& cache = catalogue_;
    auto& list = cache.order;
    if (cache.revision != item_revision || cache.rules != rules_gen() || cache.lang != loc::current() ||
        cache.cats != cats || cache.group != group_ || cache.role != role || cache.tier != tier || cache.sort != sort || cache.reverse != reverse ||
        cache.classic != classic || cache.features != features || cache.ruleset != ruleset || cache.stats != sort_stats ||
        cache.search != search || cache.recommended != recommended_on || cache.build != recommended_build ||
        (recommended_on && cache.picks != recommended)) {
        scroll = 0;
        cache.revision = item_revision;
        cache.rules = rules_gen();
        cache.lang = loc::current();
        cache.cats = cats;
        cache.group = group_;
        cache.role = role;
        cache.tier = tier;
        cache.sort = sort;
        cache.reverse = reverse;
        cache.classic = classic;
        cache.features = features;
        cache.ruleset = ruleset;
        cache.stats = sort_stats;
        cache.search = search;
        cache.recommended = recommended_on;
        cache.build = recommended_build;
        if (recommended_on) cache.picks = recommended;
        list.clear();
        const std::string q = lower(search);
        std::vector<std::string_view> terms;
        for (auto pos = q.find_first_not_of(" "); pos != std::string::npos;) {
            const auto end = q.find(' ', pos);
            terms.emplace_back(std::string_view(q).substr(pos, end-pos));
            pos = q.find_first_not_of(" ", end);
        }
        const auto found = [&](int i) {
            if (terms.empty()) return true;
            const auto& hay = search_text(i, ruleset);
            return std::ranges::all_of(terms, [&](auto term) { return hay.contains(term); });
        };
        if (recommended_on) {
            for (const int i : recommended)
                if (i >= 0 && std::size_t(i) < kItems.size() && avail(i) && found(i)) list.push_back(i);
        } else {
            for (int i = 0; i < int(kItems.size()); ++i) {
                const ItemDef& d = kItems[std::size_t(i)];
                if ((role >= 0 && !(table.rows[std::size_t(i)].classes & (1u << role))) || !avail(i) || (tier >= 0 && int(M[std::size_t(i)].tier) != tier)) continue;
                if (group_ >= 0 && shop_group(i, ruleset) != group_) continue;
                bool all = true;  // [U-745] every stat filter that is on (League: combined)
                for (int c = 1; c < int(ItemCategory::Count) && all; ++c)
                    if (cats & (1u << c)) all = in_category(d, ItemCategory(c));
                if (all && found(i)) list.push_back(i);
            }
        }
        if (grouped) std::ranges::stable_sort(list, {}, [&](int i) { return std::pair(shop_group(i, ruleset), shop_price(i)); });
        else if (!recommended_on) {
            if (sort == 1) std::ranges::sort(list, {}, [](int i) { return tr(kItems[std::size_t(i)].name); });  // [fin-lang] by the shown name
            if (sort == 2) std::ranges::sort(list, {}, [](int i) { return shop_price(i); });
            if (sort == 3) std::ranges::sort(list, std::greater<>{}, [](int i) { return shop_price(i); });
            if (sort == 4) std::ranges::stable_sort(list, std::greater<>{}, [&](int i) { return table.rows[std::size_t(i)].amount(sort_stats, false); });
            if (sort == 5) std::ranges::stable_sort(list, std::greater<>{}, [&](int i) { return table.rows[std::size_t(i)].amount(sort_stats, true); });
        }
        if (reverse && !recommended_on) std::ranges::reverse(list);
        // Enter acts on the first visible result. In the default view, favour a named item
        // over another item that merely mentions it somewhere in its description.
        if (!terms.empty() && !recommended_on && sort == 0) {
            const auto rank = [&](int i) {
                const auto& d = kItems[std::size_t(i)];
                const auto name = lower(d.name), translated = lower(tr(d.name));
                if (name == q || translated == q) return 0;
                if (name.starts_with(q) || translated.starts_with(q)) return 1;
                return name.contains(q) || translated.contains(q) ? 2 : 3;
            };
            std::vector<std::uint8_t> ranks(kItems.size());
            for (const int i : list) ranks[std::size_t(i)] = std::uint8_t(rank(i));
            std::ranges::stable_sort(list, {}, [&](int i) { return ranks[std::size_t(i)]; });
        }
    }
    if (query_changed && !list.empty()) selected = tree_root = list.front(), bag_sel = -1, into_open_ = false;
    if (show_grid) {
        const bool cards = match && recommended_on && gw >= 180;
        const int cols = cards ? std::clamp(int((gw-6)/166), 1, 3) : std::max(1, int((gw-6) / 62));
        const float pitch = (gw-6)/float(cols);
        const float row_h = cards ? 64 : !recommended_on && sort >= 4 ? 88 : 76;
        const float cell_w = cards ? pitch-12 : 52;
        struct GridCell {
            int item;
            float x, y;
        };
        std::vector<GridCell> cells;
        std::vector<std::pair<int, float>> heads;  // [U-745] a group's title and where it starts
        float rows_h = 0;
        int col = 0;
        for (int cur = -1; const int i : list) {
            if (grouped && search.empty() && shop_group(i, ruleset) != cur) {
                if (col) rows_h += row_h, col = 0;
                cur = shop_group(i, ruleset);
                heads.push_back({cur, rows_h});
                rows_h += 24;
            }
            cells.push_back({i, gx + (float(col)+.5f)*pitch - cell_w/2, rows_h+3});
            if (++col == cols) col = 0, rows_h += row_h;
        }
        if (col) rows_h += row_h;
        const bool in_grid = hover(ui, gx, gy, gw, gh) && !choosing_stats;
        if (in_grid) scroll -= ui.wheel * 60;  // [U-619] the grid scrolls (there are more items than fit)
        if (static bool once = false; !once && SDL_getenv("EM_ITEM_SCROLL")) once = true, scroll = float(std::atof(SDL_getenv("EM_ITEM_SCROLL")));  // [fin-ui] (a test: the grid starts scrolled that far; too far = the maximum)
        scroll = std::clamp(scroll, 0.f, std::max(0.f, rows_h - gh));
        const SDL_Rect clip{int(gx), int(gy), int(gw), int(gh)};
        SDL_SetRenderClipRect(r, &clip);
        for (const auto& [g, hy] : heads) {
            const float yy = gy - scroll + hy;
            if (yy + 18 < gy || yy > gy + gh) continue;
            const std::string gn = group_name(g, ruleset);
            const float name_w = std::min(gw-24, text_w(gn, 1.12f));
            fill_rect(r, gx+3, yy+5, 3, 11, accent);
            text_fit(r, gx+12, yy+6, gn, name_w, amber, 1.12f);
            line(r, gx+name_w+18, yy+11, gx+gw-8, yy+11, edge);
        }
        if (cells.empty()) {
            text_fit(r, gx+8, gy+12, tr("No matches"), gw-16, muted, 1.15f);
            if (!choosing_stats && button(r, ui, gx+8, gy+34, std::min(gw-16, 160.f), 24, tr("Clear filters")))
                reset_filters(), recommended_on = false;
        }
        for (const GridCell& c : cells) {
            const int i = c.item;
            const float ix = c.x, iy = gy - scroll + c.y;
            if (iy + row_h < gy || iy > gy + gh) continue;
            const ItemDef& d = kItems[std::size_t(i)];
            const bool hot = in_grid && hover(ui, ix, iy, cell_w, 52);
            fill_rect(r, ix-3, iy-3, cell_w+6, row_h-4, hot ? mixc(surface, edge, 55) : selected == i ? mixc(surface, accent, 20) : surface);
            draw_item_icon(r, i, ix, iy, 52);
            if (cards) {
                const auto name = wrap_lines(tr(d.name), cell_w-62);
                for (std::size_t k = 0; k < name.size() && k < 2; ++k)
                    text_fit(r, ix+60, iy+4+float(k)*13, name[k], cell_w-62, ivory);
            }
            const auto caption = [&](float offset, const std::string& value, Rgba colour) {
                const auto t = fit_text(value, 56);
                text(r, ix + (52-text_w(t))/2, iy+offset, t, colour);
            };
            if (match) {  // [U-745] League's marks: the rest to pay under it (my parts count), greyed when I cannot pay, a lock when I cannot buy it at all
                const BuyPlan plan = plan_buy(*bag, i);
                const int price = dota_item_price(d, plan.price);  // ([U-695] the Dota-like ward prices)
                const bool locked = !lock_why(i, plan, buy_place(d, shop_at)).empty();
                if (locked || price > gold) fill_rect(r, ix, iy, 52, 52, {0, 0, 0, std::uint8_t(locked ? 160 : 110)});
                if (locked) draw_lock(r, cards ? ix+60 : ix+21, cards ? iy+35 : iy+55);
                else if (cards) text_fit(r, ix+60, iy+35, stat_icon(StatIcon::Gold)+" "+std::to_string(price), cell_w-62, gold >= price ? amber : muted, 1.14f);
                else caption(55, std::format("{}", price), gold >= price ? amber : muted);
                if (std::ranges::find(*bag, std::int16_t(i)) != bag->end()) rect(r, ix - 1, iy - 1, 54, 54, {120, 255, 120});  // (I carry it)
                if (queued == i) rect(r, ix - 3, iy - 3, 58, 58, {110, 170, 255});
            } else {
                const int price = dota_item_price(d, d.cost);
                caption(55, std::format("{}", price), gold < 0 || gold >= price ? amber : muted);
            }
            if (!recommended_on && sort == 4) caption(68, std::format("{:.0f}", table.rows[std::size_t(i)].amount(sort_stats, false)), {170, 230, 255});  // [U-547]
            if (!recommended_on && sort == 5) caption(68, std::format("{:.0f} %", table.rows[std::size_t(i)].amount(sort_stats, true)), {170, 230, 255});
            if (selected == i || hot) rect(r, ix - 2, iy - 2, cell_w+4, 56, selected == i ? amber : ivory);
            if (choosing_stats) continue;
            if (hot) hovered = i;
            if (const int p = picked(r, ui, i, ix, iy, 52, cell_w, in_grid)) {  // [U-745] a click selects, a right-click / double-click buys (League)
                selected = tree_root = i, bag_sel = -1, into_open_ = false;
                if (p == 2) buy_now_ = i;
            }
        }
        SDL_SetRenderClipRect(r, nullptr);
        scroll_bar(gx+gw, gy, gh, rows_h, scroll);
        if (choosing_stats) {  // [U-547] the stats that count for both sorts
            const auto& names = table.names;
            fill_rect(r, gx, gy, gw, gh, ink);
            rect(r, gx, gy, gw, gh, edge);
            const float half = (gw-20)/2;
            if (button(r, ui, gx+8, gy+6, half, 24, tr("All of them"), sort_stats.empty())) sort_stats.clear();
            if (button(r, ui, gx+half+12, gy+6, half, 24, tr("Done"))) choosing_stats = false;
            const int ncol = std::max(1, int((gw-16)/180));
            const float pitch_stat = (gw-16)/float(ncol);
            const float height = std::max(1.f, gh-40);
            const float total = float((int(names.size())+ncol-1)/ncol)*27;
            if (hover(ui, gx, gy, gw, gh)) stat_scroll_ -= ui.wheel*54;
            stat_scroll_ = std::clamp(stat_scroll_, 0.f, std::max(0.f, total-height));
            const SDL_Rect stat_clip{int(gx), int(gy+36), int(gw), int(height)};
            SDL_SetRenderClipRect(r, &stat_clip);
            for (std::size_t k = 0; k < names.size(); ++k) {
                const float bx = gx+8 + float(int(k)%ncol)*pitch_stat, by = gy+36-stat_scroll_ + float(int(k)/ncol)*27;
                const bool on = std::ranges::find(sort_stats, names[k]) != sort_stats.end();
                if (button(r, ui, bx, by, pitch_stat-4, 24, stat_label(names[k]), on)) {
                    if (on) std::erase(sort_stats, names[k]);
                    else sort_stats.push_back(names[k]);
                }
            }
            SDL_SetRenderClipRect(r, nullptr);
            scroll_bar(gx+gw-2, gy+36, height, total, stat_scroll_);
        }
        if (match) {  // [U-619] my items ([U-745] League: a click selects, a right-click sells; what selling pays is the sim's own number)
            const float sy = y + h - 56;
            fill_rect(r, gx, y + h - strip_h + 2, gw, strip_h - 2, ink);
            if (has_stash) {  // [U-745] the Dota-like stash: bought away from the shop, the courier brings it
                const float ty2 = sy - 26;
                const std::string sl = tr("Stash:");
                text(r, gx, ty2 + 7, sl, {200, 190, 150});
                float px = gx + text_w(sl) + 8;
                for (const std::int16_t it : stash) {
                    rect(r, px, ty2, 22, 22, {70, 70, 90});
                    if (held_item_visible(it)) {
                        draw_item_icon(r, it, px + 1, ty2 + 1, 20);
                        if (picked(r, ui, it, px, ty2, 22)) selected = tree_root = it, bag_sel = -1;
                    }
                    px += 26;
                }
            }
            const int columns = gw < 420 ? (kItemSlots + 1)/2 : kItemSlots;
            const float reserved = std::clamp(gw*.32f, 90.f, 175.f);
            const float isz = std::clamp((gw-reserved)/float(columns)-4, 10.f, gw < 420 ? 21.f : 39.f);
            for (int s = 0; s < kItemSlots; ++s) {
                const float ix = gx + float(s%columns) * (isz + 4), iy = sy + float(s/columns)*26;
                const int it = (*bag)[std::size_t(s)];
                rect(r, ix, iy, isz, isz, bag_sel == s ? amber : edge);
                if (!held_item_visible(it)) continue;
                draw_item_icon(r, it, ix + 1, iy + 1, isz - 2);
                const int pay = sell_gold ? sell_gold[s] : -1;
                if (pay >= 0 && columns == kItemSlots) text_fit(r, ix, iy + isz + 3, std::format("{}", pay), isz, muted);
                if (control(r, ui, ix, iy, isz, isz)) bag_sel = s, selected = tree_root = it, into_open_ = false;
                if (!hover(ui, ix, iy, isz, isz)) continue;
                hovered = it;
                if (ui.rclicked) {
                    ui.rclicked = false;
                    if (pay >= 0) sell_slot = s;
                }
            }
            const int pay = bag_sel >= 0 && (*bag)[std::size_t(bag_sel)] >= 0 && sell_gold ? sell_gold[bag_sel] : -1;
            const std::string sl = pay >= 0 ? trf("Sell for {} gold", pay) : std::string(tr("Sell"));
            const float bx = gx + float(columns) * (isz + 4) + 6, bw = gx + gw - bx;
            if (button(r, ui, bx, sy, bw, 22, fit_text(sl, bw - 8), false, pay >= 0)) sell_slot = bag_sel;
            // [U-745] League's undo: greyed when there is nothing to take back; the gold the newest step gives back (or takes: a sale)
            const std::string ul = undo_gold > 0 ? trf("Undo (+{} gold)", undo_gold) : undo_gold < 0 ? trf("Undo (−{} gold)", -undo_gold) : std::string(tr("Undo"));
            if (button(r, ui, bx, sy + 26, bw, 22, fit_text(ul, bw - 8), false, undo_n > 0)) undo = true;
        }
    }
    // [U-745] The selected item, upgrades and recipe, with a fixed purchase button.
    if (show_detail) {
        const float detail_h = y+h-ty-8;
        fill_rect(r, tx, ty, tip_w, detail_h, surface);
        rect(r, tx, ty, tip_w, detail_h, edge);
        fill_rect(r, tx, ty, tip_w, 2, accent);
        if (grove) {
            for (float dir : {-1.f, 1.f}) {
                const float end = dir > 0 ? tx : tx+tip_w;
                for (int k = 0; k < 3; ++k) {
                    const float stem = end+dir*float(5+k*6);
                    line(r, stem, ty+1, stem+dir*4, ty-3, amber);
                    line(r, stem+dir*4, ty-3, stem+dir*8, ty+1, amber);
                }
            }
        }
        if (match && selected < 0 && !list.empty()) selected = tree_root = list.front();
        if (match) {
            const float qy = single ? y+41 : y+7, qw = single ? tip_w : tip_w-gold_w;
            // Keep the tracked recipe accessible while inspecting a component or browsing elsewhere.
            if (queued >= 0) {
                const auto& d = kItems[std::size_t(queued)];
                const int left = dota_item_price(d, plan_buy(*bag, queued).price);
                const int full = std::max(1, dota_item_price(d, d.cost));
                const float progress = std::clamp(1.f-(float(left)-float(gold))/float(full), 0.f, 1.f);
                fill_rect(r, tx, qy, qw-29, 27, surface);
                draw_item_icon(r, queued, tx+1, qy+1, 22);
                text_fit(r, tx+28, qy+1, tr(d.name), qw-60, ivory);
                text_fit(r, tx+28, qy+13, left > gold ? trf("{} gold short", left-gold) : tr("Item queued"), qw-60, muted);
                fill_rect(r, tx, qy+24, (qw-29)*progress, 3, left > gold ? accent : amber);
                if (control(r, ui, tx, qy, qw-29, 27)) selected = tree_root = queued, bag_sel = -1, into_open_ = false;
                if (button(r, ui, tx+qw-25, qy, 25, 26, "X") || (ui.rclicked && hover(ui, tx, qy, qw, 27)))
                    queued = -1, ui.rclicked = false;
            } else if (avail(selected) && std::ranges::any_of(M[std::size_t(selected)].parts, avail)) {
                if (button(r, ui, tx, qy, qw-4, 26, tr("Queue item"), false, !act_for(selected, gold, action, can).locked))
                    queued = selected, queued_have_ = int(std::ranges::count(*bag, std::int16_t(queued)));
            } else {
                text_fit(r, tx+3, qy+7, tr("Details"), qw-8, accent, 1.16f);
            }
        }
        const int sel = selected;  // (a click below picks the next one: this frame shows this one)
        if (sel < 0 || sel >= int(kItems.size())) {
            float line_y = ty+18;
            for (const auto& tip : {tr("Click an item to see it."), tr("Right-click or double-click an item to buy it.")}) {
                for (const auto& row : wrap_lines(tip, tip_w-26)) {
                    text(r, tx+13, line_y, row, muted);
                    line_y += 17;
                }
                if (!match) break;
                line_y += 4;
            }
        } else {
            const ItemDef& d = kItems[std::size_t(sel)];
            if (tree_root < 0 || tree_root >= int(kItems.size())) tree_root = sel;
            const int root = tree_root;
            const Act a = act_for(sel, gold, action, can);
            const float d_top = ty+59, d_bot = y+h-80-(a.why.empty() ? 0.f : 16.f), dh = std::max(1.f, d_bot-d_top);
            draw_item_icon(r, sel, tx+9, ty+7, 44);
            text_fit(r, tx+62, ty+9, tr(d.name), tip_w-72, amber, 1.4f);
            if (avail(sel)) text_fit(r, tx+62, ty+32, trf("Gold efficiency: {:.0f} %", table.rows[std::size_t(sel)].amount({}, true)), tip_w-72, mint);
            line(r, tx+8, d_top-5, tx+tip_w-8, d_top-5, edge);
            // Keep the buy action fixed. The recipe and description share one scroll pane.
            if (desc_for_ != sel) desc_for_ = sel, desc_scroll_ = desc_height_ = 0;
            const bool in_detail = hover(ui, tx, d_top, tip_w, dh);
            if (in_detail) desc_scroll_ -= ui.wheel*45;
            desc_scroll_ = std::clamp(desc_scroll_, 0.f, std::max(0.f, desc_height_-dh));
            const SDL_Rect clip_detail{int(tx), int(d_top), int(tip_w), int(dh)};
            SDL_SetRenderClipRect(r, &clip_detail);
            const auto pick_detail = [&](int id, float px, float py, float size) {
                if (in_detail && hover(ui, px, py, size, size)) hovered = id;
                return picked(r, ui, id, px, py, size, size, in_detail);
            };
            float ly = d_top-desc_scroll_+3;
            std::vector<int> into;  // builds into: up to 7, the 7th "+N" opens the rest (League)
            for (const std::int16_t k : M[std::size_t(sel)].into)
                if (avail(k)) into.push_back(k);
            if (into.empty()) into_open_ = false;
            else {
                text(r, tx+8, ly, tr("Builds into:"), muted);
                ly += 17;
                const int per_row = std::max(2, int((tip_w-16)/36));
                const bool many = int(into.size()) > per_row;
                const int shown = many && !into_open_ ? per_row-1 : int(into.size());
                if (many && button(r, ui, tx+8+float(per_row-1)*36, ly, 32, 30,
                                   into_open_ ? "−" : std::format("+{}", int(into.size())-shown), into_open_)) into_open_ = !into_open_;
                for (int k = 0; k < shown; ++k) {
                    const int slot = k + (many && k >= per_row-1);
                    const float px = tx+8+float(slot%per_row)*36, py = ly+float(slot/per_row)*36;
                    const int item = into[std::size_t(k)];
                    draw_item_icon(r, item, px, py, 30);
                    if (const int p = pick_detail(item, px, py, 30)) {
                        selected = tree_root = item, into_open_ = false, bag_sel = -1;
                        if (p == 2) buy_now_ = item;
                    }
                }
                ly += 36*float((shown+int(many)+per_row-1)/per_row);
            }
            if (std::ranges::any_of(M[std::size_t(root)].parts, avail)) {
                const bool back = sel != root;
                text_fit(r, tx+8, ly+4, tr("Recipe components"), tip_w-(back ? 91 : 16), accent);
                if (back && button(r, ui, tx+tip_w-78, ly, 70, 18, tr("Back")))
                    selected = root, into_open_ = false, bag_sel = -1;
                ly += 24;
                // [U-261][U-745] the recipe tree, every level (League): under each part the rest to pay, "owned" on a part I carry (its own parts
                // greyed: they are in it); a click on a part shows it and keeps the tree, a right-click / double-click buys it
                struct Node {
                    int item, depth, parent;
                    float cx;
                    bool owned, covered;
                };
                std::vector<Node> nodes;
                const auto leaves = [&](const auto& self, int it, int depth) -> int {
                    int n = 0;
                    if (depth < 3)
                        for (const std::int16_t p : M[std::size_t(it)].parts)
                            if (avail(p)) n += self(self, p, depth + 1);
                    return std::max(1, n);
                };
                const int all = leaves(leaves, root, 0);
                const float cw = std::min(46.f, (tip_w - 16) / float(all)), s = std::clamp(cw - 6, 8.f, 32.f), row = s + 18;
                std::array<bool, kItemSlots> used{};  // (the bag places counted, as plan_buy counts them: from the top, left to right)
                const auto add = [&](const auto& self, int it, int depth, int parent, float left, bool covered) -> void {
                    Node n{it, depth, parent, left + float(leaves(leaves, it, depth)) * cw / 2, false, covered};
                    if (match && depth > 0 && !covered)
                        for (std::size_t k = 0; k < bag->size() && !n.owned; ++k)
                            if (!used[k] && (*bag)[k] == it) used[k] = n.owned = true;
                    nodes.push_back(n);
                    const int at = int(nodes.size()) - 1;
                    if (depth >= 3) return;
                    for (const std::int16_t p : M[std::size_t(it)].parts)
                        if (avail(p)) self(self, p, depth + 1, at, left, covered || n.owned), left += float(leaves(leaves, p, depth + 1)) * cw;
                };
                add(add, root, 0, -1, 0.f, false);
                const float left0 = tx + 8 + (tip_w - 16 - float(all) * cw) / 2;
                int depth_n = 0;
                for (const Node& n : nodes) {  // the lines first
                    depth_n = std::max(depth_n, n.depth + 1);
                    if (n.parent < 0) continue;
                    const Node& p = nodes[std::size_t(n.parent)];
                    const float px = left0 + p.cx, py = ly + float(p.depth) * row + s + 12, cx = left0 + n.cx, cy2 = ly + float(n.depth) * row, mid = cy2 - 3;
                    const auto path = n.owned ? mint : n.covered ? edge : mixc(edge, accent, 40);
                    line(r, px, py, px, mid, path);
                    line(r, px, mid, cx, mid, path);
                    line(r, cx, mid, cx, cy2, path);
                }
                for (const Node& n : nodes) {
                    const float nx = left0 + n.cx - s / 2, ny = ly + float(n.depth) * row;
                    draw_item_icon(r, n.item, nx, ny, s);
                    const bool sold = avail(n.item);
                    if (n.covered || !sold) fill_rect(r, nx, ny, s, s, {0, 0, 0, 150});
                    if (n.owned) rect(r, nx - 1, ny - 1, s + 2, s + 2, {120, 255, 120});
                    if (n.item == sel) rect(r, nx - 2, ny - 2, s + 4, s + 4, {255, 255, 255});
                    if (n.owned) text(r, nx, ny + s + 2, fit_text(tr("owned"), cw), {120, 255, 120});
                    else if (!n.covered && !sold) draw_lock(r, nx+(s-10)/2, ny+s+2);
                    else if (!n.covered) {
                        const ItemDef& nd = kItems[std::size_t(n.item)];
                        const int pr = dota_item_price(nd, match ? plan_buy(*bag, n.item).price : nd.cost);
                        text_fit(r, nx, ny+s+2, std::format("{}", pr), cw-2, gold < 0 || gold >= pr ? amber : muted);
                    }
                    if (const int p = pick_detail(n.item, nx, ny, s)) {
                        selected = n.item, into_open_ = false, bag_sel = -1;  // (the tree stays)
                        if (p == 2) buy_now_ = n.item;
                    }
                }
                ly += float(depth_n) * row;
                text(r, tx + 8, ly, fit_text(trf("Combine cost: {} gold", recipe_cost(kItems[std::size_t(root)])), tip_w - 16), {200, 200, 160});
                ly += 14;
            }
            // what it does: every line wrapped (none cut), the wheel scrolls them

            std::vector<std::pair<std::string, Rgba>> lines;
            for (const std::string& l : item_lines(d))
                for (std::string& wl : wrap_lines(l, tip_w - 16)) lines.push_back({std::move(wl), {225, 225, 235}});
            if (match && !league_combat())  // [fin-sections] [U-320] how far my bag is in each set of this item
                for (const ItemSetRule& sr : kItemSets)
                    if (in_item_set(sr, d) && !item_set_bonus_text(sr).empty()) {
                        const int n = item_set_count(sr, *bag);
                        lines.push_back({fit_text(trf("\"{}\": you carry {} of {}", tr(sr.name), n, sr.need), tip_w - 16), n >= sr.need ? Rgba{120, 255, 140} : Rgba{200, 200, 160}});
                    }
            if (SDL_GetModState() & SDL_KMOD_ALT) {  // [U-520] Alt: the parts in words, with what each one gives
                for (const std::int16_t pi : M[std::size_t(sel)].parts) {
                    if (!avail(pi)) continue;
                    lines.push_back({fit_text(std::format("{} ({})", tr(kItems[std::size_t(pi)].name), shop_price(pi)), tip_w - 16), {255, 215, 120}});
                    for (const std::string& l : item_lines(kItems[std::size_t(pi)]))
                        for (std::string& wl : wrap_lines(l, tip_w - 24)) lines.push_back({"  " + wl, {190, 190, 200}});
                }
            } else if (std::ranges::any_of(M[std::size_t(sel)].parts, avail)) {
                lines.push_back({tr("hold Alt: what the parts give"), {150, 150, 170}});
            }
            ly += 6;
            for (const auto& [label, colour] : lines) {
                if (ly+16 > d_top && ly < d_bot) text_fit(r, tx+8, ly, label, tip_w-18, colour);
                ly += 16;
            }
            SDL_SetRenderClipRect(r, nullptr);
            desc_height_ = ly-d_top+desc_scroll_+4;
            scroll_bar(tx+tip_w-3, d_top, dh, desc_height_, desc_scroll_);
            const int full = dota_item_price(d, d.cost), price = dota_item_price(d, match ? plan_buy(*bag, sel).price : d.cost);
            fill_rect(r, tx+1, d_bot+2, tip_w-2, y+h-d_bot-11, ink);
            text_fit(r, tx+8, y+h-71, price != full ? std::format("{}: {}  ({} {})", tr("Price"), price, tr("full"), full)
                                                    : std::format("{}: {}", tr("Price"), full), tip_w-16, amber, 1.45f);
            if (!a.why.empty()) text_fit(r, tx+8, y+h-90, a.why, tip_w-16, a.locked ? Rgba{254, 161, 133} : muted);
            if (!a.label.empty()) {
                const float bx = tx+8, by = y+h-46, bw = tip_w-16;
                if (a.on && match) {
                    const bool hot = hover(ui, bx, by, bw, 34);
                    const auto tone = a.queue ? accent : a.parts ? mint : amber;
                    fill_rect(r, bx, by, bw, 34, mixc(ink, tone, hot ? 100 : 87));
                    rect(r, bx, by, bw, 34, tone);
                    const float scale = std::clamp((bw-20)/std::max(1.f, text_w(a.label)), 1.f, 1.46f);
                    const auto label = fit_text(a.label, bw-12, scale);
                    text(r, bx+(bw-text_w(label, scale))/2, by+(34-9*scale)/2, label, ink, scale);
                    if (control(r, ui, bx, by, bw, 34)) buy_now_ = sel;
                } else if (button(r, ui, bx, by, bw, 34, a.label, a.on, a.on)) buy_now_ = sel;
            }
        }
    }
    if (enter) {  // [U-745] Enter in the search: the first result is chosen and bought (League: buying from the search results)
        ui.focus = -1;
        if (!list.empty()) selected = tree_root = list[0], buy_now_ = list[0], bag_sel = -1, into_open_ = false;
    }
    const int result = buy_now_ >= 0 ? act(buy_now_, gold, action, can) : -1;
    if (hovered >= 0) {  // [U-745] the name on hover (League's tooltip), and why it cannot be bought
        const ItemDef& hd = kItems[std::size_t(hovered)];
        const auto price = dota_item_price(hd, match ? plan_buy(*bag, hovered).price : hd.cost);
        const std::string t1 = tr(hd.name);
        const std::string t2 = std::format("{} {}   ·   {}", stat_icon(StatIcon::Gold), price, group_name(shop_group(hovered, ruleset), ruleset));
        const auto offer = match ? act_for(hovered, gold, action, can) : Act{};
        const std::string reason = offer.locked ? offer.why : std::string();
        const auto brief = item_lines(hd);
        const auto n = std::min<std::size_t>(brief.size(), 3);
        float width = std::max({text_w(t1, 1.12f), text_w(t2), text_w(reason)});
        for (std::size_t k = 0; k < n; ++k) width = std::max(width, text_w(brief[k]));
        const float bw = std::min({w-12, width+24, 326.f});
        const float bh = 44.f+float(n)*15+(reason.empty() ? 0 : 17);
        const float bx = std::clamp(ui.mx+14, x+4, x+w-bw-4);
        const float by = ui.my+18+bh < y+h ? ui.my+18 : std::max(y+4, ui.my-bh-8);
        fill_rect(r, bx, by, bw, bh, ink);
        rect(r, bx, by, bw, bh, edge);
        fill_rect(r, bx, by, 3, bh, amber);
        text_fit(r, bx+10, by+7, t1, bw-19, amber, 1.12f);
        text_fit(r, bx+10, by+24, t2, bw-19, accent);
        for (std::size_t k = 0; k < n; ++k) text_fit(r, bx+10, by+39+float(k)*15, brief[k], bw-19, ivory);
        if (!reason.empty()) text_fit(r, bx+10, by+bh-17, reason, bw-19, {255, 164, 143});
    }
    return result;
}

}  // namespace em
