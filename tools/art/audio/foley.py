"""Non-cast sound library for the base pack. Render with recordings.py and the existing voice takes."""

from pathlib import Path
import math
import sys
import zlib

import numpy as np
from scipy import signal
import soundfile as sf

import studio as st

TAU = math.tau
SR = st.RATE


class Cue(st.Room):
    def __init__(self, name, span, loop=False):
        super().__init__(span, zlib.crc32(name.encode()), loop)
        self.name = name

    def save(self, db=-23, amount=0.13, tail=0.8, mono=True):
        self.write(target / (self.name + ".wav"), db, 0.72, amount, tail, mono)

    def strike(self, at, timbre, volume=1, rate=1, pan=0, limit=1.6):
        self.hit(timbre, at, volume, pan, rate, limit, 8700)

    def tone(self, at, key, gain, length=0.5, voice="wood", pan=0, bend=0):
        k = st.note(key)
        wav = st.zither(k, length, self.rng, bend) if voice == "silk" else st.sampled(voice, k, length, self.rng, bend)
        self.add(wav, at, gain, pan)

    def brush(self, at, span, gain, lo, hi, attack=0.012, pan=0):
        t = np.arange(st.frames(span)) / SR
        snd = st.noise(self.rng, span, lo, hi) * np.exp(-np.maximum(t - attack, 0) * 5 / span)
        self.add(st.fade(snd, attack, span * 0.33), at, gain, pan)

    def call(self, at, freq, span, gain, contour, rough=0.25, pan=0):
        # Breath-driven pitch modulation, then two moving formants.
        t = np.arange(st.frames(span)) / SR
        shape = np.interp(t, np.linspace(0, span, len(contour)), contour)
        f = freq * shape * (1 + rough * 0.077 * st.noise(self.rng, span, 8, 56))
        p = np.cumsum(f) * TAU / SR
        x = np.sin(p) + 0.42 * np.sin(2 * p + 0.32) + 0.16 * np.sin(3 * p)
        if rough > 0.35:
            x += 0.27 * np.cos(p * 0.498) + 0.19 * st.noise(self.rng, span, 120, 1900)
            x *= 1 + rough * 0.6 * np.sin(t * TAU * (23 + 4 * shape))
        x = st.fade(x, 0.16 * span, 0.51 * span)
        self.add(x, at, gain, pan)

    def drops(self, at, size, count, gain, pan=0):
        for _ in range(count):
            dt = self.rng.uniform(0, size)
            f = math.exp(self.rng.uniform(math.log(340), math.log(2750)))
            t = np.arange(st.frames(self.rng.uniform(0.022, 0.085))) / SR
            drop = np.sin(TAU * f * (t + 2.6 * t * t)) * np.exp(-t * (125 + f * 0.08))
            self.add(
                st.fade(drop, 0.00075, 0.01),
                at + dt,
                gain * self.rng.uniform(0.17, 1),
                np.clip(pan + self.rng.uniform(-0.35, 0.35), -1, 1),
            )


FRAME = "EthnicLargeHand_hit_"
HI = "LogDrumHi_MedM_v1_rr1_Sum"
LO = "LogDrumLo_MedM_v1_rr2_Sum"
GONG = "gong_hit_pp"
BELL = "fx1_short_r01_main"
BASS = "bdrum_muted_mp_1"


