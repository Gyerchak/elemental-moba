RESOURCE PACKS — how they work (docs/making-a-pack.md has the whole story with examples)

ORDER: the first pack that has a file wins. The game looks in:
  1. my packs, in my order (Options → Graphics, or the lobby's Game loadout tab, step 3)
  2. the lobby's packs (the lobby owner picks them; the ones I do not have are skipped)
  3. the game version's own pack (versions/<name>/pack/) and the pack the version links (resource_pack = …)
  4. the map's pack (resourcepacks/map_<map id>/)
  5. default
The lobby's step 3 button "Where each file comes from" lists every file and its pack; so does
  python3 tools/pack_index.py --sources my_pack,autumn_realm --map foggy_swamp

THE PACKS HERE:
  default/                the game's own art, models, sounds and music (everything)
  autumn_realm/           the map in autumn colours (textures)
  hubert-test/            a test: pictures + a model for an own champion and a skin
  map_elemental_world/    the Elemental World's own pack (used while that map is played)
  map_foggy_swamp/        the Foggy Swamp's own pack (murky ground)
  sample_variants/        a sample: numbered variants, data lines and patches, its own game loadout, a manifest

IN EACH PACK:
  pack.txt        name = …, description = …, kind = full / textures / models / sounds / music / skins / map / sample,
                  author = …, loadout = <name | version | map | packs | mode | systems | features | description> (one per line:
                  an entry of the lobby's Game loadout tab). The old pack.txt of two lines (the name, then the description) is read too.
  README.txt      what goes where, and what this pack has (python3 tools/pack_index.py <pack> --readme-only writes it)
  manifest.json   optional: every file with its size and hash (python3 tools/pack_index.py <pack>); the game finds files through it
                  and checks it when it reads it — run the tool again after every change (an old one: the pack is searched on the disk)
  the same folders as default/: champions/, models3d/, textures/, icons/, screens/, sounds/, music/, fonts/, emotes/, fx/
  data/           optional: version lines (*.txt) or JSON (*.json) — rules, numbers, mode blocks, patches — used while the pack is one
                  of the lobby's packs
  <file>_01, _02  numbered variants of a file; the game key variant.<id> = 02, 01, base picks them (a version, a mode, a patch …)
