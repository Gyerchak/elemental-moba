# Elemental MOBA — Project Documentation

| | |
|---|---|
| **Author** | Hubert Gierczak ("Gyerchak") |
| **Version** | 0.37.776 (network protocol 37, commit `0ac5277`) |
| **Documentation date** | 28 Nov 2026 (2026-11-28) |
| **Work period** | 23 Oct 2026 – 28 Nov 2026 (776 commits; 23 Oct — first plan, 25 Oct — first commit) |
| **Author's prompts** | **431** prompts · **176,113** characters · on average **409** characters per prompt (main build session 23 Oct – 28 Nov 2026; only text typed by the author, without system messages and tool results) |
| **Expansion plan** | [PlanROZBUDOWY.txt](../PlanROZBUDOWY.txt) (in Polish) — how to resume and keep expanding the project |
| **License** | MIT (open source) |
| **Status** | early development version (long-term project) |
| **Helper tools** | Claude Code through Agent Code (models Claude Opus 5.5, Fable 5.2, Sonnet 5.5, Haiku 5.5); git + GitHub (+ GitHub Actions); CMake + Ninja; GCC / Clang (C++23); Python 3; Blender; ComfyUI; FL Studio; Ollama — details in chapters 1 and 3 |

Polish version: [../pl/DOKUMENTACJA.md](../pl/DOKUMENTACJA.md)
Creators documentation (champions, maps, items, loadouts, units): [creators/README.md](creators/README.md)

> **Important:** all graphics, 3D models, animations, sounds, music and other media in the game are currently
> **temporary (placeholders)**. They exist only so that the game "has some look" while the mechanics are being built.
> Every one of these elements can be improved or replaced completely.

---

## Table of contents

**Part 1 — project and technology**

0. Legend of markers
1. Helper tools used to create graphics, models and sounds
2. Project description
3. System solutions and technologies
4. Engine structure — list of elements
5. Game files — types, locations and manual editing

**Part 2 — the game**

6. Game mechanics
7. Champion mechanics — what can be coded
8. Maps
9. Example champions (test state)
10. Switchable, unused and possible features
11. Graphics and media — current state
12. What the game looks like now — screenshots
13. Development plans

**Part 3 — the makers** (in the PDF at the end of this document; in the repository separate files in `creators/`)

14. [Makers — index and introduction](creators/README.md)
15. [Champion maker](creators/champion-maker.md)
16. [Map maker](creators/map-maker.md)
17. [Item maker](creators/item-maker.md)
18. [Unit maker](creators/unit-maker.md)
19. [Loadout maker](creators/loadout-maker.md)
20. [Extra tools](creators/extra-tools.md)

---

## 0. Legend of markers

The documentation distinguishes three sources of ideas. The same marker is used in both parts.

### 0.1 Idea origin markers

| Marker | Meaning | Example |
|---|---|---|
| **[O]** | **the author's own idea** (Hubert's), original — to our knowledge it does not appear in the base versions of other MOBA games (League of Legends, Dota 2, Smite) | terrain stored as a 32-bit cell that abilities can raise and lower |
| **[B: LoL]** | **based on** League of Legends | the draft system (picks and bans) |
| **[B: Dota 2]** | based on Dota 2 | the courier, "deny" of your own units |
| **[B: Smite]** | based on Smite | over-the-shoulder camera behind the character |
| **[B: Minecraft]** | based on Minecraft | resource pack order, easy server hosting |
| **[B: …]** | based on another game — its name is given | [B: Margonem], [B: Europa Universalis 4] |
| **[AI]** | **proposed by the AI assistant** (Claude) and accepted by the author | authoritative server, 128 Hz simulation rate |

Rules for combining markers:

1. **[O] + [B: …]** — the author's idea that combines or extends something that exists in another game.
   Example: the seismic sense (in LoL a similar "seeing underground" belongs to one champion, Rek'Sai — here it is a whole system of senses).
2. **[B: …] + [AI]** — the author asked for a solution "like in game X", and the assistant chose the details and numbers.
3. Motifs from the series *Avatar: The Last Airbender* / *The Legend of Korra* (a TV series, not a MOBA game) are marked **[O]**
   if the mechanic derived from the motif is the author's idea. The Avatar universe is **only a source of theme** (see 2.1).
4. The judgement "does not appear in other MOBAs" comes from general knowledge of those games, not from a full market review.

### 0.2 Markers in code and project files

Every plan item and every piece of code has exactly one marker in a comment. Thanks to this, it is always
clear where a given feature comes from (e.g. `// [U-133]` in C++ code).

| Marker in code | Description file | Meaning | Count |
|---|---|---|---|
| `[U-xx]` | `SPEC.md` | **the user's plan** — Hubert's ideas (written down from his files in `zrodla/`) | 756 items (U-01 … U-756) |
| `[X-xx]` | `ENGINE-EXTRAS.md` | **additions by the AI assistant** — things the MOBA engine needs, or creative proposals; accepted by the author on 23 Oct 2026, they can still be changed or removed | 300 entries (X-01 … X-303) |
| `[?-xx]` | `OPEN-QUESTIONS.md` | **open question** — the plan was unclear; the assumption made and the author's answer are recorded | 53 questions |

How this maps to the legend in section 0.1:

| In code | In this documentation |
|---|---|
| `[U-xx]` — the author described the idea in his own words | **[O]** |
| `[U-xx]` — the author wrote "like in League / Dota / Smite / Minecraft" | **[B: …]** (the author reported the idea, but the model is another game) |
| `[X-xx]` | **[AI]** |

In the technical chapters (3–5), the code number is also given next to technical decisions,
e.g. "Vulkan [U-496]" or "ENet [X-01]", so the source can be checked in `SPEC.md` or `ENGINE-EXTRAS.md`.

---

## 1. Helper tools used to create graphics, models and sounds

> **All graphics, models, animations, sounds and other media are currently TEMPORARY (placeholders).**
> They were created automatically, locally, on the author's computer ("nothing leaves this computer" — a comment in `tools/art/hq_art.py`).
> They can be improved in every aspect: it is enough to replace a file in the resource pack (chapter 5.3).

### 1.1 Tools that were used

| Tool | What it was used for in the project | Notes |
|---|---|---|
| **ComfyUI** + model **FLUX.2 klein 4B** (GGUF) | first temporary images: icons of abilities, items and runes, screens (menu, loading, victory, defeat), terrain textures | script `tools/art/gen_art.py`; local ComfyUI server; one description (prompt) per element |
| **ComfyUI** + model **FLUX.2 klein 9B** | better images: map textures (also the alternative pack), champion icons and large images (splash), leaf and bark "cards" for 3D trees, front / back / side views of characters | scripts `hq_art.py`, `views_art.py`, `mob_art.py`; the back and side views are an edit of the front view |
| **Blender 5.2.3 LTS / 5.3.0** (windowless mode, *headless*) | all 3D `.glb` models: champions, monsters, minions, companions, buildings, trees, rocks, map objects, fountain spirits | scripts `art_models.py`, `make_models.py`, `world_models.py`, `mode_models.py`, `spirit_models.py`, `skin_models.py` |
| **Blender** — skeletal animation | skeleton (bones) and animation clips: `idle`, `walk`, `run`, `attack`, `cast`, `death`, emotes and others | animations are **generated procedurally** (formulas in Python), not animated by hand |
| own exporter `glb_export.py` | one shared export: merging textures into one atlas, skeleton, writing `.glb` | used by all model scripts |
| **Python + numpy / scipy** | temporary sound effects: one sound for every ability shape × element, interface and world sounds | `tools/art/make_sounds.py` (noise, tones, envelopes) |
| **Python + Pillow (PIL)** | procedural icons: stats, item icons in the LoL and Smite style, swamp and volcano textures; installer icons | `stat_icons.py`, `item_icons_lol.py`, `smite_item_icons.py`, `place_textures.py`, `tools/make_icons.py` |
| **Piper TTS** (voice "ryan") | English announcer (match announcements, e.g. kills, streaks) | `make_sounds.py` |
| **Chatterbox Multilingual** | Polish announcer | `tools/art/pl_voices.py`; **espeak-ng** as a fallback |
| **faster-whisper** | automatic check that the Polish announcer says the correct text (speech-to-text and comparison) | `pl_voices.py` |
| **FL Studio** (through Wine) | better sound effects: emotes, companions, interface, pings, hits, abilities | own reader and writer for `.flp` project files (`flp.py`); command-line rendering (`FL64.exe /R /Ewav`) |
| **Ollama** + model **qwen3:14b** | draft Polish translation of all game texts and grammar proofreading | `tools/lang_fill.py`, `tools/lang_proof.py`; lines written by hand are not changed |
| **MediaPipe** (models `hand_landmarker`, `face_landmarker`, Apache 2.0 license) | hand control (21 points per hand) and face control | helper `hands/em_hands.py` (Python + OpenCV) |
| **OpenSeeFace** (ONNX models, BSD-2 license) | tracking of head, eyes, mouth and gaze direction | program `em_face` (C++ + ONNX Runtime) |
| **ImageMagick** (`magick`) | resizing and converting images, map preview (`map.ppm` → `.png`), checking screenshots | helper tool |
| **ffmpeg** | cutting frames from reference videos (bending animations), test videos for face tracking; in the game — video recording of replays (F10) | helper tool |
| **yt-dlp** | downloading titles and lengths of the YouTube reference videos pointed out by the author | used only as a source of references |

Music (`music/menu.wav`, `music/match.wav`) are also temporary files of the default resource pack.

### 1.2 Tools that were checked but NOT used

| Tool | What it was supposed to do | Why it was not used |
|---|---|---|
| **TRELLIS / TRELLIS.2** | 3D model straight from an image (*image-to-3D*) | model weights are not on disk; the task in `PLAN.md` is still open |
| **TripoSR** | 3D model from an image | the weights were not downloaded |
| **Hunyuan3D** | 3D model from an image | only looked up, never run |

Instead, models are built in Blender from FLUX.2 images (see 1.4.2 and 3.4).

### 1.3 GPU working rule

On the author's computer (a 12 GB card), **ComfyUI and a local language model (Ollama) are never run at the same time** —
once it caused a graphics card out-of-memory error.

### 1.4 AI models and their exact settings

Everything below ran **locally** on the author's PC (RTX 3060 12 GB graphics card). Nothing was sent to cloud services.
The source of every number: the scripts in `tools/art/`, `tools/`, `hands/`, `src/apps/face_tracker.cpp`, and measured files in the
`resourcepacks/default/` pack. Values that cannot be confirmed are clearly marked.

#### 1.4.1 Pictures — ComfyUI 0.33.3 + FLUX.2 klein

ComfyUI runs as a local server (`127.0.0.1:8188`). Python scripts build the graph (workflow) in code and send it to ComfyUI —
there are no saved `.json` workflow files in the project. Loader nodes: the **ComfyUI-GGUF** extension (`UnetLoaderGGUF`, `CLIPLoaderGGUF`).

**Model files used:**

| Role | File | Size | Used for |
|---|---|---|---|
| Image model **FLUX.2 klein 4B** (GGUF Q8_0) | `diffusion_models/flux-2-klein-4b-Q8_0.gguf` | 4.3 GB | the first placeholder set: skill, rune, mastery, emote and ping icons, 50 item icons, 8 menu/loading screens, monsters and minions, front views of the 71 base champions |
| Image model **FLUX.2 klein 9B** (GGUF Q8_0) | `diffusion_models/flux-2-klein-9b-Q8_0.gguf` | 10.0 GB | the better set: champion icons and splash arts (85), terrain textures, leaf and bark "cards", all back and side views, own-champion pictures |
| Text encoder for 4B | `text_encoders/Qwen3-4B-Q8_0.gguf` (type `flux2`) | 4.3 GB | understanding the description (prompt) |
| Text encoder for 9B | `text_encoders/Qwen3-8B-Q8_0.gguf` (type `flux2`) | 8.7 GB | understanding the description (prompt) |
| VAE (both models) | `vae/flux2-vae.safetensors` | 0.3 GB | turning the hidden (latent) image into pixels |

**Sampler (KSampler) settings** — the same in every script except the number of steps:

| Setting | 4B (`gen_art.py`, `mob_art.py`, `gen_custom.py`) | 9B — image from text (`hq_art.py`) | 9B — image edit (`views_art.py`) |
|---|---|---|---|
| Sampler / scheduler | `euler` / `simple` | `euler` / `simple` | `euler` / `simple` |
| Steps | **9** | **12** | **8** (12 for own champions) |
| CFG | **1.0** | **1.0** | **1.0** |
| Denoise | 1.0 | 1.0 | 1.0 (the front view is given as `ReferenceLatent`, not img2img) |
| Empty start image | `EmptyLatentImage` | `EmptyLatentImage` | `EmptyFlux2LatentImage` |
| Seed | fixed: `crc32("<category>/<id>")` or `1000 + n` | fixed counters, e.g. icons `8000+i`, splash `9000+i`, textures `7000+i` | fixed counters, e.g. champion views `4100+i` |
| Batch | 1 | 1 (up to 4 retries on a GPU error) | 1 per sampler; several views in one job |

Fixed seeds mean that **the same script always gives the same picture** — the art can be reproduced.
Note: the author's own hand-made ComfyUI workflows have CFG 0.6 in their names (the author's test); the game's pictures were made with CFG 1.0.

**Resolutions by kind of picture:**

| Picture | Model | Generated → in the game | Post-processing |
|---|---|---|---|
| Champion — front view | 4B (71 base), 9B (own and extra champions) | 768×1024 → source for the 3D model | none (background cut out later in Blender) |
| Champion — back / side view (87 + 87) | 9B, **edit of the front view** | 768×1024 → source for the 3D model | none |
| Champion icon (85) | 9B | 768×768 → **256×256** | ImageMagick `-resize`, `-strip` |
| Splash art (85) | 9B | 832×1216 → **640×935** | `-resize`, 4096-colour palette |
| Skill icons (about 510) | 4B (own champions: 9B) | 512×512 → **96×96** | `-resize 96x96` |
| Item icons (50 painted) | 4B | 512×512 → 96×96 | `-resize` |
| Runes (21), masteries (42), damage sources (12) | 4B | 512 → 96×96 | `-resize` |
| Emotes (6) / pings (5) | 4B | 512 → 96 / 48 | `-resize` |
| Companions — animals (9) | 9B: side from text (1024×768), front and back as edits | source for 3D | none |
| Monsters (13) and minions (4) | 4B; back/side views and nation recolour: 9B (edit) | 768×1024 | none |
| Buildings (9 pictures) | 9B | 768×1024 | only a **colour reference** for the Blender models |
| Terrain textures (20 + 20 in the alternative pack) | 9B | 768×768 → **512×512** | "seamless" edge blending in numpy |
| Leaves, needles, bushes, grass, bark (5) | 9B | 768×768 → 1024 atlas | white background → transparency in Blender |
| Menu / loading screens (8) | 4B | 1216×832 | `-strip` |

**Example descriptions (prompts)** — shortened, from `tools/art/hq_art.py` and `views_art.py`:

```text
Champion icon (9B):
close portrait bust of {champion description}, strong rim light, dark painted background,
hand painted fantasy game art, rich detail, confident brush work, cinematic light,
Eastern fantasy world of the four elements, one original character, no text, no letters, no logo, no frame
negative: text, letters, watermark, signature, logo, frame

Back view (9B, edit of the front picture):
Show the same character from directly behind: back view, the whole body from head to feet,
the same clothes, colours, hair, armour and proportions ... plain flat white background
negative: text, watermark, several views, cropped, extra limbs
```

**NOT used:** LoRA (the folder is empty), ControlNet, IP-Adapter, PuLID, upscaling models (RealESRGAN, UltraSharp),
RMBG-1.4 / SAM background removal, GFPGAN, FLUX.1 dev / Kontext. The background is removed by the Blender script (filling the white background from the edges).

**Art that is NOT from AI:** about 700 of the 755 item icons and the 121 stat icons (drawn in Python with the PIL library),
the swamp and basalt textures (numpy noise), the game icon (a crop of the menu screen, PIL), the music (generated in C++).

#### 1.4.2 3D models — Blender (headless)

| Item | Value |
|---|---|
| Version | **Blender 5.2.3 LTS** (champions, units, big buildings) and **5.3.0** (newer models) — read from the `.glb` file headers |
| Start command | `blender -b --factory-startup -P tools/art/art_model_blender.py -- <job.json>` |
| Method | **from pictures, not generative 3D:** silhouette from the front view → body; depth from the side view; colour projected from the front / back / side views; baked into one texture atlas |
| Baking | Cycles engine, CPU by default (GPU OptiX/CUDA only with `EM_GPU=1`), 4–16 samples |
| Skeleton | champion: 20 bones (hips, spine, head, arms, legs); animals: 16; fountain spirits: 31 — weights computed by the script |
| Champion animations | 18 clips generated by code (no motion capture): `idle`, `walk`, `run`, `attack`, `attack2`, `crit`, `cast`, `dash`, `death`, `recall`, `ride`, `swim` and 6 emotes; **30 fps**; the cast pose depends on the element |
| Triangle counts | near model **16,000**, far model (`_lod`) **4,000**; companions 9,000 / 3,000 |
| Textures | one PNG atlas: champions **2048×2048**, far models 1024, small objects 512 |
| Buildings, rocks, trees | **procedural Blender shapes** (no AI); FLUX pictures only as a colour reference |
| "Shadow" skins (71) | no Blender: the texture inside the `.glb` is darkened with ImageMagick (`-modulate 55,70,90`) |
| Export | binary glTF (`.glb`), metres, Y axis up, one material, one UV map, extra attributes `_TEAM` (team colour) and `_GLOW` (glow) |
| Total in the pack | 409 files: 214 models, 124 far models, 71 skins; about 1.2 GB |

**NOT used:** "image → 3D" models (TRELLIS.2, TripoSR, Hunyuan3D): their weights were not downloaded or the models were never run.

#### 1.4.3 Voice and sound

| Tool / model | File / version | Used for | Settings |
|---|---|---|---|
| **Piper TTS** + voice `en_US-ryan-high` | `en_US-ryan-high.onnx` | English announcer (34 lines) | Piper defaults; 22,050 Hz mono; then normalisation and an "arena echo" (3 delayed copies: 70, 160, 270 ms) |
| **Chatterbox Multilingual** (Resemble AI) | model `ResembleAI/chatterbox` (3.0 GB), class `ChatterboxMultilingualTTS`, on the GPU | Polish announcer (the same 34 lines) | language `pl`; reference voice: the official `pl_m.flac` sample (male voice); **exaggeration 0.75** for shouts (first blood, kills, victory), **0.5** for the rest; **cfg_weight 0.4**; **temperature 0.7**; fixed seed; 44,100 Hz |
| **faster-whisper large-v3** | `Systran/faster-whisper-large-v3`, CPU, int8 | automatic check of the Polish announcer (speech → text → comparison) | `language="pl"`, `beam_size=5`; match threshold 0.97 — 34 of 34 lines matched |
| espeak-ng | `-v pl+m3 -s 138 -p 38` | the first Polish announcer; today only a fallback | — |
| **FL Studio 2026** (via Wine / Proton-CachyOS) | exact build number unknown | **72 effects**: emotes, companions, interface, pings, hits, death, 8 skill shapes × 5 elements | the `.flp` project is written by code (`flp.py`); instruments from FL templates: **808 Kick, 808 Clap, 808 HiHat, 808 Snare** + 5 **3x Osc** synths; tempo 120 BPM; element = pitch shift (water −5, earth −12, fire 0, air +7 semitones); command-line render `FL64.exe /R /Ewav`; then mono, silence trimmed, 44,100 Hz |
| **Python numpy / scipy** | `make_sounds.py` | the other sounds: own champions, monsters, statuses, world | 44,100 Hz, mono, 16-bit; filtered noise, pitch sweeps, echo |
| Music | `tools/make_default_pack.cpp` (C++) | `menu.wav` (24 s, 84 BPM), `match.wav` (32 s, 112 BPM) | 22,050 Hz, mono — placeholder, no AI |

All game sounds are **WAV, mono, 16-bit** files (325 files). Voice chat and voice control use **no AI**
(IMA ADPCM codec at 16 kHz; vowel recognition with an own LPC-formant algorithm).

#### 1.4.4 Translation — Ollama

| Model | Used for | Settings |
|---|---|---|
| **qwen3:14b** (9.3 GB) via Ollama (`127.0.0.1:11434`) | draft Polish translation of the whole game → `lang/pl.txt` (`tools/lang_fill.py`) | `temperature 0.2`, `think: false`, `num_ctx 8192`; batches of 6 texts; a 27-term glossary (e.g. *cooldown = czas odnowienia*); an answer is rejected if it changes numbers or `{}` placeholders |
| the same model | grammar proofreading (`tools/lang_proof.py`) | `temperature 0.1`, batches of 12 texts |

Result: 4 runs (5 Nov 2026) accepted 1,062 + 432 + 222 + 409 texts. The parts the model could not handle
were written by the code-writing AI assistant (marked "written by hand" in the file).

#### 1.4.5 Face and hand tracking

