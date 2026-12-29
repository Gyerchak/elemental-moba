# Live voice chat

Open **Options → Voice → My outgoing voice** on a desktop. Choose a microphone mode separately. Hold **K** for proximity or shared chat and **L** for team radio with the default bindings.

| Choice | What other players hear |
|---|---|
| Original (off) | Your normal voice. This is the default. |
| Built-in | Stone, Ember, Gale or Tide. These effects come with the game and run on your CPU. |
| By champion | A locally assigned RVC voice. Unassigned kits use a stable variation from the optional starter voices if installed. Otherwise they use one of the four built-in effects. |
| RVC model | A single local model selected on this computer. This requires a compatible NVIDIA GPU. |

Built-in effects alter the pitch and tone of your own voice. They do not imitate an actor. A player with no matching checkpoint can still use a character-specific effect. If a configured RVC model fails to load, only outgoing speech is muted. The game never silently sends the original microphone signal or replaces a failed model with another voice. You can still hear other players if listening is enabled.

## Optional GPU setup

1. On a Windows or Linux x86-64 PC with a CUDA 12.8 compatible NVIDIA driver, open **Options → Voice → RVC model** from the main menu. Your existing W-Okada and Applio installations can be detected automatically.
2. On a new machine with 64-bit CPython 3.11 or 3.12, select **Install GPU support**. Read the prompt and choose **Continue** to install an isolated runtime and helper models. This can download several GB. The game does not upload speech. If the Python executable is in a nonstandard folder, use the [command-line setup](../tools/voice/SETUP.md) or set `EM_RVC_SETUP_PYTHON` to its absolute path.
3. Pick **Get five starter voices** and confirm the 275 MB download from the upstream W-Okada sample library. The five AISO voices are generic composites. They have no connection to the characters' voice actors. Choose **By champion** to vary the voice by kit, or select a specific voice under **RVC model**. [Creator’s description](https://booth.pm/en/items/4701666) · [License and credits](../tools/voice/AISO-LICENSE.md)
4. Alternatively, choose the sample rate of a trusted RVC v2 F0 export you may use, confirm the import and choose its `.pth` file. Import creates a new local slot. It does not replace existing models. You can also use [the import command](../tools/voice/import_voice.py). Slot metadata is checked when listed. The worker validates the tensor layout on first use.
5. Select a model. Start with a pitch offset of zero. Hold the talk key to start loading and wait for **RVC ready** before speaking. In voice-activated mode the first detected speech starts loading. Speech during startup is discarded.
6. To remember your choice, use **RVC model → Use for this champion** during a match. This switches to **By champion**. The assignment uses the exact game and kit key, independent of disguises and temporary control of another unit. To return to the local catalog choose **Remove my assignment**.

Use **Refresh** after adding a model or resolving a GPU or file issue. Select **Original (off)** to transmit your normal voice again. Let others know when you use a converted voice. No third-party character checkpoints are bundled. For a missing model, see [local training](../tools/voice/TRAINING.md) with an authorized voice performance. The optional training tool requires a full Applio installation.

## Where the files live

The optional setup uses `~/.local/share/elemental-moba/rvc` on Linux and `%LOCALAPPDATA%/Elemental MOBA/rvc` on Windows. The `server/model_dir` subdirectory stores imported slots. The runtime has its own `Applio/.venv` and uses only the components needed for inference. If you have an existing Python-based W-Okada installation, its server directory takes priority for voice slots.

| Optional local override | Location |
|---|---|
| `EM_RVC_ROOT` | Server root containing `model_dir`, normally `~/voice-changer/server` or the managed server directory |
| `EM_APPLIO_ROOT` | Full Applio or the managed inference directory, normally `~/Applio` when no managed runtime is installed |
| `EM_RVC_PYTHON` | Python executable for inference, normally in the Applio environment |
| `EM_RVC_SETUP_PYTHON` | Python executable used to install the optional runtime |

Use absolute paths to trusted local installations. Local RVC modules run as Python code. A mod or voice server cannot choose a checkpoint file path. Keep weights and recordings out of your Git repositories and public game packs.

### Starter voices

The optional voice set is stored in a separate `rvc-starters` folder next to the managed runtime. Its logical slots 500–504 are Soft, Cool, Smooth, Mellow and Crisp. Personal slots 0–499 and manually pinned choices are unchanged. The set becomes selectable after all five checksums pass. If you remove the folder, clear any pins to its models and refresh the menu.

### Optional shared local catalog

Create `elemental-voices.tsv` beside `model_dir` to assign a model to an exact kit. Use four tab-separated columns, one entry per game and champion. The last two columns contain an installed slot and a pitch offset in semitones. Replace the illustrative keys and slot numbers with your own.

```tsv
base	example_hero	12	0
my_game	example_hero_earlier	13	-2
```

A personal in-game assignment takes priority. The pitch slider adds an offset to a catalog entry and the result is limited to ±24 semitones.

## Performance and privacy

Only the speaking computer runs the effect or loads a model. The microphone helper sends completed audio to the ordinary network codec. The relay and listeners receive the same voice packet format as before. No checkpoint, local path, model ID or unconverted input is included in a filtered packet. The underlying voice transport is unchanged. Conversion does not add transport encryption.

The neural worker uses CUDA device 0, speaker 0, ContentVec and a 768-channel RVC v2 decoder. Personal pitch-enabled models use RMVPE at 32, 40 or 48 kHz. The starter voices use a 40 kHz decoder without a pitch input. The worker keeps 2.04 seconds of past signal for context. Pitch adjustment for these voices happens locally after neural conversion. Retrieval-index blending is disabled. Local 16 kHz audio is grouped into 120 ms blocks. The converter keeps 40 ms of overlap and context. Inference and buffering add latency. It releases its model after a minute of inactivity. A slow or crashed worker mutes outgoing speech until a refresh. Muting and switching routes discard queued audio. Built-in effects need neither a GPU nor a background Python service.

If GPU startup fails, check the selected slot, hardware, driver and available video memory. If the game cannot find the optional tools, verify the paths and use matching copies of the game, voice helper and worker. Voice conversion requires an active voice-enabled multiplayer match. It does not change announcers, champion dialogue, microphone commands or replay audio.
