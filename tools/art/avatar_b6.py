"""[U-719] The Avatar Legends pack, batch 6 (spirits, beasts, the mecha and the twins): the words its pictures are made from.

    AVATAR_B6       hq_art.py avatar: (look, the action of the splash, its place) per champion (a skin: "<champion>__<skin>")
    ICON_B6         what each skill icon shows (a description has numbers and rules, not a picture); ICON_NOTE_B6: what a
                    portrait must keep
    FX_B6           a champion's one look for its skill icons ("<champion>:<sub>": only those of that sub-element;
                    "<champion>/<skill>": that one skill)
    SIDE_B6         the reference picture of a long body (model.rig = serpent / koi: tools/art/art_model_blender.py long_main):
                    how it lies in its side picture (art/raw/companion_side/<id>.png, facing left); an animal's side picture
                    when "standing on four legs" is wrong (Appa's six); LEGS_B6: its legs in the splash words
    FROM_B6         a champion whose reference pictures come from another one: ("copy", <pictures' id>) the same pictures (Nyla =
                    the shirshu companion: one animal), ("edit", <id>, words) an edit of that champion's front picture (Wing =
                    his twin Wei's, so the two share a face and a build)
    FORM_B6         a second look of a champion in its form (form_ clips: Hei Bai's six-legged rage): an edit of its side picture
                    → art/raw/companion_side/<id>_form.png (+ its front / back views); [avl-polish] SIX_LEGS_B6: that side picture
                    on six legs (tools/art/six_legs.py)
    SPLASH_REF_B6   a second reference picture for a splash (June rides the shirshu: its side picture)
    NO_MODEL_B6     pictures only, no 3D model here (Appa: a fan-made model comes from another worker)

hq_art.py takes these like batch 5's (tools/art/avatar_b5.py). The four-legged ones (model.body = quadruped) have a side picture
as their reference (like Geet and Ruhi); the koi spirits and the Dragon a side picture of their long body; the Mecha Tank, the
twins and Tui's Yue skin a front picture. Fan renditions made from these WORDS only (research/avatar-legends-design.md entries
61 - 71, "Look"): no frame of the series and no other picture is ever a reference.
"""

