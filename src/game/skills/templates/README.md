# Standard skill templates

A champion file can start with `w = @circle_blast` and override individual values with lines such as `w.dmg = 90`. The champion maker lists these same templates.

## Find and edit

Follow the link for a key in the [alphabetical index](INDEX.md), or search this folder for the exact key, including `@`. For example, from the project root run `rg -F '"@circle_blast"' src/game/skills/templates -g '*.inc'`. Each `.inc` file groups related mechanics. Edit the matching `add` call to change its description or its `SkillDef` fields. The field definitions and units are in `src/game/content.hpp`.

## Add a template

1. Copy a nearby `add` call and give it a unique `@name`. Existing keys are used by saved champions. The parser also accepts `@ultimate_thief` as an alias of `@steal_ultimate`.
2. Set only the fields that differ from the defaults in `registry.cpp`. Its `add` helper applies the shared scaling rule after your changes. The `row` and `none` helpers are available below their declarations.
3. For a new group, include the file once inside `skill_templates()` in `registry.cpp`. Include order and the order of calls in each file determine the maker list. Keep existing entries in their relative order and add your new key to [the index](INDEX.md).
4. Rebuild `dump_content`, try the key in a champion file, and run `./build/dump_content --check-champ path/to/file.champ`. Check the resolved fields with `./build/dump_content --resolved` for champions loaded from packs.

The `.inc` files are compiled only through `registry.cpp`. The parser in `src/game/champions/custom.cpp` handles key lookup and champion overrides.
