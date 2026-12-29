# Private character voice training

Run from the repository root on Linux with Python 3.11+, Bubblewrap, a trusted existing Applio virtual environment with its local RMVPE, ContentVec and 40 kHz HiFi-GAN weights, CUDA GPU 0 and W-Okada. The default locations are `~/Applio` and `~/voice-changer/server`. Override them with `EM_APPLIO_ROOT` and `EM_RVC_ROOT`. Use EM_RVC_TRAINING_HOME for a private writable training directory when the game installation is read-only. No dependency or weight downloads are performed.

Use your own original character performance or a consenting speaker's isolated speech. Confirm the speaker understands model training and voice conversion, and that you hold all required rights to both the recordings and their use. Exclude public figures, music, songs, game audio, unknown packs, other voices and background effects. Listen to every clip. The signal checks cannot establish identity, consent, speech content or likeness.

1. Copy the exact scope and hero ID from the game. Replace the illustrative IDs below. Check existing assignments first. The tool only counts explicit TSV assignments and occupied directories. A model matched by name in the game may already work.

   ```sh
   voice=tools/voice/train_voice.py
   scope=base
   hero=example_hero
   python3 "$voice" "$scope" "$hero"
   ```

2. Supply one dedicated local directory containing only distinct mono PCM16 WAV clips, 32–48 kHz, 2–60 seconds each. Record at least five minutes above approximately −40 dBFS. Each clip needs 40% active windows and under 0.1% near-clipped samples. Keep raw recordings outside version control. This check reads the files without writing.

   ```sh
   speech="$HOME/my-authorized-speech"
   python3 "$voice" "$scope" "$hero" --recordings "$speech" --confirm-authorized-speech
   ```

3. When GPU 0 is free and local dependencies are ready, start a fresh training run. Keep the printed 16-character run ID. The script rewraps PCM in numbered WAVs, preprocesses at 40 kHz, extracts pitch and features, trains for 100 epochs and checks the final RVC v2 weights and FAISS index. The index check covers presence and integrity only. Bubblewrap isolates networking and redirects Applio logs into the run directory. Namespace or dependency errors stop the run. There is no online fallback.

   ```sh
   python3 "$voice" "$scope" "$hero" --recordings "$speech" --confirm-authorized-speech --train
   ```

4. Review the final `*_100e_*s.pth` and matching index with your own test speech in a trusted local RVC player. They live under `tools/voice/private/<scope>/<hero>/<run>/logs/em_<run>/`. Keep that entire private directory local, including failed attempts. It contains voice data and is ignored by Git. Never substitute downloaded checkpoints or edit the receipt.

5. Stop the game and voice service. Check the first free slot again and replace both examples below. Deployment requires an unused slot from 0 to 499 and optional pitch in semitones from −24 to 24. Avoid concurrent manual edits. Restart the service and game and test locally.

   ```sh
   python3 "$voice" "$scope" "$hero" --confirm-authorized-speech --deploy 0123456789abcdef --slot 12 --pitch 0
   ```

Deployment creates a new `model_dir/<slot>/` and adds a tab-separated scope, hero ID, slot and pitch row to `elemental-voices.tsv` in the server root. An interrupted deployment may leave an unassigned slot. Inspect it before retrying. To undo, stop both processes, remove only the added TSV row and move the newly created slot to a private backup outside `model_dir`. Preserve any existing assignments.
