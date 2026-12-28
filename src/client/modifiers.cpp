// [U-237][U-253][U-255] See modifiers.hpp.
#include "game/match/pipeline.hpp"
#include "client/modifiers.hpp"
#include "game/match/maps.hpp"
#include "game/mobs/smite_data.hpp"  // [U-690] (sec-smite)
#include "game/mechanics/element_rules.hpp"

#include <algorithm>
#include <format>
#include <iterator>

#include "client/locale.hpp"
#include "client/skill_text.hpp"
#include "core/modifiers.hpp"
#include "core/sky_effects.hpp"
#include "core/status.hpp"
#include "core/surface_rules.hpp"

namespace em {

namespace {
struct Look {
    const char* tag;
    const char* name;
    const char* detail;
    Rgba colour;
    bool debuff;
};
constexpr Look kStatus[] = {
    {"STN", "Stun", "cannot move, attack or cast", {255, 220, 60}, true},
    {"ROT", "Root", "cannot move", {120, 200, 80}, true},
    {"SLW", "Slow", "moves slower", {120, 160, 255}, true},
    {"SIL", "Silence", "cannot use abilities", {200, 120, 255}, true},
    {"CHI", "Chi blocked", "no bending (its elements): bending skills and bending autoattacks", {160, 160, 160}, true},  // [U-474]
    {"AIR", "Airborne", "knocked up: cannot act", {230, 240, 255}, true},
    {"FRZ", "Frozen", "frozen in ice: cannot act, no heat", {170, 230, 255}, true},
    {"BLD", "Blind", "sees less, no targeted skills", {90, 90, 90}, true},
    {"BRN", "Burn", "takes fire damage every second", {255, 120, 40}, true},
    {"SHD", "Shield", "absorbs damage", {235, 235, 235}, false},
    {"HST", "Haste", "moves faster", {120, 255, 160}, false},
    {"FLY", "Flying", "in the air: melee and ground skills miss", {200, 230, 255}, false},
    {"BLB", "Bloodbound", "moved by a bloodbender", {200, 30, 50}, true},
    {"CHN", "Channelling", "channelling (recall, portal, group bending)", {200, 220, 255}, false},
    {"SWM", "Swimming", "half speed, no spells except water mobility", {60, 110, 220}, true},
    {"WAT", "Water ride", "raised on water: melee and ground skills miss", {90, 170, 255}, false},
    {"RDR", "Redirection", "lightning redirection window is open", {255, 240, 120}, false},
    {"WET", "Wet", "lightning damage taken +25 %; the next fire hit −25 % (then dry)", {80, 160, 255}, true},
    {"GRV", "Grievous wounds", "healing on it is reduced", {170, 60, 60}, true},
    {"FER", "Fear", "runs away in fear: cannot act", {150, 60, 160}, true},  // [U-472]
    {"DSA", "Disarmed", "no weapon autoattacks, no weapon skills", {200, 160, 110}, true},  // [U-474]
    {"SBD", "Subdued", "no bending and disarmed: only non-elemental magic is left", {120, 100, 140}, true},
    {"HEX", "Hexed", "a harmless critter: no skills, no autoattacks, very slow", {120, 200, 120}, true},  // [U-476]
    {"BRK", "Break", "passives switched off", {150, 110, 90}, true},
    {"IMM", "Debuff immune", "no new crowd control or debuffs", {255, 210, 90}, false},
    {"PLY", "Polymorph", "a harmless critter: no autoattacks, no skills, −60 move speed", {230, 150, 230}, true},  // [U-484]
    {"INV", "Invisible", "enemies cannot see it (true sight can); attacking or casting ends it", {170, 170, 230}, false},
    {"SLP", "Asleep", "cannot act; damage wakes it", {150, 150, 240}, true},  // [U-524]
    {"DRW", "Drowsy", "slowed, soon falls asleep", {180, 180, 240}, true},
    {"CHM", "Charmed", "walks to the one who charmed it", {255, 140, 200}, true},
    {"TNT", "Taunted", "walks to the one who taunted it and attacks it", {240, 120, 70}, true},
    {"TRF", "Panic", "runs away in a zig-zag", {160, 70, 120}, true},  // [U-478][U-606]
    {"RGC", "Regen cut", "health regeneration reduced", {150, 80, 60}, true},  // [U-612]
    {"SBK", "Shield break", "new shields lose part of their strength", {200, 200, 120}, true},
    {"MRK", "Marked", "another skill of the one who marked it uses the mark up", {255, 200, 60}, true},  // [U-622]
    {"SPS", "Spell shield", "blocks the next enemy skill", {180, 140, 255}, false},  // [U-614]
    {"DRD", "Damage reduction", "takes less damage", {170, 190, 210}, false},
    {"IVL", "Invulnerable", "takes no damage at all", {255, 235, 150}, false},  // [U-614] coreB
    {"UND", "Undying", "health cannot drop below 1", {230, 60, 60}, false},  // [U-614] coreB
    {"FNZ", "Frenzy", "attacks the closest enemy, nothing else", {255, 90, 40}, false},  // [U-614] coreB
    {"UNS", "Unsensed", "enemy senses (hearing, seismic, heat, wind) miss it", {150, 160, 190}, false},  // [U-614] coreB
    {"RVL", "Revealed", "seen even when invisible", {255, 240, 120}, true},  // [U-614] coreB
    {"GRD", "Guard", "blocks the damage coming from its front", {170, 200, 255}, false},  // [U-614] coreB
    {"RFL", "Reflect", "enemy projectiles fly back", {255, 170, 240}, false},  // [U-614] coreB
    {"NSG", "Nearsighted", "sees less far", {100, 90, 120}, true},  // [U-614] coreB
    {"STS", "Stasis", "a golden statue: cannot act, cannot be targeted or hurt", {255, 205, 70}, false},  // [U-589]
    // [fin-bending] [U-59] cold and the roots of bending, [U-614] bleeding
    {"COL", "Cooling", "chilled: moves slower; fire warms it up, water on it freezes", {160, 215, 245}, true},
    {"FRG", "Freezing", "moves slower; one more cold hit freezes it solid; fire ends it", {120, 190, 255}, true},
    {"FRB", "Frostbite", "takes cold damage every second; fire ends it", {150, 225, 255}, true},
    {"VIN", "Plant root", "vines hold the feet: cannot move; fire burns them away", {90, 170, 60}, true},
    {"ICR", "Ice root", "the feet are frozen to the ground: cannot move; fire melts it", {190, 235, 255}, true},
    {"STR", "Earth root", "the feet are stuck in stone: cannot move; earthbenders are immune", {160, 125, 80}, true},
    {"MTR", "Metal root", "metal shackles: cannot move; lightning hurts more; metalbenders are immune", {175, 180, 195}, true},
    {"BLE", "Bleeding", "takes physical damage every second; more hits, more bleeding", {190, 20, 30}, true},
    {"ETH", "Ethereal", "no physical damage taken, cannot autoattack, takes more magic damage", {170, 255, 200}, true},  // [sec-dota] [U-692]
    {"LSH", "Leashed", "cannot move far from where it began, no dashes or blinks", {200, 170, 120}, true},
};
static_assert(std::size(kStatus) == std::size_t(StatusKind::Count));

constexpr Look kExtra[] = {
    {"SRG", "Elemental Surge", "hits on the same champion (3rd = bonus damage)", {255, 150, 255}, false},
    {"SHC", "Stoneheart", "cooling down", {170, 140, 100}, false},
    {"CHI", "Chi Rush", "next autoattack +30 % damage", {255, 230, 150}, false},
    {"LOT", "Lotus", "cast speed up", {255, 170, 220}, false},
    {"FLK", "Flask", "cannot die, strong healing", {120, 255, 200}, false},
    {"UNT", "Untargetable", "cannot be targeted", {230, 230, 255}, false},
    {"WND", "Wind Sense", "senses moving units through the wind", {220, 240, 200}, false},
    {"BIG", "Bigger", "model size up", {200, 200, 150}, false},
    {"STL", "Skill stolen", "one skill was stolen", {150, 90, 160}, true},
    {"AVA", "Avatar State", "flying, +50 % power, +25 % skill size", {120, 230, 255}, false},
    {"CYC", "Elemental Cycle", "elements used in a row (4 = next skill +40 %)", {200, 255, 230}, false},
    {"MAG", "Magic stance", "your skills and autoattacks are elemental magic now", {200, 160, 255}, false},
    {"ICE", "", "", {200, 240, 255}, false},  // [U-674] (ModKind::SourceIce: no longer sent)
    {"UP", "Stat up", "for a while", {150, 230, 150}, false},  // [U-614]
    {"DWN", "Stat down", "for a while", {230, 130, 110}, true},
    {"MOD", "Autoattack mode", "the autoattacks of this mode", {255, 200, 120}, false},  // [U-614]
    {"AMO", "Ammo", "shots left; empty: the next mode", {220, 220, 160}, false},
    {"CNT", "Hit count", "the passive works on the last one", {255, 230, 140}, false},
    {"EMP", "Empowered", "the next autoattacks are stronger", {255, 200, 80}, false},
    {"ESK", "Empowered skills", "the next skills are stronger", {255, 170, 60}, false},
    {"OVH", "Overheated", "silenced; the autoattacks burn hotter; then the bar is empty", {255, 80, 30}, true},
    {"DNG", "Danger zone", "skills are stronger", {255, 140, 40}, false},
    {"STL", "Stolen skill", "a skill taken from an enemy is on one of your keys", {190, 120, 230}, false},  // [U-614] dota
    {"PCK", "Pick a skill", "press the key of the skill you want to take", {230, 170, 255}, false},
    {"SPI", "Spell immune", "no magic damage, enemy debuffs or targeted skills", {255, 230, 120}, false},
    {"ATT", "Attached", "attached to an ally", {150, 230, 255}, false},
    {"AEG", "Extra life", "dying, you come back where you fell", {255, 215, 90}, false},
    {"CCI", "Crowd-control immune", "no hard crowd control for a moment", {230, 230, 160}, false},
    {"CRD", "Cards", "recast to pick the card shown", {230, 200, 255}, false},  // [U-614] League section
    {"STY", "Style", "hits with different keys raise it", {255, 120, 200}, false},
    {"GRT", "Grit", "stored from the damage you took", {200, 170, 130}, false},
    {"BRW", "Borrowed skill", "a skill that is not yours, for a while", {180, 120, 255}, false},
    {"DSG", "Disguised", "enemies see another champion", {150, 220, 150}, false},
    {"SVD", "Saved", "your health drains away; a takedown saves you", {255, 120, 120}, true},
    // [U-689] [sec-epic] the League-like objectives
    {"DRK", "Drake Slayer", "your team's drake stacks", {255, 160, 90}, false},
    {"SOL", "Drake Soul", "your team's soul", {255, 200, 120}, false},
    {"GLM", "Hand of the Great Gloom", "attack and power up, faster recall, empowered minions near you", {180, 110, 240}, false},
    {"ELD", "Dragonfire Aspect", "your hits burn; enemies under 20 % health are executed", {255, 230, 150}, false},
    {"TCH", "Touch of the Gloom", "your autoattacks burn enemy structures", {170, 110, 230}, false},
    {"HNG", "Hunger of the Gloom", "fighting a turret calls a Shade Mite", {190, 120, 250}, false},
    {"PTL", "Crimson Petals", "adaptive force for each petal", {230, 60, 90}, false},
    {"EYE", "Spirit Eye", "use it to call the Spirit Charger", {120, 230, 210}, false},
    {"RCL", "Empowered recall", "your next recall takes half the time", {150, 220, 255}, false},
    {"BRL", "Borrowed Life", "if you die, you come back where you fell", {240, 120, 160}, false},
    {"DOM", "Spirit Eye's blessing", "alone, less damage from champions; corruption builds a strong hit", {120, 230, 210}, false},
    {"CND", "Cinders", "ability haste for each cinder taken", {255, 120, 40}, false},
    {"WRT", "Mother's Wrath", "empowered minions near your team", {200, 200, 200}, false},
    {"BUF", "Buff", "", {255, 200, 90}, false},                                     // [U-690] (sec-smite) a Smite buff (its own name)
    {"CRS", "Curse", "the boss's curse stacks on you", {230, 170, 60}, true},
};
static_assert(std::size(kExtra) == std::size_t(ModKind::Count));

ModView view(const Look& l, int value, std::int64_t left) {
    if (league_combat() && std::string_view(l.tag) == "BRN")
        return {l.tag, tr("Burn"), tr("Damage over time"), l.colour, l.debuff, false, left, value};
    return {l.tag, tr(l.name), tr(l.detail), l.colour, l.debuff, false, left, value};
}
std::string pct(int v) { return std::format("{:+} %", v); }
}  // namespace

Rgba status_colour(int k) { return k >= 0 && k < int(StatusKind::Count) ? kStatus[k].colour : Rgba{200, 200, 200}; }
const char* status_name(int k) { return k >= 0 && k < int(StatusKind::Count) ? kStatus[k].name : ""; }

std::vector<ModView> env_modifiers(Element e, const SkyState& s) {
    std::vector<ModView> out;
    if (!sky_enabled()) return out;
    auto add = [&](const char* tag, const char* name, std::string detail, Rgba c, bool debuff, bool minor) {
        out.push_back({tag, tr(name), std::move(detail), c, debuff, true, -1, 0, minor});
    };
    const SkyBoost b = sky_boost(e, s);
    const int sight = vision_range_pct(s);
    // day / night: sight for everybody, +5 % power for fire by day [X-53]; water follows the moon [U-370]
    if (s.is_day && !s.solar_eclipse)
        add("DAY", "Day", e == Element::Fire ? std::format("{} {}, {} {}", tr("fire power"), pct(5), tr("fuel regen"), pct(fuel_regen_pct(s) - 100))
                                             : std::format("{} {} %", tr("sight"), sight), {255, 220, 120}, false, e != Element::Fire);
    if (!s.is_day)
        add("NGT", "Night", std::format("{} {} %", tr("sight"), sight), {120, 130, 200}, sight < 100, true);
    // [U-370] the moon, all month long: water power +0.5 % per 1 % of moon phase (0 % new … 100 % full)
    add("MOO", "Moon", e == Element::Water ? std::format("{} {} %, {} +{:.1f} %", tr("moon phase"), s.moon_light_pct, tr("water power"),
                                                         moon_power_pm(s.moon_light_pct) / 10.0)
                                           : std::format("{} {} %", tr("moon phase"), s.moon_light_pct),
        {200, 210, 240}, false, e != Element::Water);
    if (s.full_moon)
        add("MON", "Full moon", e == Element::Water ? std::format("{} {}, {} {}, {} −10 %, XP {}, {}", tr("ranges / sizes (also water autoattacks)"), pct(kFullMoonSizePct),
                                                              tr("radius / length"), pct(kFullMoonSizePct), tr("cooldowns"), pct(25), tr("bloodbending allowed"))
                                                    : tr("waterbenders: +50 % power, +25 % ranges, −10 % cooldowns"), {235, 240, 255}, false, e != Element::Water);
    if (s.new_moon) add("NEW", "New moon", e == Element::Water ? std::format("{} +0 %", tr("water power")) : tr("darkest nights"), {70, 70, 110}, false, true);
    if (s.solar_eclipse) {
        const bool fire = e == Element::Fire;
        add("ECL", "Solar eclipse", fire ? std::format("{} {} %{}", tr("fire power"), b.power_pct, b.muted ? std::string(" — ") + tr("FIRE MUTED") : "")
                                         : tr("firebenders lose their power; darkness"), {150, 60, 60}, fire, !fire);
    }
    if (s.comet_landed && unlimited_fuel(s))
        add("CMT", "Comet", e == Element::Fire ? std::format("{} {}, {} {}, {} −20 %, XP {}, {}", tr("fire power"), pct(100), tr("ranges / sizes (also fire autoattacks)"), pct(50), tr("cooldowns"), pct(50), tr("unlimited fuel"))
                                               : tr("firebenders: +100 % power, +50 % ranges, −20 % cooldowns"), {255, 90, 60}, false, e != Element::Fire);
    if (s.planetary_alignment)
        add("ALN", "Planetary alignment", e != Element::None ? std::format("{}: {} {}, {} {}, {} {}, {} {}, {} {}, {} {}", tr("magic skills"),
                                                                           tr("power"), pct(25), tr("width"), pct(25), tr("radius"), pct(25),
                                                                           tr("speed"), pct(25), tr("duration"), pct(25), tr("DoT duration"), pct(25))
                                                             : tr("all benders +25 % (not non-benders)"), {200, 140, 255}, false, e == Element::None);
    return out;
}

std::vector<ModView> terrain_modifiers(const Cell& c, Element e, int cx, int cy) {
    std::vector<ModView> out;
    if (c.bush() == Bush::Alive) out.push_back({"BSH", tr("Brush"), tr("hidden from enemies outside the brush"), {60, 150, 60}, false, false, -1, 0});
    if (league_combat()) return out;
    const Surface s = c.surface();
    if (e == Element::Earth && !earth_bendable(s))
        out.push_back({"NOE", tr("No earth"), std::format("{}: {}", tr(surface_name(s)), tr("earthbending not possible here")), {150, 110, 70}, true, false, -1, 0});
    if (s == Surface::Glacier || s == Surface::Water)
        if (e == Element::Water) out.push_back({"H2O", tr(surface_name(s)), tr("water all around"), {90, 170, 255}, false, false, -1, 0});
    if (s == Surface::Magma) out.push_back({"MAG", tr("Magma"), tr("burning ground"), {255, 110, 30}, true, false, -1, 0});
    // [U-638] the places of the map
    if (e == Element::Water && in_rain(cx * kCellUnits + kCellUnits / 2, cy * kCellUnits + kCellUnits / 2))
        out.push_back({"RAN", tr("Rain"), trf("rain: a water source ({}% of one, never used up)", elements::kRainWaterPct), {120, 170, 235}, false, false, -1, 0});
    if (place_at(PlaceKind::Swamp, cx, cy))
        out.push_back({"SWP", tr("Swamp"), trf("mud slows walkers {}%; mud skills by mud +{}%; water to bend", elements::kMudGroundSlowPct, elements::kGroundSourceBonusPct),
                       {110, 120, 70}, false, false, -1, 0});
    if (place_at(PlaceKind::Volcano, cx, cy))
        out.push_back({"VOL", tr("Volcano"), trf("lava burns {}% of max HP a second; lava skills by lava +{}%; eruptions", elements::kLavaGroundBurnPct, elements::kGroundSourceBonusPct),
                       {200, 80, 40}, false, false, -1, 0});
    return out;
}

ModView wire_modifier(std::uint8_t kind, int value, std::int64_t left_ms) {
    if (kind < kModWireBase) {
        if (kind >= std::size(kStatus)) return {"?", "?", "", {200, 200, 200}, false, false, left_ms, value};
        ModView v = view(kStatus[kind], value, left_ms);
        if (value != 0 && (kind == std::uint8_t(StatusKind::Slow) || kind == std::uint8_t(StatusKind::Haste) || is_cold_slow(StatusKind(kind))))
            v.detail += std::format(" ({} %)", value);
        else if (value != 0 && is_dot(StatusKind(kind)))  // ([fin-bending] frostbite, bleeding too)
            v.detail += std::format(" ({} / s)", value);
        else if (value != 0 && kind == std::uint8_t(StatusKind::Shield))
            v.detail += std::format(" ({})", value);
        return v;
    }
    const int k = kind - kModWireBase;
    if (k >= int(std::size(kExtra))) return {"?", "?", "", {200, 200, 200}, false, false, left_ms, value};
    if ((k == int(ModKind::Lotus) && !allows(StatKey::CastSpeed)) ||
        (k == int(ModKind::Bigger) && !allows(StatKey::ModelSize)) ||
        (k == int(ModKind::SurgeStacks) && !allows(StatKey::ElementalPower))) return {};
    if (league_combat() && (k == int(ModKind::SurgeStacks) || k == int(ModKind::Cycle) || k == int(ModKind::MagicStance))) return {};
    ModView v = view(kExtra[k], value, left_ms);
    if (k == int(ModKind::AvatarState) && (!allows(StatKey::SkillRadius) || !allows(StatKey::ElementalPower)))
        v.detail = tr("flying");
    if (k == int(ModKind::SurgeStacks)) v.detail = std::format("{} / 3 — {}", value, v.detail);
    if (k == int(ModKind::Bigger)) v.detail += std::format(" (+{} %)", value);
    if ((k == int(ModKind::StatUp) || k == int(ModKind::StatDown)) && value >= 0 && value < int(StatKey::Count)) {  // [U-614] which stat
        if (!allows(StatKey(value))) return {};
        std::string n(combat_stat_name(StatKey(value), kStatKeyNames[value]));
        std::ranges::replace(n, '_', ' ');
        v.detail = std::format("{}{} — {}", stat_icon(StatKey(value)), tr(n), v.detail);  // [U-626] with its icon
    }
    if (k == int(ModKind::SmiteBuff) && value > 0 && value < smite::kBuffCount) {  // [U-690] (sec-smite) its own name and effect
        const smite::BuffDef& b = smite::kBuffs[std::size_t(value)];
        v.name = tr(b.name), v.detail = tr(b.desc), v.colour = {std::uint8_t(b.colour >> 16), std::uint8_t(b.colour >> 8), std::uint8_t(b.colour)};
    }
    if (k == int(ModKind::Burden)) {
        static constexpr const char* kCurse[] = {"", "Curse of Riches: slower; your killer gets 20 gold a stack", "Curse of War: you take more damage",
                                                 "Curse of Dread: you deal less damage"};
        v.detail = std::format("{} × {} — {}", value % 100, smite::kBurdenPct, tr(kCurse[std::clamp(value / 100, 0, 3)]));
    }
    if (k == int(ModKind::DangerZone)) v.detail = std::format("+{} % — {}", value, v.detail);
    if (k == int(ModKind::Card))  // [U-614]
        v.detail = value > 10 ? trf("card {} picked: your next autoattack plays it", value - 10) : trf("card {} shows — {}", value, v.detail);
    if (k == int(ModKind::Style) || k == int(ModKind::Grit)) v.detail = std::format("{} — {}", value, v.detail);
    if (k == int(ModKind::Borrowed) && value >= 0 && value < kSkillSlots) v.detail = std::format("{} — {}", "PQWERTYFG"[value], v.detail);
    if (k == int(ModKind::AutoMode)) v.detail = std::format("{} {} — {}", tr("Mode"), value, v.detail);  // [U-614]
    if (k == int(ModKind::Ammo) || k == int(ModKind::HitCount) || k == int(ModKind::Empowered) || k == int(ModKind::SkillEmpowered)) v.detail = std::format("{} — {}", value, v.detail);
    if (k == int(ModKind::DrakeSlayer) || k == int(ModKind::TouchOfGloom) || k == int(ModKind::CrimsonPetals) || k == int(ModKind::Cinders) ||
        k == int(ModKind::HeraldBuff) || k == int(ModKind::GloomHand))  // [U-689] [sec-epic]
        v.detail = std::format("{} — {}", value, v.detail);
    if (k == int(ModKind::DrakeSoul) && value >= 0 && value < int(DrakeKind::Count)) v.name = tr(std::format("Soul of the {}", kDrakeElements[value]));
    if (v.left_ms > 900'000) v.left_ms = -1;  // (no timer: shown while it holds)
    if (k == int(ModKind::Cycle)) {
        v.detail = value >= 4 ? tr("READY: the next skill deals +40 %") : std::format("{} / 4 {}", value, tr("elements used"));
        v.left_ms = -1;
    }
    return v;
}

void status_modifiers(std::uint64_t bits, std::vector<ModView>& out) {
    for (int k = 0; k < int(StatusKind::Count); ++k)
        if ((bits >> k) & 1) out.push_back(view(kStatus[k], 0, -1));
}

NextEvent next_sky_event(std::int64_t real_ms) {
    if (!sky_enabled()) return {};
    const MapRules rules = cur_rules();  // [U-578] the map's day length and the events it has
    const std::int64_t ms = real_ms * 120 / std::clamp(rules.day_seconds, 30, 600);
    // event starts in real time [U-515]: new moon + eclipse 25:00 (every 60:00), full moon 55:00, comet 29:00, alignment 60:00
    NextEvent best{"", 0};
    auto consider = [&](const char* name, std::int64_t at) {
        if (at > ms && (best.name.empty() || at - ms < best.in_ms)) best = {tr(name), at - ms};
    };
    for (int c = 0; c < 4; ++c) {
        if ((rules.sky_events & kSkyEclipse) && rules.day_night) consider("Solar eclipse", WorldClock::kNewMoonMs + c * WorldClock::kMoonCycleMs);
        if (rules.sky_events & kSkyFullMoon) consider("Full moon", WorldClock::kNewMoonMs + WorldClock::kMoonCycleMs / 2 + c * WorldClock::kMoonCycleMs);
    }
    if (rules.sky_events & kSkyComet) consider("Comet", WorldClock::kCometMs);
    if (rules.sky_events & kSkyAlignment) consider("Planetary alignment", WorldClock::kAlignStartMs);
    best.in_ms = best.in_ms * std::clamp(rules.day_seconds, 30, 600) / 120;  // back to real time
    return best;
}

}  // namespace em
