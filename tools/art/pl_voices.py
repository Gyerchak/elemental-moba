#!/usr/bin/env python3
"""[U-512] Polish announcer voice with Chatterbox Multilingual (a real Polish voice instead of espeak-ng).

    ~/chatterbox/.venv/bin/python tools/art/pl_voices.py gen   [--ids a,b] [--seed N] [--prompt pl_m.flac] [--out DIR]
    ~/ai-tools/faster-whisper/bin/python tools/art/pl_voices.py check [--ids a,b] [--min 0.85]

gen   writes resourcepacks/default/sounds/pl/announce/<id>.wav (same arena echo as the English lines).
check transcribes the files with faster-whisper (language=pl) and compares to the Polish text of make_sounds.ANNOUNCE.
Weights: ResembleAI/chatterbox (t3_mtl23ls_v2, s3gen, ve) come from the Hugging Face cache (~3 GB).
The voice prompt is the official Polish male sample
https://storage.googleapis.com/chatterbox-demo-samples/mtl_prompts/pl_m.flac (not stored in the repo): pass it with --prompt.
"""
import argparse
import ast
import difflib
import re
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

SND = Path(__file__).resolve().parents[2] / "resourcepacks" / "default" / "sounds"
OUT = SND / "pl" / "announce"
# short shouts get more drama, calm information lines less
SHOUT = {"first_blood", "double_kill", "triple_kill", "quadra_kill", "penta_kill", "shutdown", "killing_spree", "rampage",
         "unstoppable", "dominating", "godlike", "legendary", "ace", "victory", "shrine_destroyed", "awakened"}


def announce_table():
    """make_sounds.ANNOUNCE read from the source (the check env has no scipy, which make_sounds imports)"""
    src = (Path(__file__).resolve().parent / "make_sounds.py").read_text()
    i = src.index("ANNOUNCE = {")
    return ast.literal_eval(src[src.index("{", i): src.index("\n}\n", i) + 2])


ANNOUNCE = announce_table()


def args_ids(a):
    return a.ids.split(",") if a.ids else list(ANNOUNCE)


def gen(a):
    import make_sounds as ms  # save, announcer, RATE (needs scipy)
    import torch
    from chatterbox.mtl_tts import ChatterboxMultilingualTTS
    model = ChatterboxMultilingualTTS.from_pretrained("cuda" if torch.cuda.is_available() else "cpu")
    out = Path(a.out) if a.out else OUT
    for vid in args_ids(a):
        pl = ANNOUNCE[vid][1]
        torch.manual_seed(a.seed + sum(map(ord, vid)))
        wav = model.generate(pl, "pl", audio_prompt_path=a.prompt, exaggeration=0.75 if vid in SHOUT else 0.5,
                             cfg_weight=0.4, temperature=0.7)
        s = wav.squeeze().cpu().numpy().astype(np.float64)
        loud = np.nonzero(np.abs(s) > 0.01)[0]
        if len(loud):
            s = s[: loud[-1] + 1]  # trim the silence at the end
        t = np.linspace(0, len(s) - 1, int(len(s) * ms.RATE / model.sr))
        ms.save(out / f"{vid}.wav", ms.announcer(np.interp(t, np.arange(len(s)), s)))
        print("voice", vid, flush=True)


def norm(t):
    return re.sub(r"[^\w ]", "", t.lower().replace("-", " ")).split()


def check(a):
    from faster_whisper import WhisperModel
    wm = WhisperModel("large-v3", device="cpu", compute_type="int8")
    bad, n = [], 0
    for vid in args_ids(a):
        segs, _ = wm.transcribe(str(OUT / f"{vid}.wav"), language="pl", beam_size=5)
        got = " ".join(norm(" ".join(s.text for s in segs)))
        want = " ".join(norm(ANNOUNCE[vid][1]))
        r = difflib.SequenceMatcher(None, got, want).ratio()
        n += 1
        print(f"{'ok ' if r >= a.min else 'BAD'} {r:.2f} {vid}: {got!r} (want {want!r})", flush=True)
        if r < a.min:
            bad.append(vid)
    print(f"match {n - len(bad)}/{n}")
    print("bad:", ",".join(bad))


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("cmd", choices=["gen", "check"])
    p.add_argument("--ids")
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--prompt")
    p.add_argument("--out")
    p.add_argument("--min", type=float, default=0.85)
    a = p.parse_args()
    gen(a) if a.cmd == "gen" else check(a)
