Resource pack "Avatar Legends" (avatar_legends)
Fan champions of the Avatar series with their real names (batch 1: Aang, Korra, Toph, Zuko, Katara, Azula, Iroh, Sokka, Suki, Bumi, Ty Lee, Mai): their kits, pictures, 3D models and sounds. Its champions play while it is one of the lobby's packs.
Made for elemental-moba. A pack only changes looks and sounds — and, in data/, the game's numbers and rules (docs/making-a-pack.md).
Packs are used in ORDER (Options → Graphics, the lobby's step 3): the first pack that has a file wins; anything missing comes from
the next pack, then the version's pack, the map's pack and "default".

WHAT GOES WHERE (the same paths as resourcepacks/default/):
  champions/<id>/base/          icon.png, splash.png of a champion without a skin (<id> = its name, lower case, '_' for spaces)
  champions/<id>/skins/<skin>/  icon.png, splash.png, sounds/*.wav of a skin
  models3d/<id>.glb             3D models (<champion>__<skin>.glb a skin's, <id>_lod.glb far away)
  models3d/<id>_01.glb …        numbered VARIANTS of a model: the game key variant.<id> = 02, 01, base picks the order
  textures/                     the ground: one picture per surface (grass, sand, lava, bush …; *.png / *.bmp)
  icons/skills|items|stats|…/   icons (<slug>.png: "Fire Lord's Mantle" → fire_lords_mantle)
  screens/                      menu, loading, victory, defeat pictures
  sounds/ (fx, ui, world, …)    sound effects (*.wav / *.ogg)
  music/                        menu.wav, match.wav
  fonts/                        *.ttf
  data/*.txt, data/*.json       version lines (rules, items, units, mode blocks, patches) used while this is one of the lobby's packs
  champions_data/<id>.champ     champions this pack CARRIES (own-champion files, docs/champion-file.md): they play only while this is
                                one of the lobby's packs (the server sends them to every player)
  pack.txt                      name = …, description = …, kind = …, author = …, loadout = <a game loadout line> (one per line)
  manifest.json                 written by tools/pack_index.py (run it after every change: an old one makes the game search the disk)

THIS PACK HAS:
  champions_data/               1 files
  data/                         1 files
  champions it carries: 1

---- the pack's own notes (kept by tools/pack_index.py --readme) ----

AVATAR LEGENDS (U-719)
Fan champions of the Avatar series (Avatar: The Last Airbender, The Legend of Korra, Seven Havens) with their real names.
There is no Avatar MOBA: every kit is our own design from the series' most iconic moves (design: research/avatar-legends-design.md
of the work folder), every picture, 3D model and sound is our own fan rendition made by the game's pipeline (tools/art). Nothing
was taken from the shows or from other games.

HOW TO PLAY THEM: put "avatar_legends" in the lobby's packs (step 3). The champions come with it (champions_data/*.champ) and leave
with it; the server sends them to every player.

BATCH 1 (12 champions): Aang, Korra, Toph Beifong, Zuko, Katara, Azula, Iroh, Sokka, Suki, Bumi, Ty Lee, Mai.
The pack's rules (data/avatar_legends.txt) switch on the section mechanics these kits use (style, grit, seeking, bailout,
multicast, random rolls, autoattack evasion) while the pack is one of the lobby's packs.

FAN MODELS THAT COULD REPLACE OURS (not downloaded: Sketchfab needs a login). Our models are made by the game's pipeline from
our own pictures. If you download one of these (check its licence on its page; CC-BY needs the author's name in CREDITS.txt,
-NC means non-commercial only), make it a game model with
    python3 tools/art/model_from_file.py <the downloaded .glb / .fbx / .obj> resourcepacks/avatar_legends/models3d/<id>.glb
(it keeps the file's own skeleton and animations; the game needs at least an "idle" clip — docs/champion-file.md section 10).
  aang   Daniel Cardona, CC-BY, 37k faces, "made for a friend", Mixamo-ready (the best candidate)
           https://sketchfab.com/3d-models/none-f0868095cc704fd1bfb729effdc724a1
         usd95, CC-BY, 122k faces  https://sketchfab.com/3d-models/none-3bd2c4b511ef4ba5821c8ff80fada09a
         Sebastian Nebaeus, CC-BY, 986 faces (pixel-art style)  https://sketchfab.com/3d-models/none-61e2dcbcf7dc4eb39bc1192ec1674e34
         Friendl-e-Duck, 1.3k faces, PSX style (provenance not stated)  https://sketchfab.com/3d-models/none-dee9fa49a65d46d0bc3223fd8560ddf5
  korra  the_regressor, CC-BY, 498 faces  https://sketchfab.com/3d-models/none-dcf9e981df2d48759fd14d9fb3cc77f8
         SpoiledCheese, CC-BY, 1k faces (PSX style)  https://sketchfab.com/3d-models/none-89dced4d68524777ba91892fcbb94078
         Galvanicplane, CC-BY, 4.2k faces (may be reworked from another model)  https://sketchfab.com/3d-models/none-cbfa9012eee344f0b291b715ff8e017e
  toph_beifong  hanjisung, CC-BY, 6,956 faces ("for my sister"; isabel.quispe has the same model — provenance unclear)
           https://sketchfab.com/3d-models/none-db7e5723685949e5b49f80e9cdb7e8be
         Skodvirr, CC-BY, a 583k-face bust (no body)  https://sketchfab.com/3d-models/none-6e784c6936c94292aa66a2d5fd69dace
  zuko   Eyuiiii, CC-BY, 6k faces (provenance unclear)  https://sketchfab.com/3d-models/none-374418679d224d948d8165c0539c11c5
         C-List, CC-BY, a 361k-face Sculptris sculpt (not game-ready)  https://sketchfab.com/3d-models/none-0500308e40e34c769561d82d39d9ae13
  azula  sarazamoramx, CC-BY-NC, 82k faces (a class project)  https://sketchfab.com/3d-models/none-30102ef5a54f4619a91e4ebe69d4afc3
  iroh   scoobyhax, CC-BY, 49k faces, a T-pose made in Blender (a good candidate)
           https://sketchfab.com/3d-models/none-7bce598ebe8e4745a32be68dbe971983
  suki   Acalli Twiss, CC-BY, 60k faces, a Maya model (a good candidate)
           https://sketchfab.com/3d-models/none-abcb4c29ebe740b5a9bef640c72cccbe
  katara, sokka, bumi, ty_lee, mai: no full-body fan model with a good licence was found (only game rips, which are excluded).
  Props: Sokka's meteor sword (EmClear, CC-BY) https://sketchfab.com/3d-models/none-ff27a400c44143fba04a924c1a0ad7c0 ,
         an airbender glider (Popcorn WorkShop) https://sketchfab.com/3d-models/none-51e59cfced4c4cc8acffd2d1862af9bf

SOUNDS: voice-less and synthesised (CREDITS.txt also lists the Freesound recordings that could be layered in; they need a login).
