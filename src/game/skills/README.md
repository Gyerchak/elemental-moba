# Shared skills

For a change to one champion, start with the [champion file guide](../../../docs/champion-file.md).
Find shared `@name` definitions in the [template index](templates/INDEX.md).

Each `.inc` file contains one complete C++ array entry, including its trailing comma.
The matching header lists the entries in game order. Open the header to browse a
category or search this directory for the skill's English name.

| Category | Registry | Example entry |
| --- | --- | --- |
| Q options | [q_options.hpp](q_options.hpp) | [Water Whip](q_options/water/water_whip.inc) |
| Elemental and non-bender specials | [specials.hpp](specials.hpp) | [Iron Armour](specials/earth/iron_armour.inc) |
| Summoner spells | [summoners.hpp](summoners.hpp) | [Spirit Strike](summoners/spirit_strike.inc) |
| Item actives | [item_skills.hpp](item_skills.hpp) | [Warden's Mend](item_skills/wardens_mend.inc) |
| Awakening skills | [awaken_skills.hpp](awaken_skills.hpp) | [Healing Water](awaken_skills/healing_water.inc) |

Q options and specials use the picking element as a subfolder. `none/` means
non-benders. Check the category and element when names repeat. For example,
[Metal Cable on Q](q_options/earth/metal_cable.inc) and
[Metal Cable as a special](specials/earth/metal_cable.inc) have separate definitions.

[Scepter upgrades](scepter_skills.hpp) map one skill name to another. The
awakening sets in [roster.cpp](../champions/roster.cpp) also reference skills
by name and reuse some Q options. Check those references before renaming a skill.

## Editing or adding a skill

1. Edit the existing entry or copy a nearby one to a new `lower_snake_case.inc`
   file. Keep fields in [SkillDef](../content.hpp) declaration order. The
   [common aliases](../champions/common.hpp) are `K` for skill kind, `S` for
   subelement and `C` for status.
2. Append a new entry's `#include` at the end of its array. **Keep the existing
   order** because saved picks use indices. Summoner spells follow elemental
   specials in the combined list. For a new summoner spell, also append its
   enum value before `Summoner::Count` and check its cast handling.
3. Rebuild `dump_content` and inspect `dump_content --audit` for the resulting
   skill data. When only moving files, compare the output with the previous build.
