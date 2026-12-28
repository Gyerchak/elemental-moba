# Local skin import

1. Place an asset you own or have permission to use in `custom_skins/` next to the game. The desktop client creates this folder at startup.
2. Use an installed champion's ID. For example, `custom_skins/rook/snow.fantome` assigns the package to `rook`, even if it originally named another character. Champion names use lowercase and underscores. A target directory is the most reliable way to assign a package.
3. Restart the client and select the skin in champion select. Check `.skin_cache/report.txt` in the active game's directory for the chosen name, conversion result or error.

A package dropped directly into `custom_skins/` can also identify a single installed champion by its `characters/<id>/`, `champions/<id>/` or `<id>.wad.client` paths, a model name or its own filename. It also recognizes unambiguous aliases defined by the active packs in `champions/search.txt`. Use `<id>__<skin>` for explicit filenames. The importer adds appearances to existing champions. No champions are installed by a skin package.

OwnGames read their own `versions/own_games/<game>/custom_skins/` first, then the main game's folder. Each game keeps its own cache and checks against its own active roster. Manually selected resource packs take priority. Move a source out of the input folder and restart to remove its entry. Old cache directories can be discarded with the game closed. Import uses file names, sizes and timestamps, the installed base models and converter revision to invalidate cached results. The converter never writes to the original files.

## Examples

```text
custom_skins/
  rook__mist.glb
  rook__mist.albedo.png
  rook/
    snow.fantome
    autumn.modpkg
    silver/
      body.skn
      body.skl
      diffuse.tex
      idle.anm
    indigo.png
    skins/
      evening/
        icon.png
        splash.bmp
```

- A self-contained GLB 2 can keep its own rig and animation. Use embedded PNG images. A sibling `.albedo.png` overrides the single image. A loose texture such as `indigo.png` reuses the active single-image GLB and needs matching UVs. Recolours keep the installed model’s `.gait.txt`, `.clips.txt` and `.takes` siblings in the cache. External packages cannot override these files. PNG, BMP, JPEG, Pillow-supported DDS and standard 2D TEX in BGRA8, BC1 or BC3 are accepted.
- ZIP and Fantome accept stored or deflated members, loose data and WAD archives. Binary modpkg v1 reads the base layer, raw or Zstd chunks. WAD v1–3 accepts raw, gzip and single-frame Zstd, identifying models and textures by header where only hashes survive. Redirects, multi-frame chunks and named clips inside hash-only WADs are unsupported.
- A multi-model package may contain up to 16 distinct `Characters/<id>/Skins/<skin>/` or `Champions/<id>/Skins/<skin>/` folders for one champion. For example, `pair.fantome` containing `Skins/Base` and `Skins/Skin01` yields `pair_base` and `pair_skin01`. This works with named ZIP/Fantome or modpkg entries and unpacked WAD directories. Each model gets only the skeleton, texture, portraits and clips from its own folder. The package is rejected as a unit if a folder is incomplete, the folders target different characters, names collide, two models share a folder or there is no unique diffuse atlas. To import just one variant, copy its folder into `custom_skins/<champion-id>/`. Hash-only WADs cannot supply the folder grouping.
- A file named `*Loadscreen*.dds` is used as the splash unless the folder supplies an explicit splash image. SKN requires a matching modern SKL and diffuse texture. The converter uses one atlas, preferring diffuse/albedo names and then larger files. It mirrors the model, places its feet at ground level and normalizes its height to 1.9 m. It can convert named idle, walk, run, attack, death, channel and recall clips from compressed ANM or uncompressed v4. It skips transitions and uses the run cycle for walking if no walk clip is supplied. Without clips it imports the bind pose. It cannot infer missing skeletons or game data, apply client patches, or reproduce custom scripts, shaders, particles or audio.
- Only use trusted sources. The importer reads package data locally, never runs package programs, never extracts archive paths and never contacts a server. It does not authenticate package signatures. The normal multiplayer skin sharing preference still controls splash pictures.
- Limits include 64 jobs per scan, 4,096 entries, 128 MiB per file, 256 MiB combined member budget including unpacked WAD data, 256 MiB combined output per multi-model package, 4,096 pixels per side, 256 joints and a 45-second client wait. ZIP64, encrypted archives, links and traversing paths are rejected. Split large collections and restart to retry.

## Runtime and checks

Use Python 3.10+ on PATH. The desktop client runs `tools/import_skins.py` in isolated mode. PNG conversion requires Pillow and SKN conversion requires NumPy. Zstd requires Python 3.14's compression module or the zstandard module. These must be visible to the isolated interpreter. No modules or assets are downloaded automatically. Missing interpreter errors go to the client log.

Run `python3 -I /path/to/tools/check_skin_import.py` from a writable scratch directory with Python 3.14, NumPy and Pillow. It generates synthetic fixtures and checks import, failure handling, cache invalidation, game isolation and multi-skin ZIP/Fantome, modpkg and loose WAD folders.

A local, unpacked sample was also checked with SKN v2, modern SKL, DDS, compressed ANM and uncompressed ANM v4. Its WAD path was a directory. The binary WAD and modpkg parsers have synthetic coverage only. No sample art ships with the importer.

Format references include [LeagueToolkit's package reader](https://github.com/LeagueToolkit/league-mod/blob/main/crates/ltk_modpkg/src/read.rs), [CommunityDragon's WAD reader](https://github.com/CommunityDragon/CDTB/blob/master/cdtb/wad.py) and [the TEX reference](https://wiki.leaguetoolkit.dev/reference/file-formats/tex/).
