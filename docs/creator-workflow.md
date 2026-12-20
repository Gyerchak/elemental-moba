# Editing maps, champions and equipment

## Start with a map

Open **Map maker** from the game. Choose **New** and select a blank layout or one of the three editable starting maps. Tidal Pass has one lane, Frostwater has two, and River Grove has three. These are drafts. Name and save your copy to use it in another session.

| Goal | Action |
| --- | --- |
| Paint terrain | Use keys 1–6 for the drawing tools. Change brush size with the bracket keys. G toggles the grid. |
| Repeat an area | Press Ctrl+C, drag across the area, press Ctrl+V, and click to stamp. R rotates the stamp. Esc returns to the brush. |
| Move around | Use the wheel to zoom, middle-drag or hold Space and drag to pan. Home fits the play area. |
| Adjust a route | In **Lanes**, insert on a segment or append a point. Drag to move it. Right-click a point to remove it. Choose a road width before building a walkable road. |
| Add objectives | Select **Objects** and **Mode object**. Place the object and check its mode settings. Use the same team numbers as the rules for the match. |
| Check the layout | Use **Check** to find placement and route issues. Review the markers on the canvas. |
| Change dimensions | Choose whether to crop or extend the terrain or scale it together with object positions. |
| Revise | Ctrl+Z undoes a map edit. Ctrl+Y or Ctrl+Shift+Z redoes it. Pack files and immediate version changes have separate lifetimes. |

### Place a temple or Smite objects

1. Open **Objects → Temple and Smite**. The map shows these markers separately so moving a camp leaves the regular jungle underneath intact. **Map objects** switches back.
2. Pick **Air temple**, **Camp or boss**, **Breakable prop**, **Ritual site** or **Base teleporter**, then click the terrain. A camp can be **Single** or **Mirrored**. Temples, breakable objects and teleporters always have a mirror copy. Place each ritual site separately.
3. Press Esc or **Stop placing**. Drag a solid marker to move it or right-click to remove it. Dim markers follow the original. When markers overlap, click a row in the list to zoom in and select the marker you want. Ctrl+Z undoes a change.

Each group holds up to 64 placements before mirroring. The temple is decorative in every mode. Placing Smite objects leaves the match settings unchanged. The enabled mechanics and era determine which objects appear in play.

### Inspect the actual materials

Press **V** or **3D preview**. The preview uses a copy of the unsaved terrain with nearby scenery and buildings. Use the mini-map to move, drag to orbit, hold Space and drag to pan, and scroll to zoom. Check noon, dusk and night. **Edit here** places the editor over the inspected spot. Esc returns without moving the editor.

The preview pack selector changes the inspection view only. Missing materials fall back to the default pack. Matches also apply the player's pack order, version overrides, units, effects and visibility. Use **Test in practice** to check those interactions. The editor saves unsaved work to a separate copy for practice.

### Customize a map's appearance

In the 3D view, open **Map style**. Move a slider or select its number. **Revert style** restores the values loaded for this preview. **Save map style** writes a separate file to the map's own `map_…` pack. Confirm the second click to replace an existing style. Save the map itself to keep its pack assignment. For a shared pack, **Copy style** puts the four lines on the clipboard. Paste them into `textures/landscape.txt` in the desired pack and refresh its manifest if it has one.

Each value accepts 0–100. Omitted values default to 100. For example, this profile gives the original textures more weight, with gentle motion and softer shadows.

```ini
paint = 64
foliage = 60
waves = 40
shadows = 72
```

- **Terrain paint** controls the stylized surface mix. A full-strength custom map picture takes precedence.
- **Foliage motion** controls wind in trees and shrubs and the fine meadow strokes.
- **Water motion** controls the flow of ripples. Setting it to zero leaves the surface still.
- **Cast shadows** adjusts shadows from the submitted 3D models. The game also respects the Shadows switch. Low and Medium skip the projected shadow texture. The ground keeps its ambient shading.

## Build a champion

1. Start a blank champion or filter the starting kits by champion, element or role. Selecting a base keeps your explicit changes. A copied kit needs its base champion in the active roster.
2. Select **Skills**, a key and **Find a setting**. Search a field label or the underlying file key, such as `cd_ms`. Selecting a match opens its page and section. The numbered page button opens the full list. Shape and appearance have direct shortcuts.
3. Check **Q options**. Shared options must pass the same element, targeting and scaling rules used in champion select. The editor flags incompatible entries and filters replacements. A private Q still belongs to its own champion.
4. Use **Fit model**, rotate the model and cycle through the lighting presets. In a skill view, click to aim and inspect the hitbox over its lifetime. A projection or wall path can change during a real match.
5. Use Ctrl+Z and Ctrl+Y to revise the draft. A slider drag counts as one change. **Save as new** keeps the original file. **Overwrite** checks whether the existing champion file changed on disk. A test of an unsaved draft creates a copy.

See the [champion format](champion-file.md), [skill definitions](../src/game/skills/README.md) and [hitbox review tool](../tools/hitbox_atlas/README.md).

### Make a model from pictures

Open the champion maker's **Model & audio** tab. The model controls open by default. For a picture conversion, pick any optional views first. **Side view** takes a side picture of the character facing left. **Back view** takes a back picture. Use the same full-body pose across views and keep the hands, feet and clothing visible. The side view helps set the body's depth, and the back view helps shape and paint surfaces the front cannot show.

Select **Choose front picture or 3D file and build**, then pick the front picture. You can also paste its path or drop it in the model view. A front picture works by itself. Use **Clear** to remove a previously selected optional view. The build runs in Blender in the background. Rotate the finished model and try several animations before saving the champion. The maker creates one preview GLB per build and preserves the source files.

**Load GLB** opens an existing GLB directly. Use **Use pack model** to return to the original. The panel shows the triangle, joint and animation counts. Picture conversion requires Python 3 and Blender on the desktop, both accessible from the game process. See the [model workshop](model-workshop.md) for multi-angle inspection and fitting. The build button can also convert GLB, glTF, FBX and OBJ files, using their existing models without the picture inputs.

From the project directory, the same picture conversion is available on the command line. Supply a destination that does not exist.

```sh
python3 tools/art/model_from_file.py front.png new-model.glb --side side.png --back back.png
```

## Edit a version

The item, unit and loadout editors share the version selector, searchable pickers and edit history. Choose an existing version or start one while editing. Check the preview and save, then select **Use version**. The game remembers that choice in settings. Custom maps are registered before map-dependent version rules are applied.

With the cursor outside a text field, **Ctrl+Z** undoes an edit, **Ctrl+Y** or **Ctrl+Shift+Z** redoes it and **Ctrl+S** saves the changes. You can also use Command on macOS. Close any open picker or dialog first.

- **Items** show component costs, crafting cost, bonuses and active effects. Resolve recipe loops and missing parts before testing.
- **Units** show the multipliers and available auto-cast slots. Start from another unit with **Copy settings from…**.
- **Loadouts** show the selected effect, its counter and bonus. **Exact amount** accepts fractions and negative values. Apply edited text before saving.

Save or reopen a file if the editor reports a conflicting external change. A version can contain rules for multiple editors, so other sections of the same file are preserved.
