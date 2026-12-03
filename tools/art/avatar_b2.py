"""[U-719] The Avatar Legends pack, batch 2 (The Legend of Korra): the words the art and sound tools make its champions from.

    AVATAR_B2       hq_art.py avatar: (look, the action of the splash, its place) per champion (+ a skin: <champion>__<skin>)
    AVATAR_SND_B2   make_sounds.py --avatar: (element of the death, pitch, {slot: (shape, [(layer, gain), …])})
    KEEP_ICON_B2    skills named like a skill the game already has (the same move): they keep the game's icon
    ICON_B2         what each skill icon shows; FX_B2: a champion's one look for all its skill icons; ICON_NOTE_B2: what a
                    portrait must keep

The tools of the pack (hq_art.py AVATAR, make_sounds.py AVATAR_SND) take these with AVATAR.update(AVATAR_B2) and
AVATAR_SND.update(AVATAR_SND_B2). A skin is "<champion>__<skin>" (its pictures go to champions/<champion>/skins/<skin>/).
Fan renditions made from these WORDS only (research/avatar-legends-design.md "Look" and "Sound"): no frame of the series and no
other picture is ever a reference; no voices.
"""

AVATAR_B2 = {
    "asami_sato": ("Asami Sato from The Legend of Korra, a nineteen-year-old young woman, pale skin, green eyes, long wavy black hair in a "
                   "loose low ponytail over one shoulder, red lipstick, a dark red and black jacket with a high collar and gold buttons, "
                   "black trousers and tall boots, a brass and bronze electrified glove of riveted plates with a round glowing green core "
                   "on the back of her right hand",
                   "punching forward with the electrified glove as blue-white sparks crackle around it",
                   "a street of Republic City at night with a vintage 1920s red roadster and glowing neon signs"),
    "mako": ("Mako from The Legend of Korra, a tall lean eighteen-year-old young man, slicked-back black hair with a spiky fringe, amber "
             "eyes, thick dark eyebrows, a long red scarf around his neck, a dark green-grey police detective coat over a dark shirt, "
             "black trousers, fingerless black gloves",
             "shooting blue-white lightning from two pointed fingers, the red scarf blowing back",
             "the rooftops of Republic City at dusk with an airship in the sky"),
    "bolin": ("Bolin from The Legend of Korra, a big broad cheerful eighteen-year-old young man with a dimpled grin, short spiky black hair, "
              "green eyes, an earth-green sleeveless pro-bending vest with brown leather pads, brown trousers, a yellow-green scarf, "
              "a small red fire ferret peeking out of his collar",
              "kicking up a flat stone disc and flinging it, a glowing pool of red lava cracking the ground beside him",
              "a pro-bending arena ring over the water with bright stage lights"),
    "lin_beifong": ("Lin Beifong from The Legend of Korra, a strong fifty-year-old woman with a hard stare, grey-streaked dark hair tied "
                    "back short with a long lock at the side, two thin scars on one cheek, steel-grey metalbending police armour "
                    "with layered plate shoulders, a police badge on the chest, wrist cases that hold coiled metal cables",
                    "lashing two metal cables from her wrists, one cable catching a running enemy",
                    "a Republic City police headquarters rooftop at night with searchlights"),
    "suyin_beifong": ("Suyin Beifong from The Legend of Korra, a tall graceful woman in her forties, long wavy black hair with a few grey "
                      "strands, a calm half-smile, a long layered green and gold robe with a wide metal belt, silver-green armour plates "
                      "on the forearms, a small metal crest on the chest",
                      "spreading both arms as curved metal plates rise and close into a shining dome",
                      "the city of Zaofu with great domes of silver and green metal petals in a valley"),
    "kuvira": ("Kuvira from The Legend of Korra, a lean tall woman of thirty with sharp features, a cold confident look, black hair pulled "
               "back into a bun with a loose strand, a dark green military uniform with a high collar, a dark green cape-collar over the "
               "shoulders, silver-green metal plates on the shoulders, black gloves and boots, coils of thin metal strips on her forearms",
               "whipping out long strips of metal that blindfold and bind a row of soldiers",
               "a huge green metal mecha giant standing over a captured city"),
    "tenzin": ("Tenzin from The Legend of Korra, a tall broad bald man of fifty with a blue arrow tattoo from his forehead over the top of "
               "his head, a short dark goatee, calm grey eyes, a long yellow-orange and maroon Air Nation robe with a sash and a maroon "
               "cape-collar, a wooden prayer-bead necklace, sandals",
               "spinning in a deep stance as a circle of wind shields the people behind him",
               "Air Temple Island with its white towers and orange roofs on a bay"),
    "jinora": ("Jinora from The Legend of Korra, a calm girl of fourteen with light brown skin, grey eyes, a long brown ponytail, a blue "
               "arrow tattoo on her forehead and her hands, a yellow and orange Air Nation top with a maroon sash and cape-collar, wooden "
               "prayer beads, no glasses",
               "meditating cross-legged in the air while a glowing blue transparent spirit of herself steps out of her body",
               "the misty Spirit World with glowing floating lights and giant trees"),
    "opal": ("Opal from The Legend of Korra, a young woman of nineteen with a short black bob haircut, green eyes, a blue arrow tattoo on her "
             "forehead, a red-orange and yellow airbender wingsuit with wings of cloth under the arms, a maroon sash, soft boots",
             "diving down from the sky with the wingsuit spread, an air blade in each hand",
             "the silver metal domes of Zaofu under a clear sky"),
    "zaheer": ("Zaheer from The Legend of Korra, a tall lean man of forty, a shaved head, a short black beard, narrow calm eyes, a loose "
               "dark red-grey tunic with a high collar and a sash, plain grey trousers and boots, a small red lotus emblem on the chest",
               "floating up into the air in a perfectly still pose, arms at his sides, wind rushing around him",
               "a mountain temple on a cliff above the clouds"),
    "noatak": ("Noatak from The Legend of Korra, a tall weathered man of fifty with a lined face, short brown hair, piercing blue eyes, "
               "a dark blue Northern Water Tribe coat with a high fur collar, a dark sash, dark trousers and boots, black gloves",
               "one arm reaching out with the fingers closing as a faint red thread pulls at a distant figure",
               "a frozen northern lake at dusk under a pale moon"),
    "noatak__amon": ("Amon from The Legend of Korra, a tall masked man, a smooth white featureless mask with dark red eye shapes and a red "
                     "mark on the forehead, a deep dark grey hood, a long dark grey and black Equalist robe with a red sash, black gloves",
                     "standing tall over a kneeling bender in front of him, his gloved thumb pressed to the bender's brow to take away "
                     "his bending",
                     "a dim arena of the Equalists with red banners and spotlights"),
    "tarrlok": ("Tarrlok from The Legend of Korra, a tall slim man of forty, long dark brown hair in a half-ponytail with two locks at the "
                "front, a sly faint smile, a long blue Northern Water Tribe councilman's coat with white fur trim and a high collar, a "
                "dark vest underneath, silver buttons",
                "both hands raised with the fingers working like a puppeteer as ice darts fly and a waterfall curls behind him",
                "his council office in Republic City with a waterfall wall and blue banners"),
}
# [avl-art] what a portrait must keep (the icon is an edit of the front picture: "the same face" took Amon's mask off)
ICON_NOTE_B2 = {"noatak__amon": "the face always hidden behind the smooth white mask with the dark red eye shapes, under the dark grey hood"}
# skills of batch 2 named like a skill the game already has (the same move): they keep the game's icon
KEEP_ICON_B2 = {"iron_armour", "metal_wall"}
# what each skill icon shows (a description has numbers and rules, not a picture; the image model paints numbers as text)
ICON_B2 = {
    # Asami Sato
    "glove_charge": "a brass and bronze electro-glove with a round glowing green core, sparks crackling round the fist",
    "sparking_cable": "a thin cable lashing out from a glove, crackling with electric sparks along its length",
    "satomobile": "a vintage 1920s red roadster with round headlamps racing forward, dust and speed lines behind it",
    "grappling_hook": "a steel grappling hook flying on a taut cable toward a stone wall",
    "electro_net": "a square net of cable on the ground, electric sparks running along every strand",
    "hummingbird_mecha_suit": "a small round flying mecha suit with spinning rotor blades and missile pods",
    # Mako
    "pro_benders_rhythm": "two fists jabbing in quick turns, small fire pellets flying from each",
    "triple_fire_jab": "three small fireballs flying one after another from a punching fist",
    "flare": "a blinding burst of fire flashing white in the middle",
    "lightning_arc": "two pointed fingers shooting a jagged bolt of lightning",
    "roll_dodge": "a young man in a long red scarf rolling low across the ground",
    "lightning_net": "a net of crackling lightning spread over the ground",
    # Bolin
    "light_on_his_feet": "a big cheerful earthbender springing lightly on his toes, dust puffs under his feet",
    "triple_disc": "three flat round stone discs flung through the air in a row",
    "pebble_snipe": "one small pebble flicked from a finger, flying very far in a straight line",
    "boulder_lift_and_throw": "two arms heaving a huge boulder over a head",
    "lava_surprise": "a patch of ground turning into a bubbling pool of lava",
    "lava_surge": "two palms pressed on the ground as a wide wave of lava rolls forward",
    # Lin Beifong
    "armoured_plates": "overlapping steel police armour plates with a metal badge",
    "wrist_cable": "a steel cable shooting from an armoured wrist and reeling in a figure",
    "bind_and_throw": "a metal cable coiled tight round a figure, swinging it through the air",
    "seismic_stomp": "a boot stamping the ground, a ring of rock bursting up around it",
    "roundup": "many steel cables pulling a group of figures together into the middle",
    # Suyin Beifong
    "master_craftsman": "a metalworker's hands shaping glowing silver-green metal on an anvil",
    "iron_cloak": "a cloak of curved iron plates wrapping round a figure",
    "metal_cable_lasso": "a loop of metal cable thrown like a lasso",
    "masters_touch": "a sword and a shield being forged with silver-green light",
    "zaofu_dome": "curved metal petals closing into a shining silver-green dome",
    # Kuvira
    "conquest": "a dark green military banner with a silver-green emblem planted on a hill",
    "blind_and_bind": "thin metal strips flying out in a fan, wrapping round eyes and wrists",
    "blade_spiral": "a spiral of thin metal blades whirling round a figure",
    "cable_climb": "a metal cable pulling a figure up a sheer cliff",
    "colossus_stomp": "a giant metal foot slamming down, the ground cracking around it",
    "spirit_energy_cannon": "a huge beam of glowing green-white spirit energy firing from a cannon",
    # Tenzin
    "masters_calm": "a calm bald monk with arrow tattoos breathing slowly, soft wind circling him",
    "spiral_kicks": "a spinning kick throwing a fan of pale wind",
    "wind_barrier": "a tall wall of swirling pale wind across a road",
    "whirlwind_hold": "a small whirlwind lifting a figure off the ground and holding it",
    "meditation": "a monk sitting cross-legged in meditation, soft glowing calm around him",
    "guardian_gale": "a great circle of wind closing round a group of figures",
    # Jinora
    "stillness": "a meditating girl fading into thin air",
    "glider_lift": "a wooden glider with orange wings riding the wind",
    "gust_spiral": "a long spiral of wind rolling forward",
    "spirit_projection": "a glowing blue see-through spirit stepping out of a meditating girl",
    "guiding_lantern": "a glowing spirit lantern floating in the dark",
    "spirit_guide": "a glowing blue spirit leading a group of figures through a portal of light",
    # Opal
    "zaofu_heritage": "a young airbender running fast, wind streaming behind her",
    "wingsuit_glide": "a figure gliding in a red-orange wingsuit with cloth wings spread",
    "cyclone_kicks": "a spinning double kick throwing a fan of wind",
    "air_blade_volley": "four pale crescents of air flying out in a fan",
    "metal_run": "a figure running up and over a stone wall in a rush of wind",
    "wingsuit_dive": "a figure in a red-orange wingsuit diving steeply down from the sky",
    # Zaheer
    "beyond_nations": "a red lotus emblem in a cloud of swirling wind",
    "air_fist_combo": "a fist punching a hard blast of wind forward",
    "suffocation": "a figure choking as the air is pulled out of it in a pale stream",
    "cyclone_throw": "a cyclone throwing figures up into the air",
    "air_stride": "a figure stepping lightly on the air over a wall",
    "free_flight": "a bald bearded man floating high in the sky, arms at his sides",
    # Noatak
    "mask_of_equality": "a smooth white featureless mask with dark red eye shapes in a dark hood",
    "water_spout_rush": "a figure riding a tall spinning spout of water",
    "psychic_bloodbend": "a hand with bent fingers, faint dark red threads pulling at a distant figure",
    "northern_water_whip": "a long whip of water cracking forward",
    "electro_glove_arrest": "a black electrified glove jabbing forward, blue sparks crackling",
    "take_bending": "a thumb pressed to the brow of a kneeling figure, the light going out of it",
    # Tarrlok
    "cold_needles": "a spray of thin sharp ice needles",
    "water_dome": "a dome of clear water closing round a figure",
    "ice_dart_barrage": "six ice darts fanned out in flight",
    "puppet_hold": "a hand with fingers like a puppeteer, a figure frozen stiff on dark red threads",
    "task_force_raid": "two dark-clad officers rushing in at night",
    "council_of_puppets": "two raised hands working the fingers, three figures hanging on dark red threads",
}
# [avl-art] a champion whose skills share one look that is not its sub-element's (Asami's gadgets: electric, not smoke and leather);
# "<champion>:<sub>": only its skills of that sub-element
FX_B2 = {"asami_sato": "blue-white electric sparks, brass and bronze machinery",
         "noatak:Physical": "dark grey and deep red, a cold faint light"}  # (his mask and glove: not a non-bender's smoke and leather)

