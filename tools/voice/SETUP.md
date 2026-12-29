# Optional live GPU voice conversion

Use a Windows or Linux x86-64 desktop with a CUDA 12.8 compatible NVIDIA GPU and driver. Install 64-bit CPython 3.11 or 3.12 with `venv` and `ensurepip`. Linux needs glibc 2.28 or newer for the PyTorch wheel. Allow several GB of downloads and additional space for unpacking and the pip cache.

From the game directory containing `tools/voice`, run one command as your normal user.

**Windows PowerShell**

```powershell
py -3.11 -I tools/voice/setup_rvc.py
```

**Linux**

```sh
python3.11 -I tools/voice/setup_rvc.py
```

For Python 3.12, substitute `3.12` for `3.11`. Type `INSTALL` to consent. The game can pass `--install` after obtaining the same consent. Keep the Python installation in place. The private virtual environment depends on it.

The installer checks Python imports and CUDA device 0, verifies both helper models, then writes `READY`. Import your own trusted, authorized RVC v2 pitch-enabled inference checkpoint (`.pth`, 32, 40 or 48 kHz). The worker tests conversion with the selected voice when it starts. Setup includes no character voices.

## Files and recovery

| OS | Runtime directory |
| --- | --- |
| Windows | `%LOCALAPPDATA%\Elemental MOBA\rvc` |
| Linux | `~/.local/share/elemental-moba/rvc` |

The installer leaves an existing runtime untouched. If setup fails, read the first error, correct the problem and retry. A failed install normally remains beside the runtime directory as `rvc-incomplete-…`. An interrupted install can leave an unmarked `rvc` directory. For a fresh install or removal, close the game, back up `server/model_dir` inside the runtime directory and move the runtime directory aside. Keep the backup until your imported voices work. Existing external Applio and voice-changer installations stay in place.

## Download sources

The installer fetches six Python files from [w-okada/voice-changer](https://github.com/w-okada/voice-changer/tree/f1caf8e7c39fd0d6866202be27bf142790191a51/server/voice_changer/RVC/inferencer/rvc_models/infer_pack) and [IAHispano/Applio](https://github.com/IAHispano/Applio/blob/085197e738ce9dd4c0bae1e0a74df5de25b89444/rvc/lib/predictors/RMVPE.py). ContentVec and RMVPE come from [Applio on Hugging Face](https://huggingface.co/IAHispano/Applio/tree/fa013c74c160d5d9964da9b128b0485f3312a105/Resources). The installer pins SHA-256 digests for these files and the [PyTorch 2.11 CUDA 12.8 wheel](https://download.pytorch.org/whl/cu128/torch/). It pins direct PyPI package versions and lets pip resolve their dependencies from [PyPI](https://pypi.org/) using binary wheels only. Transitive versions can change.

## Starter voices

Once GPU setup succeeds, choose **Options → Voice → RVC model → Get five starter voices**. This additional 275 MB fetch is opt-in. The [publisher](https://booth.pm/en/items/4701666) describes a composite voice with five variations. [License and source](AISO-LICENSE.md). The optional weight files stay on the speaking PC.

Alternatively, run `python3.11 -I tools/voice/starter_voices.py` or `py -3.11 -I tools/voice/starter_voices.py` and approve the prompt. Add `--from-dir DIRECTORY` for offline installation from an extracted folder of matching V2-AISO files. The script verifies size and SHA-256 for each file before writing the completion marker. It retains complete matching slots on retry. It never writes to the personal W-Okada model directory.

Keep the application open while the in-game installer runs. The five voices use non-F0 RVC v2 models. The low-latency adapter works with a rolling context. The publisher recommends long analysis windows, so check the result on your own GPU before relying on it in a match.