def ui():
    # A lacquered switch, paper moving, then a short resolving interval.
    for name, pitch in [("click", 1.31), ("back", 0.86), ("page", 1.14), ("lock", 0.97), ("error", 0.68)]:
        q = Cue("ui/" + name, 0.46 if name != "lock" else 0.7)
        q.strike(0, "claves_pp1", 0.46, pitch)
        q.strike(0.009, HI if name in ("page", "click") else LO, 0.85, pitch, limit=0.24)
        if name in ("page", "back"):
            q.brush(0.015, 0.26, 0.036, 1150, 6000, 0.048)
        if name == "lock":
            q.tone(0.018, "D5", 0.44, 0.27, "silk")
            q.tone(0.10, "A5", 0.27, 0.14, "harp")
        if name == "error":
            q.strike(0.087, LO, 0.94, 0.52)
            q.brush(0, 0.15, 0.06, 110, 740)
        q.save(-26 if name == "click" else -24, 0.09, 0.4)
    for name, run in [("buy", "D6 A6"), ("sell", "A6 D6"), ("level_up", "D4 A4 D5 E5 A5")]:
        q = Cue("ui/" + name, 1.58 if name == "level_up" else 0.81)
        q.strike(0.0, HI, 0.34, 1.31)
        q.strike(0.006, BELL, 0.17, 1.17)
        for i, k in enumerate(run.split()):
            t = 0.012 + i * (0.079 if len(run) > 7 else 0.064)
            q.tone(t, k, 0.34, 0.45, "harp")
            q.tone(t + 0.004, k, 0.104, 0.34, "bell" if name != "level_up" else "silk")
        q.save(-23, 0.18, 1.1)
    # Map pings are recognisable by contour as well as by colour on the map.
    for i, phrase in enumerate(["A5", "D5 D5 A4", "E5 B5 E5", "A4 D5 E5", "D5 A5 D6", "A5 E5 A5"]):
        q = Cue(f"ping_{i}", 0.98)
        for j, key in enumerate(phrase.split()):
            t = j * (0.099 if i == 1 else 0.126)
            q.strike(t, LO if i == 1 else HI, 0.42, 0.89 + 0.12 * j, limit=0.16)
            q.tone(t, key, 0.38, 0.28, "silk")
            q.tone(t, st.note(key) + 12, 0.12, 0.32, "bell")
        if i == 1:
            q.strike(0.0, FRAME + "f_2", 0.64)
        q.save(-20.5)
    for name, notes in [
        ("cheer", "D4 A4 E5 A5"),
        ("dance", "A4 D5 A4 F#5 E5"),
        ("joke", "D4 E4 A3"),
        ("laugh", "B4 A4 G4 D4"),
        ("taunt", "F4 E4 D4 A3"),
        ("wave", "A4 E5 D5"),
    ]:
        q = Cue("emote_" + name, 1.15)
        for i, key in enumerate(notes.split()):
            q.tone(i * 0.108, key, 0.32, 0.27, "wood" if i % 2 == 0 else "harp")
        q.strike(0.002, HI, 0.32, 0.92)
        q.save(-25, 0.15)
    for i, (k, b) in enumerate(
        [(146, 0.61), (280, 0.35), (134, 0.82), (99, 0.71), (430, 0.17), (291, 0.45), (121, 0.85), (670, 0.16), (348, 0.27)]
    ):
        q = Cue("companion_" + str(i), 1.01)
        q.call(0, k, 0.66, 0.28, [0.78, 1, 1.18, 0.92, 0.72], b)
        q.brush(0.06, 0.68, 0.045, 180, 1580, 0.1)
        if k > 220:
            q.call(0.33, k * 1.35, 0.30, 0.14, [1, 0.89, 1.11], 0.19)
        q.strike(0.16, FRAME + "ppp_2", 0.21, 1.35)
        q.save(-24, 0.23, 1.32)


