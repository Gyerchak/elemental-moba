# Skill hitbox atlas [U-774]

This read-only tool uses the game libraries to generate a single large PNG and an offline HTML review sheet. Run it from the project root after building the game libraries. It uses C++23, nlohmann/json headers, Python 3, Pycairo and DejaVu Sans. Set `OUT` to a private output directory and `LOCK` to the shared test lock.

```sh
mkdir -p "$OUT"
clang++ -std=c++23 -Isrc tools/hitbox_atlas/export.cpp build/libem_game.a build/libem_core.a -o "$OUT/export"
flock "$LOCK" "$OUT/export" > "$OUT/data.json"
flock "$LOCK" python3 tools/hitbox_atlas/render.py "$OUT/data.json" .
```

Append any local champion filenames as separate arguments to the exporter before redirection. The renderer's last argument is the game directory containing the resource packs used for portraits. The generated files include personal champion data when supplied. Keep all output outside source control.

Open `Hitbox-review.html` locally. The two filters for champions and skill groups can be combined to isolate shared choices or a single kit. The family sort brings similar designs together. Click a diagram for a larger view, description, variant details and non-default skill fields. Select a decision again to clear it. Export decisions before closing since local storage depends on the browser and file location. A decision only produces text.

## Reading the snapshot

- All packs join once. The exporter rejects registration failures. Shared Q and F/G identifiers use zero-based game indices and the S prefix identifies conditional summoner spells. An unavailable Q listed in a kit is marked blocked. Names and slot IDs identify the choices in the exported text.
- The exporter uses the game's stage sizing, effect shape, polygon, sweet spot preview and keyframe helpers. A static card samples nominal rank-one dimensions, one fluid tick, rightward aim and unobstructed travel. Range, width and radius labels use game units. Shape diagrams fit their own bounds.
- Variants show individual aspects and talent changes. Other skill-line changes appear in the detail view. Wall paths are schematic. Projectile paths and target selectors indicate potential reach. A moving or triggered skill can resolve differently with actual targets, terrain, modifiers, steering and other skills. The tool does not simulate a match.