AVATAR_B6 = {
    "appa": ("Appa the sky bison from Avatar The Last Airbender, a huge gentle flying bison with thick fluffy white fur, SIX short thick "
             "legs in three pairs with light brown fur on the lower legs, a broad flat beaver-like tail, a big brown arrow marking on the "
             "top of his head pointing forward to his face, big dark kind eyes, two short curved pale horns, a wide flat nose, a leather "
             "saddle with a red and yellow wooden frame on his back",
             "flying through the clouds seen from the side, a three-quarter view from the front left like the reference pictures: his long fluffy body "
             "level, his head turned a little toward us, ONE broad flat paddle tail streaming out behind him, all six short legs hanging down under "
             "his belly, three on the near side in a row",
             "the sky above the snowy peaks of the Eastern Air Temple"),
    "naga": ("Naga the polar bear dog from The Legend of Korra, a big strong polar bear dog, a bear-like dog with thick white fur shading "
             "to pale grey on the legs and belly, a long snout with a black nose, small rounded ears, dark eyes, big furry paws, a thick "
             "bushy tail held low behind",
             "bounding through deep snow at full gallop, snow flying up from her big paws",
             "a snowy Southern Water Tribe plain under a pale morning sky"),
    "nyla": ("Nyla the shirshu from Avatar The Last Airbender, a large shirshu, a heavy low mole-like beast with short dense violet-grey "
             "fur, NO EYES AT ALL (smooth fur where eyes would be), a long narrow tapering snout that ends in a star-shaped ring of many "
             "short pink fleshy feelers round the nose tip, small round ears close to the head, broad front paws with long curved digging "
             "claws, a short thick tail",
             "lunging forward with her long pink tongue lashing out, nose low on the scent",
             "a dusty Earth Kingdom road through a canyon at noon"),
    "dragon": ("a great Fire Nation dragon from Avatar The Last Airbender, a long serpent-like body of glossy red-orange scales with a "
               "pale gold belly, two big leathery red wings, a horned head with a short golden beard, golden cat-like eyes, a wide flat "
               "nose and two long whiskers, a golden mane along the neck, four short clawed legs, a long thin tail ending in a golden tuft",
               "coiling through the air as it breathes a great spiral of fire around itself",
               "the stepped stone ruins of the Sun Warriors' ancient city in a jungle at sunset"),
    "badgermole": ("a badgermole from Avatar The Last Airbender, a huge stocky blind badger-mole, short thick dark grey-brown fur, a broad "
                   "long white stripe from its nose over the top of its head, a long flat snout with a dark nose, tiny closed eyes, "
                   "enormous curved digging claws on its broad front paws, short strong legs, a few small green crystals sprouting from "
                   "its back",
                   "rearing up and slamming its huge claws into the ground as rocks burst up around it",
                   "a vast underground cave lit by glowing green crystals"),
    "la": ("La the Ocean Spirit from Avatar The Last Airbender, a large black koi fish with white swirling markings, long flowing black "
           "fins with white edges and a long trailing forked tail fin, long thin whiskers, a calm pale eye, a faint blue glow inside its "
           "body",
           "rising out of a great swirling wave of glowing water",
           "the Spirit Oasis of the Northern Water Tribe at night under a full moon"),
    "tui": ("Tui the Moon Spirit from Avatar The Last Airbender, a slender white koi fish with black swirling markings, long flowing white "
            "fins and a long trailing tail fin, a calm dark eye, a soft silver-white glow",
            "circling in a ring of silver moonlight and water drops",
            "a moonlit pond in the Spirit Oasis with the full moon reflected in it"),
    "tui__yue": ("Princess Yue from Avatar The Last Airbender as the Moon Spirit, a slender gentle young woman of sixteen, pale skin with a "
                 "soft silver glow, long white hair in a high style with two loops and a small silver ornament, the rest of her long white "
                 "hair falling down her back, kind blue eyes, a flowing pale blue and white moon gown with silver trim and long sleeves, a "
                 "white fur collar",
                 "rising into the night sky with her arms open as she becomes the moon, silver light pouring from her",
                 "the Spirit Oasis under a full moon"),
    "hei_bai": ("Hei Bai the forest spirit from Avatar The Last Airbender, a large gentle panda-like spirit with a round white body, black "
                "ears, black shoulders and black legs, a wide white face with black patches round its calm dark eyes, a small black nose",
                "roaring a ring of sound that flattens the bamboo, the shadow of its six-legged rage form looming behind it",
                "a burnt bamboo forest at dusk with a village of tiled roofs beyond"),
    "mecha_tank": ("an Equalist mecha tank from The Legend of Korra, a squat two-legged walking machine of riveted bronze-grey steel "
                   "plates in a 1920s style, a boxy armoured hull with a small round glass cockpit dome on top with a goggled pilot "
                   "inside, round glowing green core lights on its chest, two thick mechanical arms, the right arm ending in a big "
                   "three-fingered claw, the left arm ending in a short cannon, short thick legs with wide flat feet, dark seams and "
                   "brass rivets, small blue-white electric arcs on the hull",
                   "firing its cannon with a bright muzzle flash as blue-white electricity crackles over its hull",
                   "a foggy Republic City street at night with searchlights sweeping"),
    "wei": ("Wei from The Legend of Korra, a lean young man of eighteen, one of identical twin brothers, short black hair parted from right "
            "to left, olive-green eyes, a cocky grin, a green and silver Metal Clan outfit: a dark green tunic with silver plates on the "
            "shoulders, a round silver necklace, a belt with a round buckle, a silver band on his left upper arm, grey trousers, black "
            "boots",
            "flicking a flat metal disc side-arm with a cocky grin, two more discs spinning through the air",
            "a sunny Metal Clan sports court in Zaofu under the great metal domes"),
    "wing": ("Wing from The Legend of Korra, a lean young man of eighteen, one of identical twin brothers, short black hair parted from "
             "left to right, olive-green eyes, a grin, a green and silver Metal Clan outfit: a dark green tunic with silver plates on the "
             "shoulders, a pointed silver necklace, a belt with a hexagonal buckle, a silver band on his right upper arm, grey trousers, "
             "black boots, a little broader in the shoulders",
             "heaving a big boulder up out of the ground with both arms, dust falling from it",
             "a Metal Clan training yard in Zaofu under the great metal domes"),
}
ICON_B6 = {
    # Appa
    "warm_fur": "a small figure resting against the thick warm white fur of a huge sky bison, soft golden light",
    "tail_slap": "a broad flat white-furred tail sweeping sideways in a wide arc, soldiers thrown back by a gust",
    "heavy_landing": "a huge white sky bison landing heavily, a ring of dust bursting out under it",
    "yip_yip": "a white sky bison with a brown arrow on its head flying up into the clouds, riders on its saddle",
    "bison_bellow": "a white sky bison's open mouth sending out a rolling ring of shockwave, no sound lines, no letters",
    "evacuation_flight": "a white sky bison flying away over a burning city wall with people crowded on its saddle",
    # Naga
    "momentum": "a white polar bear dog running at full speed, snow streaming behind in long lines",
    "bite": "the open jaws of a white polar bear dog snapping forward",
    "snowfield_charge": "a white polar bear dog charging head down through a snowfield, snow bursting up",
    "snow_dive": "a white polar bear dog diving head first into deep snow, a burrow trail behind",
    "snow_pounce": "a white polar bear dog pouncing through the air with its big front paws forward",
    "frozen_stampede": "a white polar bear dog stampeding forward on a road of ice, frost and snow flying",
    # Nyla
    "nose_for_trouble": "an eyeless violet-grey snout with a star of pink feelers sniffing a faint glowing trail",
    "paralysing_tongue": "a very long pink tongue lashing out from an eyeless violet-grey snout, a small pink flash at its tip",
    "scent_track": "a star of pink feelers on an eyeless snout raised high, glowing scent trails in the air around it",
    "wall_climb": "a violet-grey mole-like beast with big claws climbing up a stone wall",
    "snap_bite": "the jaws of an eyeless violet-grey beast snapping shut, a ring of pink feelers round the nose",
    "run_them_down": "an eyeless violet-grey mole-like beast running low and fast, dust streaming behind",
    # the Dragon
    "dragon_scales": "close glossy red-orange dragon scales with flames sliding off them harmlessly",
    "dragonfire_stream": "a red dragon's head breathing a long curving stream of fire",
    "tail_sweep": "a long red dragon tail with a golden tuft sweeping in a wide arc",
    "wing_dive": "a red dragon diving low on spread leathery wings, a trail of fire under it",
    "dance_of_the_masters": "a spinning ring of fire in many colours rising from the ground, two dragon shapes circling it",
    "sun_warriors_judgment": "two great dragons breathing a wide fan of fire in many colours over a stone stair",
    # the Badgermole
    "blind_seer": "a blind badger-mole's long snout pressed to the ground, faint rings of vibration spreading through the earth",
    "claw_burrow": "huge digging claws tearing into the ground, rocks and dirt flying",
    "tunnel_network": "a round dark tunnel mouth in a rock face, a second one far behind it",
    "cave_in": "the ground caving in into a round pit of broken rock",
    "rock_hide": "plates of grey rock growing over a badger-mole's dark fur like armour",
    "mother_mountain": "a mountain of rock rising up round a huge badger-mole, green crystals glowing",
    # La
    "eternal_tide": "a black koi with white markings circling in a glowing pool of water",
    "water_pillar": "a tall spinning pillar of water rising from a pool, a black koi at its top",
    "arm_of_the_ocean": "a huge arm of sea water reaching out and grabbing",
    "tidal_wave": "a great tidal wave curling over, white foam at its crest",
    "whirl_of_the_deep": "a deep swirling whirlpool of dark water seen from above",
    "koizilla": "a giant glowing blue water koi spirit rising out of the sea over tiny ships",
    # Tui
    "moons_light": "a full moon shining silver light down on calm water",
    "moonbeam": "a beam of silver moonlight rolling across the water",
    "tide_pull": "the moon pulling a swirl of water up toward it",
    "silver_shield": "a bubble of glowing silver water round a figure",
    "reflection": "the moon reflected in still water, a ripple of silver light thrown back",
    "moons_embrace": "a white koi and a circle of silver moonlight round figures standing safe in it",
    # Hei Bai
    "calm_panda": "a large gentle black and white panda spirit sitting calmly among bamboo",
    "bamboo_growth": "green bamboo shoots bursting up out of the ground in a thick grove",
    "sonic_blast": "a black and white spirit's open mouth sending out rings of shockwave that flatten the bamboo, no letters",
    "spirit_doorway": "a glowing round doorway of light in a forest, a panda spirit stepping through",
    "rage_shift": "a black and white panda spirit turning into a dark six-legged monster with a white mask face and red eyes",
    "rampage": "a dark six-legged spirit monster rampaging through a wooden house, splinters flying",
    # the Mecha Tank
    "armour_plating": "thick riveted bronze-grey steel plates of a machine's hull, a dent where a blow bounced off",
    "rocket_fist": "a big mechanical claw fist flying forward on a rocket flame, a cable behind it",
    "grapple_cable": "a steel grapple hook on a cable flying forward and biting into a wall",
    "electro_arc": "blue-white electric arcs crawling over a riveted steel hull",
    "missile_pod": "six small rockets flying out of a pod in a fan, smoke trails",
    "siege_mode": "a walking machine planted low with braces in the ground, its long cannon firing a beam",
    # Wei
    "twin_rhythm": "two flat metal discs spinning side by side in step, two twin silhouettes behind them",
    "disc_volley": "three flat metal discs flying out one after another, bouncing",
    "disc_catch": "a hand catching a flying metal disc, a spark where it lands",
    "metal_meteorite": "a dark heavy chunk of meteorite metal hurled through the air",
    "cable_dash": "a metal cable shot from a wrist pulling a young man through the air",
    "disc_storm": "five flat metal discs flying out in a wide fan from two sweeping arms",
    # Wing
    "brothers_rhythm": "two twin brothers back to back, a boulder and a metal disc between them",
    "boulder_lift": "a big boulder lifted up out of the ground, dust falling from it",
    "metal_clan_wall": "a long wall of stone rising out of the ground across a path",
    "metal_plate": "silver metal plates closing over a young man's chest and shoulders",
    "hand_off": "a young man dashing toward his twin brother's outstretched hand",
    "boulder_fan": "three boulders flying out in a fan from two heaving arms",
}
# what a portrait must keep
NOSE = ("a long narrow mole-like snout whose tip is a star-nosed mole's nose: a ring of many short soft plump pink fleshy finger-like "
        "feelers round the nostrils, soft, not spikes, not thorns, not a pig's snout")
