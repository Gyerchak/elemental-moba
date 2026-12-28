# Champion voice lines and effects

Place `champion_audio.tsv` beside `pack.txt` in a local resource pack. The base game and custom games use the same format. The client reads the active pack order. No recordings, paths or new events are sent over the network.

Use UTF-8, one recording per line, with five tab-separated fields and no header. Blank lines and lines beginning with `#` are ignored.

```tsv
ember	-	lock	voice	sounds/champions/ember/speech/ready.ogg
ember	-	cast_q	voice	sounds/champions/ember/speech/spark_1.ogg
ember	-	cast_q	voice	sounds/champions/ember/speech/spark_2.ogg
ember	-	cast_q	sfx	sounds/champions/ember/spark.wav
ember	frost	cast_q2	sfx	sounds/champions/ember/frost/shatter.ogg
```

1. **Champion** uses the engine's champion folder ID from `Resources::champion_id`, such as `fire_keeper` for Fire Keeper.
2. **Skin** is the local skin folder ID, or `-` for the base. Match cues follow the same skin selection and visibility settings as the model.
3. **Event** uses one of the case-sensitive keys below.
4. **Channel** is `voice` for speech or `sfx` for an effect. Keep speech and effects in separate recordings.
5. **File** is an exact `.wav` or Vorbis `.ogg` path below the pack's `sounds/` directory. A pack inside the active custom game can also point into that game's `library/audio/` directory, for example `library/audio/ember/ready.ogg`. Paths use forward slashes. Absolute paths, dot components and links escaping the chosen root are rejected. Only include audio you have permission to use.

## Event keys

| Event | When it plays |
| --- | --- |
| `select`, `lock`, `ban` | Clicking a different champion, confirming a pick, or confirming a ban. `choose` is an alias for `lock`. |
| `spawn`, `respawn`, `death` | First appearance in the opening three seconds, returning to life, or dying. |
| `first_move`, `move`, `long_move` | First observed walking, further movement, or at least nine seconds of continuous walking. Both specific keys fall back to `move`. |
| `attack`, `attack_<target_id>` | Weapon sounds on release. The spoken line follows a confirmed hit. A visible opposing champion in the roster can select a target-specific response. Pellets within 80 ms share one release. |
| `first_encounter`, `first_encounter_<target_id>` | Once per visible opposing player within 900 units. Hidden players and obscured silhouettes cannot trigger a line. |
| `hit_crit`, `hit_tower`, `hit_wood`, `hit_stone`, `hit_metal`, `hit_flesh` | Critical or material-specific auto impact. Tower impacts can try stone. Materials fall back to `hit_auto`. |
| `cast_q`, `cast_w`, `cast_e`, `cast_r` | Skill effects or an observed completion for a skill without a projectile. Append the stage number for a multicast, such as `cast_q2`. A missing stage falls back to the slot. Alternate forms try cast_A, cast_B, cast_C or cast_D before falling back to Q–R. Each channel resolves its own fallback. |
| `cast_p`, `cast_t`, `cast_y`, `cast_f`, `cast_g` | Other slots when identified by the effect. A newly started full cooldown on a previously ready local T or Y can also identify a cast without a visible effect. Delayed parts use their uppercase cues independently. Evolutions can fall back to their base slot. |
| `hit_q`, `hit_w`, `hit_e`, `hit_r` | Direct impact with a known skill slot. The server carries the slot on visible hits with the default number style. Spoken hit lines require a champion target. Earlier recordings, custom number styles, periodic damage and combinations retain ordinary impact sounds. |
| `hurt`, `low_health`, `transform` | Taking damage, reaching 25% health or less after being healthy, or entering an alternate form. Health warnings rearm at 40%. |
| `kill`, `kill_<victim_id>`, `first_blood`, `assist` | A local score increase. A matching public kill announcement can identify first blood or the defeated champion. Specific kill keys fall back to `kill`. |
| `level_up`, `buy`, `sell`, `recall` | A level increase, inventory change with or without a gold decrease, or starting a home recall. |
| `laugh`, `taunt`, `dance`, `joke`, `wave`, `cheer` | A visible champion starts a built-in emote. |
| `victory`, `defeat` | Local match result. The ordinary announcer remains independent. |

## Resolution and controls

For each channel, the client tries packs in normal search order. Within each pack, it tries the exact event for the chosen skin, then the base skin, before less specific events. Rows with the same key rotate in file order. A stronger pack can replace the voice while a lower pack supplies the effect. Missing or invalid recordings give the next candidate a turn. Without a mapping, existing sound lookups remain available. Reload the pack after editing the table.

In **Options → Sound**, **Champion voices** scales speech under **Voices**. Set it to zero to keep the announcer and mute champion lines. **Effects** controls the other channel. The graphics toggle does not disable a voice bank. In combat only the local player speaks, except for visible, audible emotes. Positional effects use the existing hearing range. Nearby hidden silhouettes cannot supply a new speaker. Multiple effects from the same actor and slot within 250 ms share a cue unless they identify different stages. Frequent speech has a cooldown and ordinary lines wait for the previous line to end or are skipped. Lock, ban, death, respawn and match results can interrupt.

The index accepts up to 100,000 lines and 32 MiB per pack. Each recording may use up to 8 MiB on disk and run up to 30 seconds. The client decodes mapped recordings on demand and keeps a cache of up to 512 clips or 64 MiB of sample data. Voices already playing retain their recordings until playback ends.

## Cast confirmations in protocol 47

A timed completion sets the finished flag and carries the stage in bits 12 through 14. The instant-animation flag stays clear. Older completions with zero stage use the slot fallback. A manual projectile split takes its new stage from the recast. Natural splits keep the original stage.

On an allied champion with no ward, the otherwise unused ward lifetime can hold five three-bit stamps for an accepted passive trigger (including a passive revive or entry into stealth) and the four secondary parts. The keys are `cast_p` and `cast_L`, `cast_M`, `cast_N`, `cast_O`. These small hints serve shields, blinks, transformations and terrain-only rings without their own persistent effect. Ordinary effects have priority. The stamps expire after 160 ms. Simultaneous events on different keys stay independent. The usual 250 ms gate can coalesce repeated events on one key. A gap in snapshots can drop a short cue.

For allied champions a negative width on a completion identifies an alternate form (26–29) or an evolution (14–25) using the same index as a visible effect. The original form is recorded before a switch. Width is always a physical dimension during windup. Clients accept only a source matching the confirmed slot.

The server withholds these hints for enemies, disguised identities, clones and hidden silhouettes. It leaves real ward timers intact. Earlier readers ignore the field on champions. Earlier servers send no stamps. Archived simulations can regenerate them on a newer engine. Target-dependent passive cues require team sight of the target. For custom stages 8 through 10, timed completions carry the original age and an unnumbered cue.