def world():
    for terrain in ("stone", "earth", "water", "snow", "wood"):
        for i in range(3):
            q = Cue(f"world/step_{terrain}_{i}", 0.32)
            speed = 1 + 0.09 * (i - 1)
            q.strike(0.002, FRAME + "pp_1", 0.34, speed * 1.47, limit=0.13)
            q.brush(0.02, 0.18, 0.054, 90, 600, 0.028)
            if terrain == "water":
                q.drops(0.008, 0.123, 65, 0.164)
                q.brush(0, 0.24, 0.135, 460, 4020, 0.025)
            elif terrain == "snow":
                q.brush(0.012, 0.28, 0.089, 530, 3500, 0.041)
                q.brush(0.025, 0.16, 0.069, 2400, 6800, 0.017)
            elif terrain == "wood":
                q.strike(0.009, LO, 0.28, speed * 0.62, limit=0.21)
                q.strike(0.044, "claves_pp1", 0.068, speed * 0.78)
            elif terrain == "stone":
                q.strike(0.001, "claves_pp1", 0.164, speed * 0.58, limit=0.15)
                q.brush(0.023, 0.12, 0.12, 700, 4000)
            else:
                q.brush(0.016, 0.16, 0.073, 290, 2730, 0.011)
                q.brush(0.064, 0.12, 0.052, 1650, 4010)
            q.save(-23, 0.035, 0.28)
    for name in [
        "grapple",
        "mud",
        "recall",
        "shimmer",
        "stealth_in",
        "structure_down",
        "sweep",
        "ward_break",
        "ward_place",
    ]:
        q = Cue("world/" + name, 2.4 if name in ("structure_down", "recall") else 0.98)
        if name == "structure_down":
            q.strike(0.01, "bdrum_ff_1", 1, 0.67)
            q.strike(0.133, "gong_hit_mp", 0.78, 0.53)
            q.brush(0.04, 1.86, 0.31, 58, 443, 0.083)
            for i in range(19):
                pos = q.rng.uniform(0, 1.11)
                q.strike(pos, "slapstick_quiet2" if i % 2 else LO, 0.44 * (1.3 - pos), q.rng.uniform(0.33, 1.1))
                q.brush(pos, 0.21, 0.057, 700, 6200)
        elif name == "recall":
            q.brush(0, 1.98, 0.058, 170, 1340, 0.36)
            for i, k in enumerate("D4 A4 E5 D5".split()):
                q.tone(0.016 + i * 0.173, k, 0.26, 1.24, "harp")
            q.strike(0.26, BELL, 0.2, 0.79)
        elif name == "mud":
            q.drops(0.016, 0.26, 81, 0.24)
            q.brush(0, 0.53, 0.19, 220, 780, 0.049)
            q.strike(0.009, FRAME + "mp_1", 0.6, 0.72)
        elif name == "grapple":
            q.strike(0, "slapstick_quiet1", 0.57, 0.82)
            q.strike(0.031, "Anvil_Hit1_v1_Sum", 0.44, 1.18)
            q.brush(0.066, 0.36, 0.065, 430, 3820)
        elif name.startswith("ward"):
            broken = name.endswith("break")
            q.strike(0.003, "slapstick_quiet2" if broken else LO, 0.64, 0.8)
            q.strike(0.049, HI, 0.24, 0.79)
            q.tone(0.06, "A4" if broken else "E5", 0.28, 0.49, "silk")
            if broken:
                q.brush(0.003, 0.35, 0.12, 860, 8000)
        else:
            q.brush(0.01, 0.65, 0.138, 220, 1400, 0.071)
            q.brush(0.092, 0.58, 0.067, 860, 5300, 0.044)
            if name == "shimmer":
                q.strike(0.025, BELL, 0.31, 1.12)
            if name == "stealth_in":
                q.strike(0.01, FRAME + "pp_1", 0.47, 0.73)
            if name == "sweep":
                q.strike(0.01, "maraca2", 0.36, 0.58)
        q.save(-21 if name == "structure_down" else -24, 0.17, 1.1)
    for name, span in [("death", 0.61), ("death_champion", 1.9), ("hit_auto", 0.23), ("auto_ranged", 0.32)]:
        q = Cue(name, span)
        if name.startswith("death"):
            q.strike(0.004, BASS, 0.6, 0.81)
            q.strike(0.062, FRAME + "mp_1", 0.48, 0.63)
            q.brush(0.035, span * 0.72, 0.069, 80, 900, 0.033)
            if name == "death_champion":
                q.strike(0.107, GONG, 0.55, 0.72)
                q.tone(0.147, "D3", 0.35, 1.47, "bow")
        else:
            q.strike(0, "slapstick_quiet2", 0.34, 0.88)
            q.strike(0.006, FRAME + "f_1", 0.28, 1.45)
            q.brush(0.002, 0.19, 0.093, 410, 3940, 0.004)
            if name == "auto_ranged":
                q.tone(0.004, "D3", 0.27, 0.13, "pizz")
        q.save(-21, 0.115)


