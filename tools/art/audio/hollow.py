#!/usr/bin/env python3
"""Crescent Hollow ambience and the two stone locks, synthesized locally."""
import math
from pathlib import Path
import subprocess
import tempfile

import numpy as np

from foley import Cue
import studio as st


def lock(west):
    """A low stone latch in the west, a double bronze catch in the east."""
    q = Cue("hollow/lock/" + str(west), 1.48)
    side = -.32 if west else .32
    q.brush(.01, .42, .20, 84, 720, .13, side)
    for onset in ((.17,) if west else (.14, .26)):
        q.brush(onset, .18, .64, 87, 510, .003, side)
        q.brush(onset, .09, .41, 950, 5700, .001, side)
        # Inharmonic resonances of a single impact, with a different decay per mode.
        t = np.arange(st.frames(.96)) / st.RATE
        freqs = (101, 284, 472, 813, 1756) if west else (164, 370, 693, 1374, 2725)
        for i, freq in enumerate(freqs):
            pulse = np.sin(math.tau * freq * t) * np.exp(-t * (7 + i * 2.4))
            q.add(pulse, onset, .46 / (1 + i), side)
    return q


def bed(name, seconds):
    q = Cue("hollow/" + name, seconds, True)
    rng = q.rng
    phase = np.arange(len(q.x)) / len(q.x) * math.tau
    for sign in (-1, 1):
        bands = [(57, 275, .45), (295, 1190, .13), (1500, 3600, .08)]
        if name == "stream":
            bands = [(83, 460, .29), (480, 1420, .39), (1600, 5300, .22)]
        for i, (low, high, gain) in enumerate(bands):
            wind = st.noise(rng, seconds + .45, low, high)
            n = len(wind) - len(phase)
            wind[:n] = wind[-n:] * st.ramp(n)[::-1] + wind[:n] * st.ramp(n)
            burst = 1 + .26 * np.sin(phase * (2 + i) + sign) + .17 * np.cos(phase * (1 + i) - sign)
            q.add(wind[:len(phase)] * burst, 0, gain, sign * .64)
        if name == "highland":
            # Wind passes through openings in the stone at two distances.
            q.brush(3.35 + sign, 4.1, .40, 260, 440, 1.65, sign * .59)
            q.brush(11.9 + 1.4 * sign, 3.2, .24, 580, 930, 1.36, sign * .8)
        elif name == "stream":
            q.drops(0, seconds, 172, 3.2, sign * .75)
            for _ in range(10):
                q.brush(rng.uniform(0, seconds), rng.uniform(.26, .9), .31, 310, 2600, .15, sign * .58)
        else:
            for _ in range(12):
                start = rng.uniform(0, seconds)
                q.brush(start, rng.uniform(.45, 1.55), .25, 1150, 5300, .25, sign * .83)
                if name == "dusk":
                    f = rng.uniform(2800, 4100)
                    for j in range(int(rng.integers(2, 6))):
                        q.call(start + .13 * j, f, .060, .17, [1, 1.024, .97], .04, sign * .64)
    if name == "dusk":
        for t, pan, pitch in [(3.3, -.65, 364), (14.2, .55, 318)]:
            q.call(t, pitch, .63, .34, [.86, 1.04, 1, .89, .78], .055, pan)
            q.call(t + .83, pitch * .96, .33, .28, [.94, 1.02, .87], .06, pan)
    return q


if __name__ == "__main__":
    dest = Path(__file__).resolve().parents[3] / "resourcepacks/map_crescent_hollow/sounds/ambience"
    dest.mkdir(parents=True, exist_ok=True)
    for west in (True, False):
        sound = "altar_west.wav" if west else "altar_east.wav"
        lock(west).write(dest.parent / "world" / sound, -24, .69, .14, .73)
    with tempfile.TemporaryDirectory(dir=dest) as folder:
        for name, length in (("leaves", 17.4), ("stream", 16.3), ("highland", 19.7), ("dusk", 21.3)):
            wav = Path(folder) / (name + ".wav")
            bed(name, length).write(wav, -29, .72, .13, 1.95)
            subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(wav), "-c:a", "libvorbis", "-q:a", "4",
                            "-threads", "1", str(dest / (name + ".ogg"))], check=True)
