// [U-474] OWN MECHANICS of this game: crowd control that splits BENDING from WEAPONS.
//   Chi block (StatusKind::Mute) — bending of the elements in its value is gone: those bending skills AND bending
//                                  autoattacks (0 = every element). Non-bending skills still work.
//   Disarm                       — no weapon autoattacks, no non-magical (weapon) skills. Bending still works.
//   Subdue                       — both kinds at once: no bending at all and disarmed (only arcane magic is left).
// Silence (no abilities at all) is a League of Legends mechanic: lol.cpp.
// [fin-bending] [U-59] COLD and the ROOTS OF BENDING (bending_cc below), each with its own rules:
//   Cooling         an ice slow; puts a burn out; on a wet unit it becomes Freezing; fire ends it; firebenders: half the time
//   Freezing        an ice slow; a freezing hit of ANOTHER source on it freezes it solid (Frozen kFreezeSolidMs; one source
//                   alone, e.g. a field ticking, never chains it); fire ends it. A frozen unit gets no more cold
//   FreezingDamage  cold damage a second (frostbite, combat.cpp step_dots); a burn and fire end it, it puts a burn out
//   PlantRoot       vines: not on fliers / water riders; fire frees (a burning unit is not caught); firebenders: half the time
//   IceRoot         frozen feet: not on fliers / water riders; fire frees; waterbenders: half the time; wet: +50 %
//   EarthRoot       stone: not on fliers, water riders or swimmers; earthbenders are immune (they bend it away)
//   MetalRoot       shackles: not on fliers; metalbenders are immune; lightning on it +25 % (effects.cpp)
// The roots are roots everywhere else (StatusSet::rooted): no walking, a channel / recall breaks, the same dispels.
// A skill is BENDING when its sub-element has an element (fire, water, earth, air families); WEAPON = no element and
// not arcane (SkillDef::arcane = non-elemental magic, never blocked by these three).
#include "game/content.hpp"
#include "game/world.hpp"

