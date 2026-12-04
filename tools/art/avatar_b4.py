"""[U-719] The Avatar Legends pack, batch 4 (Seven Havens and the new faces): the words its pictures are made from.

    AVATAR_B4       hq_art.py avatar: (look, the action of the splash, its place) per champion
    ICON_B4         what each skill icon shows (a description has numbers and rules, not a picture)
    FX_B4           a champion's one look for its skill icons ("<champion>:<sub>": only those of that sub-element;
                    "<champion>/<skill>": that one skill)

hq_art.py takes these like batch 2's (tools/art/avatar_b2.py). Geet and Ruhi are animals (model.body = quadruped): their reference
picture is a side view and tools/art/art_models.py builds the four-legged rig. Fan renditions made from these WORDS only
(research/avatar-legends-design.md entries 37 - 48, "Look"): no frame of the series and no other picture is ever a reference.
"""

AVATAR_B4 = {
    "pavi": ("Pavi from Avatar Seven Havens, a small nine-year-old girl with brown skin, dark purple hair in a short messy bob, green eyes, a "
             "worn plain tunic of faded green and tan with patches, rolled-up trousers, a carved wooden prosthetic left leg below the knee, "
             "a small wooden kalimba hanging from her belt",
             "pressing both small palms on the ground as a dome of stone rises round her, a faint red glow in her eyes",
             "a ruined village on the outskirts of a walled city at dusk"),
    "nisha": ("Nisha from Avatar Seven Havens, a nine-year-old girl with brown skin, dark purple hair in a high ponytail, green eyes, a "
              "boastful grin, practical white and blue training clothes of the Order of the White Lotus with a dark sash, wrapped wrists, "
              "soft boots",
              "a high kick throwing a stream of fire while red spirit energy bursts round her",
              "the training yard of the White Lotus inside a walled city"),
    "karthik": ("Karthik from Avatar Seven Havens, a strong airbender man of fifty, brown hair with grey streaks tied back, a short beard, "
                "grey eyes, orange and yellow Air Nomad robes with white and blue White Lotus trim, a dark sash, sandals",
                "turning his arms in a slow circle as a towering hurricane of wind rises round him",
                "the walls of a city on a cliff above a stormy sea"),
    "jae": ("Jae from Avatar Seven Havens, an earnest young airbender man of twenty, brown hair tied back with a blue hair tie, light grey "
            "eyes, a yellow and orange airbender squad uniform with a blue sash and arm wraps, soft boots",
            "skimming over the ground on a sphere of spinning air with both arms out",
            "the crowded rooftops of a walled city"),
    "agam": ("Agam from Avatar Seven Havens, a cheerful woman of thirty, hazel eyes, dark hair kept up under a parna headcovering tied "
             "from one long cloth, a baker's apron over a sand-coloured tunic, sleeves rolled up, fine sand drifting off her hands",
             "throwing a fist of hardened sand while a golden round kachori pastry flies beside it",
             "a busy bakery street in a walled city, sand blowing along it"),
    "daemin": ("Daemin from Avatar Seven Havens, a cheerful boyish young man of nineteen, short black hair, grey-blue eyes, a playful grin, "
               "a blue and white waterbender squad uniform with a dark belt and arm guards",
               "laughing as rings of ice snap round a running thief's feet",
               "a canal in a walled city at noon"),
    # [avl-art] the layered Faceless fighting outfit (a plain "dark outfit" became a black bodysuit)
    "zi": ("Zi from Avatar Seven Havens, an agile young woman of twenty-five, black hair in a tight bun, brown eyes, the layered fighting "
           "outfit of the Faceless: a dark charcoal short tunic split at the hips over black trousers, a hood hanging down her back, a "
           "dark red sash with knotted ends, quilted dark leather shoulder guards and a crossed chest wrap, two dagger sheaths on her "
           "belt, grey wrappings on her forearms and shins, soft black boots, a grey cloth mask over the lower half of her face",
           "spinning in a kick that throws a ring of fire, two daggers of flame flying from her hands",
           "a dark alley of a walled city at night"),
    "geet": ("Geet the cat monkey from Avatar Seven Havens, a compact strong cat monkey with a patchwork coat of tan, white and brown "
             "fur, blue eyes, big ears, dexterous monkey paws, a long tail",
             "leaping over a gap between two rooftops, her long tail streaming",
             "the tiled rooftops of a walled city"),
    "ruhi": ("Ruhi the cat monkey from Avatar Seven Havens, a sturdy cat monkey with black, tan and white fur, green eyes, strong limbs, a "
             "long balanced tail",
             "crouched wide and low, guarding the way, fur bristling",
             "a training yard at dusk"),
    "tagah": ("Tagah from Avatar Seven Havens, a lean hard-faced airbender man of thirty, hazel brown eyes, dark brown hair, yellow and "
              "orange Air Acolyte robes, a long wooden airbender staff held low in one hand",
              "rushing forward on a current of crackling air, the staff pointed ahead",
              "a canyon of red rock"),
    "iroh_ii": ("General Iroh II from The Legend of Korra, a tall upright officer of thirty, black hair in a neat topknot, amber eyes, a "
                "small moustache, a dark red and black United Forces officer uniform with gold buttons and a rank badge, white gloves",
                "flying on jets of fire from his fists and feet, one fist forward",
                "the sky over a harbour full of battleships"),
    "sozin": ("Fire Lord Sozin from Avatar The Last Airbender, a tall sharp-featured man of forty-five, gold eyes, a long black topknot "
              "held by a small golden hairpiece shaped like a single flame (the Fire Lord's crown: a small metal ornament, no fire, no "
              "crown band), a heavy black and red Fire Lord's robe with gold dragons, a long red cape",
              "standing wide as a great wave of fire rolls out before him, a huge comet burning in a red sky",
              "a balcony of the Fire Nation palace"),
}
ICON_B4 = {
    # Pavi
    "close_to_the_ground": "a small hand flat on the ground, rings of feeling spreading through the earth",
    "shelter_walls": "a tall wall of stone rising across a road",
    "kalimba_lullaby": "a small wooden kalimba with soft music notes drifting out of it",
    "burrow_pop": "a small figure tunnelling up out of the ground in a burst of dirt",
    "observe_and_replicate": "a watchful green eye with a mirrored swirl of earth",
    "absorb_the_dome": "a girl inside a dome of stone, red energy flowing into her",
    # Nisha
    "emotion_fed": "a fist clenched in anger, red energy flaring round it",
    "fire_stream_kick": "a high kick throwing a stream of flame forward",
    "stone_wall_raise": "a wall of stone bursting out of the ground in a straight line",
    "freezing_wave": "a huge wave freezing solid into ice",
    "whirlwind_around": "a tight whirlwind spinning figures off their feet",
    "overflow": "a burst of red spirit energy exploding outward",
    # Karthik
    "veterans_reflex": "an open palm turning aside a flying blast with a swirl of wind",
    "deflect_the_blast": "a fireball sent back the way it came by a ring of wind",
    "guard_sweep": "two arms sweeping a wide fan of wind",
    "vacuum_head": "a sphere of still air round a choking head",
    "safe_gust": "a gust of wind lifting figures to safety inside soft shields",
    "human_hurricane": "a towering hurricane with a man at its heart",
    # Jae
    "squad_leader": "a young man pointing the way, a blue hair tie, wind at his back",
    "air_skimmer": "a figure riding a spinning sphere of air",
    "redirect": "circling arms turning a flying arrow back in a swirl of wind",
    "gust_blast": "a blast of wind knocking figures off their feet",
    "quiet_mind": "a calm face with closed eyes, soft wind circling",
    "unite_the_havens": "seven small shields of light joined in a ring",
    # Agam
    "hospitality": "a golden round fried kachori pastry on a cloth, warm steam rising",
    "kachori_toss": "a fist of hardened sand punching forward, a kachori pastry beside it",
    "sand_slide": "a figure sliding on a stream of sand",
    "quicksand_trap": "a figure sinking into swirling quicksand",
    "dust_veil": "a thick cloud of blowing sand",
    "wall_of_the_dunes": "a very long wall of sandstone rising across the desert",
    # Daemin
    "squad_mate": "a hand of water washing chains off an ally's wrists",
    "lashing_whip": "a long whip of water cracking forward",
    "ice_handcuffs": "a ring of ice snapping round a pair of feet",
    "ice_support": "a long bridge of ice across a canal",
    "stream_redirect": "a stream of water flowing through the air to a new place",
    "mass_restraint": "rings of ice freezing round many feet at once",
    # Zi
    "faceless_edge": "a masked face half in shadow, a flame dagger glinting",
    "fire_daggers": "two daggers of flame flying forward",
    "dagger_recall": "two flame daggers flying back to an open hand",
    "spinning_fire_kick": "a spinning kick throwing a ring of fire",
    "blade_at_the_throat": "a thin blade of flame held at a throat",
    "faceless_raid": "a masked figure fading into the night",
    # Geet
    "four_legged_sprint": "a cat monkey running fast on all fours, dust behind it",
    "rooftop_leap": "a cat monkey leaping over a rooftop",
    "claw_combo": "three slashes of sharp claws",
    "tunnel_dash": "a cat monkey squeezing through a gap in a wall",
    "strong_grip": "a strong furry paw gripping an arm",
    "outrun_the_anomaly": "a cat monkey sprinting flat out, speed lines streaming behind",
    # Ruhi
    # [avl-art] her icons on four paws (the words "cat monkey" stood her up like an ape)
    "loyal_companion": "a four-legged cat-like animal on all four paws curled protectively round a sleeping child",
    "tether": "a glowing cord tying a four-legged cat-like animal, standing on all four paws, to a running figure",
    "riders_seat": "a cat monkey riding on a running figure's shoulder",
    "pounce": "a cat monkey pouncing down with claws out",
    "shake_it_off": "a four-legged cat-like animal on all four paws shaking itself like a wet dog, drops and dust flying off",
    "hold_fast": "a four-legged cat-like animal planted wide and low on all four paws, glaring, fur bristling",
    # Tagah
    "canyon_crawler": "a figure rushing through a narrow canyon on the wind",
    "compressed_bolt": "a tight bolt of pressed air flying like a bullet",
    "supercharged_current": "a figure riding a crackling current of air",
    "volatile_air": "a ball of charged air bursting",
    "air_sphere": "a sphere of spinning air held in front of a staff",
    "quench_the_storm": "a raised staff calming a storm, the lightning fading",
    # Iroh II
    "command_presence": "a general's rank badge on a red and black uniform",
    "fire_jet_flight": "a figure flying on jets of fire from fists and feet",
    "lightning_shot": "a long jagged bolt of blue-white lightning shot from two pointed fingers, no fire, no flames",
    "rapid_barrage": "six small fire pellets punched out in a fan",
    "pilots_dash": "a low fast rush on a jet of fire",
    "air_strike": "biplanes diving and a blast falling from the sky",
    # Sozin
    "hunger_for_more": "a clenched fist wreathed in rising fire",
    "blue_dragon_strike": "a blue dragon rushing forward breathing blue fire",
    "heat_redirect": "two hands drawing a stream of heat into the chest",
    "wave_of_fire": "a great wave of fire rolling across the land",
    "betrayal": "a Fire Lord with a small flame-shaped golden hairpiece in his topknot turning away from a friend, a broken bond of light",
    "sozins_comet": "a huge burning comet streaking across a red sky",
}
# the animals: their skill icons in fur and motion, not a non-bender's smoke and leather
FX_B4 = {"geet:Physical": "tan, white and brown fur, quick motion lines", "ruhi:Physical": "black, tan and white fur, a firm stance",
         "iroh_ii/lightning_shot": "crackling blue-white lightning, no fire"}  # [avl-art] (his Fire sub-element painted it as fire)
