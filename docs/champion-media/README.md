# Champion media and voice lines

[Open Champion Media](../../ChampionMedia.html) · [Configure voices](../champion-audio.md) · [Skill graphics](../skill-effects.md)

These tables cover the default kit files and the optional champion pack. The browser reads the local files, and no server is required. The sound player starts only on a click.

| Inventory | Scope |
|---|---|
| [Champions](profiles.tsv) | 84 base kits with their model, portrait, attack and voice setup |
| [Skill declarations](skills.tsv) | 504 core slots, 293 Q choices including repeated declarations, two evolutions and four combinations |
| [Sounds](audio.tsv) | 1,825 voice assignments and 588 procedural effect assignments |
| [Appearance files](looks.tsv) | 84 base looks and 14 extra looks |
| [Models](models.tsv) | 196 full or reduced champion models and three supporting models |
| [Animation keys](animations.tsv) | 4,048 labels on the champion models and 12 on auxiliary models |
| [Graphics](graphics.tsv) | Icons, splash art and effect pictures |
| [Effect declarations](details.tsv) | Skill formula, picture and shape overrides |

## Speech and effects

The base and optional packs have separate copies of the shared stock voice pool so either can be used on its own. There are 236 distinct original synthetic English recordings. The performances use six unmodified Kokoro voices, with no voice cloning. Each of the 73 speaking champions has 25 takes for 19 events including a signature line. Eleven kits intentionally retain effects without dialogue. Champion voices and effects have separate volume controls. The 381 speech files include duplicates across the two packs. All 588 existing effect WAVs were checked and added to the banks.

## Limitations

Every full and reduced model binds an embedded colour texture. Four also carry vertex colours. Of the 420 W–Y slots, 307 have a dedicated cast key and 113 use a generic motion. All 504 core skill icons resolve. The [skill table](skills.tsv) also records six secondary names that lack an exact icon. A missing dedicated movement or icon is distinct from an unusable skill. The costume entry without a separate portrait uses its base image. The checks cover files, declarations, decoding and compilation. Playback and gameplay have not been tested.