namespace em {

bool World::chi_blocked(const Unit& u, Element el) const {
    if (el == Element::None) return false;
    if (u.st.has(StatusKind::Subdue)) return true;
    if (!u.st.has(StatusKind::Mute)) return false;
    const std::int32_t mask = u.st.value(StatusKind::Mute);
    return mask == 0 || (mask & (1 << int(el))) != 0;
}

SubElement World::auto_sub(const Unit& u) const {
    if (u.kind != UnitKind::Champion) return SubElement::Physical;
    const ChampionDef& c = champions()[std::size_t(u.champ)];
    if (const AutoAttackDef& a = auto_def(u); a.sub != 255) return SubElement(a.sub);  // [U-614] the mode's own element
    if (c.element != Element::None) return c.sub;
    if (u.magic_until > now_ms) return SubElement(u.magic_sub);  // [U-264] a non-bender in a magic stance
    return SubElement::Physical;
}

const char* World::skill_block_reason(const Unit& u, const SkillDef& d) const {
    if (lol_silenced(u)) return "silenced: no abilities";
    const SubElement sub = skill_sub(u, d);
    const Element el = base_element(sub);
    if (chi_blocked(u, el)) return "chi blocked: no bending";
    if (el == Element::None && !d.arcane && (u.st.has(StatusKind::Disarm) || u.st.has(StatusKind::Subdue)))
        return "disarmed: no weapon skills";
    return nullptr;
}

bool World::auto_allowed(const Unit& u) const {
    if (u.project_until > now_ms) return false;  // [avl-b2] [U-719] E1 a projected spirit does not fight
    if (!u.st.can_attack() && !(u.pup_on && u.st.puppet_free())) return false;  // ([avl-b2] E3 a puppet strikes for its bloodbender)
    const Element el = base_element(auto_sub(u));
    if (u.st.has(StatusKind::Swimming)) {  // [U-650] in deep water: only an autoattack type that allows it (waterbending: by default)
        const std::uint8_t w = auto_def(u).from_water;
        if (w == 2 || (w == 0 && el != Element::Water)) return false;
    }
    if (el != Element::None) return !chi_blocked(u, el);  // a bending autoattack
    return !u.st.has(StatusKind::Disarm) && !u.st.has(StatusKind::Subdue);  // a weapon autoattack
}

bool World::bends(const Unit& u, Element el) const {
    if (u.kind != UnitKind::Champion || el == Element::None) return false;
    const ChampionDef& c = champions()[std::size_t(u.champ)];
    return c.avatar || c.element == el;
}

bool World::bends_metal(const Unit& u) const {
    if (u.kind != UnitKind::Champion) return false;
    const auto metal = [](SubElement s) { return s == SubElement::Metal || s == SubElement::MetalArmor; };
    if (metal(champions()[std::size_t(u.champ)].sub)) return true;
    for (const Slot s : {Slot::F, Slot::G})
        if (const SkillDef* d = u.skill[std::size_t(s)]; d && metal(d->sub)) return true;
    return false;
}

// [fin-bending] [U-314] elemental strength works for: earth skills of earthbenders, ice skills of waterbenders, every bending skill of
// an Avatar (and for those only the stat counts: the others bend with the standard 1.00)
bool World::strength_covers(const Unit& u, const SkillDef& d) const {
    if (league_combat() || u.kind != UnitKind::Champion) return false;
    const ChampionDef& c = champions()[std::size_t(u.champ)];
    const SubElement s = skill_sub(u, d);
    if (c.avatar) return base_element(s) != Element::None;
    return (c.element == Element::Earth && base_element(s) == Element::Earth) || (c.element == Element::Water && s == SubElement::Ice);
}
std::int32_t World::bend_power(const Unit& u, const SkillDef& d) const {
    const std::int64_t base = d.bend_strength > 0 ? d.bend_strength : 100;
    return std::int32_t(strength_covers(u, d) ? base * std::max(0, u.stats.elemental_strength) / 100 : base);
}

inline constexpr std::int32_t kFreezeSolidMs = 900;  // [U-59] Freezing + a freezing hit of another source = frozen solid this long

bool World::bending_cc(const Unit& dst, std::uint32_t src, StatusKind& k, std::int32_t& ms, std::int32_t& value) const {
    const bool off_ground = dst.flying() || dst.st.has(StatusKind::WaterRide);
    const bool fire = bends(dst, Element::Fire) && !champions()[std::size_t(dst.champ)].avatar;  // the inner fire (not the Avatar's)
    switch (k) {
        case StatusKind::Cooling:
        case StatusKind::Freezing:
            if (dst.st.has(StatusKind::Frozen)) return false;
            if (k == StatusKind::Freezing)
                for (int i = 0; i < dst.st.size(); ++i)
                    if (dst.st[i].kind == StatusKind::Freezing && dst.st[i].source != src) {  // a second bender's freezing: frozen solid
                        k = StatusKind::Frozen, ms = kFreezeSolidMs, value = 0;
                        return true;
                    }
            if (k == StatusKind::Cooling && dst.st.has(StatusKind::Wet)) k = StatusKind::Freezing;  // the water on it freezes
            if (fire) ms /= 2;
            return true;
        case StatusKind::FreezingDamage:
            if (fire) ms /= 2;
            return true;
        case StatusKind::PlantRoot:
            if (off_ground || dst.st.has(StatusKind::Burn)) return false;  // nothing to grab / the vines catch fire at once
            if (fire) ms /= 2;
            return true;
        case StatusKind::IceRoot:
            if (off_ground || dst.st.has(StatusKind::Burn)) return false;
            if (bends(dst, Element::Water)) ms /= 2;
            if (dst.st.has(StatusKind::Wet)) ms = ms * 3 / 2;
            return true;
        case StatusKind::EarthRoot: return !off_ground && !dst.st.has(StatusKind::Swimming) && !bends(dst, Element::Earth);
        case StatusKind::MetalRoot: return !dst.flying() && !bends_metal(dst);
        default: return true;
    }
}

void World::bending_cc_landed(Unit& dst, StatusKind k) {
    switch (k) {
        case StatusKind::Burn: warm(dst); break;
        case StatusKind::Cooling: case StatusKind::Freezing: case StatusKind::FreezingDamage: dst.st.remove(StatusKind::Burn); break;
        case StatusKind::Frozen: dst.st.remove(StatusKind::Freezing), dst.st.remove(StatusKind::Cooling); break;  // the ice prison takes over
        default: break;
    }
}

void World::warm(Unit& u) {
    for (const StatusKind k : {StatusKind::Cooling, StatusKind::Freezing, StatusKind::FreezingDamage, StatusKind::PlantRoot, StatusKind::IceRoot})
        u.st.remove(k);
}

}  // namespace em