| Model | File | Input | How it runs |
|---|---|---|---|
| OpenSeeFace — face detection | `face_models/mnv3_detection_opt.onnx` | 224×224 | the `em_face` program (C++), **ONNX Runtime 1.29.0, CPU only**, 2 threads |
| OpenSeeFace — 68 face points | `face_models/lm_model1_opt.onnx` | 224×224 | as above; confidence < 0.5 = face lost |
| OpenSeeFace — gaze direction | `face_models/mnv3_gaze32_split_opt.onnx` | 32×32 (eye) | as above |
| MediaPipe Hand Landmarker | `hand_models/hand_landmarker.task` | camera 640×480 | `hands/em_hands.py`, MediaPipe 1.0.1 + OpenCV, CPU; 2 hands × 21 points; confidence thresholds 0.5 |
| MediaPipe Face Landmarker | `hand_models/face_landmarker.task` | as above | 1 face, with facial expressions (*blendshapes*) |

Licences: OpenSeeFace — BSD-2, MediaPipe — Apache 2.0 (the licence files are next to the models).

#### 1.4.6 Code-writing AI

| Model | Role | Number of replies | Period |
|---|---|---|---|
| **Claude Opus 5.5** (`claude-opus-5-5`) | main session: code, tools, documentation | 7,995 | 23 Oct – 28 Nov 2026 |
| **Claude Fable 5.2** | main session while the Opus limit was used up | 192 | 10 Nov – 13 Nov 2026 |
| Claude Opus 5.5 — sub-agents | parallel work in separate git branches | 31,086 | 9 Nov – 28 Nov 2026 |
| **Claude Sonnet 5.5** — sub-agents | parallel work, translations, checks | 4,792 | 29 Oct – 27 Nov 2026 |
| **Claude Haiku 5.5** — sub-agents | small tasks | 36 | 5 Nov – 25 Nov 2026 |

Environment: **Claude Code** run through **Agent Code** (a terminal interface built on the Claude Agent SDK).
The ideas and design decisions come from the author (markers [O] / [B: …]); the assistant's proposals are marked [AI].

#### 1.4.7 Installed but not used in the game

FLUX.1 dev and Kontext, ControlNet (canny, depth), IP-Adapter, PuLID, RMBG-1.4, SAM, GFPGAN, RealESRGAN, 4x-UltraSharp, RIFE,
AnimateDiff, SD 1.5, TRELLIS.2, TripoSR, Hunyuan3D, other speech synthesisers (Kokoro, Qwen3-TTS, CosyVoice, IndexTTS, GPT-SoVITS),
the Polish Piper voice `pl_PL-darkman-medium` (does not work with the installed Piper version), the other Ollama models.
They may be used in the future to improve the art and sounds.

**Could not be determined:** the exact FL Studio build number, the Chatterbox package version, and the measured frame rate of face and hand tracking.

---

## 2. Project description

### 2.1 What the game is about

**Elemental MOBA** is a **MOBA** (*multiplayer online battle arena*) game: two teams fight on a map with lanes,
towers, minions and a jungle; the team that destroys the enemy base wins.

The distinguishing feature of the game is **"bending"** — magical control of the elements.

| Element | Description |
|---|---|
| Elements | **fire, water, earth, air** + **non-bending** characters (weapon combat, no magic) |
| Sub-elements | water: ice, plants, blood, mud, steam · earth: lava, metal, armor · fire: blue fire, lightning, "combustion" (explosion) |
| Base mode | **5 vs 5**; there are also 3v3, 1v1, 2v2 modes and multi-team modes |
| Default teams | team A — **Fire Nation**, team B — **Earth Kingdom** |
| Draft | champion selection like in League of Legends (a ban phase exists, off by default) [B: LoL] |
| Champions | 73 built-in champions (test state) + custom champions from text files |
| Maps | 6 own maps (main one: *Elemental World*) + 13 map settings in the Smite style |
| Shop | no shop for real money; in a match there is an ordinary shop for gold [O] |

**Inspiration:** the universe of *Avatar: The Last Airbender*, *The Legend of Korra* and *Avatar: Seven Havens*.
The universe provides **only a theme** (elements, nations, spirits, animal companions). The default content of the game **does not use the
names of characters from the series** — champions have their own names (e.g. *Ember Monk*, *Frost Hunter*). Fan champions with real
names exist only in a separate, optional resource pack (off by default).

### 2.2 The character of the project

The author described the character of the project like this (28 Nov 2026):

> "An open source MOBA, with its own engine for self-hosting, and with solutions that help game development through
> the server, and very customizable; more than Minecraft, as far as that goes."
> *(„open source moba, z własnym silnikiem do własnego hostowania oraz z rozwiązaniami pomagającymi poprzez serwer
> gamedevelopment i bardzo customizable; bardziej niż minecraft, jeżeli o to chodzi”)*

And in the first plan file (23 Oct 2026, original in English):

> "no shop, everyone can privately host own game, full opensource philosophy and stance"

What this means in practice:

| Feature | What it means concretely | Origin |
|---|---|---|
| **Open source** | all code is public (GitHub: `Gyerchak/elemental-moba`), **MIT** license — anyone can read, change and use it | [O] (the MIT license was chosen by the assistant, the author accepted it) |
| **Own engine** | the game does not use a ready-made engine (Unity, Unreal, Godot). Simulation, network, 3D renderer, sound, interface — everything is written in **C++23** on low-level libraries (SDL3, ENet) | [O] |
| **Self-hosting** | any player can set up a server: on a local network (LAN) or on the internet; the server can run without a window, on a machine with no screen | [B: Minecraft] — "hosting a match or a server should be as simple as in Minecraft" |
| **Server that supports game creation** | the server itself sends players its content: custom champions, custom maps, the game version (numbers and rules), resource pack data, skins, custom emotes | [O] (sending skins like in Minecraft: [B: Minecraft]) |
| **In-game creators** | five creators: champions, maps, items, loadouts, units; they open inside the game window and as separate programs | [O] |
| **Highly configurable** | almost everything is an ordinary text file (details below) | [O] |

#### Why "more configurable than Minecraft"

This is a goal formulated by the author. The comparison concerns **changes without programming** — using only text files
and creators (Minecraft with Java mods of course allows more, but it requires programming).

| What can be changed | Minecraft (without Java mods) | Elemental MOBA |
|---|---|---|
| Graphics, sounds, models | resource packs | resource packs — **every** image, model, animation, sound, music track, menu screen, font [B: Minecraft] |
| Champions | — | `.champ` files (stats, 6 abilities, hit shapes, aspects, combos) + champion creator [O] |
| Game numbers | partly (e.g. game rules, data packs) | **every number** of every champion, ability, item, unit — in the version file `version.txt` [O] |
| Number notation | values | formulas: `570`, `+40`, `+30%`, `-20%`, `*1.5` — a change relative to the previous value [O] |
| Maps | generated / saved world | `.emap` files from the map creator (terrain, lanes, camps, towers, map rules) [O] |
| Whole rule systems | — | switching "systems": own, LoL style, Dota 2 style, Smite style — different hitboxes, stats, terrain heights, items, mechanics [O] + [B: LoL / Dota 2 / Smite] |
| Conditional changes | — | "patches" that work only on a given map, in a given mode, in a given system or for a single champion [O] |
| Moving to other computers | the player downloads a pack by hand or the server forces a resource pack | the server sends champions, maps, version, pack data, skins, emotes; the client saves the server's version as its own copy [O] |
| Control over what comes from where | — | the "Active values" list in the lobby shows every value, its level (game, map, version, mode, rules, patch) and what it overrode [O] |

The author (25 Oct 2026, original in English): *"literally everything should be adjustable and well easy for user modyfing files"*
— "literally everything should be adjustable and easy for the user to change in files".

#### Division of work

| Who | What they do |
|---|---|
| **Hubert (the author)** | ideas and game rules, the plan in successive rounds (`SPEC.md`, 47 sections, 756 items), decisions (what stays, what to change), game testing |
| **AI assistant (Claude Code)** | writing code according to the plan, proposing additions the engine needs (`ENGINE-EXTRAS.md`), scripts for temporary graphics and sounds |
| **Rule** | every line of code has a marker `[U-xx]` or `[X-xx]` — it is visible whether it comes from the author's plan or from an AI proposal |

### 2.3 Who it is for and why

| Audience | What the project offers |
|---|---|
| **Science club** | a ready, large project for learning: game engine, network programming, 3D graphics (Vulkan), sound, bot artificial intelligence, creator tools |
| **Students / programmers** | an example of modern C++23 in practice (modules, deterministic simulation, custom file formats, CI on three systems) |
| **Content creators** | creating champions, maps and graphics packs without programming — with creators and text files |
| **Players** | a free MOBA game with no shop for money, with their own servers |

Topics that can be learned from this project:

1. **Game engine** — a fixed simulation step separated from the frame rate; unit system; A* pathfinding.
2. **Networking** — authoritative server, UDP, client-side movement prediction, lag compensation, delta state snapshots.
3. **Graphics** — Vulkan through SDL3 GPU, GLSL → SPIR-V shaders, skeletal animation, image post-processing.
4. **Determinism** — integer mathematics, replays that store only player commands.
5. **Tools and automation** — generating content with scripts, building installers in GitHub Actions.

**The project is long-term.** The plan is developed in rounds (the last round: 27 Nov 2026, items U-727 … U-756 —
mostly not yet implemented). The order of further work set by the author: first champions,
then bots, tutorial, a bug and performance review, translation, and last of all code cleanup (chapter 13).

### 2.4 The most important unique features in brief

1. **Terrain that can be "bent"** [O] — the map is a grid of 512 × 512 cells; each cell has 32 bits (ground type,
   height from −2 to 6, fog of sight, sound, abilities, seismic sense and heat, wall, tree). Abilities
   raise and lower terrain and build walls with hit points and three states of destruction.
2. **Sky and time affect champion power** [O] — 1 minute of game = 12 hours of day; moon phases strengthen water magic,
   a comet strengthens fire, a solar eclipse temporarily switches power off, a conjunction of planets at minute 60 turns
   non-bending characters into benders.
3. **Senses instead of just a "fog of war"** [O] + [B: LoL] — seismic sense (waves in the ground), heat sense, sound waves
   outside the field of view, "ability fog"; vision depends on the champion's eyes, and there are scout hawks (an extension of the idea of
   "seeing underground" of a single LoL champion to a whole system).
4. **Hits according to body shape** [O] — a champion's hitbox has the shape of the body (shoulders, torso, tail) and moves with the animation;
   "1 pixel of ability on 1 pixel of body = hit"; attack range is measured from edge to edge.
5. **Resources depend on element and surroundings** [O] — water gathered from the surroundings (unlimited on ice), fire has fuel
   and rage, earth has no cost but casts slowly, air — no cost and fast; non-benders — ammunition / energy.
6. **No lifesteal and no healing in the base mode** [O] — only water magic can heal; this gives different gameplay than
   most MOBA games (LoL-style mechanics are available as a separate, switchable section).
7. **One engine, many rule systems** [O] + [B: LoL / Dota 2 / Smite] — the same game can run under its own rules,
   in the LoL, Dota 2 or Smite style (hitboxes, character turning, stats, heights, items) — a champion can be
   "moved" to other rules without changing its file.
8. **Body control** [O] — optional (off by default): facial expressions, hand gestures (fingers = ability keys),
   voice (vowels "a e o u i y" = abilities); a preview of what the camera sees was proposed by the assistant [AI].

---

## 3. System solutions and technologies

Every table has a **"What it means"** column — a simple explanation for a person from outside the games industry.

### 3.1 Language and build

| Element | Solution | What it means |
|---|---|---|
| Language | **C++23**, no compiler extensions, warnings `-Wall -Wextra -Wpedantic` [U-01][U-02] | the newest C++ standard; the code should work on any conforming compiler |
| Language features | `std::print`, `std::format`, `std::ranges`, `std::filesystem`, `constexpr` arrays | the modern standard library instead of old C functions |
| Build system | **CMake ≥ 3.28** + **Ninja** | one project description that builds all programs on every system |
| Compilers | **g++** or **clang++**; in CI: GCC (MSYS2 UCRT64) on Windows, LLVM clang++ on macOS, g++-15/14 on Ubuntu 24.04 | the same code compiles with three different compilers |
| Static libraries in the project | `em_core`, `em_game`, `em_net`, `em_ui`, `em_makers`, `em_render3d` | the engine is split into parts used by many programs |
| Code size | 252 C++ files in `src/` (about 90,000 lines with tools) + about 10,200 lines of Python | — |

Building:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

### 3.2 Libraries

| Library | Used for | What it means |
|---|---|---|
| **SDL3** (≥ 3.4) | window, keyboard and mouse, audio stream, file pickers, loading PNG and WAV, **SDL3 GPU API** [X-01][X-17] | a layer that hides the differences between Windows, Linux and macOS |
| **SDL3 GPU** on **Vulkan** | the only way of drawing 3D (the game will not start without a Vulkan driver) [U-214][U-496] | modern, fast access to the graphics card; the author required Vulkan instead of OpenGL |
| **Metal** (through SDL3 GPU) | macOS — shaders translated SPIR-V → MSL in CI | **untested** — the README warns that the game probably does not work on macOS |
| **SDL3_ttf** | real fonts (DejaVu Sans Mono, bundled) [U-250] | readable text in menus and the HUD |
| **ENet** | UDP networking with reliable and unreliable channels, compression [X-01][X-141] | fast client–server communication |
| **ONNX Runtime** (optional) | only the `em_face` program (face tracking) [U-551] | the game builds and runs without this library |
| **MediaPipe + OpenCV** (Python) | only the hand-tracking helper `hands/em_hands.py` [U-567] | installed separately with `pip`, not part of the game |
| System API | Winsock on Windows; POSIX sockets, `getifaddrs`, `sched_setaffinity` on Linux | e.g. pinning the voice process to the last processor cores |

**Own code instead of libraries** (a deliberate decision, fewer dependencies):

| What | Where |
|---|---|
| JSON reader | `core/json.hpp` |
| glTF / `.glb` model reader | `render3d/glb.cpp` |
| SHA-256, HMAC, PBKDF2 (login) | `net/accounts.cpp` |
| IMA ADPCM voice codec | `client/voice.cpp` |
| sound mixer | `client/` |
| unit system (ECS-style) | `game/world.*` |
| A* pathfinding | `game/mechanics/pathfind.*` |
| recognition of vowels from the microphone (LPC formants) | `client/sound_keys.*` |

Considered but **not used**: EnTT (replaced by the own unit system), the Opus codec (replaced by IMA ADPCM), OpenGL (removed — Vulkan only).

### 3.3 Graphics

| Element | Solution | What it means |
|---|---|---|
| Graphics interface | **Vulkan** through SDL3 GPU (macOS: Metal) | one device, one window |
| Shaders | **GLSL** → **SPIR-V** (`glslc`, script `tools/build_shaders.py`); the ready SPIR-V is stored in C++ headers [U-501] | no shader compiler is needed to build the game |
| 3D shaders | `mesh`, `skin` (animation on the graphics card, 4 bones per vertex), `terrain` (ground blending, animated water and lava), `sky`, `fx_sprite`, `fx_geom`, `fx_decal`, `fx_solid` | a separate program for each kind of object |
| Post-processing | `bright` → `blur` (*bloom* glow at 1/4 resolution) → `grade` (day and night tint, contrast, saturation, vignette, sharpening) [U-501][X-226] | a "cinematic" look of the image |
| Depth | reversed depth D32 float; MSAA 1× / 2× / 4× / 8× depending on quality | fewer drawing errors in the distance; smoother edges |
| Fog of war and night | a 512 × 512 light map multiplies the brightness of the ground and models | whatever the team cannot see is dark |
| Sky | sun, moon phase, stars, eclipse, five planets in a row, comet [U-645] | events in the sky are visible because they affect the game |
| Cameras | classic (orthographic, tilt 51.7°) [B: LoL], rotatable, over-the-shoulder [B: Smite], first-person, free (director / spectator) [U-174][U-552][U-637] | the same 3D world in every camera |
| Quality levels | 0 Low … 3 Ultra (MSAA, anisotropic filtering, LOD) + a separate **Effects** panel [U-502][X-228] | the game also runs on weaker hardware |
| Loading | models loaded in 3 threads, uploaded to the GPU in batches (12 ms per frame) [U-669]; every GPU memory allocation is checked [U-670] | no crash when the card runs out of memory |
| Performance (measured, RTX 3060, 1080p) | 150 animated characters + 5,000 trees + 1,872 rocks ≈ 1.1–3.0 ms per frame at MSAA 4× | target: 240 frames per second (4.17 ms) |
| Shadows | the shadow map is described in `docs/RENDER3D.md` as "the next step" | **not implemented yet** |

The order of drawing one frame:

1. **Copying data** to the card: object positions, bone matrices, changed terrain fragments, the light map.
2. **3D pass:** sky → terrain → static models (drawn in groups, *instancing*) → animated models →
   effect solids → transparent effects (ground marks, effects from the farthest, particles last).
3. **Post-processing** of the 3D image (bloom, color correction).
4. **HUD and menus** drawn on top, in 2D — always sharp, without effects.

### 3.4 Models and animations

| Element | Solution | What it means |
|---|---|---|
| Format | **`.glb`** (binary glTF 2.0) [U-667] | an open standard; the file can be opened in Blender |
| What is in 3D | **everything standing on the map**: champions, minions, monsters, companions, buildings, shops, trees, bushes, rocks, ability walls, volcano, portal, runes, totems (*wards*), courier, hawk | 2D is only in the HUD and menus |
| Number of models | **409** `.glb` files in the default pack (124 of them are simplified `_lod` versions) | — |
| Model rules | Y axis up, meters, center of the base at the origin, front = +Z, **one mesh, one texture (atlas)**; optional attributes `_TEAM` (team color) and `_GLOW` (glow) | a simple, predictable format for creators |
| Animation | **skeletal**: one skeleton (≤ 256 bones), named clips (`idle`, `walk`, `run`, `attack`, `crit`, `cast`, `dash`, `death`, `recall`, `swim`, emotes, abilities, `form_*`) [U-597][U-665] | body movement is computed from bones, not from ready-made pictures |
| Playback | sampling at draw time (*slerp* interpolation), smooth 0.15 s transition when the clip changes; the attack hit lands at 42% of the clip [X-297] | smooth animation at any frame rate |
| Walking | step speed matched to the distance actually travelled [U-675] | feet do not "slide" |
| LOD | `<id>_lod.glb` (about 4k triangles, half-size texture) for small objects on screen; never in Ultra | less work for the graphics card |
| Skins | `<champion>__<skin>.glb` (recolored atlas) + images in `champions/<id>/skins/<skin>/`; the server passes the skin on to other players [U-200][X-144] [B: Minecraft] | a player can have their own champion look |
| Effects | particles (flames, sparks, smoke), ribbons and trails, ground marks exactly in the shape of the hit, solids (ice spikes, boulders) | effects show the real hitbox of the ability |

**How a champion model is made** (everything temporary):

1. **2D images** from ComfyUI (FLUX.2 klein): the champion from the front, back and side (87 each), icon and splash (71 each).
2. The back and side views are an **edit of the front view** — so that the back is not a mirror image of the front.
3. **Blender** (`art_models.py`): cuts out the silhouette from the image, "inflates" it into a closed solid (depth from the side view),
   paints it from three views, adds a skeleton and a spell-casting style that depends on the element → `<id>.glb` + `<id>_lod.glb`.
4. `install_art.py` copies the icon (128 × 128) and splash (400 × 585) into the resource pack.

Earlier (until mid-November 2026) the game used pseudo-3D: sprite sheets in 8 directions. They were **removed**
and replaced with real 3D at the author's request: *"models shouldnt be like changable pictures but 3d model + programmed movments"*.

### 3.5 Sound

| Element | Solution | What it means |
|---|---|---|
| Format | **WAV** (loaded through SDL) | older documentation mentions `.ogg`, but the code reads only WAV |
| Mixer | own software mixer on an SDL3 stream; categories with separate volume, soft limiter, music ducking, smooth looping [U-201][X-18][X-201] | sounds do not clip when the game plays many at once |
| Announcer | English (Piper), Polish (Chatterbox); the voice language can follow the text language or be set separately [U-239][U-512] | — |
| Number of files | 323 WAV sounds + 2 music tracks in the default pack | all temporary |
| Sound as a mechanic | whatever is outside the field of view but within hearing range is shown as sound waves [O] | sound carries information in gameplay |
| **Voice chat** | 16 kHz mono, **IMA ADPCM** codec (4:1, about 64 kbit/s), 40 ms packets, UDP; separate process `em_voice`; the server only relays the voice and records nothing [X-23][X-284][U-553][U-554] | team and "nearby" (*proximity*) voice chat |

### 3.6 Network

