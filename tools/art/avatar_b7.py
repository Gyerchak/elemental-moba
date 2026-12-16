"""[U-770] The Avatar Legends pack, batch 7 (Ozai, the Fire Lord): the words his pictures are made from.

    AVATAR_B7       hq_art.py avatar: (look, the action of the splash, its place) per champion (a skin: "<champion>__<skin>")
    ICON_B7         what each skill icon shows (a description has numbers and rules, not a picture); ICON_NOTE_B7: what a
                    portrait must keep
    FX_B7           a champion's one look for its skill icons ("<champion>:<sub>": only those of that sub-element;
                    "<champion>/<skill>": that one skill)
    FROM_B7         a skin whose front picture is an edit of its champion's (the Phoenix King: the same face and build, other
                    hair, headpiece and robes); read like avatar_b6.FROM_B6

hq_art.py takes these like batch 6's (tools/art/avatar_b6.py). A fan rendition like Azula's and Sozin's, made from these WORDS only
(research/avatar-legends-design.md entry 72, "Look"): no frame of the series and no other picture is ever a reference.
"""

AVATAR_B7 = {
    "ozai": ("Fire Lord Ozai from Avatar The Last Airbender, a tall broad-shouldered man of about forty-five, stern and proud, sharp "
             "severe features, cold gold eyes, a short black beard and long black sideburns, long black hair gathered in a high topknot "
             "held by a small golden hairpiece shaped like a single flame (the Fire Lord's crown: a small metal ornament, no fire, no "
             "crown band), long red and gold Fire Nation robes with gold trim and broad dark shoulder pieces, a dark red sash, black "
             "trousers and boots, clearly visible hands",
             "standing wide and unmoved as a great blast of fire bursts out from both his fists, a huge red comet burning in the sky behind him",
             "a vast stone courtyard of the Fire Nation palace under a red sky"),
    "ozai__phoenix_king": ("Phoenix King Ozai from Avatar The Last Airbender, a tall broad-shouldered man of about forty-five, stern and "
                           "proud, sharp severe features, cold gold eyes, a short black beard and long black sideburns, very long loose "
                           "black hair falling down his back, a tall golden headpiece shaped like a rising phoenix on top of his head (a "
                           "metal ornament, no fire), long dark robes mostly black with deep crimson panels and gold trim, dark shoulder "
                           "pieces, a black sash, black boots, clearly visible hands, no wings",
                           "flying through the air on two jets of fire from his feet, his long black hair streaming behind him, fire "
                           "bursting from both fists, no wings, a huge red comet burning behind him",
                           "the burning red sky above an Earth Kingdom forest"),
}
ICON_B7 = {
    "unflinching_flame": "a tall calm figure standing unmoved in a steady wall of orange flame, small flames round him growing brighter step by step",
    "imperial_sweep": "a long thick stream of flame swung in a wide curved arc across the ground, a bright trail of fire behind it",
    "scarring_palm": "an open palm thrust forward with a short fan of fire bursting from it, a dark scorch mark on the stone beyond",
    "dominion_blast": "a great five-pointed star of fire exploding outward from a central figure, flames bursting from the hands and feet",
    "twin_lightning": "two bolts of blue-white lightning flying out one after the other from two raised fingers, forked tips",
    "phoenix_kings_wrath": "a tall figure flying up on two jets of fire from his feet under a huge red comet, fire bursting from both fists, "
                        "no wings, the whole sky red",
}
# what a portrait must keep
ICON_NOTE_B7 = {"ozai": "a stern proud man, not a woman, not a child: cold gold eyes, a short black beard and long black sideburns, the black "
                        "topknot with the small gold flame-shaped hairpiece (a metal ornament, no fire on the head), red and gold robes "
                        "with dark shoulder pieces",
                "ozai__phoenix_king": "a stern proud man: cold gold eyes, a short black beard and long black sideburns, very long loose "
                                      "black hair, the tall golden phoenix-shaped headpiece, dark robes mostly black with deep crimson "
                                      "and gold, no wings"}
# his icons in his own colours (deep red-orange fire with gold; the lightning blue-white)
FX_B7 = {"ozai": "deep red and orange fire with a dark smoke edge and gold sparks",
         "ozai/twin_lightning": "blue-white lightning with white forks"}
# the Phoenix King's front picture: an edit of Ozai's own (the same face and build), like Wing's of Wei's
FROM_B7 = {"ozai__phoenix_king": ("edit", "ozai",
                                  "Make the same man as the Phoenix King: the same face, beard, height and broad build, but his hair "
                                  "let down very long and loose behind him, a tall golden headpiece shaped like a rising phoenix on "
                                  "top of his head instead of the small topknot ornament, the robe much darker than before: mostly "
                                  "black with deep crimson panels and gold trim, dark shoulder pieces, no wings, one single figure, "
                                  "full body, front view, standing straight, both arms hanging down a little away from the body with "
                                  "a clear gap between each arm and the body, both hands visible")}
