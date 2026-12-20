# Building and inspecting character models

## Choose a starting point

Use **Create → Champion maker → Model & audio**. The first section opens with import controls and a live preview. The yellow shape in the preview is the gameplay hitbox. Changing the appearance leaves it alone.

- **Load GLB** keeps a finished model and its own animations. Try this first when an artist has supplied a rig.
- **Side view** and **Back view** add references for a build from a picture. Choose them before selecting the front. Use the same neutral stance and crop in all three views. Keep the whole body in the frame and the feet on the same baseline. Face left in the side picture. Give the background and the costume distinct colours. Leave a gap between the hands and the clothes.
- **Choose front picture or 3D file and build** starts the desktop converter. A front picture alone provides a rough draft. The converter estimates depth and extends colour around the silhouette to avoid putting a second face on the back of the head. It cannot infer all the folds, hair or props hidden from that view. Supply the other views to improve those areas.
- **Use pack model** restores the original preview. Turn the model around, change the preview light, check its measurements and try the idle, walk and attack clips before saving.

Opening an existing GLB needs only the game. The desktop picture builder needs Python 3 and Blender available on the command path as `python3` and `blender`. The conversion scripts ship with desktop packages. The phone data package omits them. The maker creates one full-resolution file. A custom reduced mesh can be added separately as `<name>_lod.glb` in the same model folder.

## Work from the command line

Run from the root of the source tree. Use an unused filename for each conversion. The output is checked for a complete mesh and binary payload before the maker accepts it.

```sh
python3 tools/art/model_from_file.py front.png build/my-pack/models3d/hero.glb --side side.png --back back.png
cmake --build build --target em_view3d -j4
./build/em_view3d --check --pack build/my-pack
./build/em_view3d --studio build/my-review --pack build/my-pack --only hero
./build/em_view3d --studio build/my-attack --pack build/my-pack --only hero --anim attack --pose 0.42
```

The studio writes a four-angle PNG for each selected file. Read panels from left to right as front, three-quarter, profile and back. The viewer uses the game's own renderer, the same sampled pose in all panels and a common framing scale. Omit `--only` to check a pack. Use `--only 'hero*'` to include additional outfits and their reduced meshes. A missing clip fails the requested pose. A rigid object can be inspected with the default command.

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
