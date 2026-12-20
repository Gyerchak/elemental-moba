"""Offline sampler and room for the original Valley score. Runtime files are ordinary WAVs."""

from functools import lru_cache
from pathlib import Path
import math
import re
import sys

import numpy as np
from scipy import signal
import soundfile as sf

RATE = 32000
RAW = Path(sys.argv[1]) if __name__ == "__main__" else None
NOTES = "C D EF G A B"
PATCH = {
    # Two different octave conventions are used in the recordings.
    "harp": ("KSHarp", 1),
    "flute": ("LDFlute_susNV", 2),
    "reed": ("LDFlute_susvib", 2),
    "solo": ("LLVln", 1),
    "bow": ("susvib", 2),
    "alto": ("ViolaEns", 2),
    "strings": ("VlnEns", 2),
    "pizz": ("pizzT", 2),
    "stroke": ("spic", 2),
    "wood": ("Marimba", 2),
    "bell": ("glock", 2),
}


def note(key):
    if isinstance(key, (int, float)):
        return key
    return 12 * (int(key[-1]) + 1) + NOTES.index(key[0]) + key.count("#") - key.count("b")


def frames(s):
    return int(round(s * RATE))


def ramp(n):
    return np.sin(np.linspace(0, math.pi / 2, max(0, n), dtype="f")) ** 2


def fade(x, attack, release):
    a, r = min(len(x), frames(attack)), min(len(x), frames(release))
    if a:
        x[:a] *= ramp(a)
    if r:
        x[-r:] *= ramp(r)[::-1]
    return x


def eq(x, hz, mode="lowpass", order=2):
    return signal.sosfilt(signal.butter(order, hz, mode, fs=RATE, output="sos"), x, axis=0).astype("f")


def noise(rng, length, lo, hi):
    data = rng.standard_normal(frames(length), dtype="f")
    buf = eq(data, [lo, hi], "bandpass")
    return buf / max(1e-5, float(np.std(buf)))