ICON_NOTE_B6 = {"nyla": f"a face with NO EYES and no eyelids at all, only smooth violet-grey fur where eyes would be, {NOSE}",
                "appa": "a huge bison's broad flat round face, not a dog, not a goat, not a cow: the big brown arrow marking on the "
                        "forehead pointing down to the nose, two short curved pale horns, small ears out to the sides, a wide flat nose, "
                        "thick white fur",
                "naga": "pure snow-white fur (not beige, not tan, not a wolf), a broad bear-like head with small round ears, a black nose, "
                        "cold pale icy blue light",
                "badgermole": "tiny closed eyes, the white stripe over the head",
                "mecha_tank": "a machine, not a person: the glass cockpit dome with the goggled pilot, the riveted bronze-grey hull",
                "la": "a koi fish, not a dragon, no horns: a black body with white swirl markings, not orange, not gold",
                "tui": "a koi fish, not a dragon, no horns: a pure white body with black swirl markings, not orange, not gold",
                "dragon": "a dragon's head, not a fox, not a cat, no fur: shining red scales, a long snout with nostrils, golden cat "
                          "eyes, two horns swept back, long whiskers, a cream beard, small spines down the neck"}
# the creatures' icons in their own colours (not a non-bender's yellow-green smoke and leather)
FX_B6 = {"appa": "white fur, brown, clouds and wind",
         "naga": "white fur, snow and pale icy blue",
         "nyla": "violet-grey fur, pink, dust",
         "dragon:Physical": "red-orange scales, gold, fire",
         "badgermole": "brown rock and stone, dark fur, small green crystals",
         "la": "dark water with white streaks, a soft blue glow",
         "tui": "silver-white moonlight on water, soft glow",
         "hei_bai": "black and white fur, pale green bamboo, a dark violet glow",
         "hei_bai/rage_shift": "black fur, a white mask, red eyes, a dark violet glow",
         "hei_bai/rampage": "black fur, a white mask, red eyes, splinters",
         "mecha_tank": "riveted bronze-grey steel, green lights, blue-white electric arcs",
         "wei": "silver metal discs with a black stripe, green and silver, motion lines",
         "wing": "brown rock, grey metal, dust"}
