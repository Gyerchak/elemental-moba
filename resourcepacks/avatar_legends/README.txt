Resource pack "Avatar Legends" (avatar_legends)
Fan champions of the Avatar series with their real names (batch 1: Aang, Korra, Toph, Zuko, Katara, Azula, Iroh, Sokka, Suki, Bumi, Ty Lee, Mai; batch 2, The Legend of Korra: Asami Sato, Mako, Bolin, Lin Beifong, Suyin Beifong, Kuvira, Tenzin, Jinora, Opal, Zaheer, Noatak with an Amon skin, Tarrlok; batch 3, the past Avatars and the Red Lotus: Roku, Kyoshi, Yangchen, Kuruk, Wan, Szeto, Unavaatu with an Unalaq skin, Ghazan, Ming-Hua, P'Li, Pakku, Jeong Jeong; batch 4, Seven Havens and the new faces: Pavi, Nisha, Karthik, Jae, Agam, Daemin, Zi, Geet, Ruhi, Tagah, Iroh II, Sozin; batch 5, the Water Tribe chiefs, the twins, the air family and Republic City: Hakoda, Piandao, June, Yakone, Tonraq, Eska, Desna, Gyatso, Ikki, Bumi II, the Equalist Chi Blocker, Huan; batch 6, spirits, beasts, the mecha and the twins: Appa, Naga, Nyla, the Dragon, the Badgermole, La, Tui with a Yue skin, Hei Bai, the Mecha Tank, Wei, Wing): their kits, pictures, 3D models and sounds. Its champions play while it is one of the lobby's packs.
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
  (the pack's folder)/          2 files
  champions/                    124 files
  champions_data/               60 files
  data/                         1 files
  icons/                        347 files
  models3d/                     127 files
  sounds/                       420 files
  champions it carries: 60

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
BATCH 3 (the past Avatars and the Red Lotus): Roku, Kyoshi, Yangchen, Kuruk, Wan, Szeto, Unavaatu (skin: Unalaq), Ghazan, Ming-Hua,
P'Li, Pakku, Jeong Jeong (research/avatar-legends-design.md entries 25-36). Their pictures, sounds: tools/art/avl_batch3.py; models:
tools/art/art_models.py; credits and the fan models worth a look later (not downloaded: Sketchfab needs a login): CREDITS-batch3.txt
(Vaatu by benee, CC-BY; Roku's and Kyoshi's crowns as props, CC-BY). The data lines switch on what their kits use (borrowed skills,
disguise, portals, execution). Stand-ins until the engine has them: Yangchen's Air Spouts lift only her (E5), Unavaatu's Dark Avatar
is a 40 % bigger form (E7). Summons: Fang (Roku's dragon), Light Spirits (Wan), Darkened Spirits (Unavaatu): the summon looks
fang / light_spirit / darkened_spirit (models3d/<look>.glb; without one the game borrows companion_dragon, wandering_spirit, dark_spirit).
BATCH 4 (Seven Havens and the new faces): Pavi, Nisha, Karthik, Jae, Agam, Daemin, Zi, Geet, Ruhi, Tagah, Iroh II, Sozin
(research/avatar-legends-design.md entries 37-48; docs/avatar-legends-batch4.md). The data lines also switch on sleep (Pavi's
lullaby), attaching (Ruhi's tether and ride), dispel (Ruhi, Tagah) and drain (Agam's kachoris heal whoever of her team takes one).
The engine mechanics made for them work everywhere (game/mechanics/legends.cpp): chakras (Pavi's walls and Nisha's stone open at
level 11 in every rule set), a personal comet (Sozin: his firebending as under the comet at half its strength, his screen red),
a mimic of what she saw (Pavi), absorbing damage to let it out (Pavi, Sozin), quenching enemy skills (Tagah), a guardian's share
of her allies' damage (Ruhi), a passive that washes an ally's crowd control off (Daemin). Sounds: voice-less, synthesised
(tools/art/make_sounds.py --avatar; a kalimba for Pavi's lullaby). Pictures and models: our own (tools/art/hq_art.py avatar with
the words of tools/art/avatar_b4.py; the grown-ups' models from A-pose front pictures): Pavi and Nisha have a child's body
(model.body = child), Geet and Ruhi are four-legged cat monkeys (model.body = quadruped: the companion rig; it rears up to cast).
No fan model of the Seven Havens cast, Iroh II or Sozin was found with a good licence (the series is too new; none on Sketchfab).
Stand-ins: Jae's and Iroh II's passives reach the allies only where auras work; Twin Link (Nisha) counts an ally earthbender, as two
Avatars never share a team.
BATCH 5 (the Water Tribe chiefs, the twins, the air family and Republic City): Hakoda, Piandao, June, Yakone, Tonraq, Eska, Desna,
Gyatso, Ikki, Bumi II, the Equalist Chi Blocker, Huan (research/avatar-legends-design.md entries 49-60; docs/avatar-legends-batch5.md).
The data lines also switch on debuff immunity (Tonraq's Frozen Stand, Eska's Cold Resolve). The engine mechanics made for them work
everywhere: a passive on a dash (Bumi II), a passive that works only near water (Hakoda) or only with a named ally near (Desna with
Eska), a passive that shows whom it hurts to the team (June), a gift shield for the nearest ally (Gyatso), a passive's moon scaling
on every skill (Yakone), the condition my_form (Bumi II's glider only after his awakening), an area skill's ally effect (Tonraq's
stand, Desna's tide shield, Gyatso's Undying; Sokka's eclipse haste works now too), a summon whose every 4th bite stuns (Nyla), a
sculpted wall of a custom shape (Huan), Energy Bending breaking a bloodbending hold (Yakone's). Summon looks: shirshu (June's Nyla)
and metal_monument (Huan's Monument) (models3d/<look>.glb). Sounds: voice-less, synthesised (tools/art/make_sounds.py --avatar).
Pictures and models: our own (tools/art/hq_art.py avatar with the words of tools/art/avatar_b5.py; the models from A-pose front
pictures): Ikki has a child's body (model.body = child); the summon looks are our own too (shirshu: the four-legged rig from the
default pack's shirshu companion pictures; metal_monument: built in Blender by tools/art/mode_models.py). No fan model of these
twelve with a good licence was looked for yet. Stand-ins: Eska's Betrothal taunts instead of charming (charm works only in League rules); Desna's
Spirit Tide shields the allies it passes instead of healing them; Bumi II's charge slows instead of knocking back.
BATCH 6 (spirits, beasts, the mecha and the twins): Appa, Naga, Nyla, the Dragon, the Badgermole, La, Tui (skin: Yue), Hei Bai, the
Mecha Tank, Wei, Wing (research/avatar-legends-design.md entries 61-71; docs/avatar-legends-batch6.md). The data lines also switch on
the leash (the Mecha Tank's Siege Mode holds it where it stands while its cannon fires; the Badgermole's tunnel is a portal: on since
batch 3). The engine mechanics made for them work everywhere: passengers (E5: allies ride along on a flight, a pillar or a dash, cast
or attack from it as the skill says, ground skills miss them; Appa, Naga, La, and Yangchen's Air Spouts now lift her companions too),
the condition fighting (Appa's and Hei Bai's passives work out of combat), a passive's heal for every ally in a radius (Appa, Tui),
momentum (Naga), element resists as stats (the Dragon takes half the fire damage), and spirit_return: La and Tui are never shown
killed, they return to the Spirit World (the feed, the banners, the body sinks away in a glow of water). Sounds: voice-less,
synthesised (tools/art/make_sounds.py --avatar); La and Tui fade out with a singing bowl. Pictures and models come later (the art
worker): the animals are four-legged (model.body = quadruped; Appa has model.legs = 6), the koi spirits ask for a rig of their own
(model.rig = koi), the Mecha Tank is broad. Stand-ins: the Dragon's judgment shields the allies it touches instead of healing them; the
Badgermole's mountain is a field (slow, shelter); La's pillar is an updraft; the Mecha Tank's weakness to lightning is not there, its
charged lance is a long line shot (its second autoattack mode in Siege Mode); the twins' passives give +10 % damage only.
