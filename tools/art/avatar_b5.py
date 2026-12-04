"""[U-719] The Avatar Legends pack, batch 5 (the Water Tribe chiefs, the twins, the air family and Republic City): the words its
pictures are made from.

    AVATAR_B5       hq_art.py avatar: (look, the action of the splash, its place) per champion
    ICON_B5         what each skill icon shows (a description has numbers and rules, not a picture); ICON_NOTE_B5: what a
                    portrait must keep
    FX_B5           a champion's one look for its skill icons ("<champion>:<sub>": only those of that sub-element;
                    "<champion>/<skill>": that one skill)

hq_art.py takes these like batch 4's (tools/art/avatar_b4.py). Ikki is a child (model.body = child). June's shirshu Nyla and Huan's
Metal Monument are summon looks (the pack's models3d/shirshu.glb, metal_monument.glb). Fan renditions made from these WORDS only
(research/avatar-legends-design.md entries 49 - 60, "Look"): no frame of the series and no other picture is ever a reference.
"""

AVATAR_B5 = {
    "hakoda": ("Hakoda from Avatar The Last Airbender, a big broad-shouldered Southern Water Tribe chief in his forties, brown skin, blue "
               "eyes, short dark hair with a small wolf-tail topknot, a thin short beard on the chin, a dark blue Water Tribe tunic with a "
               "white fur collar, a wide brown leather belt, pieces of carved bone armour on his shoulders and forearms, dark blue trousers, "
               "fur-trimmed boots, a whale-tooth war club hanging from his belt",
               "swinging his whale-tooth war club in a wide arc as Water Tribe warriors charge up the beach behind him",
               "a stony shore with Water Tribe war canoes landing in the surf"),
    "piandao": ("Master Piandao from Avatar The Last Airbender, a tall calm upright sword master of sixty, a long grey hair-knot with a "
                "white streak, a neat grey moustache, calm sharp eyes, a deep red and black layered Fire Nation robe with gold edges and "
                "wide sleeves, a small white lotus tile hanging at his belt, a long straight sword in a black sheath on his left hip",
                "drawing his sword in one perfect cut, a thin white line of light where the blade passed, a sheet of paper cut in two "
                "drifting down",
                "the stone courtyard of a sword master's castle in green Fire Nation hills"),
    "june": ("June from Avatar The Last Airbender, a tall lean bounty hunter woman of twenty-five, long dark hair in a high ponytail, dark "
             "eyes, a bored smirk, a sleeveless dark maroon vest over a black top, dark cloth wraps on her forearms, a wide belt with a "
             "small dart pouch, dark trousers and tall brown boots, a long chain whip coiled at her hip",
             "riding a huge eyeless mole-like shirshu beast with violet-grey fur and a star-shaped ring of pink feelers round its snout, "
             "cracking her chain whip",
             "a dusty Earth Kingdom road through a canyon at noon"),
    "yakone": ("Yakone from The Legend of Korra, a tall thin hard-eyed man of fifty, white-grey hair slicked back, a long sharp face, a "
               "small scar on one cheek, a cold sneer, a long high-collared dark blue-black Northern Water Tribe coat with a white fur "
               "collar, long thin hands with long fingers, dark boots",
               "lifting both hands with the fingers bent like claws as the people round him freeze in place, dark red threads of power in "
               "the air",
               "a grand courtroom of Republic City, a full moon through the tall windows"),
    "tonraq": ("Tonraq from The Legend of Korra, a big strong broad-shouldered man in his fifties, tan skin, blue eyes, dark hair in a "
               "wolf-tail with grey streaks, a short dark beard, a stubborn jaw, a blue Southern Water Tribe coat with thick white fur trim, "
               "silver armour pieces on his shoulders, a tribal bead necklace, dark blue trousers, fur boots",
               "punching forward as a thick wall of pale blue ice bursts up beside him",
               "a snowy Southern Water Tribe camp in a blizzard"),
    "eska": ("Eska from The Legend of Korra, a slim pale young woman of eighteen, long straight black hair with a straight blunt fringe, "
             "half-lidded blank grey eyes, no expression at all, dark lips, dark blue-and-white Northern Water Tribe robes with a big white "
             "fur collar, a small blue spirit-water marking on her robe",
             "locking a figure in a jagged block of ice with one stiff hand, her face calm and unmoved with half-lidded eyes",
             "a frozen northern shore under green northern lights"),
    "desna": ("Desna from The Legend of Korra, a slim pale young man of eighteen, short straight black hair with a fringe, half-lidded "
              "calm grey eyes, a small friendly smile, dark blue-and-white Northern Water Tribe robes with a big white fur collar, a small "
              "blue spirit-water marking on his robe",
              "reaching out with two long arms of water that grab and pull, his twin sister's shadow beside him",
              "an icy Northern Water Tribe city of canals at night"),
    "gyatso": ("Monk Gyatso from Avatar The Last Airbender, a round-faced kind old Air Nomad monk of seventy, a bald head with a light blue "
               "arrow tattoo (a broad blue line down the middle of his head ending in a downward-pointing arrowhead on his forehead), a "
               "white bushy moustache that hangs down, a happy squint, saffron-yellow and orange Air Nomad robes with a "
               "maroon sash, a wooden prayer-bead necklace",
               "laughing as he sends a round fruit pie flying on a swirl of wind",
               "the courtyard of the Southern Air Temple among mountain peaks"),
    "ikki": ("Ikki from The Legend of Korra, a small ten-year-old airbender girl, big expressive grey eyes, a wide open grin, thick black "
             "hair in two pigtail braids, a light blue arrow tattoo on her forehead, a yellow and maroon Air Nation outfit with a short "
             "tunic, leggings and soft shoes",
             "spinning on a little ball of air and chattering, gusts of wind whirling round her",
             "the garden of Air Temple Island over a sunny bay"),
    "bumi_ii": ("Commander Bumi from The Legend of Korra, a bulky cheerful man of fifty, a short grey beard and short grey hair, a big "
                "laughing grin, a dark green United Forces army officer's uniform with a rank badge and brass buttons, a brown belt, dark "
                "boots, a sabre in a sheath on his hip",
                "leaping forward with his sabre raised and a laughing war cry, a swirl of wind round his feet",
                "a misty jungle battlefield of spirit vines"),
    "equalist_chi_blocker": ("an Equalist chi blocker from The Legend of Korra, a lean agile masked fighter, a dark grey fitted suit with a "
                             "padded charcoal vest and straps across the chest, a round red-orange emblem on the chest, goggles with round "
                             "green lenses over a smooth grey mask that hides the whole face, a utility belt with pouches and small smoke "
                             "bombs, black gloves, a bronze electro-glove with a glowing green core on the right hand, black boots",
                             "a low fast strike with two stiff fingers at a bender's shoulder, blue-white sparks crackling from the "
                             "electro-glove",
                             "a foggy Republic City street at night under street lamps"),
    "huan": ("Huan from The Legend of Korra, a thin young man of twenty, pale skin, black hair swept over his face with one long green-dyed "
             "streak in front and the left side shaved short, olive-green eyes, a moody frown, a green and silver Metal Clan tunic with a "
             "high collar and a loose grey scarf, grey trousers, black shoes, metal dust on his sleeves",
             "bending a twisting abstract sculpture of metal ribbons in the air with a frown",
             "the domed metal city of Zaofu among green gardens"),
}
ICON_B5 = {
    # Hakoda
    "master_of_the_seas": "a Water Tribe war canoe with a wolf-head prow riding a big wave",
    "club_arc": "a heavy whale-tooth war club swung in a wide arc, a white motion trail",
    "harpoon_pull": "a bone harpoon on a rope flying forward, the line pulled taut",
    "tribal_shield_wall": "a big round Water Tribe war shield of hide and bone held up, arrows bouncing off it",
    "battle_chant": "a warrior chief shouting a war chant with one fist raised",
    "charge_of_the_tribes": "Water Tribe warriors charging up a beach from war canoes behind a chief with a raised club",
    # Piandao
    "sword_mastery": "a long straight sword held level before calm eyes, a gleam along the blade",
    "paper_cut": "a sheet of paper cut cleanly in two by a sword, the halves drifting apart",
    "sword_dance": "a sword trailing three white arcs: a thrust, a fan and a full circle",
    "riposte": "a sword blade turning aside another blade, then lunging forward",
    "masters_mark": "a small throwing blade stuck in a target mark, a dashing swordsman behind it",
    "perfect_cut": "one perfect straight white line of a cut across the whole picture, a swordsman beyond it",
    # June
    "scent_trail": "a beast's snout ringed with pink feelers sniffing a glowing trail of footprints",
    "chain_whip": "a long chain whip cracking forward with a white flash at its tip",
    "tranquilizer_dart": "a thin needle dart flying, a drop of green sleeping poison at its tip",
    "hunters_bola": "a bola of three weights on cords spinning through the air",
    "nyla_attack": "a big violet-grey star-nosed mole beast with pink feelers leaping forward, its long tongue out",
    "bounty_contract": "a bounty hunter riding a huge violet-grey star-nosed beast at full gallop, dust behind",
    # Yakone
    "moons_debt": "a full moon over dark water, thin red veins of light reaching down from it",
    "moonlit_grasp": "a hand with bent fingers reaching out, dark red threads holding a frozen figure under the moon",
    "blood_wave": "a dark wave tinged with red rolling forward",
    "pain_wrack": "a long line of dark red pain cutting across a figure doubled over",
    "silent_bend": "a still hand with two fingers barely raised, a figure frozen silent",
    "courtroom_takeover": "a courtroom of frozen figures held up by dark red threads from two raised hands",
    # Tonraq
    "stubborn_as_a_wolf": "a snarling wolf's head of blue ice, a stubborn glare",
    "tide_slam": "a fist of water slamming into the ground, a fan of spray thrown out",
    "southern_ice_plate": "plates of thick blue ice closing over a fur-trimmed coat like armour",
    "chiefs_wall": "a long thick wall of blue ice rising across a snowy path",
    "return_of_the_chief": "a big man leaping down into a ring of shattering ice",
    "frozen_stand": "a ring of tall ice spikes round a warrior standing his ground in a blizzard",
    # Eska
    "cold_resolve": "a young woman's calm unmoved face with half-lidded eyes, cold blue frost round her",
    "betrothal": "an ice-blue ribbon of water winding round a figure and pulling it close",
    "ice_prison": "a figure locked inside a block of clear ice",
    "shard_volley": "six needles of ice flying out in a fan",
    "jealous_wall": "a ring of ice walls rising round a point, closing it in",
    "dark_water_pair_strike": "a dark tide of water crashing down in a ring from above, two twin silhouettes",
    # Desna
    "eager_brother": "two twin silhouettes back to back, a ring of water joining them",
    "brothers_ward": "a skin of glowing water closing round a figure like a bubble",
    "tide_arms": "two long arms of water reaching out and grabbing",
    "pulling_current": "a swirling whirlpool of water drawing things to its middle",
    "tide_heal": "a splash of glowing healing water falling on figures",
    "spirit_tide": "a broad glowing spirit tide rolling across the land",
    # Gyatso
    "mentors_gift": "an old monk's open hand giving a small swirl of air like a gift",
    "temple_gale": "a broad push of wind sweeping across a temple courtyard",
    "fruit_pie_prank": "a round fruit pie with a lattice crust flying through the air on a puff of wind",
    "monks_cushion": "a soft cushion of swirling air holding up a falling figure",
    "gentle_step": "a figure drifting light like a leaf over a wall, a falling leaf beside it",
    "gyatsos_sacrifice": "an old monk standing alone in a storm with his arms spread, shielding the ones behind him",
    # Ikki
    "bouncy": "a little girl bouncing on her toes, tiny swirls of air round her feet",
    "rapid_gusts": "three tiny quick puffs of air shot from a small hand",
    "air_scooter_spin": "a small girl riding a spinning ball of air",
    "whirl_of_words": "a small playful whirlwind spinning along the ground, little swirls round it",
    "spirit_vision": "a wide open child's eye glowing, faint spirit waves in the air",
    "never_ending_story": "gusts of wind whirling all round a small girl with her arms spread",
    # Bumi II
    "commanders_charge": "a sabre lunging forward out of a roll, a burst of dust",
    "sabre_slash": "a curved cavalry sabre cutting a wide arc",
    "leaping_roll": "a soldier rolling forward through a cloud of dust",
    "warriors_roar": "a bearded soldier roaring, the figures in front of him running away",
    "glider_dive": "a man diving through the sky on an orange airbender glider",
    "harmonic_awakening": "a grey-bearded man lifted by a sudden swirl of air, a glowing spiral of light behind him",
    # the Equalist chi blocker
    "anonymous_mask": "a featureless grey mask with round green goggles in shadow",
    "chi_jab": "two stiff fingers jabbing a pressure point on a shoulder, a small flash",
    "live_wire_glove": "an electro-glove crackling with blue-white sparks jumping from one figure to two more",
    "moto_charge": "an old 1920s style dark motorcycle with a round headlamp racing forward, a masked rider low over it, dust behind",
    "equalist_smoke_bomb": "a small round smoke bomb bursting into a thick grey cloud",
    "anti_bending_net": "a wide net dropping over figures, electric sparks along its strands",
    # Huan
    "artists_eye": "a narrowed eye studying a metal plate, a weak point glowing on it",
    "abstract_sculpture": "a jagged zig-zag sculpture of metal plates rising out of the ground",
    "shaped_metal": "a shard of shaped metal flying along a curve",
    "metal_sphere": "a heavy metal sphere rolling forward, cracks behind it",
    "guard_the_children": "metal plates closing round a small figure like a shield",
    "monument": "a tall abstract monument of twisted metal ribbons on a stone plinth",
}
# what a portrait must keep (like batch 2's ICON_NOTE_B2: the Equalist's first portrait showed his bare face)
ICON_NOTE_B5 = {"equalist_chi_blocker": "the face always hidden behind the smooth grey mask and the round green goggles, no skin of the face showing"}
# the non-benders' icons in their own colours, not a non-bender's yellow-green smoke and leather
FX_B5 = {"hakoda:Physical": "dark blue and white, bone and hide, sea spray",
         "piandao:Physical": "a thin white line of a sword cut, dark red and gold",
         "june:Physical": "a metal-grey chain, dusty brown leather, a short white flash",
         "bumi_ii:Physical": "a steel sabre, army green and brass, dust",
         "equalist_chi_blocker": "blue-white electric sparks, dark grey and red-orange"}