# a long body's side picture: the creature lies level, so its spine runs along the picture (art_model_blender.long_main)
SIDE_B6 = {
    "appa": "full body side view of one huge six-legged bison facing left, standing, SIX legs: three short thick legs on the near "
            "side (a front, a middle and a hind leg) and three on the far side, a round fluffy body as big as a house, the broad flat "
            "tail behind, the whole animal visible",
    "dragon": "full body side view of one long dragon facing left, flying level, its long serpent body stretched out horizontally in a "
              "gentle wave, its two wings raised straight up above its back close together, its four short legs tucked under the body, "
              "its tail stretched out behind, the whole dragon visible",
    "la": "full body side view of one big koi fish facing left, swimming level, its body straight, its long fins and tail fin trailing "
          "behind it, the whole fish visible",
    "tui": "full body side view of one slender koi fish facing left, swimming level, its body straight, its long fins and tail fin "
           "trailing behind it, the whole fish visible",
}
FROM_B6 = {"nyla": ("copy", "companion_shirshu"),
           "wing": ("edit", "wei", "Make this young man's identical twin brother: the same face, the same height and build and the same "
                    "green and silver Metal Clan outfit, but his short black hair parted from left to right, a pointed silver necklace "
                    "instead of the round one, a hexagonal belt buckle, the silver band on his RIGHT upper arm, a little broader in the "
                    "shoulders, a small grin, one single figure, full body, front view, standing straight, both arms hanging down a "
                    "little away from the body with a clear gap between each arm and the body, both hands visible")}