# id: (element of the death, pitch, {slot: (shape, [(layer, gain), …])}) — the slots p w e r t y (p: the passive's own sound)
AVATAR_SND_B2 = {
    "asami_sato": ("Non-bender", 1.1, {"p": ("auto", [("zap", 1), ("metal", 0.3)]), "w": ("cone", [("zap", 1), ("metal", 0.5)]),
                                        "e": ("dash", [("drone", 1), ("wind", 0.6)]), "r": ("bolt", [("metal", 1), ("knife", 0.4)]),
                                        "t": ("field", [("zap", 0.8), ("metal", 0.4)]), "y": ("tornado", [("drone", 1), ("zap", 0.5), ("wind", 0.5)])}),
    "mako": ("Fire", 1.05, {"p": ("auto", [("fire", 1)]), "w": ("bolt", [("fire", 1), ("hiss", 0.4)]), "e": ("burst", [("fire", 1), ("boom", 0.4)]),
                            "r": ("bolt", [("zap", 1.1), ("thunder", 0.5)]), "t": ("dash", [("cloth", 0.8), ("wind", 0.5)]),
                            "y": ("field", [("zap", 1), ("thunder", 0.9)])}),
    "bolin": ("Earth", 0.9, {"p": ("auto", [("rock", 1), ("taps", 0.3)]), "w": ("bolt", [("rock", 1), ("wind", 0.3)]),
                             "e": ("bolt", [("taps", 1), ("rock", 0.4)]), "r": ("boulder", [("rock", 1), ("rumble", 0.6)]),
                             "t": ("field", [("fire", 0.6), ("rumble", 0.8)]), "y": ("wave", [("rumble", 1.1), ("fire", 0.7), ("boom", 0.5)])}),
    "lin_beifong": ("Earth", 0.85, {"p": ("auto", [("metal", 1), ("rock", 0.3)]), "w": ("bolt", [("metal", 1), ("knife", 0.3)]),
                                    "e": ("bolt", [("metal", 1), ("rock", 0.5)]), "r": ("burst", [("rock", 1.1), ("rumble", 0.8)]),
                                    "t": ("boulder", [("metal", 0.9), ("gong", 0.3)]), "y": ("burst", [("metal", 1), ("rumble", 0.9), ("zap", 0.3)])}),
    "suyin_beifong": ("Earth", 1.0, {"p": ("heal", [("metal", 0.5), ("bowl", 0.5)]), "w": ("boulder", [("metal", 1), ("rumble", 0.4)]),
                                     "e": ("heal", [("metal", 0.6), ("bowl", 0.6)]), "r": ("bolt", [("metal", 1), ("knife", 0.3)]),
                                     "t": ("heal", [("metal", 0.7), ("gong", 0.6)]), "y": ("field", [("metal", 0.8), ("bowl", 1), ("gong", 0.4)])}),
    "kuvira": ("Earth", 0.95, {"p": ("auto", [("metal", 1)]), "w": ("cone", [("metal", 1), ("blade", 0.5)]), "e": ("cone", [("blade", 1), ("metal", 0.6)]),
                               "r": ("bolt", [("metal", 1), ("wind", 0.3)]), "t": ("burst", [("rock", 1), ("rumble", 0.9)]),
                               "y": ("field", [("drone", 1), ("boom", 0.6), ("zap", 0.3)])}),
    "tenzin": ("Air", 0.85, {"p": ("auto", [("wind", 1)]), "w": ("cone", [("wind", 1), ("cloth", 0.5)]), "e": ("field", [("wind", 1), ("gong", 0.4)]),
                             "r": ("tornado", [("wind", 1.1)]), "t": ("heal", [("bowl", 1), ("wind", 0.2)]),
                             "y": ("tornado", [("wind", 1.2), ("gong", 0.6)])}),
    "jinora": ("Air", 1.3, {"p": ("heal", [("bowl", 0.7), ("wind", 0.3)]), "w": ("dash", [("wind", 1), ("cloth", 0.7)]),
                            "e": ("wave", [("wind", 1)]), "r": ("heal", [("bowl", 1), ("drone", 0.3)]),
                            "t": ("lantern", [("bowl", 0.6), ("fire", 0.3)]), "y": ("tornado", [("bowl", 1), ("wind", 0.6), ("gong", 0.4)])}),
    "opal": ("Air", 1.2, {"p": ("auto", [("wind", 1)]), "w": ("dash", [("wind", 1), ("cloth", 0.9)]), "e": ("cone", [("wind", 1), ("cloth", 0.4)]),
                          "r": ("bolt", [("wind", 1)]), "t": ("dash", [("wind", 0.8), ("taps", 0.4)]),
                          "y": ("burst", [("wind", 1.1), ("cloth", 0.8), ("rock", 0.5)])}),
    "zaheer": ("Air", 0.9, {"p": ("auto", [("wind", 0.8), ("rock", 0.4)]), "w": ("cone", [("wind", 1), ("rock", 0.4)]),
                            "e": ("field", [("wind", 0.7), ("drone", 0.6)]), "r": ("tornado", [("wind", 1.2)]),
                            "t": ("dash", [("wind", 1)]), "y": ("tornado", [("wind", 1.3), ("drone", 0.4)])}),
    "noatak": ("Water", 0.8, {"p": ("auto", [("taps", 1), ("cloth", 0.3)]), "w": ("wave", [("water", 1), ("pour", 0.6)]),
                              "e": ("field", [("creak", 1), ("drone", 0.4)]), "r": ("bolt", [("water", 1)]),
                              "t": ("cone", [("zap", 0.9), ("taps", 0.4)]), "y": ("heal", [("drone", 1), ("rumble", 0.5), ("creak", 0.4)])}),
    "tarrlok": ("Water", 1.0, {"p": ("auto", [("ice", 1)]), "w": ("heal", [("water", 0.8), ("bowl", 0.5)]), "e": ("cone", [("ice", 1), ("knife", 0.5)]),
                               "r": ("field", [("creak", 1), ("water", 0.3)]), "t": ("dash", [("cloth", 0.6), ("rock", 0.3)]),
                               "y": ("field", [("creak", 1), ("drone", 0.6), ("water", 0.4)])}),
}