| Element | Solution | What it means |
|---|---|---|
| Model | **authoritative server**: clients send only commands, the server computes the result and validates every command (range, cooldown, resource) [X-01][X-24][U-211] | makes cheating harder — the client does not decide the outcome |
| Simulation step | **128 Hz** (128 steps per second), independent of the frame rate [U-102][X-05] | the same game precision at any smoothness of the picture |
| Mathematics | **integers**: positions in sub-units (1 unit = 256 sub-units, "Q24.8" format), HP in hundredths, percentages as integers; floating-point numbers only in drawing [X-04] | the result is identical on every computer |
| Determinism | the same random seed + the same commands = the same state hash (`state_hash()`) [U-592] | the basis of replays and tests |
| Transport | **ENet over UDP**, port **7777**; voice on port 7778 | — |
| State snapshots | every 2 steps = **64 Hz** (`snap_div=2`; `--snap-div 1` = 128 Hz) [X-93]; since protocol 35 **only the changes** since the last snapshot acknowledged by the client are sent [U-572] | less data on the network |
| Snapshot contents | only numbers and results; all graphics computed on the client [U-211]; the server decides who sees what (fog of war) | the opponent cannot be "spied on" from the data |
| Client | separate network thread every 1 ms [X-125]; prediction of the own champion's movement [X-02]; lag compensation — abilities start half a ping earlier (max 100 ms) [X-03][X-283] | the game responds quickly despite network delay |
| Lobby | the lobby owner chooses the map, systems, mode; invitation link `em-join://host:port` [U-422][X-194] | — |
| Matchmaking | queue on dedicated servers (`queue_min` players → random teams) [U-423]; acceptance of a found match [U-623] [B: LoL] | — |
| Ranking | hidden Elo (MMR, start 1200), visible LP points, ranks Iron … Master; team balance by skill [U-276][X-139] [B: LoL] | ranking is separate for every server; can be disabled (`ranked=0`) |
| Accounts | optional (`registration=1`); SCRAM-SHA-256-style login: the password is **never sent**, the server stores only the salt, iteration count and key [U-103][U-182][U-374] | secure login without sending the password |
| Content over the network | the server sends custom champions, `.emap` maps, version files (with an identifier from a checksum) [B: Europa Universalis 4], pack data, skins, emotes [U-277][U-374][U-375][U-525] | the player does not have to install anything by hand |
| Replays | `.emr` files: match settings, players, random seed, **all commands**, checksums; played back by running the engine again (about 1.5 KB per minute) [X-19] | a replay is very small because it does not record the picture |
| Spectators | `--spectate`, view of a chosen team, director (F9), video recording through ffmpeg (F10) [X-20][U-549][U-587] | — |
| Public address | the server checks its own public address by itself (STUN query) [X-276] | easier hosting on the internet |

### 3.7 Platforms and installers

| System | Package | How it is built |
|---|---|---|
| Windows 10 / 11 | `elemental-moba-setup-<version>.exe` (Start menu, desktop icon, server and creators, uninstaller; unsigned) | Inno Setup (`install/windows/elemental-moba.iss`), CI on `windows-latest` with MSYS2 |
| macOS (Apple Silicon) | `elemental-moba-<version>-macos.dmg` | `install/macos/make_app.sh`, CI on `macos-latest` |
| Linux x86-64 | `…-x86_64.AppImage` (single file) and `…-linux-x86_64.tar.gz` with `install.sh` / `uninstall.sh` | `install/linux/make_packages.sh`, CI on Ubuntu 24.04 |
| From source | `install/linux.sh` (Arch/CachyOS, Debian/Ubuntu, Fedora, openSUSE), `install/macos.sh` (Homebrew), `install/windows.ps1` (MSYS2) [U-499] | one script per system |
| USB stick | `tools/make_bundle.sh <folder>` — game, programs, installers, checksums | [U-526] |

| Element | Description |
|---|---|
| **CI (GitHub Actions)** | `.github/workflows/build.yml`: on every push to `main` it builds Windows, macOS and Linux; on a `v*` tag it attaches three installers to the release (*Release*) [X-258][U-593] |
| Version number | `0.<network protocol>.<number of commits>` (script `install/version.sh`) — that is why CI fetches the whole git history |
| Read-only installation | a game installed in `/opt`, as an AppImage or `.app`, copies its files once per version into the user's folder so that settings, replays and custom champions can be saved |
| **Status** | the installers are built automatically by CI, but **have not yet been checked manually** by a human (PLAN M33/M35); the macOS version is untested |

### 3.8 Helper tools in C++ and Python

**C++ tools** (built together with the game):

| Tool | Used for | What it means |
|---|---|---|
| `sim_run` | a bot match without a window; result every minute; `--profile` (time of each part of the simulation), `--hash` (determinism check) [X-21][X-147] | a quick test of balance and performance |
| `fuzz_templates` | builds random champions from ability templates and checks that nothing breaks (slow steps, wrong positions, HP, stuck states) [U-592] | automatic bug hunting |
| `dump_content` | prints and checks content: `--check-champ <file>`, `--check-version <name>`, `--interactions`, `--stat-systems`, `--audit`, `--check-icons` [X-187] | checking a file without running the game |
| `make_default_pack` | creates the temporary default resource pack [U-197] | — |
| `map_preview` | the map as an image (1 pixel = 1 cell) | — |
| `sky_timeline` | a table of day, night, moon and events from 0:00 to 66:00 | — |
| `em_view3d` | the 3D renderer alone: terrain, buildings, champions; `--check` verifies every `.glb` model (meters, placement, animation looping…) [U-667] | model quality control |

**Python tools:**

| Script | Used for |
|---|---|
| `tools/build_shaders.py` | GLSL → SPIR-V → C++ headers (`--msl` for macOS) |
| `tools/pack_index.py` | resource pack index `manifest.json`, `README.txt`, pack check, "where each file comes from" [U-698][X-303] |
| `tools/lang_fill.py`, `tools/lang_proof.py` | draft translation and proofreading of the Polish language file with a local model (Ollama) [U-508][U-512] |
| `debug/automated/skill_audit.py` | looks for abilities whose numbers do not match the description [U-508] |
| `tools/make_icons.py` | installer icons |
| `tools/items/dota_items.py` | generates a Dota 2-style item set as the game's **own** items (own names, rescaled numbers) [U-656] |
| `tools/art/*.py` | graphics, models and sounds — chapter 1 |
| `hands/em_hands.py` | hand and face tracking (MediaPipe); outputs only numbers, never images [U-567][U-704] |

---

## 4. Engine structure — list of elements

### 4.1 Architecture diagram

```
  PLAYER'S COMPUTER (client: elemental_moba)              SERVER (em_server or elemental_moba --server)
 +--------------------------------------------+         +---------------------------------------------+
 |  input: keyboard, mouse                    |         |  net/  server.cpp  — fixed 128 Hz step      |
 |  (optional: em_face, em_hands.py,          |         |        server_lobby — lobby, draft, queue   |
 |   vowel recognition)                       |         |        server_match — snapshots, pause      |
 |            |                               |         |        server_replay — replays, spectators  |
 |            v                               | command |        ranking, accounts, server_config     |
 |  client/  screens, HUD, shop, settings  ---+-------->|                 |                           |
 |           net_client (1 ms thread)         |         |                 v                           |
 |            ^                               |  (UDP)  |  game/  World — simulation (integers)       |
 |            |                               |         |         champions, abilities, mechanics,    |
 |            |       state snapshots 64 Hz   |<--------+         units, bots, versions, packs        |
 |            |       (changes only)          |         |                 |                           |
 |            v                               |         |                 v                           |
 |  render3d/ 3D renderer (SDL3 GPU, Vulkan)  |         |  core/  512x512 grid, 32-bit cell,          |
 |  postfx    bloom, color correction         |         |         elements, stats, sky clock          |
 |  audio     mixer, announcer                |         |  map/   terrain generators                  |
 +--------------------------------------------+         +---------------------------------------------+
        ^                                                         |
        |      server content: custom champions, maps,            |
        +------ game version, pack data, skins, emotes <----------+

  em_voice (client)  <====== voice, UDP port 7778 ======>  em_voice (server — relay only)
```

The most important rules:

1. **The server computes, the client draws.** The simulation (`game/`, `core/`, `map/`) is shared by the server and the practice mode.
2. **The client sends only commands** (move, attack, ability), the server sends back only numbers.
3. **All visual effects** (models, particles, sounds) are created on the client from those numbers.
4. **Voice and face / hand tracking run in separate processes** so they do not slow the game down.

### 4.2 Modules of the `src/` directory

| Module | Lines of code | What it contains | Key files |
|---|---|---|---|
| `src/core/` | 5,210 | deterministic "building blocks": mostly `constexpr` data and integer mathematics | `cell.hpp` (32-bit map cell), `grid.hpp` (512 × 512 grid), `world_clock.hpp` (day, moon, events), `sky_effects.hpp`, `elements.hpp` (elements and what blocks what), `stats.hpp`, `status.hpp` (crowd-control effects), `hitbox.hpp`, `numbers.hpp` (number formulas `+30%`, `*1.5`), `json.hpp` |
| `src/map/` | 805 | terrain generators (deterministic noise) | `default_map.cpp` (Elemental World), `twisted_grove.cpp` (Foggy Swamp), `mode_maps.cpp` (Seal Ring, Howling Gorge, Ember Pit, Crescent Hollow), `places.cpp` (swamps, volcanoes) |
| `src/game/` | 38,363 | simulation and all game content | `world.hpp/.cpp` (world, units, commands, fixed step, `state_hash()`), `content.hpp` (ability and champion definitions), `champions/` (73 built-in champions, `custom.cpp` — the `.champ` file reader), `skills/`, `mechanics/` (combat, casting, effects, movement, paths, vision, senses, resources, economy; **sections by origin**: `lol*.cpp`, `dota*.cpp`, `smite*.cpp`, own `bending_cc.cpp`), `mobs/` (minions, jungle, towers, objectives), `match/` (maps, modes, rules, settings order), `loadout/` (runes, masteries, aspects), `ai/` (bots), `versions.cpp`, `packs.cpp` |
| `src/net/` | 4,651 | network with an authoritative server | `protocol.hpp` (messages, snapshots), `server.cpp`, `server_lobby.cpp`, `server_match.cpp`, `server_replay.cpp`, `ranking.*`, `accounts.*`, `server_config.*` |
| `src/client/` | 23,676 | the player's program: screens, HUD, input, sound, settings, packs | `app.cpp` (window, main loop), `game_view.cpp`, `world3d.cpp`, `hud.cpp`, `item_browser.cpp` (shop), `camera3d.cpp`, `net_client.cpp`, `postfx.cpp`, `resources.cpp` (looking up files in packs), `locale.cpp` (translations), `settings.cpp`, `face_track.cpp`, `hand_gestures.cpp`, `sound_keys.cpp`, `voice_link.cpp`; `screens/` (menu, multiplayer, champion select, game setup, options, post-match screen, friends) |
| `src/render3d/` | 7,825 | the only 3D renderer (SDL3 GPU) | `renderer.*` (pipelines, data upload, asynchronous model loading, protection against running out of GPU memory), `glb.cpp` (own glTF reader), `anim.*` (skeletal animation), `terrain.*` (terrain in 16 × 16 chunks), `camera.*` (5 cameras), `effects.*` (ability effects), `shaders/` |
| `src/apps/` | 7,173 | separate programs | five creators, `server_app.cpp`, `face_tracker.cpp`, `voice_app.cpp`, `main_maker.cpp` |
| `src/main.cpp` | 140 | entry point of the game `elemental_moba` (client + `--server`) | — |

Other engine features:

| Feature | Description |
|---|---|
| Unit system | own, simple (vectors of units and effects + an id → index map); one 5v5 match step ≈ 0.8 ms [X-83] |
| Unit types | champions, minions, towers, inhibitors, nexus ("Nation Shrine"), monsters, bosses, companions, couriers, wards, summons |
| Pathfinding | A* on a 512 × 512 grid (8 directions, path smoothing), a clearance map for body size, a limit of 15,000 cells per step [X-09][X-148][X-162] |
| Performance guards | `logs/slow_ticks.txt` (step > 50 ms), `logs/slow_frames.txt` (frame > 200 ms) [X-211] |

### 4.3 Programs built from the project

| Program | Used for |
|---|---|
| `elemental_moba` | **the game**: menu, practice with bots, joining a game, hosting a match; with `--server` — a server without a window |
| `em_server` | **server only**, with a window of all settings (saved in `server.cfg`) or without a window (`--nogui`) [U-511] |
| `em_champion_maker` | champion creator (also inside the game window) |
| `em_map_maker` | map creator |
| `em_item_maker` | item creator |
| `em_loadout_maker` | loadout creator (keystones, trees, shards, classic runes, masteries) — writes lines in the game version |
| `em_unit_maker` | unit creator (minions, structures, monsters) — writes lines in the game version |
| `em_view3d` | 3D renderer viewer and model checker |
| `em_face` | face tracking (only when ONNX Runtime is found) [U-551] |
| `em_voice` | voice chat (client side and server side) [U-553][U-554] |
| `sim_run`, `fuzz_templates`, `dump_content`, `make_default_pack`, `map_preview`, `sky_timeline` | tools (section 3.8) |

The creators are described in separate documentation: [creators/README.md](creators/README.md).

### 4.4 Launch options (command line)