FORM_B6 = {"hei_bai": "Make the same spirit in its rage form: a huge hunched six-legged monster standing on six long black legs in three "
                      "pairs, long shaggy black and dark grey fur, a long body, a pale white mask-like face with glowing red eyes and a "
                      "wide dark mouth, the same size in the picture, full body side view facing left, the whole monster visible"}
SPLASH_REF_B6 = {"june": "companion_shirshu"}
# [avl-polish] the rage form's side picture on SIX legs, made by hand from the four-legged one (tools/art/six_legs.py: FLUX counts no
# legs): id → (the column the body is cut at, the strip of columns stretched into the new room, its width, the far / near front leg's
# copies' shift to the right)
SIX_LEGS_B6 = {"hei_bai": (565, 562, 578, 300, 350, 325)}
LEGS_B6 = {"appa": "six"}  # (an animal's splash: on four legs, else these)
# skill icons drawn from the creature's side picture (the words alone gave the shirshu eyes and a wolf's head): what to keep
ICON_REF_B6 = {"nyla": f"the same animal as in the picture: NO EYES at all, smooth violet-grey fur where eyes would be, {NOSE}"}
# what a splash must keep (June's shirshu kept getting eyes and a boar's snout)
SPLASH_NOTE_B6 = {"appa": "EXACTLY SIX LEGS like in the two reference pictures: three short legs on each side in a row (a front, a middle and a "
                          "hind leg, three brown feet on the near side), ONE broad flat paddle-shaped beaver tail with a rounded end behind "
                          "the body (the tail is not a wing and there are no wings), a big brown arrow on top of the head pointing forward, two "
                          "short curved horns, a gentle kind face, cream-white fur",
                  "nyla": ICON_NOTE_B6["nyla"],
                  "june": f"the shirshu she rides has NO EYES at all, only smooth violet-grey fur where eyes would be, {NOSE}"}
