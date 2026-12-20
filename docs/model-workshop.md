# Building and inspecting character models

Open **Create → Champion maker → Model & audio**. The preview uses the same model data as the game. The yellow outline marks the existing hitbox. A change to the mesh leaves the hitbox and gameplay alone.

## Choose a starting point

| What you have | What to use | What to inspect |
| --- | --- | --- |
| An animated and textured GLB | **Load GLB**, then **Load matching _lod.glb beside this file** if available | Check idle, attack and run at both distances. |
| A static GLB, glTF, FBX or OBJ sculpt | **Choose donor rig**, then **Bind static model** | Use an animated project GLB with the same rest stance and similar proportions. Inspect the palms, shoulders, hem and feet. |
| Front, side and back pictures | Set **Side view** and **Back view** first. Choose **Automatic** and select the front view with the build button. | Compare the profile and rear with the references. Raise each arm and check the sleeve. |
| One full-body picture | **Automatic** makes a draft using estimated depth. | Check the inferred rear, especially hair, straps, clothing and props. |

Use a neutral standing pose with the arms slightly away from the torso, gaps around the hands, visible feet and a consistent baseline. Match the pose across views. Show the left-facing profile from the side. Use transparency or a contrasting background.

**Fitted** traces cross-sections along the torso, sleeves and legs, closes each surface, and blends the reference views on a UV atlas. It rejects ambiguous silhouettes. **Automatic** tries that method first and reports when it falls back to **Legacy relief**. Choose the latter directly to reproduce a previous picture build. Animal, mechanical and long-body rigs retain their specialized paths.

**Near model** and **Far model** switch the preview between the two exports. Select a clip, rotate the camera and move the light. **Use pack model** restores the original preview. A hand touching a robe in the source can still give a convincing idle pose and pull a triangle across the screen during an attack.

### Files and recovery

The desktop maker needs `python3` and `blender` on the command path for conversion. Both the desktop game and mobile client can use the completed assets without the conversion tools. Loading a finished GLB directly requires no Blender installation.

- Keep `models3d/hero.glb` and the optional `models3d/hero_lod.glb` in the same pack folder. A skin uses `hero__outfit.glb` and `hero__outfit_lod.glb`. Existing `champions/hero/` model folders still work.
- The maker stages both outputs and checks the files again when saving. It keeps displaced files in `resourcepacks/_maker/backups/`. Replacing a pair with a different standalone GLB also retires the old far mesh. To restore a pair, load the backed-up full model and its sibling.
- A skin without its own matching far mesh keeps its full appearance at a distance. A higher-priority pack can replace an outfit without inheriting an unrelated far mesh from another pack.
- For a pack with an index, refresh it with `python3 tools/pack_index.py resourcepacks/my-pack` after installing changes. Verify it by adding `--check`.

## Build a pair from the command line

Run from the root of the source tree. Choose new filenames. The command keeps a previous export intact if either destination already exists. Omit `--lod` to make a single file.

```sh
python3 tools/art/model_from_file.py front.png build/my-pack/models3d/hero.glb \
  --side side.png --back back.png --method auto \
  --lod build/my-pack/models3d/hero_lod.glb
```

For an existing character, add `--champion path/to/hero.champ`. This reads the existing height, proportions, element and clip choices. Use `--skin outfit` to read a skin-specific height override. Leave out either reference view if unavailable.

### Bind an existing sculpt

Use an upright, full-length mesh facing forward, with the props and scenery removed. A static GLB facing +Z with Y up, one UV atlas and an embedded base-colour PNG is the easiest input to check. Match the donor's shoulder angle and hand positions. Export the mesh in its rest pose without an armature, skin or shape keys.

```sh
python3 tools/art/model_from_file.py sculpt.glb build/my-pack/models3d/hero.glb \
  --rig path/to/animated-donor.glb --lod build/my-pack/models3d/hero_lod.glb
```

The converter fits the height and centre, checks the distance between the two surfaces in both directions, and transfers weights from nearby donor triangles. It traces connected sleeves below the shoulders and supports the centre of a continuous hem. Both outputs reuse the donor's skeleton, inverse bind matrices and sampled animations. A rejected fit usually needs a closer rest pose. Inspect connected props, clasped hands and loose fabric manually.

### Optional offline sculpting

For a new mesh from several views, `tools/art/sculpt.py` is an optional source-tree tool. It uses a local TRELLIS-image-large installation, CUDA, a local DINOv2 checkout and the matching encoder weights. It runs the model in stages to reduce peak GPU memory. The game and the standard maker never start this tool. Use transparent full-body PNGs with the same framing and pose. Inspect the static sculpt before binding it.

```sh
python tools/art/sculpt.py front.png sculpt.glb --side side.png --back back.png \
  --trellis "$TRELLIS" --weights "$MODEL_DIR" --dino "$DINO_REPO" --encoder "$DINO_WEIGHTS" \
  --portrait 0.18
```