| Option | Effect |
|---|---|
| `--windowed`, `--size` | window instead of full screen, window size |
| `--server` | dedicated server without a window |
| `--port N` | server port (default 7777) |
| `--tick N` | simulation steps per second (default 128) |
| `--snap-div N` | a snapshot every N steps (default 2 = 64 Hz) |
| `--pick-seconds N` | champion selection time (0 = no limit) |
| `--unranked`, `--no-matchmaking` | no ranking, no queue |
| `--version <name>` | game version (a folder in `versions/`) |
| `--map`, `--queue`, `--queue-min`, `--start-min`, `--first-wave` | map, queue, minimum number of players, start time, first minion wave |
| `--join`, `--name` | join a server, player name |
| `--practice`, `--practice-map` | practice, practice map |
| `--practice-with <file.champ>` | practice with the given champion (used by the creator's "Test in practice" button) |
| `--spectate`, `--replay` | spectator mode, replay playback |
| `--lang`, `--quality`, `--effects` | language, graphics quality, effects level |
| `--autotest N`, `--champ N`, `--shot`, `--shots`, `--manual`, `--no-start`, `--wait` | automatic tests and screenshots |

Examples:

```sh
./build/elemental_moba                        # game menu
./build/em_server --nogui --port 7777         # server without a window
./build/elemental_moba --server --port 7777   # the same from the game program (also reads server.cfg)
SDL_VIDEO_DRIVER=offscreen ./build/elemental_moba --autotest 40 --shot shot.bmp --champ 0   # test without a screen
```

The game finds the `resourcepacks/` and `lang/` folders by itself (in the current folder, next to the program, or 1–2 folders up) [X-129].

---

## 5. Game files — types, locations and manual editing

General rule: **the game's content is data, not code.** Mechanics are in the engine; champions, versions, maps, packs and settings
are files that can be opened with an ordinary text editor (except graphics, models and sounds).

### 5.1 File table

| File / extension | Where | What it contains | Text? | Manual editing |
|---|---|---|---|---|
| `.champ` | `custom_champions/`; from the server: `custom_champions/_server/`; in a pack: `resourcepacks/<pack>/champions_data/` | one custom champion: values only (stats, abilities P W E R T Y, own Q/F/G, aspects, combos, model keys) | yes (`key = value`, `#` comment) | **yes** — text editor or champion creator; check: `dump_content --check-champ` |
| `version.txt` | `versions/<name>/` | game version: description, `base = official-0.1`, number changes (`champion.`, `skill.`, `item.`, `setup.`, `aspect.`, `unit.`), `rule.` rules, `allow.` lists, `map.<id>.` map settings, `mods`, `resource_pack`, `[patch …]` blocks | yes | **yes** — a single error rejects the whole version (the official numbers remain) |
| `patches/*.txt` | `versions/<name>/patches/` | a patch as a separate file (conditions `when.map`, `when.mode`, `when.systems`, `when.champion`) | yes | **yes** |
| `pack/` | `versions/<name>/pack/` | graphics and sounds used only in this version (e.g. item icons of the `lol-mod` version) | folders of files | yes — replacing files |
| `pack.txt` | `resourcepacks/<pack>/` | name, description, kind (`full`, `textures`, `models`, `sounds`, `music`, `skins`, `map`, `sample`, `champions`), author, `loadout = …` lines | yes | **yes** |
| `manifest.json` | `resourcepacks/<pack>/` | a list of every pack file: id, kind, path, size, BLAKE2b hash, variants, data, loadouts | JSON | **no** — generated by `tools/pack_index.py` (run after every pack change) |
| `README.txt` | every pack | what lies where + notes by the pack author | yes | yes (notes below the marked line are preserved during generation) |
| `data/*.txt`, `data/*.json` | `resourcepacks/<pack>/data/` | version lines and patches carried by the pack (work only when the pack is a lobby pack) | yes | **yes** |
| pack folders | `resourcepacks/<pack>/` | `champions/`, `models3d/`, `textures/`, `icons/`, `screens/`, `sounds/`, `music/`, `fonts/`, `emotes/`, `fx/`; variants `<file>_01`, `_02` | binary files | yes — replacing any file |
| `.glb` | `resourcepacks/<pack>/models3d/` | 3D model (binary glTF): mesh, atlas, skeleton, animation clips; `_lod` = far version; `<champion>__<skin>` = skin | binary | in Blender / the champion creator; check: `em_view3d --check` |
| `.png` | packs | icons, splashes, textures, screens, emotes | binary | image editor |
| `.wav` | packs (`sounds/`, `music/`), `custom_emotes/` | sounds, music, announcer (folders `en/`, `pl/`) | binary | sound editor |
| `.emap` | `custom_maps/<id>.emap` | custom map: header `EMAP1`, settings as lines of text, then terrain cells (binary, run-length encoding) | **mixed** | header — yes; terrain — only in the map creator |
| `.emr` | `replays/` | replay: `EMR1`, version, map, seed, commands, checksums | binary | no |
| `.emh` | `replays/` | match history entry (`EMH1`): players, stats | binary | no |
| `settings.cfg` | game folder (private, outside git) | all player settings: name, language, keys, camera, graphics, sound, face/hands/voice, game setups | yes (`key=value`) | **yes** — deleting the file restores the default settings; contains the player's private key — **do not share** |
| `server.cfg` | game folder (outside git) | all server settings (for `em_server` and `elemental_moba --server`) | yes (`key=value`) | **yes** — or the `em_server` window |
| `lang/<code>.txt` | `lang/pl.txt` (9,115 lines) | translation: every line `English text=translation` | yes | **yes** — the right side; a missing line = English text |
| `custom_emotes/<name>/` | `custom_emotes/` | custom emote: `emote.png` (≤ 256 × 256 px, ≤ 96 KB) + optional `sound.wav` (≤ 256 KB, about 4 s) | files | **yes** |
| `SERVER.txt` | main folder | address of the public test server | yes | yes |
| `server_data/` | game folder (outside git) | `ratings*.txt` (MMR / LP), `accounts_<port>.txt` (salt, iterations, key — not the password) | yes | not recommended |
| `logs/` | game folder | `server.log`, `slow_ticks.txt`, `slow_frames.txt`, tool logs | yes | no (read only) |
| `.onnx`, `.task` | `face_models/`, `hand_models/` | face and hand tracking models (external, with licenses) | binary | no |
| `.flp` | created temporarily by `tools/art/fl_make_sounds.py` (not stored in the repository) | FL Studio projects for sounds | binary | in FL Studio |
| `CMakeLists.txt` | main folder | build description | yes | for programmers |
| `.github/workflows/build.yml` | repository | CI (YAML) | yes | for programmers |
| `install/game-files.txt` | `install/` | list of files needed by the installed game | yes | for programmers |
| `SPEC.md`, `ENGINE-EXTRAS.md`, `OPEN-QUESTIONS.md`, `PLAN.md` | main folder | the author's plan, AI additions, open questions, milestones | yes (Markdown) | project documents |
| `zrodla/` | repository (private, outside git) | original files with the author's ideas — copied, never edited | yes | no |

Older technical documents (in English) describe selected files in more detail:
[../champion-file.md](../champion-file.md) (the `.champ` file), [../making-a-pack.md](../making-a-pack.md) (resource packs),
[../game-setup.md](../game-setup.md) (versions, patches, settings order), [../own-champions.md](../own-champions.md),
[../RENDER3D.md](../RENDER3D.md) (model format).

### 5.2 Examples of files for manual editing

#### A custom champion — `custom_champions/example.champ` (the whole file)

```ini
# Own champion. Copy this file, change it, then enable it in Menu → Own champions.
# Every error = the file is skipped (the reason is shown in the menu).
base = Ember Monk          # copy everything from this champion
name = Ash Monk            # new, unique name
hp = 560                   # health
attack = 55
move_speed = 340
attack_range = 470         # edge to edge
colour = cc7733
w = Lava Pool              # any existing ability, by name
y = Volcano                # Y = ultimate ability (from level 6)
```

(The comments are in English in the actual file.)

A fragment of a more elaborate champion (`custom_champions/cinder_ronin.champ`) — an ability from the `@cone` template:

```ini
w = @cone                  # a fan of fire from the sword; the tip burns the strongest
w.name = Ember Fan
w.sub = Fire
w.dmg = 70                 # damage
w.dmg_rank = 35            # + damage per rank
w.ad = 70                  # + 70% of attack
w.range = 330
w.width = 280
w.cd_ms = 7000             # cooldown 7 s
w.cc = Burn                # effect: burning
w.cc_ms = 2000
w.sweet_pct = 30           # "sweet spot" (the tip) hits 30% harder
```

Number notation works the same way everywhere (champions, versions):

| Notation | Meaning |
|---|---|
| `570` | set the value |
| `+40` / `-40` | add / subtract |
| `+30%` / `-20%` | 30% more / 20% less than the previous value |
| `150%` | 150% of the previous value |
| `*1.5` | multiply |

#### A resource pack — folder layout

```
resourcepacks/my_pack/
  pack.txt                       name, description, kind, author
  README.txt                     what lies where (generated by tools/pack_index.py --readme)
  manifest.json                  list of files (generated by tools/pack_index.py)
  champions/
    ember_monk/
      base/icon.png              champion icon (128 x 128)
      base/splash.png            large image (400 x 585)
      skins/comet/icon.png       skin "comet"
      skins/comet/splash.png
  models3d/
    ember_monk.glb               champion model
    ember_monk_lod.glb           far version
    ember_monk__comet.glb        skin model (two underscores)
  textures/grass.png             ground
  textures/grass_01.png          numbered variant
  icons/skills/  icons/items/  icons/stats/
  screens/                       menu, loading, victory, defeat
  sounds/fx/  sounds/ui/  sounds/world/  sounds/champions/<id>/  sounds/pl/  sounds/en/
  music/menu.wav  music/match.wav
  fonts/
  emotes/<name>/emote.png
  data/*.txt  data/*.json        (optional) numbers and rules of the pack
  champions_data/<id>.champ      (optional) champions carried by the pack
```

A pack **does not have to be complete** — whatever is missing, the game takes from the next pack (section 5.3).

Example `pack.txt` (`resourcepacks/autumn_realm/pack.txt`):

```ini
name = Autumn Realm
description = The whole map in autumn colours. Any file of the default pack can be replaced here.
kind = textures
```

#### A game version — `versions/<name>/version.txt`

The whole file `versions/dota-6.88/version.txt` — a game with Dota 2-style rules from the 6.88 era:

```ini
description = Dota-like 6.88: one river pit, side shops, team courier, Attribute Bonus, old runes and gold
base = official-0.1

allow.dota = 1
rule.dota.era = 688
```

A fragment of `versions/balance-test/version.txt` — number changes:

```ini
description = Small balance test: Ember Monk tougher and faster, Fire Bolt weaker, ...
base = official-0.1

champion.Ember Monk.hp = 570            # officially 540
champion.Ember Monk.move_speed = 345    # officially 335
skill.Fire Bolt.damage = 70             # officially 80
skill.Fire Bolt.cooldown_ms = 6000      # officially 5000
setup.mastery.Sparks.value = +20%       # a change in the mastery system
```

A patch (a fragment of `versions/patch-test/version.txt`) — works only on one map in one mode:

```ini
[patch Swamp altars]
when.map = foggy_swamp
when.mode = twin_altars
champion.Ember Monk.hp = -5%
rule.crit_damage = 160
```

Ready-made versions in the `versions/` folder: `balance-test`, `lol-mod`, `patch-test`, `dota-6.88`, `dota-7.07`, `dota-7.23`,
`dota-7.33`, `smite-season-4`, `smite-year-12` (described in chapter 6.2).

#### Server settings — `server.cfg` (fragment)

```ini
# Elemental MOBA server settings. Used by em_server and by elemental_moba --server.
name=elemental-moba server
motd=Welcome!
version=official-0.1
port=7777
tick_hz=128                  # simulation steps per second
snap_div=2                   # a snapshot every 2 steps = 64 Hz
pick_seconds=90              # champion selection time
registration=0               # player accounts off
ranked=1                     # ranking on
matchmaking=1
allow_custom_champions=1     # the server accepts and distributes custom champions
allow_own_emotes=1           # players' own emotes
queue_min=2                  # minimum number of players in the queue
```

Additional rules and packs lines (an example from `docs/game-setup.md`):

```ini
rules = rule.crit_damage 200; allow.denies 0
packs = autumn_realm         # lobby packs
lobby_versions = 1           # the lobby owner can change the game version
```

(Server IP addresses and passwords are not given in the documentation.)

#### Translation — `lang/pl.txt` (fragment)

```ini
# Polski. Każda linia: tekst angielski=tekst polski. Skopiuj ten plik jako lang/<kod>.txt, aby dodać język.
# Brakująca linia = zostaje tekst angielski.
Add server=Dodaj serwer
ALIGNMENT=KONIUNKCJA
Attack range=Zasięg ataku
Attack speed=Szybkość ataku
BAN PHASE — choose a champion to ban=FAZA BANÓW — wybierz bohatera do zbanowania
```

(The two comment lines say: "Polish. Every line: English text=Polish text. Copy this file as lang/<code>.txt to add a language. A missing line = the English text remains.")

The left side (the English text) is the **key** — it must not be changed. Only the right side is translated.

#### A custom emote — `custom_emotes/`

```
custom_emotes/
  example_wave/
    emote.png        PNG, max. 256 x 256 pixels and 96 KB
    sound.wav        optional, max. 256 KB (played for about 4 s)
```

1. The first 4 folders (alphabetically) go into the emote wheel, next to the 6 official emotes.
2. Emotes are sent after the champion is confirmed.
3. Other players see them only when the server allows it (`allow_own_emotes=1`) **and** when they have themselves turned on
   "Show other players' own emotes" in the options.
4. Official emotes are changed with a resource pack: `resourcepacks/<pack>/emotes/<name>/emote.png`.

### 5.3 Pack loading order and overriding

It works **like in Minecraft** [B: Minecraft]: for the same file, **the first pack** that has it **wins**.

| Order | From where | Who chooses |
|---|---|---|
| 1 | **my packs**, in my order | the player (Options → Graphics or step 3 in the lobby tab "Game loadout") |
| 2 | **lobby packs** (the ones the player does not have are skipped by the game) | the lobby owner / server (`packs = …`) |
| 3 | **the game version's pack** (`versions/<name>/pack/`) and the pack named by the version (`resource_pack = …`) | the game version |
| 4 | **the map pack** (`resourcepacks/map_<map id>/`) | the map |
| 5 | **default** (`resourcepacks/default/`) | always last |

Checking where each file comes from:

- in the game: the "Where each file comes from" button in step 3 of the lobby;
- in a terminal: `python3 tools/pack_index.py --sources my_pack,autumn_realm --map foggy_swamp`.

Packs in the repository:

| Pack | What it contains |
|---|---|
| `default/` | all the temporary graphics, models, sounds and music of the game (about 1.4 GB) |
| `autumn_realm/` | the map in autumn colors (textures) |
| `hubert-test/` | the author's test: images of a custom champion and skins |
| `map_elemental_world/`, `map_foggy_swamp/` | map packs |
| `sample_variants/` | an example: numbered variants, data, patches, a custom game loadout |
| `avatar_legends/` | an optional fan pack with champions (off by default) |

Numbers and rules have a **separate, similar order** (from the lowest priority): game → map → version (+ lobby pack data)
→ game mode → server rules → patches. The higher level wins. Details: [../game-setup.md](../game-setup.md) and chapter 6.2.

### 5.4 Safe rules for manual editing

1. **Make a copy** of the file before changing it (e.g. `my_champion.champ.bak`). The files are small and text-based.
2. **Edit with an ordinary text editor** (UTF-8 encoding). One line = one key `key = value`; a comment starts with `#`.
3. **Do not change the official game.** Make number changes in your own version (`versions/<name>/version.txt`), and appearance changes in your own
   pack. The default pack and the `official-0.1` version stay untouched.
4. **Check the file before running the game:**
   - champion: `./build/dump_content --check-champ custom_champions/<name>.champ`
   - version: `./build/dump_content --check-version <name>`
   - pack: `python3 tools/pack_index.py resourcepacks/<pack> --check`
   - models: `./build/em_view3d --check`
5. **An error does not break the game:** a champion file with an error is skipped (the menu gives the reason); a version with an error is rejected entirely
   (the official numbers remain); a faulty pack data line disables the pack data (the lobby gives the reason).
6. **After changing a pack, run `tools/pack_index.py` again** — an old `manifest.json` makes the game search the pack
   on disk (and record this in the log).
7. **After a change, restart the game or the server** so that the files are loaded again.
8. **Champions from the server** (`custom_champions/_server/`) are copies sent by the server. Changes are made in the original
   on the server (the server's `custom_champions/`) — the server sends them to every player when they join.
9. **Creators do not overwrite without asking:** "Save as new" never overwrites, "Overwrite" needs a second click.
   A champion with the key `replaces = 1` replaces a built-in champion; deleting the file restores the original.
10. **`settings.cfg` is private** — it contains the player's personal key. Do not send it to anyone. Deleting the file restores
    the default settings.
11. **Only your own work in packs** — no files copied from other games (a rule from `docs/making-a-pack.md`).
12. **Do not delete files permanently** — move them to the trash; the change is then easy to undo.

---

## 6. Game mechanics

This section describes **all game mechanics**, grouped by topic. Every table has the same layout:

| Column | Meaning |
|---|---|
| **Mechanic** | name of the mechanic |
| **Description** | 1–3 sentences: what it does |
| **Origin** | **[O]** the author's own idea (original) · **[B: game]** based on another game · **[AI]** proposed by the AI assistant (Claude) and accepted by the author |
| **Similar to** | a game that has something similar (also for [O], when there is a similarity); "—" = no counterpart found |

> **Note on numbers.** All numbers in this section come from the current code (state as of 28.11.2026). They are **test values** — they may change in every balance round.
>
> **Note on "[O]".** The tag [O] means: "we did not find this mechanic in the core rules of League of Legends, Dota 2 or Smite, to the best of our knowledge". Many [O] ideas take their **motif** from the series *Avatar* (*Avatar: The Last Airbender*, *The Legend of Korra*) — the series is a source of theme, not a game, so such elements carry the note "(motif: Avatar)".

---

### 6.1 Elements, sub-elements and bending styles

The basis of the game is **bending** — magical control of an element (a concept from the series *Avatar*). Every champion belongs to one style.

| Style | Sub-elements in code | Resource | Character of the style |
|---|---|---|---|
| **Water** | water, ice, wood (plants), blood, mud, steam | **Water** — like mana, but it regenerates depending on the water nearby | flexible, depends on the surroundings |
| **Earth** | earth, lava, metal, earth armour, metal armour (+ mud shared with water) | **none** | slow casting, long cooldowns, very strong effects |
| **Fire** | fire, blue fire, lightning, combustion (explosion) | **Fuel** + **Fire rage** | offensive, depends on the sun and the comet |
| **Air** | air (+ steam shared with water) | **none** | no cost, short cooldowns, fast |
| **Non-benders** | physical | **Ammo / Energy** | weapons, technology, machines |
| (Dota-like section only) | — | **Mana** | as in Dota 2 |

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| Four magic styles + non-benders | The whole game (resources, interactions, terrain, sky) is built around the split into elements. | [O] (motif: Avatar) | — |
| Sub-elements | Every style has variants (e.g. water → ice, blood, plants) with their own rules and interactions. | [O] (motif: Avatar) | — |
| "Avatar" type | A mage of all four elements: unique, powerful, difficult. At most **one Avatar and one Dark Avatar per team**; a unique champion appears only once in a match (in the normal or the dark version). | [O] (motif: Avatar) | — |
| Awakening of non-benders | At minute 60 (planetary conjunction) non-benders receive a magic stance with a full set of skills of a chosen or random element. | [O] | — |
| 9 levels of fire heat | From red (600 °C) to blue (3333 °C): hotter fire = more damage, speed, burning and light, faster ice melting; white and hotter fire turns groundwater into steam. | [O] + [AI] (numbers) | — |
| Teams as nations | By default team A = **Fire Nation**, team B = **Earth Nation**. | [O] (motif: Avatar) | — |
| Mages and non-mages scale differently | Mages scale with **elemental power**, non-mages always with **attack**. | [O] | LoL (AP / AD) |

---

### 6.2 Match modes, "setups" and game versions

#### 6.2.1 Basic match parameters

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| 5 v 5 | Basic mode: two teams of five, three lanes, goal: destroy the enemy base. | [B: LoL] | LoL, Dota 2, Smite |
| Up to 32 players | Hard limit of 16 v 16 on one map; mode presets support from 2 to 8 teams. | [O] | — |
| Draft (pick and ban) | Champion selection as in LoL; the ban phase exists, but it is off by default. | [B: LoL] | LoL |
| Blind Pick, All Random, classic draft | Champion selection modes. | [B: LoL] + [AI] | LoL |
| Own hosting | Anyone can host a match or a server (LAN or Internet); a multiplayer window as in Minecraft. | [O] + [B: Minecraft] (way of hosting) | Minecraft |
| No store for real money | Only the ordinary shop for gold earned in the match remains. | [O] | — |
| Game phases | Early 0:00–18:00, middle 18:00–40:00, late from 40:00; 60:00 = very late game (planetary conjunction). | [AI] (the split) + [O] (60:00) | LoL (phases are informal) |
| Longer matches | Matches are meant to last longer than in LoL: level 18 is expected between minute 25 and minute 66. | [O] | — |

#### 6.2.2 Entering a game — 5 steps and patches

Every match is built in the same order:

1. game **version** (e.g. official, test, "Dota 7.07"),
2. **map**,
3. **resource packs** (graphics, sounds, extra champions),
4. **game mode**,
5. **rules** (rule set / system),
6. at the end **patches**, which overwrite everything.

Priority of settings (from the lowest): **game defaults < map < version < game mode < rules < patches**. The lobby opens on the **"Game loadout"** tab: ready-made combinations of these steps are chosen with one click.

Origin: **[O]** (the order of steps and the idea "everything can be overwritten") + **[AI]** (implementation in code).

#### 6.2.3 Ready-made game sets (game loadouts)

| Set | What it switches | Origin | Similar to |
|---|---|---|---|
| **Elemental-Moba** (first, default) | official version on the Elemental World map, all systems according to the game's own design | [O] | — |
| **3v3: two lanes** | systems of the old 3v3 mode: Spirit Altars, boss crest, old runes and masteries — on an **own** map, with no content from another company | [O] + [AI] (own layout) | the old, removed 3v3 mode from LoL |
| entries from packs | every resource pack can add its own sets (`loadout =` lines) | [O] | — |
| **League-like** | `lol-mod` version, League-like section: items, stats and mechanics in LoL style | [B: LoL] | LoL |
| **Dota-like** | Dota-like section + all 7 switchable features (section 10.1) | [B: Dota 2] | Dota 2 |
| **Smite-like** | Smite-like section: its objectives, camps, items, stats | [B: Smite] | Smite |
| every mode preset | 32 mode presets on own maps (6.2.5) | [B: LoL] (rules) + [O] (implementation as sets of systems) | LoL |

#### 6.2.4 What a "system" (rule set) switches

The most important idea of this part: **one game and one engine**, in which whole sections of rules are switched on and off — **[O]** ("one unified game"). The "Elemental-Moba" column is the game's own design **[O]**; the other columns are based on the games named in the header.

| Part | Elemental-Moba (default) [O] | League-like [B: LoL] | Dota-like [B: Dota 2] | Smite-like [B: Smite] |
|---|---|---|---|---|
| **Hitboxes** | body-shaped hitboxes (3–6 circles, they sway when walking) | perfect circles with radii as in LoL | circles, sizes as in Dota | circles, the Smite way |
| **Character turning** | each champion's own turn speed: "not instant as in LoL, not slow as in Dota" | instant | speeds as in Dota | instant |
| **Stats** | own (elemental power, two kinds of haste, …) | ability power (AP), LoL stats | attributes Strength / Agility / Intelligence | Smite percentage scalings |
| **Terrain height** | vision ends on higher ground; melee reaches 1 level up | height is visual only | higher ground blocks vision, 25 % misses uphill (depending on the era) | 3D line of sight, cliffs stop projectiles |
| **Items** | basic set | LoL-style set + LoL-only effects | Dota-style set, secret shop, neutral items, courier | Smite-style set, relics, consumable items |
| **Mechanics** | own bending crowd control (Chi Block, Disarm, Subdue) | lifesteal, omnivamp, "grievous wounds", critical hits, on-hit effects, silence, magic penetration, summoner spells, wards (totems), roles | denying own creeps (deny), buyback, glyph, mana, bash, hex, break, dispel, talents | critical ability damage, deployables, buffs from objectives, mouse aiming as in Smite |

Additional rules of systems:

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| Allow lists | For a map or a version, whole sections or single stats / mechanics can be "invisible, unavailable, not working at all". | [O] | — |
| Sections in code | Core, League-like, Dota-like, Smite-like, **Margonem-like**. | [O] | — |
| Margonem-like section | Chances for any effect, many kinds of dodge, the "very" effect (×2), criticals of everything. | [B: Margonem] + [O] (transfer to a MOBA) | Margonem (Polish MMORPG) |
| Rule values with one priority | E.g. critical damage 175 %, ability crit 150 %, dodge cap 90 %. | [O] + [AI] (numbers) | — |

#### 6.2.5 Mode presets (32)

The names are our own; the rules are counterparts of modes from other games, recreated as sets of systems. Origin of the whole group: **[B: LoL]** (rules) + **[O]** (names, maps, implementation).

| Preset | Similar to |
|---|---|
| Normal | the map as it is |
| Spirit Crossing, Seal Trio, Ascent, Dying Star (Seal Ring map) | LoL: Dominion, Ascension, Dark Star |
| Twin Altars (+ old version), Hollow Altars (+ 2015, classic), Six Winds of the Hollow | the old 3v3 mode from LoL (altars, boss), Hexakill 3v3 |
| Frostbridge Brawl (+ old version), Legend of the Pup King, Mirror Pond, Tidewreck Bridge (Howling Gorge map) | LoL: ARAM, Legend of the Poro King, Mirror Mode, Butcher's Bridge |
| Ember Pit, Ember Pit: eight teams / six trios | LoL: Arena (2v2v2v2, rounds, upgrades) |
| Rapid Spirit (+ all random, first version), Sloth Spirit | LoL: URF / ARURF; Sloth Spirit = the opposite (slower) |
| One Soul | LoL: One for All |
| Avatar Scroll | LoL: Ultimate Spellbook |
| Six Winds | LoL: Hexakill |
| Spirit Rush | LoL: Nexus Blitz (random events) |
| Voyage: Rescue | LoL: Odyssey (PvE) |
| Doom Constructs | LoL: Doom Bots |
| Smugglers' Brawlers | LoL: Black Market Brawlers |
| Duel Pit (+ 2v2) | LoL: Showdown |

**Smite-style map presets (13)** — **[B: Smite]**: Conquest (5 eras: current, years 9–12, seasons 5–6, season 4, seasons 1–2), Joust, Duel, Assault, Arena, Slash, old Siege, Clash, Domination.

#### 6.2.6 Game versions (folder `versions/`)

A **version** is a snapshot of the whole game, chosen by the host. Every version has an identifier computed from the file contents (a hash); when joining a server, the game switches to the server's version by itself or downloads it.
Origin: **[O]** + **[B: Europa Universalis 4]** (the idea of an identifier computed from files).

| Version | What it is | Origin |
|---|---|---|
| `official-0.1` | the built-in game (it is not a folder) | [O] |
| `balance-test` | small balance changes (e.g. Ember Monk stronger, Fire Bolt weaker) + table changes — a test of the version system | [AI] |
| `lol-mod` | `mods = lol` + `allow.league = 1`: three items from a mod with its own icon pack | [B: LoL] |
| `patch-test` | a test of version keys, map settings and three patches (map+mode, systems, one champion) | [AI] |
| `dota-6.88`, `dota-7.07`, `dota-7.23`, `dota-7.33` | Dota-like section in the style of a given patch era (e.g. 6.88: "one pit on the river, side shops, team courier, old runes") | [B: Dota 2] |
| `smite-season-4`, `smite-year-12` | Smite-like section in the style of a given era (e.g. season 4: the old gold boss and fire giant from 10:00) | [B: Smite] |

---

### 6.3 Combat — basics

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| Basic attack (AA) with the right mouse button | Range is measured **edge to edge**: from the edge of the attacker's hitbox to the nearest edge of the target. | [B: LoL] + [O] (edge-to-edge measuring) | LoL |
| Kinds of skills | Projectiles, skills without a projectile, skillshots, point-and-click, multi-hit. | [B: LoL] | LoL |
| Almost no targeted skills | At most **1 targeted skill per champion**; the rest must be aimed. The champion file parser checks this. | [O] | — |
| Blocking projectiles | Walls, shields and wind walls can stop projectiles. | [B: LoL] | LoL |
| Cast time, moving while casting | Cast time depends on stats; some skills root the caster, some let them walk. A separate **cast speed** stat. | [B: LoL] + [O] (the stat) | LoL |
| Skill sizes as stats | Speed, range, width, length and radius of skills are stats: they grow with items, buffs, ranks and levels. | [O] | — |
| Scaling | Every skill can scale with elemental power, rank, attack, bonus attack, level, charges, % of current / max / missing HP. | [B: LoL] | LoL |
| No level and rank limit | XP curve: 280 + 100 × (n − 1) (up to 18 as in LoL); income 331 → 995 XP/min; optional soft cap after 30 (off by default). | [O] (no limit) + [AI] (curve) | LoL (curve up to 18) |
| Damage formula | `damage × 100 / (100 + effective defence)`; *elemental lethality* = flat penetration, *elemental penetration* = % penetration; order of penetrations exactly as in LoL. | [B: LoL] + [O] (elemental names) | LoL |
| Damage types | Physical / elemental (every element has its own colour); counted before and after reduction; **true** and **absolute** (they ignore damage reductions too). | [B: LoL] + [O] (absolute damage) | LoL |
| No critical hits | The base game has no crits; big hits only get more spectacular numbers. Crits exist only for champions with `crits = 1` and in sections from other games. | [O] | (the opposite of LoL and Dota 2) |
| **Sweet spots** | A better part of a skill (centre / edge / tip / strip), shown in magenta in the preview; it can have its own CC or its own fire heat. | [O] (as a system for every skill) | single skills in LoL |
| Defence bonus for melee fighters | Melee champions have +15 % effective defences. | [O] | — |
| Elemental basic attacks | Speed = attack speed + 10 % elemental haste; damage = attack + 15 % elemental power. | [O] + [AI] (numbers) | — |
| Two kinds of haste | Elemental and non-elemental haste (+ haste of ordinary skills and ultimates). | [O] | LoL (ability haste) |
| Shields | An extra part of the health bar, visible to everyone, showing the kind of shield; damage absorbed by a shield does not interrupt channels. | [B: LoL] | LoL |
| Kill credit | A champion who hit the victim in the last 10 s gets the kill, even when a tower or a minion finishes them. | [B: LoL] (deliberately not as in Dota 2) | LoL |
| Kill rewards | 300 gold, +100 per kill streak (max 1000), −50 per death streak (min 100); assists 50 %; XP per kill 140 + 30 × level (shared); shutdown rewards. | [B: LoL] + [AI] (numbers) | LoL |
| Collisions for everyone | Allies, enemies, minions and monsters block each other; spirits, "ghost" items and Mist Form pass through. | [O] | Dota 2 (body blocking) |
| Combustion backlash | Combustion interrupted by a stun, knock-up, silence or displacement explodes on the caster and the allies next to them. | [O] (motif: Avatar) | — |
| Lava hurts its own | Lava in any champion also hurts the caster and allies. | [O] | — |
| Death recap | Who, with what (skill / AA / item / passive / effect), what damage type, CC times, charts, damage dealt. | [B: LoL] + [O] (charts, CC) | LoL |
| Announcements | First blood, multikills up to pentakill, streaks, shutdown, ace, structures, objectives; banner + voice + event feed. | [B: LoL] | LoL |
| Numbers and bars | Damage numbers, CC times above units, health bars with ticks every 100 / 1000 HP. | [B: LoL] | LoL |

---

### 6.4 Crowd control (CC) and statuses

**One status system** handles every CC and every buff: charges, duration, **tenacity** (cap 80 %). Knock-ups and bloodbending ignore tenacity. Origin: **[AI]** (system and cap) at the author's request.

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| Classic CC | Stun, root, slow, burn, knock-up; silence belongs to the League-like section. | [B: LoL] | LoL |
| New CC of the elements | Chill, freeze, frost damage, burning; roots: **plant, ice, earth, metal**; slow resistance counted separately for ice and for other slows. | [O] | — |
| **Chi Block** | Blocks bending of chosen elements: skills **and** basic attacks of that element. Non-magic skills still work. | [O] (motif: Avatar) | silence from LoL (but selective) |
| **Disarm** | No weapon attacks and no skills that use a weapon. | [O] | Dota 2 (disarm) |
| **Subdue** | Chi Block of all elements + Disarm at the same time. | [O] | — |
| Blind (own definition) | No vision (only other senses remain) and no targeted skills or attacks. | [O] | LoL (there blind only ruins AA) |
| Displacement as CC | Push / pull counts as CC: it lasts "distance / 1200 units per second". | [O] + [AI] (the number) | — |
| Fear, panic, taunt, charm, sleep | Fear (flees almost straight), panic (flees zigzag), taunt, charm (League section), sleep preceded by drowsiness. | [B: LoL] | LoL |
| **Pinning to a wall** | Water, earth or metal pins the target to a wall; also water-hand grabs. | [O] (motif: Avatar) | — |
| Reapplication | The same effect a second time: the longer one stays, they add up, or it starts again — set per skill. | [AI] | — |
| Rules of channel interruption | Every channel has its own rules: which CC, damage, displacement, and whether an ally or an enemy interrupts it. | [O] | — |
| Bloodbending | Controlling an enemy like a puppet; works **only at full moon**, ignores tenacity. | [O] (motif: Avatar) | LoL (Malzahar's ultimate — control only) |

**Statuses in code (`StatusKind`, 56 kinds)**, grouped:

| Group | Statuses |
|---|---|
| Immobilising | stun, root, knock-up, freeze, sleep, drowsiness, fear, panic, charm, taunt, hex, polymorph, stasis, leash, bloodbound |
| Action blocks | silence, Chi Block (mute), Disarm, Subdue, break (disabled passives), blind, nearsight |
| Elemental | burning, wet, chill, freeze, frost damage, plant / ice / earth / metal roots, bleeding |
| Movement and position | slow, haste, flight, swimming, riding a water spout, ethereal |
| Defensive | shield, spell shield, damage reduction, untouchable, undying, guard, reflect, debuff immunity |
| Weakening | grievous wounds, no regeneration, shield breaking, mark, frenzy |
| Vision and senses | invisibility, reveal, "unsensed" |
| Technical | channel, lightning redirect window |

---

### 6.5 Interactions of the elements

This is the **core of the author's idea** — the elements react with each other and with the surroundings. The full list of rules is in the game (**Menu → Interactions**) and in the file [`../INTERACTIONS.md`](../INTERACTIONS.md), generated from the same tables as the code.

| Interaction | What happens | Origin |
|---|---|---|
| Minions of the nations | Minions of the Earth side remove obstacles, Fire minions carry explosive charges; a minion is never blocked for longer than 3 s. | [O] |
| Fire vs trees and bushes | Fire burns trees and bushes in stages (first the leaves, then a burnt trunk that can be walked through); water can put out a fire; plants grow back. | [O] |
| Fire and water vs ice | Fire melts ice; water magic also melts ice; an ice wall = a weaker wall that melts faster. | [O] |
| Water counters fire | One water skill blocks one fire skill. | [O] |
| What stops what | Water does not stop air or stone; earth stops air and fire, and water partly (50 % passes through as mud). | [O] + [AI] (50 %) |
| Attack from above | Water attacks from above; air and fire pass over earth walls when the caster stands higher. | [O] |
| Bending of trees | Some water mages control trees (wood). | [O] (motif: Avatar) |
| Change of the state of water | Turning water into ice or steam weakens the skill by 20 % (range, radius, damage). | [O] |
| **Water source** | On ice the water resource is unlimited, on water it gathers fast. A skill from a **source** (river, sea, glacier, puddle, ice wall) costs nothing and has +25 % range, +15 % damage. You first choose the source, then the target. | [O] + [AI] (numbers) |
| **Wet** status | From water and swimming: lightning +25 % on the wet target and on iron armour; a wet target cannot catch fire; the first fire hit −25 % and dries the target. | [O] + [AI] (numbers) |
| **Steam** | Water on lava or fire creates a steam cloud: it blocks vision of **both teams** like a wall, but it can be walked through. Heat Draw turns steam into puddles; ice condenses steam. | [O] |
| Smoke, air and fire | Burning trees give smoke; air on fire = +25 % for fire; two fires that collide: the stronger one pushes out the weaker. | [O] |
| **Mud** | Dried water on earth; a source for water **and** earth mages; fire turns it into ordinary ground. | [O] |
| Lightning and water | Lightning chains through connected shallow water. | [AI] |
| Metal attracts lightning | Metal walls attract lightning. | [O] |
| **Lightning redirection** | A well-timed window sends incoming lightning back **towards the cursor** (also an ally's lightning). | [O] (motif: Avatar) |
| **Combined skills** | Skills of allies (or an Avatar's own skills) that meet combine on 4 levels: minimal (effect only), weak +5 %, medium +10 %, strong +20 % damage per skill. A champion can have its own, unique combination result. | [O] (idea and levels) + [AI] (table of pairs) |
| **Group bending** | Several mages power one thing: e.g. a tornado grows by +25 % size and +20 % damage for each contribution. | [O] + [AI] (numbers) |
| Collision with an enemy | Strength = damage × element advantage (water 150 % vs fire, earth 200 % vs fire and air); the stronger skill flies on with the strength (1 − weaker / stronger). | [O] + [AI] (formula) |
| Skills vs walls | A table: which element melts ice / is stopped by stone / metal; % of damage each element deals to walls. | [O] |
| Sand and snow bending | An air mage can control sand (weaker than an earth mage, shorter CD); snow gives a weaker blind. | [O] (motif: Avatar) |
| Items against elements | A defensive item: −25 % damage from one element (cap 60 %). | [O] + [AI] (numbers) |

**Pairs of elements in combined skills** — **[AI]** (the table), on an **[O]** idea:

| Combination | Result |
|---|---|
| Lightning + Water | Thunderstorm |
| Ice + Air | Blizzard |
| Fire + Air | Firestorm |
| Fire + Earth | Lava |
| Water + Earth | Mud |
| Water + Air | Ice shards |
| Air + Earth | Sandstorm |
| Fire + Water | Steam |
| The same element | Group bending |

---

### 6.6 Terrain: height, surfaces, walls, water

Terrain is a **layer of combat**, not just a background — this is the strongest block of the author's own ideas.

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| Map grid | A map of 16 384 units = 512 × 512 cells of 32 units; **every cell has 32 bits** (surface, height, fogs, passability, walls, trees, seismic and heat fog). | [O] (bit layout) + [AI] (compression) | — |
| Surfaces | Land, dry land, glacier, shallow water, sand, stone, wood (bridges), deep water, magma, metal, platinum, stone road, forest path, mud. Each affects bending (e.g. earth only on an earth base, not on a glacier or wood). | [O] | — |
| **Height** | Levels from −2 to 6; a difference of 1 level = can be climbed, 2 levels = a cliff. Skills raise terrain temporarily, levels add up, each has its own timer; there are also hollows (−1 / −2). | [O] | — |
| Wall strength | Map walls = 6 × the strength of a typical skill; natural rocks are stronger than conjured ones, but can be destroyed; rubble grows back after 3 minutes. | [O] + [AI] (3 min) | — |
| **Player walls** | Segments **100 units long**, thickness 33 / 66 / 99, height 1 or 2 levels; HP 300 (ice 100, metal 600); 3 crack states; rotatable; neutral (the own team destroys them too); other mages can split, move or destroy them, or use them as a source. A unit standing on a growing segment is lifted (level 2 = trapped). | [O] | — |
| Stones | Heavy stones: first lift, then throw; two earth mages can push one stone; a stone always visibly floats before the throw; thrown stones collide and leave a small stone. | [O] | LoL (skills that lift rocks) |
| Underground | An earth mage hides for a moment underground (with movement); sinkhole (hollow); twisting the ground (displacement). | [O] | — |
| Height of water and ice | Height from water only on deep water, from ice on a glacier and deep water; riding a water spout lets you cast freely; Ice Path freezes water so you can walk on it. | [O] (motif: Avatar) | — |
| **Deep water** | Without water skills a champion **swims**: slowly, no spells, no basic attacks; a swimmer feels freezing more strongly; frozen water becomes passable. | [O] | — |
| Flying | Fire flight (Jet Propulsion), air lift, rare free flight; units in the air cannot be hit by melee or ground skills. | [O] (motif: Avatar) | — |
| Hitbox height | Skills reach 40 units up (melee / ground) or 160; some hit flying units or are aimed higher. | [O] + [AI] (numbers) | — |
| Ice | A slippery surface, sliding on ice. | [O] + [AI] | — |
| Terrain changes | Trees grow back (1 game day), walls fall, lava cools — the change is visible to everyone at once; new terrain pushes out trapped units. | [O] | — |
| Lava | Lava on earth melts walls (ice fastest), 12 % cools into rocks; magma glows. | [O] + [AI] (numbers) | — |
| Special places | Swamps (mud + murky water), volcanoes (eruptions, lava streams), **storm places** (natural lightning at random points); rain in a storm is a water source. | [O] | — |
| Height systems of maps | Elemental (default) / League-like / Dota-like / Smite-like, chosen per map. | [O] (default) + [B: LoL / Dota 2 / Smite] | LoL, Dota 2, Smite |

Technical details: [`../elevation-systems.md`](../elevation-systems.md), [`../map-layout.md`](../map-layout.md).

---

### 6.7 Time and sky

A match has its **own sky clock**: day, night, moon phases and cosmic events change the mages' strength during the match. To our knowledge none of the games LoL, Dota 2 or Smite has such a system. Origin of the whole group: **[O] (motif: Avatar)**; some of the numbers were added by **[AI]** (marked below).

> The numbers below are **values from the code** (`src/core/world_clock.hpp`, `src/core/sky_effects.hpp`). The older description in [`../time-and-sky.md`](../time-and-sky.md) has partly outdated values — the code is binding.

**Clock rule:** 1 real minute = 12 game hours, so **a full day = 2 minutes**. The match starts at **18:00 game time** (start of the night). The day lasts from 06:00 to 18:00; full light 08:30–15:30.

#### Match timeline

| Match time | Event | Effect |
|---|---|---|
| 0:00 | start, 18:00 game time | the night begins |
| 0:30 / 1:30 | midnight / noon | the rhythm of the day repeats every 2 minutes |
| **25:00** | **new moon** (exactly) | the weakest vision at night |
| **25:00–26:00** | **solar eclipse** (darkest at 25:30, at noon) | fire power falls linearly 100 % → 0 % → 100 %; **all firebending silenced for 6 s** in the middle (25:27–25:33) |
| **29:00–33:00** | **comet** (4 minutes) | fire = **2 × the full-moon bonus**: +100 % power, +50 % size, speed and range of fire AA, cooldowns × 0.80, XP +50 %, **unlimited fuel**; the light turns red |
| **55:00–57:00** | **full moon** | water: +25 % size, range and speed, cooldowns × 0.90, XP +25 %; **bloodbending only now** |
| **60:00–66:00** | **planetary conjunction** | every magic skill of every mage: +25 % power, width, radius, speed, duration and time of damage over time; non-benders awaken a magic stance |
| 85:00 | the next new moon | the eclipse repeats at every new moon |

#### Constant sky modifiers

| Mechanic | Description | Origin |
|---|---|---|
| Day | A smooth light curve: dawn from 02:30, full light 08:30–15:30, dusk until 21:30. | [O] + [AI] (curve) |
| Moon | A cycle of 30 game days = 60 real minutes; the moon phase sets night vision (5 % at new moon … 85 % at full moon). | [O] |
| Water and moon | Water power **+0.5 % for every 1 % of moon phase** (from 0 to +50 %). | [O] |
| Height of the sun | Regeneration of fire fuel: +0 % at sunrise → +30 % at noon → 0 at sunset. | [AI] (numbers) on an [O] idea |
| Fire by day | Fire has +5 % power in the daytime. | [AI] |
| The sky affects the element of skills | The Avatar's water skills feel the moon, the fire ones — the comet. The modifier is shown next to the champion (Alt expands the details). | [O] |
| Sky in 3D | Sun, moon phase, stars, eclipse, five planets, comet. | [O] + [AI] (implementation) |

The tool `./build/sky_timeline` prints the full table of events.

---

### 6.8 Light, vision, senses, invisibility

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| Terrain-dependent vision | Each team's fog of war is computed on the grid; trees, walls and higher ground block it. | [B: Dota 2] | Dota 2 |
| **Vision from the eyes** | Full range only in a 210° cone in front of the champion; behind only 160 units ("body feeling"); the point of view = the head. | [O] | — |
| **Light vision** | A second layer of vision: lit places can be seen from afar even at night. Light comes from fire skills, embers, fire in hand, lanterns, fire baskets on towers, burning trees, magma — and it helps **both teams**. | [O] | — |
| Bushes | A champion is hidden only when the **whole hitbox** is in the bush; to see inside, the eyes must be inside; units in bushes are drawn at 75 % visibility. | [O] (stricter rule) | LoL (bushes) |
| **Hearing** | Moving units out of sight but within hearing range are seen as sound waves (footsteps grey, fighting bright); a standing unit cannot be heard; range = 50 % of daytime vision; some assassins are quieter. | [O] | — |
| **Seismic Sense** (earth) | Waves at moving enemies on the ground, shared with the team; does not sense flying units; other people's earthbending is seen as "the terrain changed" waves; does not work in the air. | [O] | LoL (vibration sense of one champion) |
| **Heat Sense** (fire) | Heat sources as waves; frozen units have no heat, so they are invisible to this sense. | [O] | — |
| **Wind Sense** (air) | Skills out of sight are seen only as moving waves, with no information on what they are. | [O] | — |
| Sensed targets | Some skills can target an enemy sensed by a sense (not seen). | [O] | — |
| **Hawks** | A messenger hawk flies to a place, comes back, and the team replays what happened there as grey "ghosts". | [O] (motif: Avatar) | — |
| Clouds | Steam, smoke, sand and snow block the view of both teams. | [O] | — |
| Vision ranges | Set per unit; towers see much further. | [O] | LoL, Dota 2 |
| Vision in the League section | Wards (yellow, blue, red), control wards, old wards by era, invisibility, camouflage, hidden traps, true sight, a short flash (0.6 s) of a hidden unit after being hit, vision score. | [B: LoL] | LoL |
| Vision in the Dota section | Invisibility + true sight (towers 700, Sentry Lantern 900) — a switchable feature. | [B: Dota 2] | Dota 2 |

---

### 6.9 Resources

| Resource | Who | How it works | Origin | Similar to |
|---|---|---|---|---|
| **Water** | water mages | Regenerates depending on the surroundings: × (1 + 0.25 for each water cell nearby), full on a glacier; carried water is small (ice walls need a source); the Avatar carries 150 water. | [O] + [AI] (numbers) | mana (but depends on the surroundings) |
| **Fuel** | fire mages | A calm flame; missing fuel is paid with health × 2; regeneration depends on the sun; unlimited during the comet. | [O] | — |
| **Fire rage** | fire mages | A separate bar: +10 % damage dealt and +5 % damage taken, it falls outside combat; a skill paid with rage is 20 % stronger. | [O] + [AI] (numbers) | LoL (rage bars) |
| none | earth mages | No cost; in exchange slow casting and long cooldowns. | [O] | — |
| none | air mages | No cost, short cooldowns, fast skills. | [O] | — |
| **Ammo / Energy** | non-benders | A resource of weapons and technology. | [O] | LoL (energy) |
| **Mana** | Dota-like section only | Classic mana. | [B: Dota 2] | Dota 2 |
| Own champion bar | any champion | Defined in the champion maker (e.g. heat, fury): gain per cast / AA / hit / kill, decay, effect at a full bar. | [O] + [AI] | LoL (unique per-champion bars) |
| Skill charges | any skill | A skill with several charges; an adaptive resource stat. | [B: LoL] | LoL (charges) |

---

### 6.10 Items and the shop

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| Items for mages and non-mages | About **1000 item entries** in the code: the base set + League-like, Dota-like and Smite-like sets (own versions with own names). Mages can build both kinds. | [O] | — |
| **Spiritual Water Flask** | 60 s of strong healing + "immortality": instead of death, 3 s of being downed, then 5 × 5 % max HP; CD 6 min. | [O] (motif: Avatar) | — |
| Build paths | Bigger items from smaller ones + recipe cost; tiers including mythic (one per champion); starting, early, middle, late items, potions. | [B: LoL] | LoL |
| Items that change skill size | E.g. Tidecaller's Reach, Ember Lens, Monk's Beads, Wide Stance Bracers, Lotus Tile — they increase range, width, cast speed. | [O] | — |
| Inventory | 11 slots: a 3 × 3 box + a boots slot + a special slot (wards / role item). | [O] | — |
| **Shop** | A clickable building in the base with a range of 1100 units; buy in range or after death; categories as in LoL, sorting by stats and by **gold efficiency**, descriptions that compute the effects, undo of sales, recommended, a movable window; an item browser and own builds in the menu; **automatic buying** from a saved build (off by default). | [B: LoL] + [O] (efficiency, automation) | LoL |
| Item limits | Buy many times / once / one per category; sets (N different items from a group give a bonus). | [B: LoL] | LoL, Smite |
| Items against elements | Wet Wraps (vs fire), Clay Plate (vs water), Windbreaker (vs air), Rootweave (vs earth). | [O] + [AI] (names) | — |
| Dota-like items | Secret shop, side shops, courier (with a body), neutral items, dropping items, scepter upgrades, backpack. | [B: Dota 2] | Dota 2 |
| Smite-like items | Relics, consumable items, placed wards, charges and evolution of items. | [B: Smite] | Smite |
| No lifesteal | The base game has no lifesteal, omnivamp or healing reduction (they exist only in the League and Dota sections) — only water magic heals. This is meant to give "a completely different kind of gameplay than in most MOBA games". | [O] | — |

---

### 6.11 Jungle, objectives, minions, towers, fountains

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| Monsters = spirits and magical animals | Passive camps (Wandering Spirit, Spirit Wolf …), **aggressive camps** that attack passers-by (Cursed Spirit, Angry Beast, Bandits), dark spirits at portals. | [O] (aggressive camps) | LoL, Dota 2 (camps) |
| Leash and patience | Leash 1100 (boss 1400); a monster gives up only when nobody hits it for 2.5 s; regeneration after a fight. | [B: LoL] | LoL |
| Monster balance | One table: stat growth with each respawn, XP, gold, respawn time; jungle XP is shared between attackers from the last 3 s (a killer counts as N). | [O] (sharing formula) | — |
| Buff camps | Platypus Bear → **Ember** buff (AAs burn and slow); Knowledge Seeker → **Wisdom** buff (regeneration, CD). | [B: LoL] + [O] (motif: Avatar) | LoL (red / blue buff) |
| Epic monsters | **Lion Turtle** (team +4 % power per charge, permanent), **Sun Dragons** (250 gold for every champion of the team), **Face Stealer** (a spirit boss, steals the killer's skill); epic islands at sea. | [O] (motif: Avatar) + [AI] (Face Stealer) | LoL (dragons, stacking bonuses) |
| Objectives of the League-like section | Elemental dragons, Great Gloom (like Baron), Gloom Grubs, Spirit Herald, Hungering Spirit, river crab; information in Tab, counters. | [B: LoL] | LoL |
| Objectives of the Smite-like section | Counterparts of the gold boss and fire giant, Ox-Spirit King, phoenixes, titan, gold pots. | [B: Smite] | Smite |
| Objectives of the Dota-like section | Ancient Colossus (like Roshan, day / night pits), tormentors, watchers, outposts, lotus pools, runes, shrines. | [B: Dota 2] | Dota 2 |
| Minions | Waves every 30 s from 1:05: 3 melee, 3 ranged, siege every 3rd wave (Fire: explosive, Earth: digging); target priorities as in LoL from 2016, less aggressive towards champions (60 % damage); they do not enter water, they avoid structures. | [B: LoL] + [O] (nation minions) | LoL |
| Structures | 3 lanes; on each 1–3 towers + an inhibitor; 2 base towers; **Nation Shrine** = nexus (destroy it to win); structures cannot be "bent"; a destroyed structure collapses into rubble. | [B: LoL] + [AI] (name) | LoL |
| Towers | They focus on champions who attack champions; damage depends on the category of the target; fire baskets give light at night. | [B: LoL] + [O] (light) | LoL |
| Poles and spirit portals | Poles (glaciers) on the top and bottom lanes; spirit portals in the far corners of the map as pillars of light, 6 s channel, visible place of arrival. | [O] (motif: Avatar) | — |
| **Fountain guardian spirit** | An enemy entering the fountain wakes the team's spirit in 1 s (it grows from 15 % size); it chases the enemy, 1.33 attacks/s: 10 % max HP true damage + 50 % max HP elemental damage, elements in turn Fire → Air → Water → Earth. Allies see it as Raava, enemies as Vaatu. | [O] (motif: Avatar) | LoL, Dota 2 (fountain laser / protection — the same goal) |
| Water fountains in bases | Water mages are not weakened in the base. | [O] | — |

---

### 6.12 Champion development and sets (talents, runes, masteries, shards, keystones)

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| Skill keys | **P** passive + **Q W E R T Y** + two special skills (slots F/G, keys **G H**); every skill can have its own passive. | [O] | — |
| **Q chosen in champion select** | 3 Q options per element (27 options in code), from the element's pool, not the champion's. | [O] | — |
| Ultimate | Default Y: learned at 6, rank at 12, 18 and every 6 levels; other skills max rank 2 before 6, 3 before 12 …; 0, 1 or 2 ultimates per champion. | [B: LoL] (rhythm) + [O] (rules) | LoL |
| **Special skills (G / H)** | Chosen per element in champion select (65 skills), e.g. earth: Seismic Sense, stone / iron armour, sand, magma / metal, burying yourself; air: Updraft, Wind Sense, Chi Blocking, Gale Wall; water: healing, **Bloodbending**, self-freezing, Water Spout, Ice Path; fire: Fire in Hand, Heat Draw, Sky Lantern, Heat Sense, lightning bending, lightning redirection; non-benders: hook, lantern, smoke bomb, stances. | [O] (motif: Avatar) | — |
| Summoner spells (League section) | Wind Step (Flash), Kindle (Ignite), Spring Water (Heal), Chi Drain (Exhaust), Stone Skin (Barrier), Purifying Mist (Cleanse), Phantom Stride (Ghost), Spirit Gate (Teleport), Spirit Strike (Smite). | [B: LoL] | LoL |
| **Keystone** | 5 keystones: Elemental Surge, Stoneheart, Tailwind, Fuel the Fire, Chi Rush. | [B: LoL] (modern runes) | LoL |
| Specialisation trees | Ferocity, Resolve, Insight, Harmony. | [B: LoL] | LoL |
| Shards | Rows: offence / defence / utility. | [B: LoL] | LoL |
| Classic runes | Marks, seals, glyphs + quintessences. | [B: LoL] (old runes) | LoL (the old system) |
| Masteries 30 / 30 / 30 | Offence, Defence, Utility; 42 masteries. | [B: LoL] (old masteries) | LoL (the old system) |
| **Aspects** | Every champion has 6 aspects, the player picks 2; each changes one of the skills P W E R T Y (up to 3 variants per skill; groups exclude each other; ultimates rarely). | [O] | Smite 2 (the same name "aspects", different rules) |
| Full setups | A saved set: runes + trees + keystone + Q/G/H + build + level order; loaded with one click per champion; **automatic levelling** (off by default). | [B: LoL] + [O] (full scope) | LoL (rune pages) |
| Talents (Dota section) | Levels 10 / 15 / 20 / 25: a choice of one of two bonuses (a switchable feature). | [B: Dota 2] | Dota 2 |
| Role quests, positions (League section) | | [B: LoL] | LoL |

---

### 6.13 Champion select, lobby, loading, pause, post-game, replays

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| Champion select | Icons, sorting and filters (class, element, non-benders, Avatars, built-in / custom), search, favourites (right click); animated 3D models on a stage (my champion in the middle, allies at the sides); choice of Q, G/H, skins, companion, set; chat. | [B: LoL] | LoL |
| Lobby | The owner chooses the map, systems, mode, version, packs; handing over ownership, invitations; lobby chat; queue (map + mode, random teams), **match accept**. | [B: LoL] | LoL |
| Loading screen | One screen with large artwork and players' sets (aspects with a description on hover); models load in the background; min. 6 s, max. 3 min — otherwise the match is dissolved. | [B: LoL] + [O] (limits, sets) | LoL |
| Pause | Voting as in Dota: `/pause`, `/unpause` in chat, a limit per player, team pause time. | [B: Dota 2] | Dota 2 |
| Post-game | Statistics, keystone impact, charts (gold, XP, advantage, damage dealt / taken, healing, highest hit, CS …), team charts, chat. | [B: LoL] + [O] (keystone impact) | LoL |
| Match history | Instead of a list of replays: starting a replay and details as on the post-game screen; also matches from servers. | [O] | LoL |
| Replays and spectating | Everywhere, with a **director** (camera, timeline, sequences, video). | [B: LoL] (League Director) | LoL |
| Rankings | Elo MMR + LP + ranks per server; can be switched off. | [B: LoL] | LoL |

---

### 6.14 Controls, camera, HUD, chats, emotes, voice, face and hand tracking

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| Keys | Right click move / attack; Q W E R T Y skills, G H special; Ctrl+key = level up a skill; Alt+key = self-cast; A / D attack-move; S stop; **Z cancels a cast or channel**; Space camera on me; Ctrl+Space change stance; B recall; V spirit portal; I shop; 1–8 items; Tab scoreboard; Ctrl+1…6 emotes; **Ctrl+right click = waypoints**; **arrow keys move the champion**; everything can be changed. | [B: LoL] + [O] (Z, waypoints, arrows) | LoL |
| Quick cast, queue, cast out of range | Per skill + "quick cast everything" (N); queuing the next skill; cast at max range or walk closer. | [B: LoL] | LoL |
| **Drawing and steering skills** | Hold a key and draw a wall, or steer a projectile with the mouse. | [O] | — |
| **Key combinations** | Two or more skills pressed together (the order may matter) give a combined cast. | [O] | — |
| Cameras | Classic tilted, top-down (debug), rotating map, behind the champion, first person; each team sees its own base in the bottom left corner. | [B: LoL] + [B: Smite] (behind the champion) | LoL, Smite |
| **Casting where the eyes look** | By default in first person (with face tracking). | [O] | — |
| HUD | Bars with ticks, buff icons with time, modifiers under the bars (sky first), descriptions with formulas on Alt, portraits with HP and ultimate state, minimap, clock, CS, ping / FPS, developer view (training only). | [B: LoL] + [O] (sky modifiers, Alt) | LoL |
| Chats | Champion select, lobby, server, team, all (`/all`), whispers (`/w`), friends (`/friend`). | [B: LoL] + [B: Minecraft] (server chat) | LoL, Minecraft |
| Pings | Pings as in LoL + the **"bait" ping** (removed from LoL), ping wheel, sounds. | [B: LoL] | LoL |
| Emotes | Ctrl+1…6: laugh, taunt, dance, joke, wave, cheer; emote wheel; **custom emotes** (image + sound). | [B: LoL] + [O] (custom emotes) | LoL; Minecraft (custom files) |
| Voice chat | Modes: team radio (walkie-talkie), **proximity** (louder up close, both teams), shared channel; microphone off / push-to-talk (K) / always / "when the camera sees that I speak"; muting and volume per player. | [O] + [B: Valorant] (volume per player) | a Discord mod for LoL (proximity chat), Valorant |
| **Face control** | Head up / down / sideways = arrow keys, open mouth = stop, eyes closed for 3 s = reset; preview of the detected face; off by default. | [O] | — |
| **Hand control** | Fingers of the left hand = Q W E R T, of the right = A D F G B; flat hands = level up / items; gestures (pinch, fist, palm, pointing, thumbs, swipes); **an experimental mode of bending movements**. | [O] | — |
| **Voice sound control** | Sounds a e o u i y = Q…Y, z = A, s = D, ż/j = F, m = G; own calibration; off by default. | [O] | — |
| Smite mouse control | Left click = attack at the aim point (an option of the Smite section). | [B: Smite] | Smite |
| Window behaviour | Mouse locked in the window, true full screen. | [O] | — |

> The face preview (showing what the camera detects) was proposed by the AI assistant — **[AI]**; the author rated it very highly.

---

### 6.15 Bots, training, tutorial

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| Bots | They fill 5 v 5 in training; they have the same commands as players; random champions; they buy, level up, use spells, play the mode's blocks. Minions, monsters and structures can also cast skills like bots. | [AI] (training bots) + [O] | LoL, Dota 2 |
| Training tool | Ctrl+Shift+N no cooldowns, G +1000 gold, L level up; `-` / `+` changes the size of the last skill, with Ctrl — the hitbox, live, with saving to the champion file; every server can be a training one. | [O] | LoL (practice tool) |
| Watching bots | In the menu: spectating a bot match. | [O] | — |
| Bots with difficulty levels | **Planned, not in the code yet** (after everything else). | [O] | LoL |
| Tutorial | Own map and missions — **planned, not in the code yet** (after the bots). | [O] | LoL, Dota 2 |

---

### 6.16 Recall and companions

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| **Travel companion** (default recall) | You choose an animal (Sky Bison, Polar Bear-Dog, Monkey-Cat, Shirshu, Badgermole, Dragon, Rhino-Lizard, Running Lizard, Deer-Cat); it runs from the base at 1500 u/s and takes you home; you can be hit on the way; CD 3 min; after death it takes your body (shorter respawn time). | [O] (motif: Avatar) | — |
| Classic recall (channel) | Stays as a map setting. | [B: LoL] | LoL |

---

### 6.17 Resource packs, skins, languages

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| **Resource packs** | An ordered list: the first file that a pack has wins (my packs → lobby packs → version pack → map pack → default). **Any** graphic, animation, sound, model, screen, or even the menu can be replaced; a pack can carry rules (`data/`), and even **whole champions**; manifests with hashes. | [O] (scope "everything") + [B: Minecraft] (order of packs) | Minecraft |
| Skins as in Minecraft | The client sends its skin, others see it if the server allows; options "force own skins" / "server textures only". | [B: Minecraft] | Minecraft |
| Languages | English by default; **Polish** in the set (`lang/pl.txt`, about 9100 lines); text only or text + voice. | [O] | — |
| Content from the server | The server sends its own versions, champions, maps and emotes to joining players. | [O] | Minecraft (modded servers) |

---

### 6.18 Summary: unique vs. based-on elements

**The most important own elements [O]** (often combined with a motif from the series *Avatar*) and **the most important based-on elements [B]**:

| Author's own ideas [O] | Based on other games [B] |
|---|---|
| A MOBA about bending: 4 styles + non-benders, sub-elements, Avatar / Dark Avatar | Basis of the genre: 5 v 5, 3 lanes, towers, nexus, minions, jungle [B: LoL] |
| Resources dependent on the element (water from the surroundings, fuel + rage, no cost for earth and air) | Draft, bans, match accept, rankings [B: LoL] |
| Interactions of elements (steam, mud, wet, melting, collisions, combined skills, group bending) | Damage formula, penetrations, shields, kill credit, rewards [B: LoL] |
| Terrain as a layer of combat: height −2…6, walls from segments, deep water, lava, terrain changes | Shop, build paths, summoner spells, wards [B: LoL] |
| Sky clock: a day every 2 min, moon phases, eclipse, comet, planetary conjunction | Keystones, shards, old runes and masteries [B: LoL] |
| Senses: vision from the eyes, light layer, hearing, Seismic / Heat / Wind Sense, hawks | Courier, buyback, talents, glyph, neutral items, pause [B: Dota 2] |
| Body-shaped hitboxes, fluid skill shapes, sweet spots, skill sizes as stats | Camera behind the champion, critical ability damage, relics [B: Smite] |
| New CC: Chi Block, Disarm/Subdue, 4 kinds of roots, pinning to a wall, displacement as CC | Hosting as in Minecraft, resource packs and skins [B: Minecraft] |
| Q and special skills chosen in champion select; aspects | Version identifier from files [B: Europa Universalis 4] |
| A companion instead of recall; the fountain guardian spirit | Chances, dodges, the "very" effect [B: Margonem] |
| No lifesteal and no crits in the base game | 32 mode presets as counterparts of LoL modes; 13 Smite map presets |
| Face, hand and voice control; drawing skills; key combinations | |
| One game with switchable sections (Elemental / League-like / Dota-like / Smite-like), 5 steps of entering a game, and patches | |

The contribution of the AI assistant **[AI]** is mainly: the engine and network (server, 128 Hz tick, replays, training bots), **numbers** for the author's ideas (e.g. times, percentages), the table of combined-skill pairs, the names of the first test champions and a part of the monsters (e.g. Face Stealer).

---

## 7. Champion mechanics — what can be coded

**Basic principle:** a champion holds **only values** — every mechanic lives in the game engine. Thanks to this, a new champion can be built without programming. **[O]** (idea) + **[AI]** (implementation).

A champion can be set up in two ways:

1. **A text file `.champ`** in the folder `custom_champions/` — lines `key = value`, which can be edited in an ordinary text editor (full description of keys: [`../champion-file.md`](../champion-file.md)).
2. **The champion maker** (Champion Maker) — a window with sliders, a live hitbox preview and a "Test in practice" button; it saves the same `.champ` file. Description: [creators/champion-maker.md](creators/champion-maker.md).

Built-in champions are stored in C++ tables (`src/game/champions/`), but they have the same fields. A `.champ` file can start from any built-in champion (`base = …`) and change only what is needed. Checking a file: `./build/dump_content --check-champ custom_champions/<file>.champ`.

A short example (a fragment of the real file `custom_champions/elder_bamboo.champ`):

```ini
base = Glacier Warden
name = Elder Bamboo
element = Water
sub = Wood
role = Tank
model_size = 15            # +15 % modelu i hitboxu
w = @vine_snare            # umiejętność W startuje od szablonu
w.name = Root Lash
w.cc_ms = 1200
w.cd_ms = 11000
```

### 7.1 Champion identity

| Key | Meaning | Values / example |
|---|---|---|
| `base` | the champion the file starts from (everything is copied) | any built-in champion |
| `name` | name | `Elder Bamboo` |
| `element`, `sub` | element and sub-element | Water / Earth / Fire / Air / None; e.g. `Wood`, `Lava`, `Lightning` |
| `role` | role | Mage, Marksman, Fighter, Tank, Assassin, Support |
| `range` | melee / ranged | melee / ranged |
| `resource` | resource | Water, Fuel, None, Ammo, Energy, Rage, Mana |
| `mage` | whether it scales with elemental power | 0 / 1 |
| `avatar`, `dark` | Avatar / Dark Avatar (one per team) | 0 / 1 |
| `groups` | groups used by conditions | e.g. `Monk`, `Warrior`, `Spirit` |
| `colour` | champion colour | `6aa84f` |
| `crits` | whether it can deal crits | 0 / 1 |
| `replaces` | replaces a built-in champion | champion name |

### 7.2 Stats

| Group | What can be set |
|---|---|
| Basic | health (+ per level), attack (+ per level), elemental power per level, defence, elemental defence, movement speed, attack range (edge to edge), attack speed, max resource and its regeneration |
| Size | hitbox size, model scale, model size |
| Dota attributes | strength / agility / intelligence (+ per level), primary attribute |
| Economy | % XP, **own currency** (coins for a last hit / kill, with which skills are upgraded in the shop) |
| **Own bar** | gain per cast / AA / hit / kill, decay, effect at a full bar (an empowered skill, overheating with silence, a bonus in the danger zone) |
| Stats per system | separate values for each rule system, e.g. `league.hp`, `dota.agility`, `smite.attack_speed` |
| Bonuses (for skills, items) | more than 40 stat names: among others elemental power, two hastes, cast speed, tenacity, lifesteal, crit chance and damage, skill range and radius, on-hit damage, penetrations, regeneration, dodge, block, heal power; in items only: skill speed / width / length, element resistance, slow resistance, wall damage |

### 7.3 Body, basic attack, model, animations

| Element | Possibilities |
|---|---|
| **Body hitbox** | ready sets of circles (humanoid, slim, wide, minion, beast) or **drawn with the mouse** in the maker (up to 6 circles); sways when walking |
| Basic attack | element / sub-element and colour of fire heat; **look** (Fireball, BlueFlame, Spark, Powder, WaterOrb, IceShard, Steam, Thorn, Blood, RockShard, Lava, MetalShard, MudBall, Gust, WindBlade, Arrow, Bullet, ChiDart, Dagger); projectile or not; area / split / combined; a second attack mode; attack while moving, from deep water, hits walls, cuts bushes |
| Model | keys `model.body / height / weapon / extras / accent`; own `.glb` file |
| Animations | by name: idle, walk, run, dash, attack / attack2 / attack3 / crit, `cast_<slot><stage>`, death, recall, channel, emotes, states (stunned, frozen, airborne, flying, swim, silenced, blinded, bloodbent, burning, slowed), forms `form_*` |

### 7.4 Skill slots

| Slot | Role |
|---|---|
| **P** | champion passive |
| **Q** | chosen in champion select from the element's pool (the champion gives 3+ options: `q1`, `q2`, `q3`) |
| **W E R T** | basic skills |
| **Y** | by default the ultimate |
| **F / G** (keys G / H) | special skills chosen per element; a champion can have its own |
| second form, evolutions | separate Q W E R after a transformation and after an evolution |

### 7.5 Kinds of skill action (28)

| Group | Kinds (`SkillKind`) |
|---|---|
| Projectiles and waves | Bolt (projectile), Wave (wide wave), Boulder (boulder) |
| Areas | Burst (explosion at a point after a delay), Field (lasting zone), Cone (cone), Tornado (moving zone) |
| Terrain | Wall (wall), Pillar (raising ground), StonePush, IcePath, MoveWater, WaterSpout |
| Movement | Dash (dash), Blink (blink), Flight (flight) |
| Support and defence | Shield, Heal, Haste, SelfFreeze |
| Senses and light | Lantern, WindSense |
| Special | Bloodbend, Redirect (lightning redirection), AvatarState, MagicStance, Transform, Passive |

### 7.6 Shapes, skill hitboxes, sweet spots

| Element | Possibilities | Origin |
|---|---|---|
| Shapes (`Geo`) | circle, ring, line, rectangle, cone, arc, square, triangle, ellipse, rhombus, hexagon, star, **own polygon drawn with the mouse** (up to 24 corners); a hole in the middle for rings and arcs | [O] + [AI] |
| **Fluid shapes** | for water / fire / air / earth: a sum of up to 12 "wavering" circles (water ±14 %, fire ±20 %) | [O] (idea) + [AI] (numbers) |
| **Hitbox that changes in time** | keyframes, loops | [O] |
| The 1-unit rule | even 1 unit of a skill hitbox on a champion hitbox = a hit | [O] |
| **Sweet spot** | `sweet_pct`, zone: centre / edge / tip / strip, size, own heat, CC only on the sweet spot | [O] |

### 7.7 Numbers and scaling

| Field | What it means |
|---|---|
| Damage | `dmg` + per rank; type: normal / true / absolute (+ % of true) |
| Scaling | % elemental power, % attack, % bonus attack, % AP, % current / max / missing HP |
| Sizes | range, width, radius, speed |
| Times | cast time, cooldown, duration, delay, tick |
| Cost | cost (+ per rank) |
| Targets | which units it hits |
| Formulas | every number can grow with rank; notation like `+30%` or `*1.5` |

### 7.8 Multiple casts, charges, channels, locks

| Mechanic | Description | Origin |
|---|---|---|
| **Multicast / recast** | number of casts + a recast window; every **stage** has its own kind, shape, size, damage, sweet spot and CC | [B: LoL] + [O] (fully configurable stages) |
| Charges | several uses with recharging | [B: LoL] |
| **Scaling with waiting** | the longer you wait, the more damage; a recast detonates waiting explosions or splits projectiles | [O] |
| Channels | with interruption rules | [O] |
| Cast locks | blocking other skills during a cast; a "free cast" (during another cast); self-rooting after shaping the ground | [O] |

### 7.9 Crowd control in a skill

| Field | Possibilities |
|---|---|
| CC | `cc`, time, strength (+ per rank), **second CC**, repeat rule |
| Kinds | every status from section 6.4 (sleep, pinning, fear, panic, charm, taunt, polymorph, hex, break, dispel …) |
| Grabs | pull me / pull the target / meet in the middle |
| Knockback | knockback distance |
| Tethers | chains that pull the target back when it moves away |

### 7.10 Conditions, marks, resets, executions

| Mechanic | Description | Origin | Similar to |
|---|---|---|---|
| **Conditions** (up to 4 rows `if1…if4`) | status, mark, hit by, number of hits, **facing direction**, element, role, group, links with an ally, **sky / time of day**, level thresholds, HP above / below, alone / in a group, on the ground, my summon … → effect (damage, CD reset, dash, cast …) | [O] + [AI] | — |
| Marks | triggered by allies or by me; "vital points" on the sides of the target; marked ground | [B: LoL] | LoL |
| Cooldown resets | after a condition is met | [B: LoL] | LoL |
| Executions | HP thresholds below which the target dies | [B: LoL] | LoL |

### 7.11 Projectiles, movement, objects, summons, transformations

| Group | Possibilities | Origin |
|---|---|---|
| Projectiles | splitting, bouncing, returning, pulling dropped things, piercing, through walls / units, disappearing after a kill, **lying on the ground to be picked up** | [B: LoL] |
| Movement and objects | dashes through units / over walls, blinks, teleports (rare), pulling, walls from the path travelled, **going back in time**, trails on the ground, flipping, zones without dashes, things to catch, shield-walls, walls that block projectiles | [B: LoL] |
| Terrain and resources | needs terrain / source / night / day, source first, destroys trees, burns the ground, wall segments (thickness, level, HP per rank), height, mud, moving water | [O] |
| **Summons** | guardians, hidden traps, linear "strikers" (e.g. sand soldier, water tentacle, sapling) | [B: LoL] + [O] (look of the elements) |
| **Transformations** | % attack, % healing, speed, size, own form skills (`form.q …`) | [B: LoL] |
| **Evolutions** | a key becomes a different skill after a stat / level threshold (League section) | [B: LoL] |

### 7.12 Passives and procs

| Element | Possibilities |
|---|---|
| Passives | for every skill and for P; "when learned" stats |
| **Procs** | next attack, skill hit, every N seconds, HP below % — with their own cooldown shown on the P icon |
| Finds on the map | (League section) |

### 7.13 Combined skills and aspects

| Element | Possibilities | Origin |
|---|---|---|
| **Combined skills** | 6 slots per champion: **keys pressed together** (time window, any or fixed order) or **skills that met in the world** (parts: key / element / sub-element / kind / name; who: ally / own / both; level minimal–strong; result: a new skill that *appears* or *replaces* the parts) | [O] |
| **Aspects** | 6 slots; each: name, description, change lines (e.g. `w.radius = +30%; w.cd_ms = -1000`), exclusion group, ultimate flag; never Q, F, G | [O] |

### 7.14 Look and sound of skills

Colour, fill, glow, trail, flash at start and impact, particles, ground mark, skill image on the hitbox, size of the look (`vis.size`), type of damage number, cast sounds. **[O]** + **[AI]**.

### 7.15 Keys of sections from other games

They work only where the given section is allowed.

| Section | Example keys | Origin |
|---|---|---|
| League-like | execution, devour, borrowed skills, disguise, stasis, fragility, on-kill effects, team teleports, cards, drain, homing | [B: LoL] |
| Dota-like / Smite-like | skill stealing, random casts, multicast, spell immunity, attaching to an ally, auras, mana burn, critical ability damage | [B: Dota 2] / [B: Smite] |

### 7.16 Skill templates (`@…`)

A skill can start from a template and change only a few fields.

| Group | Templates |
|---|---|
| Basic | `@bolt`, `@line`, `@cone`, `@arc`, `@circle_blast`, `@ring_blast`, `@rect_slam`, `@field`, `@dash`, `@ghost_dash`, `@blink`, `@shield`, `@heal`, `@haste`, `@chain`, `@transform`, `@three_strikes` |
| Kits (about 40) | among others `@rebirth`, `@bleeding_cut`, `@guard`, `@waited_strike`, `@ripening_blast`, `@sand_soldier`, `@tentacles`, `@saplings`, `@turret_summon`, `@missile_swarm`, `@stance`, `@returning_bolt`, `@feather_throw`, `@charged_lance`, `@barrage`, `@bouncing_bomb`, `@null_orb`, `@aura_taunt`, `@mud_shot`, `@vine_snare`, `@grove`, `@resonance` |

### 7.17 Rules checked by the parser

The champion file parser (`kit_ok`) enforces the project's rules:

1. at most **1 targeted skill** per champion,
2. damage of a non-mage scales with attack or AP,
3. keys and ranks follow the rules of ultimates (6.12).

### 7.18 What else can be done with the current code

The sets below **do not exist in the game** — they are examples showing what new champions can be built **without changing the code**, only with a `.champ` file or in the champion maker.

| Champion idea | How to build it from existing mechanics |
|---|---|
| **Tide Guardian** (water, support) | skills only from a source (source first), a field (`Field`) that leaves mud; a combined skill with an earth-mage ally (Water + Earth = Mud) at the "strong" level |
| **Storm Smith** (earth / metal + lightning) | metal wall segments (they attract lightning), a second CC "wet" from an ally's water skill; condition "target wet" → extra damage |
| **Night Hunter** (non-mage, assassin) | conditions `if1` = time of day "night", quiet steps (smaller hearing of enemies), targeting a **sensed** enemy, execution below an HP threshold |
| **Time Wanderer** (air) | a wall from the path travelled, going back in time, blink; an aspect that changes radius and CD |
| **Dune Summoner** (earth / sand) | templates `@sand_soldier` and `@turret_summon`, a sandstorm as the result of a combination with an air ally |
| **Shapeshifting Spirit** (water / plants) | `Transform` with own form skills (`form.q …`), an own "resin" bar with an effect at a full bar |
| **Duel Master** (non-mage) | vital points, strikes from waiting (`@waited_strike`), CD resets after hitting a point |
| **Eclipse Priest** (fire) | condition "sky: eclipse / comet"; a sweet spot on the tip; 9 levels of heat of the basic attack |

All these elements already work in the engine — a new champion is just a new set of values.

---

## 8. Maps

This section describes the **main map** and a few **example maps**. A full list of maps is not needed here — all maps are built from the same elements.

Maps are created in the **map maker** (Map Maker): painting terrain, symmetry, lanes, towers, objects. The result is a file `custom_maps/<id>.emap`, which the server sends to players. Description: [creators/map-maker.md](creators/map-maker.md). Technical details of the layout: [`../map-layout.md`](../map-layout.md), [`../match-layout.md`](../match-layout.md).

### 8.1 Elemental World — the main map

![Top-down preview of the Elemental World map](../img/24-map-preview-default.png)

*Top-down view of the whole map (1 pixel = 1 cell of the 512 × 512 grid): a diagonal sea, beaches, glaciers in the corners, three lanes (brown), the jungle with groves, rivers and ponds, bases in the bottom left (Fire) and top right (Earth) corners.*

#### Basic data

| Feature | Value | Origin |
|---|---|---|
| Number of players | 5 v 5 | [B: LoL] |
| Size | 512 × 512 cells = 16 384 units | [O] |
| Symmetry | **point**: cell (x, y) = (511 − x, 511 − y); only the Fire half is built, the other half is its reflection | [O] + [AI] |
| Height | the map has no natural height by default; rocks and hills were added later | [O] |
| Team view | each team sees its own base in the bottom left corner (the view is rotated by 180°) | [B: LoL] (fixed view) + [O] (rotation for both sides) |

#### Layout: bases, lanes, terrain zones

| Zone | Description | Origin |
|---|---|---|
| **Fire Nation base** | bottom left corner: stone, dry land, desert sand; fountain, shop pavilion, decoration of an Air Nomad temple | [O] (motif: Avatar) |
| **Earth Nation base** | top right corner (a mirror reflection) | [O] |
| **Sea** | along the diagonal between the nations | [O] |
| **Middle lane** | a land bridge (tropical) between the two nations | [O] |
| **Top and bottom lane** | they cross the frozen sea at the **north and south pole** (glaciers) | [O] |
| Beaches | sandy shores of the sea | [O] |
| **Jungle** | bushes, trees, rocks, **shallow** water sources (3 ponds per side), rivers from the ponds to the bases and to the sea, shores with mud, forest paths | [O] |
| Roads | stone roads on the lanes | [O] |
| Special places | a storm forest (natural lightning), a swamp, a volcano — each in a mirrored pair | [O] |
| **Spirit portals** | in the far corners of the map (cell (10, 10) and its reflection), 6 s channel | [O] (motif: Avatar) |

#### Structures and objectives

| Element | Description | Origin |
|---|---|---|
| Towers | on each of the 3 lanes: tower 1, 2, 3 + inhibitor; 2 towers at the nexus | [B: LoL] |
| **Nation Shrine** | the counterpart of the nexus: destroying it = victory | [B: LoL] + [AI] (name) |
| Jungle (per side) | 5 camps, 3 aggressive camps, 2 buff camps, dark spirits at the portals | [O] (aggressive) + [B: LoL] (buffs) |
| **Epic monsters on islands** | Lion Turtle, Sun Dragons, Face Stealer — on islands in the sea | [O] (motif: Avatar) + [AI] (Face Stealer) |
| Minion waves | 3 melee + 3 ranged, siege every 3rd wave, the first at 1:05, then every 30 s | [B: LoL] |
| Places of sections | on the same map there are places for the Dota-like section (secret shop, runes, shrines, Colossus pits, outposts, lotus pools, side shops), the League-like section (dragons, Great Gloom, crabs, Hungering Spirit) and the Smite-like section (camps) | [B: Dota 2 / LoL / Smite] |

### 8.2 Example maps

All maps in one image (top-down preview):

![Six built-in maps from above](../img/25-map-previews-all.png)

*From the left, top row: Elemental World, Foggy Swamp, Seal Ring; bottom row: Howling Gorge, Ember Pit, Crescent Hollow.*

#### Ember Pit

![Ember Pit map](../img/19-map-ember-pit.png)

A map of the tournament mode: **four lava pits** and eight team platforms connected by stone paths (a grid of 3 × 3 nodes). Teams fight in rounds of 2v2v2v2.
Origin: **[B: LoL]** (rules as in the Arena mode) + **[O]** (lava as terrain that hurts and glows).

#### Howling Gorge

![Howling Gorge map](../img/20-map-howling-gorge.png)

5 v 5 on **one frozen lane** between ice cliffs; the whole map lies on ice. Modes: Frostbridge Brawl and variants.
Origin: **[B: LoL]** (rules as in ARAM) + **[O]** (ice as a surface for bending).

#### Foggy Swamp

![Foggy Swamp map](../img/21-map-foggy-swamp.png)

3 v 3, **two lanes around a swamp**; the roots of a huge banyan tree surround the pit of the **Swamp Monster** boss. It has its own resource pack `map_foggy_swamp` (murky textures).
Origin: **[O]** (a place from the series *Avatar*, mud and murky water as a source) + **[B: LoL]** (a two-lane layout as in the old 3v3 mode).

#### Other maps (briefly)

| Map | Description | Origin |
|---|---|---|
| Crescent Hollow | 3 v 3, two lanes around a moonlit basin, Spirit Altars, a boss pit (preset Hollow Altars) | [O] + [B: LoL] (altar rules) |
| Seal Ring | 5 v 5 around a round track with five Spirit Seals | [B: LoL] (like Dominion) |
| 13 Smite-style presets | Conquest (5 eras), Joust, Duel, Assault, Arena, Slash, Siege, Clash, Domination | [B: Smite] |

### 8.3 Map packs and custom maps

| Element | State |
|---|---|
| `map_elemental_world` | a pack only for the main map: textures, sounds, music (placeholder) |
| `map_foggy_swamp` | murky swamp textures |
| `autumn_realm` | the main map in autumn colours |
| Custom maps (`custom_maps/*.emap`) | created in the map maker; currently none is saved |

---

## 9. Example champions (test state)

> **Important: all champions are in a TEST STATE.**
> Numbers, skill sets and names will change. Graphics, models and sounds are **temporary placeholders**. The champions serve to check the engine's mechanics — this is not yet the final roster of the game.

### 9.1 How many champions there are

| Group | Number | Where |
|---|---|---|
| Built-in | **73** (Water 14, Earth 15, Fire 14, Air 15 — including the Avatar and Dark Avatar, Non-benders 15) | `src/game/champions/` |
| `.champ` files | **22**: 12 own champions, 8 template examples (`kit_*`), 1 test champion, 1 example, 1 empty sketch from the maker | `custom_champions/` |
| Total champion files | **95** | |
| Resource packs | a pack can carry its own champions (e.g. a voluntary fan pack, off by default) | `resourcepacks/` |
| Skills in the list | **530** (73 × 6 skills + 27 Q options + 65 special skills) | `dump_content` |

The champion names are generic and own (no names protected by copyright). The first 10 champions and their names were proposed by the AI assistant **[AI]**; the following packs came about at the author's request for "about 60 more" champions **[O] + [AI]**.

Below are the **6 most unique champions**. Each shows a different engine mechanic.

### 9.2 Avatar Kyren (and his twin: Dark Avatar Vael)

| Feature | Value |
|---|---|
| Element | Air + **all four elements** |
| Role | Mage (ranged) |
| Idea | The "Avatar" type: one skill from each element, long cooldowns, little health — powerful, but difficult. At most one Avatar per team. |

| Key | Skill | What it does |
|---|---|---|
| P | Elemental Cycle | use skills of water, earth, fire and air in any order → the next skill +40 % |
| Q | choice: Air Blade / Rock Throw / Fire Bolt | Q from three different elements |
| W | Tidal Coil | a water wave: pushes back and slows |
| E | Stone Bastion | an earth pillar under an enemy (knock-up); needs earth under the Avatar's feet |
| R | Dragon Spiral | a cone of fire, burns for 2 s, sweet spot |
| T | Wind Spiral | a small tornado (knock-up) |
| Y | Avatar State | glowing eyes: flight, +50 % power, +25 % skill size and movement speed for 6 s |
| W + T | **Tidal Typhoon** | own combined skill: a wave through your own tornado becomes a water typhoon |

**Dark Avatar Vael** — the same set "in other hands": Dark Cycle, Dark Spiral, Dark State; his W + T combination gives **Black Maelstrom** (a black whirl that pulls in enemies). The Avatar and the Dark Avatar share a uniqueness group — in a match there can be only one of the pair.

**What is unique:** the champion combines skills of four elements, has a passive for a cycle of elements and **own combined skills**.
**Origin:** the Avatar type and the "one per team" rule — **[O] (motif: Avatar)**; the skill set, numbers and the W + T combination — **[AI]**.

### 9.3 Moon Weaver

| Feature | Value |
|---|---|
| Element | Water / blood |
| Role | Assassin (ranged) |
| Idea | A bloodbender who is really dangerous **only at full moon** — then she can control one enemy like a puppet. |

| Key | Skill | What it does |
|---|---|---|
| P | Night Veins | faster on her feet |
| Q | choice: Water Whip / Ice Shards / Ice Spear | |
| W | Blood Thread | a thin thread: slows and deals +3 % of current health |
| E | Crimson Tide | a short fan of blood; the tip hits harder (sweet spot) |
| R | Pulse Lock | **only at full moon**: takes control of one enemy (2 s); her only targeted skill |
| T | Night Veil | +35 % movement speed |
| Y | Blood Moon | a delayed red explosion: silences, +8 % of missing health |

**What is unique:** the champion's strength changes during the match together with the **sky clock** — she is strongest at 55:00–57:00.
**Origin:** bloodbending only at full moon — **[O] (motif: Avatar)**; the set and numbers — **[AI]**.

### 9.4 Basalt Hermit

| Feature | Value |
|---|---|
| Element | Earth |
| Role | Terrain-controlling mage |
| Idea | A hermit who "carves the arena into narrow corridors" — he fights with walls, not with damage. |

| Key | Skill | What it does |
|---|---|---|
| P | Seismic Sense | feels footsteps through the ground |
| Q | choice: Lift and Throw / Raise Stone / Stone Push / Stone Wall / Earth Pillar | |
| W | Lane Line | a very long, thin wall: 5 segments, 2 levels of height |
| E | Trap Pit | a ring of stone closes around a point (earth root) |
| R | Splitting Column | a narrow pillar; aimed **where the champion looks** |
| T | Pebble Spray | a short cone of pebbles |
| Y | Stone Maze | two rings of tall walls: a maze around a point |

**What is unique:** it uses the system of **wall segments**, traps from terrain height and aiming by facing direction.
**Origin:** wall segments and height — **[O]**; the set and numbers — **[AI]**.

### 9.5 Iron Warden

| Feature | Value |
|---|---|
| Element | none (non-mage) |
| Role | Tank (melee), resource: Energy |
| Idea | An engineer in a **walking steam machine** made of riveted plates — a mechanical tank in a world of magic. |

| Key | Skill | What it does |
|---|---|---|
| P | Riveted Hull | extra tenacity |
| Q | choice: Chi Strike / Knife Throw / Bolas Throw | |
| W | Piston Punch | the arm's piston pushes forward into a blow that knocks back |
| E | Shock Grip | an electric grapple on a rope: stuns the first one hit |
| R | Steam Vents | hot steam comes out of the machine and moves with it: slows |
| T | Plate Armour | extra plates: a big shield |
| Y | Jet Leap | a jet jump of the machine, knocks up enemies on the way |

**What is unique:** it shows that a non-mage can have a full, "technical" kit in a game about magic.
**Origin:** the idea of a "robot tank" — **[O]**; the champion design and numbers — **[AI]**.

### 9.6 Voltaic Seer

| Feature | Value |
|---|---|
| Element | Fire / lightning |
| Role | Mage (ranged), resource: Fuel |
| Idea | A patient storm summoner who **sends incoming lightning back** towards the opponent. |

| Key | Skill | What it does |
|---|---|---|
| P | Static | basic attacks chain through water |
| Q | choice: Lightning Bolt / Spark Volley / Fire Bolt | |
| W | Return Current | a 0.8 s window: lightning that hits you flies on towards the cursor |
| E | Skyfork | a long, piercing lightning bolt; the last 20 % of the flight hits +25 % (sweet spot) |
| R | Charged Air | a humming field: slows and shocks |
| T | Thunderclap | a strike from above after 0.6 s, stuns; the centre +30 % |
| Y | Tempest Verdict | a huge storm that strikes again and again (also through walls) |

**What is unique:** it shows the whole chain of interactions **water → wet → lightning** and lightning redirection.
**Origin:** lightning redirection — **[O] (motif: Avatar)**; lightning over water — **[AI]**; the set — **[AI]**.

### 9.7 Elder Bamboo (an own champion, `.champ` file)

| Feature | Value |
|---|---|
| Element | Water / wood (plants) |
| Role | Tank, group: Spirit |
| Idea | A great forest spirit of living bamboo (+15 % size) — **it creates terrain**: roots, thickets, hidden saplings. |

| Key | Skill | What it does |
|---|---|---|
| P | Sap Mending | every 12 s the next attack drinks sap from the roots: +40 damage and heals 6 % of max health |
| Q | choice: Water Whip / Water Wave / Ice Spear | |
| W | Root Lash | a root holds the first one hit by the legs for 1.2 s (**fire burns through the root**) |
| E | Sapling Toss | a hidden sapling (30 s); the first enemy within range 400 makes it move at them and explode (35 % slow) |
| R | Bamboo Thicket | a thick bamboo grove for 12 s: a place to hide |
| T | Trunk Sweep | a swing of the trunk: knockback 200, 30 % slow |
| Y | Grove Awakening | the grove awakens: a wide wave of roots holds every enemy by the legs for 1.3 s |

**What is unique:** built **entirely from a text file** (no C++ code) — proof that the `.champ` system is enough for a full champion.
**Origin:** plant bending and fire vs roots — **[O]**; the champion design — **[AI]** (at the author's request for own, original champions).

### 9.8 Honourable mentions

| Champion | Why it is worth knowing |
|---|---|
| Cinder Ronin (`.champ`) | every 4 minutes he respawns at the place where he died |
| Kit Patient Duelist (`.champ`) | strikes from waiting + vital points |
| `kit_*` files (8) | each shows different kit templates — ready examples for learning how to create champions |

---

## 10. Switchable, unused and possible features

### 10.1 Switchable features (OFF by default)

They are switched on by the map (key `features`) or by the lobby owner (**Lobby → Features**). The **Dota-like** game set switches on all seven at once (`features = 127`). Origin of the whole group: **[B: Dota 2]**.

| Feature | Rule | Origin |
|---|---|---|
| Buyback | after death pay 200 + 40 × level gold to return at once; CD 5 min | [B: Dota 2] |
| Courier | buy anywhere; the item arrives after the courier's journey (600 u/s) | [B: Dota 2] |
| Neutral items | monsters can drop them (25 %); tier = 1 + minutes/10 (max 4); one neutral slot | [B: Dota 2] |
| Scepter upgrades | Sage Scepter upgrades the ultimate (+30 % damage, −20 % CD, +15 % size) or replaces / adds a skill | [B: Dota 2] |
| Talents | levels 10 / 15 / 20 / 25: one of two bonuses | [B: Dota 2] |
| Invisibility | Shade Blade: invisibility for 10 s; true sight from towers (700) and Sentry Lantern (900) | [B: Dota 2] |
| Glyph | the team's structures are untouchable for 5 s; CD 5 min | [B: Dota 2] |

### 10.2 Other switches and parts of code unused by default

| Element | State | Origin |
|---|---|---|
| Ban phase | exists, off in draft modes | [B: LoL] |
| Classic recall (channel) | a map setting; the companion is the default | [B: LoL] |
| Soft level cap after 30 | off (`soft_cap = 0`) | [AI] |
| League / Dota / Smite / Margonem sections | off in Elemental-Moba; switched on by a game set, a version or `allow` lines | [O] + [B: …] |
| Mechanics of other games "left in the code" | the author asked for them to be marked and available for mixing games | [O] |
| Height / hitbox / turning / stat systems of League, Dota, Smite | per map or setup; Elemental by default | [O] + [B: …] |
| `allow.aspects = 0` | aspects can be switched off | [O] |
| Aiming by facing direction | an option; currently only a few skills use it | [O] |
| Teleportation | possible in code; for now only a few blinks / teleports | [O] |
| Attack while moving, area AA, hitbox aimed higher | first "the mechanic itself", now set in the champion maker | [O] |
| Face, hand, voice control; bending gesture mode; eye casting in third person | off | [O] |
| Top-down camera | a debugging / design option | [O] |
| Developer view (hitboxes only) | in training only (Ctrl+Shift+D) | [O] |
| Training tools on the server | a server option | [O] |
| Server options | registration / login, server password, platform restriction, queue mode, custom emotes, custom champions, forcing server textures, repeated nicknames | [O] + [B: Minecraft] |
| Items of the `lol` mod | exist only in the `lol-mod` version | [B: LoL] |
| Margonem-style chances (dodges, "very", critical CC, unavoidable) | in the code, the section is off by default | [B: Margonem] + [O] |
| Shadows (shadow maps) | **not implemented yet** — described as the next step of the renderer | [AI] |

### 10.3 What can be done with the current code and makers — without programming

| Goal | How | Tool |
|---|---|---|
| A new champion | a `.champ` file or the champion maker; "Test in practice" starts a training match at once | [creators/champion-maker.md](creators/champion-maker.md) |
| A new map | the map maker: terrain, symmetry, lanes, towers, objects → an `.emap` file | [creators/map-maker.md](creators/map-maker.md) |
| New items, units, sets (runes, masteries, keystones) | makers of items, units and sets → lines in a version file | makers (Item / Unit / Loadout Maker) |
| An own game version | a folder `versions/<name>/` with a version file; the server sends it to players | text editor |
| An own mode | combining a map, systems, rules and patches into a game set | lobby, version files |
| New graphics, sounds, languages | a resource pack (the first in order wins) | [`../making-a-pack.md`](../making-a-pack.md) |
| A balance change | a patch that overwrites values (the highest priority) | version files |
| A "mixed" game | e.g. Elemental champions on Dota-like rules — every champion has stats for every system | lobby |

Origin: the makers in the game and "everything can be changed" — **[O]**; implementation — **[AI]**.

---

## 11. Graphics and media — current state

> **All graphics, 3D models, animations, effects, sounds, voices, music and icons are currently TEMPORARY PLACEHOLDERS.**
> They were created mostly automatically: by local AI tools for image generation and procedurally (scripts). Their quality can be improved **in every aspect**, and every file can be **entirely replaced** with a resource pack — without changing the game code.

### 11.1 How the current media were made

| Kind | Current state | How it was made |
|---|---|---|
| Icons, textures, champion art | placeholder | local ComfyUI + the FLUX.2 klein model (4B / 9B), generated on the author's computer |
| Icons of stats and item parts | placeholder | procedurally (Python, PIL) |
| 3D models (`.glb`) | placeholder | Blender in headless mode: models from front / back / side views, skeleton, animations; buildings, trees, rocks from simple solids |
| Animations | simple | generated by scripts in Blender |
| Skill effects | simple shapes and particles | the game renderer |
| Sounds | placeholder | procedurally (Python, numpy) and FL Studio (rendered from the command line) |
| Announcer voice | placeholder | English: Piper TTS; Polish: Chatterbox (checked automatically by faster-whisper) |
| Music | placeholder | files `menu.wav`, `match.wav` from the default pack |
| Maps | correct layouts, simple textures | a map generator + textures from AI and ImageMagick |

The default pack currently contains among others about **1430 icons**, **383 model files** and **239 sounds**. The author's goal for the future: model quality "like League of Legends or better", with lower settings as simplified versions of the highest.

### 11.2 How to replace the media

1. **Create a resource pack** — a folder in `resourcepacks/` with the same file paths as the default pack.
2. **Replace only what you want** — a pack does not need to have all files; missing files are taken from the next packs.
3. **Set the order** — the first pack that has a given file wins: my packs → lobby packs → version pack → map pack → default.
4. **Formats**: models `.glb`, images PNG, sounds **WAV** (other sound formats are not supported).
5. **Share** — the server sends the packs to players; manifests with hashes keep them consistent.

Literally everything can be replaced: models, animations, icons, loading screens, the menu, pings, sounds, music, voices. In addition, the **developer view** shows only the hitboxes, so gameplay can be checked independently of the graphics.
Origin: "packs for everything" — **[O] + [B: Minecraft]**.

---

## 12. What the game looks like now — screenshots

The screenshots were taken on 28.11.2026 from a real game window (build `0ac5277`). All graphics in the screenshots are **placeholders** (section 11). Players other than the local one are bots.

### 12.1 Menu and lobby

![Main menu](../img/01-menu.png)

**Main menu.** Three columns: **Play** (training, watching bots, multiplayer, hosting a match and a server, match history, options), **Collection** (champions, items and builds, setups, custom champions, interactions, version) and **Create** (five makers). The version "official-0.1" is labelled as a build with placeholders. The makers available straight from the menu are an **[O]** element.

![Champion select](../img/02-champion-select.png)

**Champion select / lobby room.** A grid of champions with role and element filters, **Q / G / H** selection rows for the selected champion **[O]**, a 3D stage with the model in the middle, team panels (Fire Nation / Earth Nation **[O]**), chats and lobby settings (Elemental World map, Classic mode). Magma Herald stands on the stage. The screen layout is based on LoL **[B: LoL]**.

![Champion select — rune set](../img/03-champion-select-loadout.png)

**Champion select with an open set (Runes tab).** Marks, seals, glyphs, quintessences and the "Gives in total" sum — old runes **[B: LoL]**. Tabs at the top: Runes, Masteries, Specialisation and Keystone, Build, Levelling and **Aspects** **[O]**.

![Loading screen](../img/04-loading-screen.png)

**Loading screen.** Ten large cards (5 per team) with the champion name, player, readiness state, skill keys, set icons and aspects; the header counts down to the start and shows the 3:00 limit **[O]**. Two cards have a coloured disc instead of artwork — their placeholders are still missing.

![Item browser](../img/14-item-browser.png)

**Items and builds (menu).** Search, stat filters, class tabs, sorting, a grid of about 100 item icons coloured by tier and a "My builds" panel on the right. The shop and builds are based on LoL **[B: LoL]**.

![Setup editor](../img/37-loadout-setups.png)

**Setups (runes, masteries, keystone, build, level order).** On the left ready setups (Mage, Fighter, Tank), in the middle the choice of marks / seals / glyphs and quintessences, on the right a summary. A full setup loaded with one click is **[B: LoL] + [O]**.

![Champion list with numbers](../img/38-champion-list.png)

**Champions — "every number".** A list of champions and the full description of every skill of Ember Monk (Mage, Fire): ranks, damage formulas, cooldowns. The page is dense with data — it shows that the game hides nothing from the player **[O]**.

### 12.2 Match

![Lane skirmish](../img/05-lane-skirmish.png)

**A skirmish in the middle of the map (day).** Ember Monk (fire) shoots a flame at a group of minions next to the big boss Moss Titan. The full HUD is visible: portraits, the list of enemies, minimap, skill bar, and in the top right corner a clock with the announcement **"next: Solar eclipse"** — the sky clock **[O]**.

![Fire skills](../img/06-skills-fire.png)

**Fire skills.** Ember Monk after five skills in a row (training mode: level 18, no cooldowns): a ring of fire spikes with an orange glow and sparks hits a bot. Night, in the background the red shop of the Fire Nation. The effects are simple placeholders.

![Ice skills](../img/07-skills-ice.png)

**Ice skills (night).** Frost Hunter creates a cluster of ice spikes on a mark on the ground. The yellow message "Ice Wall: costs more water than you carry…" shows the rule of the **water resource** — an ice wall needs a source **[O]**.

![Water skills](../img/08-skills-water.png)

**Water skills (day).** Tide Healer and a large glowing bubble of water (a shield) next to the champion. The same message about missing water. This is not a team fight — only the player and one effect.

![HUD close-up](../img/12-hud-closeup.png)

**HUD close-up.** A portrait with level 18, an expanded stats panel, the **P Q W E R T Y + G / H** bar with counters **[O]**, health and resource bars, 9 item slots, buttons (SHOP, SCORE, HOME, AA, DEV, QC, PORT, CAM, FAR) and the description of the skill "Jet Propulsion" with formulas for damage, cooldown, range and cost. The HUD layout is based on LoL **[B: LoL]**.

![Shop in a match](../img/13-shop-in-match.png)

**Shop in a match.** A movable window: search, stat filters, class tabs, sorting, recommended items for the Tank class, an empty inventory, Sell / Undo. Gold: 500. Based on the LoL shop **[B: LoL]**.

![Camera behind the champion](../img/36-camera-behind-3d.png)

**Camera behind the champion (Foggy Swamp map).** The camera of mode 2 behind the champion in the base: a stone platform, the shop building, a bot and the blue sea in the background. It shows the real 3D perspective of the world. Camera behind the champion **[B: Smite]**.

### 12.3 Sky and time

![Night sky](../img/09-night-sky.png)

**Midnight (0:33 of match time).** The camera behind the champion, tilted up: a dark, starry sky above the Fire Nation base with red pagodas. HUD badges: "Night", "Moon" and the announcement "next: Solar eclipse". A day lasts 2 minutes **[O]**.

![Solar eclipse](../img/10-solar-eclipse.png)

**The darkest moment of the eclipse (25:30, noon).** The sky is dark with stars in the middle of the day, vision falls to 5 %, badges: "Moon / New moon / Solar eclipse", the announcement "next: Comet". At this moment all firebending is silenced — the eclipse as a mechanic is **[O] (motif: Avatar)**.

![Comet](../img/11-comet-sky.png)

**Night during the comet (30:48).** The whole sky has a red tint, the HUD shows the badge "Comet" (a bonus for fire) **[O]**. To be honest: in this shot the comet object itself is not visible — only the red sky and the badge.

### 12.4 Terrain

![Lane and jungle](../img/15-terrain-lane-jungle.png)

**Lane and jungle (left edge of the main map).** A paved stone lane with grass in autumn leaves on both sides and dense jungle trees at the edges. Day, no units nearby.

![Jungle and rocks](../img/16-terrain-jungle-rocks.png)

**Jungle on the Fire side.** Dense trees, bushes and a ridge of grey boulders on orange-brown ground. The camera was supposed to show a water source, but the frame shows nearby rocks, not a pond. Rocks and trees are terrain elements that can be destroyed and burnt **[O]**.

![Glacier and sea](../img/17-terrain-glacier-sea.png)

**North pole.** A white-grey, cracked glacier surface, an iceberg (low-poly solids), deep sea water and the top lane leading out to the upper right. The glacier is an unlimited source for water mages **[O]**.

![Sand and tower](../img/18-terrain-sand-turret.png)

**Beach / edge of the Fire Nation base.** Wavy light sand, dark dry land, a red-and-gold structure with a flame in a ring (bottom left) and a black-and-red tower (top). Fire baskets on towers give light at night **[O]**.

### 12.5 Other maps

![Ember Pit](../img/19-map-ember-pit.png)

**Ember Pit.** A mossy stone crossing between four fields of glowing red-yellow lava. The minimap shows a 3 × 3 node grid. A mode like Arena **[B: LoL]**, lava as terrain **[O]**.

![Howling Gorge](../img/20-map-howling-gorge.png)

**Howling Gorge.** One diagonal stone lane with strips of grass at the sides, on a field of white, cracked ice. The minimap shows one long diagonal. A mode like ARAM **[B: LoL]**.

![Foggy Swamp](../img/21-map-foggy-swamp.png)

**Foggy Swamp (oval arena).** Paths of orange leaves cross shallow channels of grey-blue water, large dark swamp trees, a brown monster on the left. The map has its own resource pack **[O]**.

### 12.6 Post-game

![Post-game statistics](../img/22-postgame-statistics.png)

**The "VICTORY" screen, statistics tab.** For each player: level, K/D/A, CS, gold, damage, damage taken, healing, shields, vision and **keystone impact** **[O]**; my team on top, the local player highlighted in yellow. **Note: the numbers are artificial** — they were generated by a test, the match was not played.

![Post-game damage record](../img/23-postgame-damage.png)

**The same screen, "Damage record" tab.** Damage dealt / before defence / mitigated, taken, best hit, best attack, minions, monsters. **Also artificial test numbers.** There is also a third page: sets and keystones.

### 12.7 Map previews

![Preview of the main map](../img/24-map-preview-default.png)

**The Elemental World map from above.** A diagonal deep sea, beaches, glaciers in the corners, three lanes, the jungle with groves, rivers and ponds, two bases (Fire in the bottom left, Earth in the top right corner); 1 pixel = 1 cell. The layout with nations on two sides of the sea is **[O]**.

![Preview of all maps](../img/25-map-previews-all.png)

**Six built-in maps from above.** Elemental World, Foggy Swamp, Seal Ring, Howling Gorge, Ember Pit, Crescent Hollow — the tool `map_preview` draws each map from its data. The different layouts are clearly visible: diagonal, oval, ring, one lane, a grid of pits.

### 12.8 Makers

![Champion maker — skills](../img/26-champion-maker-skills.png)

**Champion maker, Skills tab.** Slots P W E R T Y Q G, sub-tabs (What it is, Numbers, Shape …), sliders for damage, range, width and speed, and a **live preview** with the champion, test dummies and a time slider (a hitbox that changes in time) **[O]**.

![Champion maker — hitbox](../img/27-champion-maker-hitbox.png)

**Champion maker, "Hitbox, model, sounds" tab.** Hitbox circles with offset and radius sliders, body-type buttons, a 3D model preview of Ember Monk with directions 0–7 and the "idle" animation. A body-shaped hitbox **[O]**.

![Map maker — terrain](../img/28-map-maker-terrain.png)

**Map maker, Terrain tab.** Brush / rectangle / line / fill tools, symmetry, a palette (grass, sand, glacier, lava, tree, bush, rock, walls …) and the whole map with a lane, tower markers (T1..T3) and base objects on an empty grassy map **[O]**.

![Map maker — lanes](../img/29-map-maker-lanes.png)

**Map maker, Lanes tab.** Buttons of the three lanes, adding and removing lanes, automatic tower placement, mirroring to the opposite lane, coordinates of points and towers; the selected lane glows yellow **[O]**.

![Item maker](../img/30-item-maker.png)

**Item maker.** A list of all items with prices on the left, on the right the open "Long Spear": a price slider, recipe slots and stat sliders (health, attack, elemental power, defence, speed, haste …) **[O]**.

![Unit maker](../img/31-unit-maker.png)

**Unit maker.** A list of minions, towers, Nation Shrine, spirits, bandits, dragons; the open "Ranged Minion" with percentage sliders (health, attack, defence, speed, range, size), a hitbox and slots for **skills that the unit casts by itself** **[O]**.

![Loadout maker](../img/32-loadout-maker.png)

**Loadout maker, Keystones page.** Tabs (Keystones, Trees, Tree nodes, Shards, Classic runes, Quintessences, Masteries), a list of keystones (Elemental Surge, Stoneheart, Tailwind, Fuel the Fire, Chi Rush) and an editor of the selected one. Most form fields are still empty. Keystones and runes **[B: LoL]**, the maker in the game **[O]**.

### 12.9 3D view

![3D view — crowd](../img/33-view3d-crowd.png)

**The renderer's test scene.** 24 animated champion models in red robes in different poses (one is lying down) on clover grass, next to wavy water. The line of text at the top shows the mode, MSAA, the time and the number of triangles (0.40 million) — an engine performance test.

![3D view — effects](../img/34-view3d-fx-showcase.png)

**Skill effects showcase.** A grid of all elements (ice, fire, water, earth, air, lightning …) in several kinds: ground marks, spikes, projectiles, shields, rings, beams; at the bottom champions casting spells. The best picture of the "look of the elements" — still a placeholder.

![3D view — lake at night](../img/35-view3d-night-lake.png)

**First-person camera at 20:00.** A dark lake with wavy water, trees and a tower on the far shore, grass up close, a dusk sky. It shows lighting that depends on the time of day **[O]**.

> **What is not in the screenshots:** the "Host a match" settings screen (no automatic entry — it needs a mouse click), a real team fight (the bots did not meet the player in a short test) and a visible comet object.

---

## 13. Development plans

**Elemental MOBA is a long-term project.** The author keeps adding new ideas (`SPEC.md` already has 756 recorded requirements) and tests the game personally. Below are things **planned but not yet present in the code** (state as of 28.11.2026, rounds 46–47 in `SPEC.md`).

### 13.1 Planned features

| Area | Plan | No. in SPEC |
|---|---|---|
| **Bots** | much smarter bots that use all the new systems; **difficulty levels** chosen per bot as in the LoL lobby | U-752 |
| **Tutorial** | an own tutorial map (outside the normal map list), missions and explanations of the basics; a tutorial of champion and set selection in the lobby | U-753 |
| **Champion maker** | a choice of which game system the default values come from; collapsible sections; smooth rotation of the model with the mouse; many more kinds of skills, multi-part skills, evolutions, a folder of custom types | U-730…U-734, U-743 |
| Sharing data | sending data from the makers to the server; downloading / syncing without deleting own files | U-735 |
| Lobby | a "show / mute system messages" switch in chat | U-737 |
| **One stacking system** | one simple rule for what stacks and how (CC, damage, areas, buffs): refresh / extend / add / strongest wins / never | U-739 |
| New conditions | states "not … for x time": out of combat, no damage, no attack, no CC | U-740 |
| More parts of a setup | tower behaviour, fountain mechanics, nexus rules (Smite works differently from LoL and Dota), homeguards, respawn times, history of minion behaviours | U-742 |
| Charges and cost | cost at every charge or only at the first | U-746 |
| Lightning redirection | CD 1 s on a miss, 30 s on a successful redirect | U-751 |
| Post-game | checking the charts (they may not work correctly at present) | U-755 |
| Shop | more intuitive, based on how the LoL shop works | U-745 |
| Mouse cursor | based on the electric glove from *The Legend of Korra* | U-727 |
| Fan pack | further champions in the voluntary fan pack (off by default) | U-719 |
| **Full translation into Polish** | the second-to-last task | U-756 |
| Code review | looking for bugs, repetitions and things that only cost performance | U-744 |
| **Code reorganisation** | "absolutely at the very end": every skill and every champion in a readable file structure for manual editing | U-754 |
| Renderer | shadows (shadow maps) as the next step of graphics | — |

### 13.2 Long-term direction

1. **Mechanics first, then looks.** The engine, rules and tools are to be complete; graphics and sound will be replaced later (resource packs).
2. **The game as a platform.** Own versions, champions, maps, items and modes — created in the makers and sent through servers; in the author's intention the game should be "more configurable than Minecraft".
3. **Openness.** Open source (MIT licence), own hosting, no paid shop.
4. **One game, many rule sets.** Developing the sections Elemental / League-like / Dota-like / Smite-like so that every champion can be moved between rule sets.
5. **Order of work** set by the author: fixes and new systems → bots with difficulty levels → tutorial → full translation → code reorganisation.
