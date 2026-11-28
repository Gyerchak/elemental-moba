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

BATCH 2, THE LEGEND OF KORRA (12 champions): Asami Sato, Mako, Bolin, Lin Beifong, Suyin Beifong, Kuvira, Tenzin, Jinora, Opal,
Zaheer, Noatak (with the Amon skin: champions/noatak/skins/amon/, models3d/noatak__amon.glb) and Tarrlok. The pack's rules also switch
on takedown effects, permanent stacks, team teleports, forging and brittle (Kuvira, Zaheer, Jinora, Suyin, Tarrlok). The engine
mechanics made for them work everywhere (game/mechanics/legends.cpp): spirit projection (Jinora), bending loss (Noatak, given back
by an ally Avatar's Energy Bending), puppets (Noatak, Tarrlok), giant forms (Kuvira's Colossus aspect).

FAN MODELS FOR BATCH 2 THAT COULD REPLACE OURS (not downloaded: Sketchfab needs a login; the same steps as above)
  lin_beifong  FreddieSign, CC-BY, a 778k-face Sculptris sculpt of Lin (fan-made, not game-ready: it needs a retopology)
           https://sketchfab.com/3d-models/none-fab643f60fe9491fafe1955da1d651ca
         (a second "Lin beifong" by joaquinpimentel2010 has exactly the face count of a known game rip: excluded)
  bolin  Galvanicplane, CC-BY, 3.6k faces, and its Pro-bender version (the description says the UVs were unwrapped by hand, so the
           base may be another model: unverified)  https://sketchfab.com/3d-models/none-dc87d5b9a58845869f8d80327776ecf8
           https://sketchfab.com/3d-models/none-8e79e761873a4b80a03ec9910e44c698
         Thiago_Areias, CC-BY, 89k faces, a retopology (provenance not stated)  https://sketchfab.com/3d-models/none-7dd51e839fec44daa561b887aa0a8c6b
  asami_sato, mako, suyin_beifong, kuvira, tenzin, jinora, opal, zaheer, noatak (Amon), tarrlok: no fan model with a good licence
  was found (Kuvira, Zaheer and the Colossus appear only in game-rip sets, which are excluded).