@lru_cache(maxsize=48)
def raw(name):
    x, rate = sf.read(RAW / (name + ".wav"), dtype="float32", always_2d=True)
    x = x[: rate * 11].mean(axis=1)
    if rate != RATE:
        g = math.gcd(rate, RATE)
        x = signal.resample_poly(x, RATE // g, rate // g)
    x = eq(x, 32, "highpass")
    level = np.max(abs(x))
    # Keep a little of the breath, bow noise and drum attack before the note.
    start = max(0, int(np.argmax(abs(x) > level * 0.042)) - frames(0.018))
    x = x[start:]
    w = 1600
    rms = np.sqrt(np.mean(x[: len(x) // w * w].reshape(-1, w) ** 2, axis=1))
    return x / max(float(np.max(rms)) * 4.3, float(np.max(abs(x))) * 0.85, 1.0e-6)


@lru_cache(maxsize=None)
def bank(voice):
    prefix, octave = PATCH[voice]
    out = []
    for path in sorted(RAW.glob(prefix + "*.wav")):
        m = re.search(r"_([A-G])([0-7])(?:_|$)", path.stem)
        if m:
            root = note(m[1] + m[2]) + (octave - 1) * 12
            out.append((root, path.stem))
    if not out:
        raise ValueError(f"No recordings found for {voice} in {RAW}")
    return out


def read(x, count, ratio):
    if np.ndim(ratio):
        pos = np.cumsum(ratio, dtype=np.float64)[:count]
    else:
        pos = float(ratio) * np.arange(count)
    # Linear interpolation with zero extension for natural sample releases.
    inside = np.searchsorted(pos, len(x) - 1)
    pos = pos[:inside]
    j = pos.astype(np.int32)
    y = np.zeros(count, dtype="f")
    y[:inside] = x[j] + (pos - j) * (x[j + 1] - x[j])
    return y


def sampled(voice, key, gate, rng, scoop=0, strength=0.5):
    root, name = min(bank(voice), key=lambda k: abs(k[0] - key) + (0.28 if ("_v2_" in k[1]) != (strength > 0.64) else 0))
    x = raw(name)
    bowed = voice in ("solo", "bow", "strings", "alto")
    flute = voice in ("flute", "reed")
    rel = 0.29 if bowed else 0.14 if flute else min(0.72, 0.15 + gate * 0.19)
    t = np.arange(frames(gate + rel), dtype="f") / RATE
    cents = rng.uniform(-3.8, 3.8)
    if flute or bowed or scoop:
        # A note is approached from below. The bend settles before vibrato enters.
        cents = cents + scoop * np.exp(-t / 0.063) + rng.uniform(-4, 4) * np.sin(2 * np.pi * t * rng.uniform(0.65, 1.07))
        if voice == "flute":
            cents += np.minimum(1, t * 1.6) * 6 * np.sin(2 * np.pi * t * 5.2)
    y = read(x, len(t), np.exp2((key - root + cents * 0.01) / 12))
    if bowed:
        y *= 0.78 + 0.22 * np.sin(np.pi * t / (gate + rel))
    if voice == "solo":
        y = eq(y, 6550)
    if voice == "harp":
        y = eq(y, 4500 + 3500 * strength)
    attack = min(0.085, gate * 0.13) if bowed else min(0.026, gate * 0.08) if flute else 0.0012
    fade(y, attack, rel)
    return y


def zither(key, gate, rng, bend=0):
    # Dispersive, decaying partials of a long plucked string. The second course
    # and the afterlength ring sympathetically behind the bridge.
    f = 440 * 2 ** ((key - 69) / 12)
    t = np.arange(frames(gate + 0.29), dtype="f") / RATE
    slide = np.clip((t - gate * 0.45) / 0.15, 0, 1)
    dt = np.cumsum(1 + (0.0079 * np.exp(-t / 0.045)) + slide * (2 ** (bend / 12) - 1), dtype=np.float64) / RATE
    wave = np.zeros_like(t)
    position = rng.uniform(0.164, 0.209)
    for h in range(1, min(18, int(13000 / f) + 1)):
        phase = 2 * np.pi * f * h * math.sqrt(1 + 0.000079 * h * h) * dt
        decay = np.exp(-t * (0.86 + 0.25 * h + 0.002 * f))
        wave += (math.sin(position * h * np.pi) / h**0.93) * decay * (np.sin(phase) + 0.28 * np.sin(phase * 1.0021 + 0.4))
    wave += 0.045 * noise(rng, len(t) / RATE, 1200, 6000) * np.exp(-t * 82)
    return fade(wave, 0.0022, 0.29) * 0.79


class Room:
    def __init__(self, length, seed=77, loop=False):
        self.x = np.zeros((frames(length), 2), dtype="f")
        self.rng = np.random.default_rng(seed)
        self.loop = loop

    def add(self, x, at, gain, pan=0):
        pos = frames(at)
        if self.loop:
            pos %= len(self.x)
        if pos < 0:
            x = x[-pos:]
            pos = 0
        if pos >= len(self.x):
            return
        pan = min(1, max(-1, pan))
        g = np.array([math.sqrt(1 - pan), math.sqrt(1 + pan)], dtype="f") * gain
        n = min(len(self.x) - pos, len(x))
        self.x[pos : pos + n] += x[:n, None] * g
        if self.loop and n < len(x):
            self.add(x[n:], 0, gain, pan)

    def hit(self, name, at, gain=1.0, pan=0, rate=1.0, length=4.0, cut=12800):
        x = raw(name)
        s = min(frames(length), round(len(x) / rate))
        y = read(x, s, rate)
        fade(y, 0.0009, min(0.12, length * 0.2))
        if cut < 12000:
            y = eq(y, cut)
        self.add(y, at, gain, pan)

    def echo(self, amount, tail):
        if not amount:
            return
        mono = self.x.mean(axis=1)
        for side in range(2):
            t = np.arange(frames(tail), dtype="f") / RATE
            ir = noise(self.rng, tail, 125, 4800) * np.exp(-t * 6.7 / tail) * np.clip((t - 0.019) * 26, 0, 1)
            ir *= amount / max(1e-8, np.linalg.norm(ir))
            for delay, g in ((0.035, 0.52), (0.071, 0.39), (0.132, 0.24)):
                ir[frames(delay + self.rng.uniform(-0.009, 0.009))] += g * amount
            wet = signal.oaconvolve(mono, ir)
            self.x[:, side] += wet[: len(mono)]
            if self.loop:
                leftover = wet[len(mono) :]
                self.x[: len(leftover), side] += leftover

    def write(self, path, level=-21, peak=0.79, room=0.14, tail=1.6, mono=False):
        self.echo(room, tail)
        x = eq(self.x, 30, "highpass")
        if mono:
            x = x.mean(axis=1)
        if not self.loop:
            x[:128] *= ramp(128).reshape((128,) if mono else (128, 1))
            end = min(len(x) // 3, frames(0.11))
            x[-end:] *= ramp(end)[::-1].reshape((end,) if mono else (end, 1))
        if not np.all(np.isfinite(x)) or np.max(abs(x)) < 1e-6:
            raise ValueError(f"Empty or nonfinite output for {path}")
        # A soft shoulder preserves the transient and allows headroom for layering.
        target = 10 ** (level / 20)
        x *= min(target / float(np.sqrt(np.mean(x * x))), peak * 1.52 / float(np.max(abs(x))))
        x = np.tanh(x / peak) * peak
        rate = RATE
        if self.loop:
            # Convert the complete cycle first. Converting the extra second
            # separately at playback can shift a loop by a fractional frame.
            rate = 44100
            x = signal.resample_poly(x, 441, 320, axis=0, padtype="wrap")
            x = np.concatenate((x, x[:rate]))
        path.parent.mkdir(parents=True, exist_ok=True)
        sf.write(path, x, rate, "PCM_16")
        print(path.name, round(len(x) / rate, 3), "s", round(20 * np.log10(np.max(abs(x))), 2), "dBFS", flush=True)
