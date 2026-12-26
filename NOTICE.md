# Licence notice — noncommercial only

elemental-moba is a free, noncommercial fan project. Nobody may sell it or use it to make money, and that includes any part of it.

| What | Licence |
|---|---|
| The code: `src/`, `tools/`, `install/`, `CMakeLists.txt`, the build files | **PolyForm Noncommercial 1.0.0** (`LICENSE`) |
| Our own art, 3D models, sounds, champion / map / version data, docs: `resourcepacks/`, `custom_champions/`, `versions/`, `custom_emotes/`, `lang/`, `docs/` | **CC BY-NC-SA 4.0** (`LICENSE-ASSETS.txt`): credit "elemental-moba (Gyerchak)", noncommercial, share changes under the same licence |
| Third-party files | **their own licences**, which are kept unchanged (list below) |

## Third-party files (their own licences)

- [stb_vorbis 1.25](https://github.com/nothings/stb/blob/master/stb_vorbis.c) by Sean Barrett and contributors decodes local Ogg Vorbis files. The source and its MIT / public domain terms are in `third_party/stb/stb_vorbis.c`.
- The original River and Sky music and sound cues use CC0 instrument recordings from [Versilian Studios, VSCO 2 Community Edition](https://versilian-studios.com/vsco-community/). The source list is in `tools/art/audio/recordings.tsv`.
- `hand_models/`: MediaPipe models (Apache 2.0; `hand_models/MediaPipe-LICENSE.txt`, `MediaPipe-NOTICE.txt`).
- `face_models/`: OpenSeeFace models (`face_models/OpenSeeFace-LICENSE.txt`).
- `resourcepacks/default/fonts/`: DejaVu Serif and Sans Mono (`resourcepacks/default/fonts/LICENSE`), Adwaita Sans (`resourcepacks/default/fonts/Adwaita-LICENSE.txt`).
- Fan-made 3D models (CC-BY 4.0; Azula's CC-BY-NC 4.0): the game models made from them (rigged, rescaled, repainted) are in `resourcepacks/avatar_legends/models3d/` and credited in `resourcepacks/avatar_legends/CREDITS.txt` with the original pages; the unchanged originals are not in the repository (`tools/art/adopt_fan_model.py` reads them from a local `art/fan_models/`).
- Any picture, model or sound credited in a pack's `CREDITS*.txt` keeps the licence named there. A CC-BY file needs its author's name. A CC-BY-NC file is also noncommercial only.

## The Avatar Legends pack
"Avatar: The Last Airbender", "The Legend of Korra", "Avatar: Seven Havens", their characters, names and world belong to their owners (Paramount / Nickelodeon). This project is not connected with them or endorsed by them. It is an unofficial, noncommercial fan work, and its pack (`resourcepacks/avatar_legends/`) may only be used noncommercially. No art, model or sound was taken from the shows or from any game: every picture, model and sound is our own fan rendition, or a credited fan-made file whose licence allows it.

## Earlier versions
Commits up to `c44d141` (published 2026-11-26) were released under the MIT licence. Copies taken from those commits keep the MIT terms. Everything after that is under the licences above.