def ecology():
    # Low, chesty calls for larger animals, struck metal for structures and
    # distinct attack and release gestures for the roaming spirits.
    animals = {
        "angry_beast": 115,
        "cursed_spirit": 174,
        "dark_spirit": 131,
        "face_stealer": 214,
        "knowledge_seeker": 487,
        "lion_turtle": 68,
        "platypus_bear": 137,
        "spirit_wolf": 264,
        "sun_dragons": 90,
        "swamp_monster": 82,
        "wandering_spirit": 366,
    }
    for path in sorted((origin / "mobs").glob("*.wav")):
        name, action = path.stem.rsplit("_", 1)
        fallen = action == "death"
        building = name in ("inhibitor", "nexus", "turret")
        span = (1.34 if fallen else 0.77) if name in animals or building else (0.67 if fallen else 0.38)
        q = Cue("mobs/" + path.stem, span)
        rate = q.rng.uniform(0.7, 1.28)
        if name in animals:
            k = animals[name]
            spirit = "spirit" in name and not "wolf" in name or name in ("face_stealer", "knowledge_seeker")
            q.call(
                0.013,
                k,
                span * 0.73,
                0.227,
                [1.0, 1.26, 0.78, 0.46] if fallen else [0.64, 1.17, 1, 0.75],
                0.22 if spirit else 0.89,
            )
            if spirit:
                q.strike(0.1, BELL, 0.24, k / 335)
            else:
                q.strike(0.018, FRAME + "mp_1", 0.41, k / 210 + 0.28)
                q.brush(0.08, span * 0.79, 0.101, 120, 1250, 0.048)
                q.call(0.1, k * 0.5, span * 0.65, 0.132, [0.9, 1.26, 0.7], 0.78)
            if name == "swamp_monster":
                q.drops(0.03, 0.32, 71, 0.16)
        elif building:
            q.strike(0.002, "bdrum_f_2", 0.54, 0.59 if fallen else 0.89)
            q.strike(0.026, "gong_hit_mf", 0.37, 0.64 if fallen else 1.36)
            q.brush(0.005, span * 0.86, 0.153, 44, 890)
        else:
            q.strike(0.003, FRAME + "p_1", 0.49, rate * (0.68 if fallen else 1.32))
            q.strike(0.01, LO if "siege" in name or "super" in name else "claves_mp", 0.32, rate * 0.69)
            q.brush(0.005, span * 0.8, 0.102, 90 if fallen else 450, 2100 if fallen else 4850)
            if "ranged" in name or "archer" in name:
                q.tone(0.01, "D3", 0.24, 0.13, "pizz", bend=-80)
            if fallen:
                q.brush(0.138, 0.33, 0.079, 110, 580)
        q.save(-24 if building or name in animals else -26.5, 0.15)
    for i, (name, root, second) in enumerate(
        [
            ("break", "D4", "G3"),
            ("charm", "G5", "B5"),
            ("chi_block", "A4", "E4"),
            ("disarm", "C5", "D4"),
            ("drowsy", "D5", "A4"),
            ("fear", "F3", "E3"),
            ("hex", "Bb4", "E4"),
            ("polymorph", "E5", "B5"),
            ("silence", "A3", "D3"),
            ("sleep", "G4", "D4"),
            ("taunt", "C4", "G4"),
            ("terrify", "G3", "C#3"),
        ]
    ):
        q = Cue("status/" + name, 0.87)
        q.tone(0.004, root, 0.31, 0.39, "silk" if i % 3 == 0 else "wood")
        q.tone(0.104, second, 0.26, 0.39, "harp")
        q.brush(0.01, 0.464, 0.033, 160, 1970, 0.062)
        if i in (0, 2, 3, 10):
            q.strike(0, "Anvil_Hit1_v1_Sum", 0.13, 0.63)
        q.save(-25.5, 0.175)


