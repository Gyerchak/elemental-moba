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
  (the pack's folder)/          1 files
  champions_data/               13 files
  data/                         1 files
  sounds/                       84 files
  champions it carries: 13

---- the pack's own notes (kept by tools/pack_index.py --readme) ----

AVATAR LEGENDS (U-719)
Fan champions of the Avatar series (Avatar: The Last Airbender, The Legend of Korra, Seven Havens) with their real names.
There is no Avatar MOBA: every kit is our own design from the series' most iconic moves (design: research/avatar-legends-design.md
of the work folder), every picture, 3D model and sound is our own fan rendition made by the game's pipeline (tools/art). Nothing
was taken from the shows or from other games.

HOW TO PLAY THEM: put "avatar_legends" in the lobby's packs (step 3). The champions come with it (champions_data/*.champ) and leave
with it; the server sends them to every player.

BATCH 3 (the past Avatars and the Red Lotus): Roku, Kyoshi, Yangchen, Kuruk, Wan, Szeto, Unavaatu (skin: Unalaq), Ghazan, Ming-Hua,
P'Li, Pakku, Jeong Jeong (research/avatar-legends-design.md entries 25-36). Their pictures, sounds: tools/art/avl_batch3.py; models:
tools/art/art_models.py; credits and the fan models worth a look later (not downloaded: Sketchfab needs a login): CREDITS-batch3.txt
(Vaatu by benee, CC-BY; Roku's and Kyoshi's crowns as props, CC-BY). The data lines switch on what their kits use (borrowed skills,
disguise, portals, execution). Stand-ins until the engine has them: Yangchen's Air Spouts lift only her (E5), Unavaatu's Dark Avatar
is a 40 % bigger form (E7). Summons: Fang (Roku's dragon), Light Spirits (Wan), Darkened Spirits (Unavaatu): the summon looks
fang / light_spirit / darkened_spirit (models3d/<look>.glb; without one the game borrows companion_dragon, wandering_spirit, dark_spirit).
