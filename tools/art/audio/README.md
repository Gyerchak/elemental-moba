# River and Sky

The original pieces share a rising fourth, a short answer and a breath. **Reed Bridge** is the menu theme. Its first phrase passes from the plucked instrument to flute and bowed strings. **Three Rivers** carries the phrase into a minor mode, alternates grouped hand drums with a walking pizzicato bass and opens out into a quieter middle passage. **Victory** and **Defeat** use separate cadences. The instrument performances come from the [VSCO 2 Community Edition](https://versilian-studios.com/vsco-community/) raw recordings, released under CC0. No episode recordings are used.

## Rebuild outside the game folder

From the repository root, choose an empty working directory and set `work` to it. The offline tools use Python 3 with NumPy, SciPy, SoundFile, curl and git. The game loads the resulting PCM WAVs directly. The recording list pins the source revision, sizes and Git blob identifiers.

```sh
python3 tools/art/audio/recordings.py "$work/recordings"
python3 tools/art/audio/score.py "$work/recordings" "$work/output"
git archive 7afc89bc resourcepacks/default/sounds | tar xf - -C "$work"
python3 tools/art/audio/foley.py "$work/recordings" "$work/output" "$work/resourcepacks/default"
```

The previous voice masters are needed only to rebuild the spoken lines. The script reverses their specific three-tap arena delay, checks the residual, trims silence and adds a shorter room response. It refuses to process already restored speech. Append `ui world ecology air` to the last command to skip speech. To make one piece, append its filename without the extension to the score command.

The long tracks have a one-second pickup copied after conversion to the mixer rate. Cues can use a different sample rate. Existing character cast recordings are independent of these scripts.

## Exercise the mixer

Run from the game root with a desktop build. The check uses SDL's dummy device. Its optional preview plays a menu transition, field ambience, voice, footsteps, notification cues and the victory theme at the default volume levels.

```sh
cmake --build build --target check_audio
build/check_audio --preview | ffmpeg -f f32le -ar 44100 -ac 2 -i - "$work/mix.wav"
```