def air():
    # Decorrelate both banks of the river, and let the insects pause instead
    # of filling the entire high band. No unit, skill or positional information.
    for name, dur in [("stream", 15.74), ("leaves", 19.12), ("highland", 17.27), ("dusk", 23.31)]:
        q = Cue("ambience/" + name, dur, True)
        rng = q.rng
        for sign in (-1, 1):
            t = np.arange(len(q.x)) / SR
            for i, (lo, hi, gain) in enumerate(
                {
                    "stream": [(90, 460, 0.59), (410, 1670, 0.63), (1890, 6800, 0.225)],
                    "leaves": [(80, 400, 0.46), (750, 1700, 0.29), (1950, 5100, 0.175)],
                    "highland": [(48, 321, 0.58), (183, 1120, 0.24), (1310, 4410, 0.056)],
                    "dusk": [(106, 492, 0.34), (660, 1300, 0.17), (1610, 5400, 0.076)],
                }[name]
            ):
                env = (
                    1 + 0.38 * np.cos(TAU * (i + 2) * t / dur + rng.uniform(0, 6)) + 0.17 * np.sin(TAU * (i + 6) * t / dur)
                )
                x = st.noise(rng, dur + 0.44, lo, hi)
                cross = len(x) - len(t)
                x[:cross] = x[:cross] * st.ramp(cross) + x[-cross:] * st.ramp(cross)[::-1]
                q.add(x[: len(t)] * env, 0, gain, 0.76 * sign)
            if name == "stream":
                q.drops(0, dur, 310, 4.4, sign * 0.59)
                for i in range(27):
                    q.brush(rng.uniform(0, dur), rng.uniform(0.22, 1.14), 0.36, 220, 3100, 0.178, sign * 0.63)
            if name == "dusk":
                for i in range(7):
                    k = rng.uniform(2710, 4150)
                    o = rng.uniform(0, dur)
                    for j in range(int(rng.integers(3, 8))):
                        q.call(o + 0.162 * j, k, 0.063, rng.uniform(0.14, 0.46), [0.97, 1.0, 1.016], 0.039, sign * 0.72)
            if name == "leaves":
                for i in range(13):
                    q.brush(rng.uniform(0, dur), 0.67, 0.42, 1100, 5580, 0.23, sign * 0.61)
                if sign == 1:
                    for o in [3.3, 12.7]:
                        for j, f in enumerate((2870, 3460, 3230)):
                            q.call(o + 0.17 * j, f, 0.126, 0.74, [0.66, 0.96, 1, 0.77], 0.016, 0.53 if o < 4 else -0.52)
            if name == "highland":
                q.call(
                    1 if sign == 1 else 12, 276 if sign == 1 else 326, 4.91, 0.236, [1, 1.011, 0.979, 1], 0.016, sign * 0.46
                )
        q.save(-29, 0.13, 1.92, False)


def speech():
    # The archived bilingual masters were printed with three conspicuous
    # repeats. Invert that specific delay pattern only on matching sources.
    for path in sorted(origin.glob("*/announce/*.wav")):
        y, rate = sf.read(path)
        kernel = np.zeros(len(y))
        kernel[0] = 1
        for t, gain in ((0.07, 0.35), (0.16, 0.2), (0.27, 0.1)):
            kernel[int(t * rate)] = gain
        dry = np.fft.irfft(np.fft.rfft(y) / np.fft.rfft(kernel), n=len(y))
        if np.max(abs(dry[-int(rate * 0.348) :])) > 0.001:
            raise ValueError(f"Use the archived voice masters with their original delays: {path}")
        dry = signal.sosfilt(signal.butter(2, 75, "highpass", fs=rate, output="sos"), dry)
        loud = np.flatnonzero(abs(dry) > 0.007)
        dry = dry[max(0, loud[0] - int(0.026 * rate)) : loud[-1] + int(0.10 * rate)]
        div = math.gcd(rate, SR)
        x = signal.resample_poly(dry, SR // div, rate // div)
        q = Cue(str(path.relative_to(origin).with_suffix("")), len(x) / SR + 0.29)
        q.add(st.fade(x, 0.004, 0.05), 0, 1)
        q.save(-19.1, 0.069, 0.51)


if __name__ == "__main__":
    st.RAW = Path(sys.argv[1])
    target = Path(sys.argv[2]) / "sounds"
    origin = Path(sys.argv[3]) / "sounds"
    for fn in sys.argv[4:] or ["ui", "world", "ecology", "air", "speech"]:
        {"ui": ui, "world": world, "ecology": ecology, "air": air, "speech": speech}[fn]()