# a picture edited once more (hq_art.py edit <key>: art/raw/<key>.png, the old one kept as art/raw/old/<key>.png): what to change
EDIT_B6 = {"companion_side/companion_shirshu": "Make the same animal in the same pose and the same picture, but its head has NO EYE at all: "
                                               "no eye, no eye slit and no eyelid line, only smooth violet-grey fur where the eye was; "
                                               f"its snout a little longer and narrower, {NOSE}; everything else the same",
           # (the portrait and the splash still drew closed eyelids)
           **{f"hq/{k}/nyla": "Make the same picture, but the animal has NO EYES: remove the eye bumps, the closed eyelids and the eye "
                              "lines completely, only smooth flat violet-grey fur on that part of the head, everything else the same"
              for k in ("icons", "splash")},
           "hq/splash/june": "Make the same picture, but the violet-grey beast she rides has NO EYES: remove its eye and eyelid "
                             "completely, only smooth violet-grey fur on that part of its head, everything else the same"}
NO_MODEL_B6 = {"appa"}
# [avl-polish] a portrait made from its own words (ICON_NOTE_B6 and the generic "close portrait" words left out) and its own seed: La's
# first portrait was a frontal catfish with a spike on its head (its dorsal fin seen end on)
ICON_WORDS_B6 = {"la": "Make a close portrait of this same black koi fish spirit seen in three-quarter profile facing left: its head and the front "
                       "third of its body fill the square picture, a big round calm pale glowing blue eye, a small rounded koi mouth with two "
                       "long thin white whiskers flowing, the white swirl markings across its cheek and back, a wide pectoral fin spread like "
                       "a wing, smooth glossy black scales with a faint blue glow inside, rings of glowing water and drops round it. A koi "
                       "fish: a rounded blunt head, not a catfish, not a dragon, no horns, no spikes on the head, no tentacles"}
ICON_SEED_B6 = {"la": 16}  # (the seed of the picture kept out of six tried: hq_art.own)
# [avl-polish] a splash drawn from renders of the champion's fan-made model (art/raw/<name>.png: tools/art/fan_render.py) — FLUX counts no
# legs, and Appa's splash kept four: two reference pictures show his six, his flat tail and the arrow on his head
SPLASH_PICS_B6 = {"appa": ("fan_refs/appa_3q", "fan_refs/appa_side")}
SPLASH_SEED_B6 = {}
# the eyes in Nyla's skill icons (a closed lid, an eye with a pupil): edited out like her portrait's (hq_art.py edit skill/<id>)
EDIT_B6.update({f"skill/{k}": "Make the same picture, but the violet-grey beast has NO EYES and no eyelids: remove the eye, the closed "
                              "eyelid and the eye lines completely, only smooth flat violet-grey fur on that part of its head, everything "
                              "else the same: the pink feelers, the claws, the glow"
                for k in ("nose_for_trouble", "wall_climb", "snap_bite")})