Use the Python environment of the local TRELLIS checkout. `MODEL_DIR` contains `pipeline.json` and `DINO_REPO` contains `hubconf.py`. The tested encoder was `dinov2_vitl14_reg4_pretrain.pth`. The portrait option projects details onto the front-facing portion of the head. Set the fraction to the distance from the highest point down to the chin divided by the full standing height. Leave the option out for an unmodified scan. To try another fraction on a saved raw scan, use the CPU command below with NumPy, OpenCV and Pillow.

```sh
python3 tools/art/sculpt.py front.png detailed.glb --mesh raw.glb --portrait 0.18
```

The supplied **Court Robes** outfit uses this workflow and the existing Ozai rig. Its detailed and reduced meshes carry the original 23 clips. The base and Phoenix King outfits keep their hand-built layers.

## Inspect the result

```sh
cmake --build build --target em_view3d -j4
./build/em_view3d --check --motion --pack build/my-pack
./build/em_view3d --studio build/my-review --pack build/my-pack --only 'hero*'
./build/em_view3d --studio build/my-attack --pack build/my-pack --only 'hero*' --anim attack --pose 0.42
```

Read each sheet from left to right as front, three-quarter, profile and back. The viewer uses the game shaders. The motion check samples nine times in every clip, compares near and far animation timing, and flags edges longer than three times their rest length plus 12% of the model's rest-box diagonal. This is a review threshold. It cannot catch every intersection or a poorly painted face.

For an isolated stretch on soft cloth, save a source-edge report. A flagged model gives the viewer exit code 1. Review the report before passing selected filenames to the brush. Keep the report and the exact source meshes together.

```sh
./build/em_view3d --check --edges --pack build/my-pack > build/edges.txt
python3 tools/art/stabilize_skin.py build/edges.txt build/my-pack/models3d build/review/models3d hero.glb
```

This adjusts joint weights in a small neighbourhood of the reported edges. Check the same poses again and compare both distances. A mechanical joint needs rigid moving parts. A missing arm segment needs geometry. Smooth weights alone cannot repair those defects.

## Fit a layered costume

A long robe can meet the hands in the source picture. Check a side view with the arm extended. If the moving sleeve takes the coat with it, separate the parts in the model. The court outfit is a worked example using the supplied Ozai rigs and portrait. It has a shaped face, hair locks, a crown, layered shoulder plates, bracers, individual fingers, a fitted jacket, lining and a separately skinned outer robe.

1. Measure the body's bind position. Keep the joint names, attachment points, inverse binds and animation tracks. Fit a new cross-section at each bend. Use the front and side widths to establish separate width and depth.
2. Build the coat and lining around the legs. Route trim along the same contours as the garment and give it the same weights. Use the nearer leg more strongly at the edges and blend both legs across the front.
3. Build the sleeve and cuff on their own arm chain. Check the armpit in an overhead pose, the elbow while attacking and the thumb against the palm. Adjust the clothing before changing a shared clip.
4. Sample the supplied portrait on one contoured surface. Give the jaw, rear skull and hair their own geometry. Use vertex pigments and a woven swatch for the clothes. The final model has one atlas and one draw primitive.
5. Reduce subdivisions on the far model while keeping the silhouette, eye line, binding and crown readable. Inspect a running step with each knee raised and the feet planted.

The next commands reproduce both outfits and their far meshes from the current pack in a separate directory. Python needs NumPy and Pillow. The pattern is fitted to these particular rigs. Use `tools/art/tailor/mesh.py` for new patterns and start with the actual measurements of the new rig.

```sh
python3 tools/art/fit_court.py resourcepacks/avatar_legends/models3d build/court/models3d
./build/em_view3d --check --pack build/court
./build/em_view3d --studio build/court-stills --pack build/court
./build/em_view3d --studio build/court-run --pack build/court --anim run --pose 0.32
```

## Validate a roster change

Keep an original export directory. Compare folders containing the same filenames. The dense GLB checker verifies vertex streams, weights, triangle indices, node transforms, inverse bind matrices and the actual animation samples even if repacking changed the accessor numbers.

```sh
python3 tools/art/check_rig.py original/models3d candidate/models3d
./build/em_view3d --check --pack candidate
```

For the 20 December fitted assets, the original directory comes from revision `856c2a37`. The repair scripts are specific to those inputs. Use separate output folders. Their module headers describe which source views they need.

| Source tool | Purpose |
| --- | --- |
| `armholes.py` | Repair shoulder connections and sleeves on 56 fitted bodies at both distances |
| `robe_hem.py` | Restore ankle outlines and robe depth on five bodies |
| `fit_clothing.py` | Reduce intersections on two fan models and repair a hand colour assignment on a third |
| `animal_finish.py` and `profile_repair.py` | Fit paws, face projections, ears, body orientation and limb connections on nine supplied assets |
| `fit_court.py` | Rebuild the two court outfits over the supplied rigs |

Some repairs need original art plates that are kept outside the published pack, plus SciPy or OpenCV. The finished GLBs are included. Keep the credits with the files. To install a reviewed model, update its matching near and far files together, regenerate the manifest with `python3 tools/pack_index.py resourcepacks/<pack>`, then run the same command with `--check`.
