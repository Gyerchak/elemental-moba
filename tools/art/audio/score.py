"""Original score for Elemental MOBA. Run with the recording directory and output pack."""

from pathlib import Path
import sys
import studio as st

# Root, fifth, two inner voices, and three notes for answering plucks.
CHORDS = {
    "D": "D2 A2 D3 F#3 A3 E4 F#4",
    "G": "G2 D3 G3 B3 D4 A4 B4",
    "A": "A2 E3 A3 B3 E4 G4 A4",
    "B": "B1 F#2 D3 F#3 A3 D4 E4",
    "E": "E2 B2 E3 G3 B3 D4 G4",
    "C": "C2 G2 E3 G3 D4 E4 G4",
    "d": "D2 A2 D3 F3 A3 E4 F4",
    "F": "F2 C3 F3 A3 C4 G4 A4",
    "g": "G2 D3 F3 Bb3 D4 A4 Bb4",
    "b": "Bb1 F2 D3 F3 A3 D4 F4",
    "a": "A1 E2 C3 E3 G3 A3 E4",
    "s": "D2 A2 D3 G3 A3 D4 E4",
    "h": "A1 E2 C#3 G3 A3 E4 G4",
    "c": "C2 G2 D3 G3 C4 D4 G4",
    "e": "E2 B2 D3 F#3 A3 D4 E4",
}
PAN = dict(
    harp=-0.33,
    zither=0.37,
    flute=-0.14,
    reed=-0.11,
    bow=0.02,
    alto=0.20,
    strings=-0.26,
    solo=0.09,
    pizz=0.04,
    stroke=0.10,
    wood=-0.28,
    bell=0.42,
)


# Each bar is a little below or above the pulse. The timing grid is shared by
# every desk, including the pick-ups across a phrase boundary.
class Score(st.Room):
    def __init__(self, harmony, tempo, drift, seed, loop):
        self.harmony = "".join(harmony.split())
        self.time = [0.0]
        for i in range(len(self.harmony)):
            self.time.append(self.time[-1] + 240 / (tempo * drift[i % len(drift)]))
        self.tempo = tempo
        super().__init__(self.time[-1] + (0 if loop else 3.4), seed, loop)

    def clock(self, beat):
        b = int(beat // 4)
        sec = self.time[b % len(self.harmony)]
        return (
            sec
            + (b // len(self.harmony)) * self.time[-1]
            + (beat % 4) * 0.25 * (self.time[b % len(self.harmony) + 1] - sec)
        )

    def play(self, voice, beat, key, beats, volume, pan=None, bend=0):
        pos = self.clock(beat)
        length = self.clock(beat + beats) - pos
        key = st.note(key)
        volume *= self.rng.uniform(0.945, 1.055)
        if voice == "zither":
            wav = st.zither(key, length, self.rng, bend)
        else:
            wav = st.sampled(voice, key, length, self.rng, bend, min(1, volume * 4))
        early = {"solo": 0.056, "strings": 0.154, "bow": 0.084, "alto": 0.11, "flute": 0.029, "reed": 0.025}.get(
            voice, 0.014
        )
        self.add(
            wav,
            pos - early + self.rng.normal(0, 0.009),
            volume,
            PAN[voice] + self.rng.normal(0, 0.06) if pan is None else pan,
        )

    def phrase(self, voice, bar, volume, lines):
        # Pitch and duration in quarter notes. Dashes are breaths. A comma
        # before a pitch marks a short grace note just ahead of the beat.
        for b, line in enumerate(lines.split("|")):
            beat = 4 * (bar + b)
            for entry in line.split():
                tone, span = entry.split(":")
                n = float(span)
                if tone != "-":
                    if "," in tone:
                        grace, tone = tone.split(",")
                        self.play(voice, beat - 0.12, grace, 0.09, volume * 0.52)
                    voice0 = voice
                    if voice == "flute" and n >= 1.8:
                        voice0 = "reed"
                    arc = 1.04 if n >= 1 else 0.78 if n < 0.45 else 0.92
                    bend = (
                        1.25
                        if voice == "zither" and n > 1.8
                        else -self.rng.uniform(9, 65)
                        if voice in ("flute", "solo", "reed")
                        else 0
                    )
                    self.play(voice0, beat, tone, max(0.08, n - (0.16 if n >= 1 else 0.105)), volume * arc, bend=bend)
                beat += n
            if beat > 4 * (bar + b + 1) + 0.001:
                raise ValueError((b, line))

    def chord(self, i):
        return [st.note(k) for k in CHORDS[self.harmony[i]].split()]

    def drum(self, i, pattern, gain):
        # Deep membrane, hand, rim, log-drum shell and an occasional brush.
        for t, mark in enumerate(pattern):
            if mark == "-":
                continue
            rr = self.rng.integers(1, 3)
            name, vol, pan, speed = {
                "O": (f"bdrum_mp_{rr}", 0.51, -0.08, 0.89),
                "o": (f"bdrum_muted_mp_{rr}", 0.37, 0.0, 1.12),
                "T": (f"EthnicLargeHand_hit_f_{rr}", 0.43, -0.23, 0.83),
                "t": (f"EthnicLargeHand_hit_mp_{rr}", 0.36, 0.23, 1.06),
                "r": (f"LogDrumLo_MedM_v1_rr{rr}_Sum", 0.19, -0.37, 0.87),
                "k": (f"LogDrumHi_MedM_v1_rr{rr}_Sum", 0.13, 0.37, 1.08),
                "w": ("EthnicLargeHand_brush_1", 0.23, 0.18, 1.15),
                "s": (f"maraca{rr}", 0.088, -0.41, 0.80),
                "p": ("claves_pp1", 0.105, 0.32, 0.88),
            }[mark]
            self.hit(
                name,
                self.clock(4 * i + t / 4) - 0.008 + self.rng.normal(0, 0.007),
                gain * vol * self.rng.uniform(0.89, 1.06),
                pan,
                speed * self.rng.uniform(0.965, 1.03),
                1.9,
                8500,
            )

    def swell(self, bar, gain):
        self.hit("gong_hit_pp", self.clock(bar * 4), gain, -0.12, 0.86, 6.5, 3000)
        self.hit("bdrum_f_1", self.clock(bar * 4) + 0.007, gain * 0.91, 0.07, 0.87, 3.8, 3800)


def menu():
    # Reed Bridge · open fifth, a call from the ridge, then the same theme
    # crosses to the solo string. The last bar leaves the next downbeat open.
    m = Score("sGDs BGeA DGEC BGAs GDCE BGeh DGBE GAsA", 77, [0.97, 1, 1.015, 0.98, 1.012, 1.015, 0.99, 0.943], 559, True)
    m.phrase("zither", 0, 0.152, "D4:1.5 A4:.5 D5:2 | B4:1.5 A4:.5 E4:1 D4:1 | -:2 F#4:.5 A4:.5 E5:1 | D5:2")
    m.phrase(
        "flute",
        3,
        0.37,
        "-:2.5 A4:.5 B4:.5 D5:.5 | E5:2.5 D5:.5 B4:1 | A4:1 B4:.5 A4:.5 G4:2 | E4:1.5 G4:.5 B4:1 D5:1 | E5:2.75",
    )
    m.phrase(
        "flute",
        8,
        0.39,
        "A4,D5:1.5 A4:.5 F#4:1 A4:1 | B4:2 D5:1 A4:1 | G4:1.5 E4:.5 D4:1 E4:.5 G4:.5 | A4,G4:2.5 E4:.5 D4:1 | F#4:2 A4:.5 B4:.5 D5:1 | E5,G5:1.5 E5:.5 D5:1 B4:1 | A4:1.5 B4:.5 A4:.75 E4:.75 | D4:3",
    )
    m.phrase(
        "solo",
        16,
        0.268,
        "B3:1.5 D4:.5 G4:2 | F#4:1.5 E4:.5 D4:1 A3:1 | C4:2 D4:.5 E4:1.5 | B3:1 G3:2 | A3,B3:2 F#4:.5 E4:.5 D4:1 | G4:2.5 A4:.5 B4:1 | A4:1.5 F#4:.5 E4:1 D4:1 | C#4:2",
    )
    m.phrase(
        "flute", 18, 0.232, "-:1 G5:1 E5:.5 D5:1.5 | E5:2 | -:2 D5:1 B4:.5 A4:.5 | B4:2 | -:2 E5:.5 D5:.5 B4:1 | A4:1 E5:2"
    )
    m.phrase(
        "reed",
        24,
        0.35,
        "A4,D5:2 A4:1 F#4:.5 A4:.5 | B4:1.5 D5:.5 G5:2 | F#5:1 E5:.5 D5:.5 B4:2 | -:.5 G4:.5 B4:1 E5:1 D5:1 | D5,B4:2 G4:1 A4:1 | E4:1.5 D4:.5 E4:1 A4:1 | D4:3",
    )
    m.phrase("zither", 28, 0.127, "-:1 D4:.5 G4:.5 B4:2 | A4:1 E4:.5 A3:.5 E4:2 | D4:1 A3:1 G3:1 | A3:1.5 E4:.5 A4:1")
    for i in range(len(m.harmony)):
        a, b, c, d, e, f, g = m.chord(i)
        start = 4 * i
        choir = [0.33, 0.68, 0.87, 0.96, 0.80, 0.85, 1.04, 0.6][i // 4]
        m.play("bow", start, a, 3.92, 0.17 * choir)
        if i not in (0, 1, 31):
            m.play("alto", start + 0.03, c + 12, 3.94, 0.104 * choir)
        if 7 < i < 16 or 19 < i < 30:
            m.play("strings", start + 0.09, d + 12, 3.7, 0.092 * choir)
        if i % 4 in (0, 2):
            m.play("bow", start + 1.6, b, 2.1, 0.092 * choir)
        if i in (0, 8, 16, 24):
            m.hit("fx1_short_r01_main", m.clock(start), 0.081, 0.44, 0.77, 5.1, 6800)
        if i in (8, 24):
            m.swell(i, 0.175)
        # Displaced arpeggios leave space for the lead.
        pattern = (
            ((0, c), (1.5, e), (2, f), (3.5, b)),
            ((0, a), (1, c), (1.5, d), (2.75, e), (3, g)),
            ((0.25, b), (1, d), (2, e), (2.5, d)),
            ((0, a), (0.5, b), (1.5, e)),
        )
        for time, key in pattern[i % 4]:
            m.play("harp", start + time, key, 2.4, 0.29 if time == 0 else 0.19 if i < 29 else 0.135)
        if i in (2, 7, 10, 14, 18, 23, 26, 30):
            m.play("bell", start + 2.55, f + 12, 1.8, 0.046)
        if 8 <= i < 15 or 20 <= i < 30:
            m.drum(i, ("O-----r-----t---", "---s--t---r---s-", "o-----r-t-----w-", "T-----t-----r-k-")[i % 4], 0.34)
        if 16 <= i < 24:
            for t, k in [(0, a), (1.65, b), (3, c)]:
                m.play("pizz", start + t, k, 0.88, 0.155)
            m.drum(i, "----s-----s-p---", 0.44)
    return m


def match():
    # Three Rivers · four movements. A phrase in D minor changes hands
    # between flute, fiddle and strings over changing groupings of the drums.
    m = Score(
        "dsCF bGAs dCaG bGhd FCGd FbAh dGab FGhs sGEC dGAs BbGd gAhd dCFG bGhd FCEG bAsc",
        97,
        [1.0, 1.0, 1.0, 0.995, 1.01, 1.01, 1, 0.97],
        1944,
        True,
    )
    m.phrase(
        "flute",
        1,
        0.29,
        "-:2 A4:.5 G4:.5 D4:1 | E4:1.5 G4:.5 A4:1 G4:1 | C5:1.5 A4:1 | -:1 F4:1 A4:1 D5:1 | B4:1 G4:.5 A4:.5 D4:2 | E4:1 A4:1 G4:1 E4:1 | D4:2.5",
    )
    m.phrase(
        "zither",
        8,
        0.21,
        "D4:.75 F4:.25 A4:.5 C5:.5 D5:2 | E5:1 G4:.5 A4:.5 E4:2 | A4:1 C5:1 E5:1 A4:1 | B4:2 G4:.75 D4:1 | F4:1.5 A4:.5 D5:2 | B4:.75 A4:.25 G4:.5 D4:.5 G4:2 | A4:1 E4:1 C#4:.5 A3:.5 E4:1 | D4:3",
    )
    m.phrase(
        "solo",
        16,
        0.265,
        "A3,C4:1 F4:2 A4:1 | G4:2 E4:1 D4:1 | B3:1 D4:.5 G4:.5 A4:1 B4:1 | A4:2.5 F4:.5 D4:1 | C4:1.5 F4:1 A4:.5 G4:1 | F4:1 D4:.5 F4:.5 A4:1 C5:1 | B4:1 E4:2 A3:1 | C#4:2",
    )
    m.phrase(
        "reed",
        22,
        0.255,
        "-:2 A4:.5 B4:.5 D5:1 | E5:2 A4:2 | D5:1.5 A4:.5 F4:1 G4:1 | A4,B4:1 D5:1 G5:1 B4:.5 A4:.5 | E5:1.5 C5:.5 A4:1 C5:1 | D5:2 A4:1 F4:1 | A4,C5:1 F5:1 C5:.5 A4:.5 F4:1 | G4:1 B4:.5 D5:.5 G5:2 | E5:1 C#5:1 A4:1 E4:1 | D4:3",
    )
    m.phrase("harp", 32, 0.30, "D4:2 A4:.5 E5:.5 D5:1 | B4:1.5 G4:.5 A4:2 | E4:1 G4:1 B4:2 | C5:1 G4:1 D4:2")
    m.phrase(
        "flute", 35, 0.29, "-:3 G4:.5 E4:.5 | F4:2 D4:1 A4:1 | G4,B4:1.5 A4:.5 G4:1 D4:1 | E4:1 A4:.5 B4:.5 E5:1.5 | D5:2.5"
    )
    m.phrase(
        "solo",
        40,
        0.215,
        "F#4:1 D4:.5 B3:.5 D4:1 F#4:.5 A4:.5 | F4:1 D4:1 Bb3:1 F4:.5 G4:.5 | A4,B4:2 G4:1 D4:1 | A3:1 D4:1 F4:1 A4:1 | Bb4:1 D5:1 A4:.5 G4:.5 F4:1 | E4:2 G4:.5 A4:.5 C#5:1 | E5:1.5 C#5:.5 A4:2 | D4:3",
    )
    m.phrase(
        "flute",
        48,
        0.312,
        "D4,A4:1.5 G4:.5 F4:1 D4:1 | E4:1.5 G4:.5 C5:1 G4:1 | F4:1 A4:1 F5:1 E5:.5 C5:.5 | G5:1.5 D5:.5 B4:1 G4:1 | F4,A4:2 D5:1 F5:1 | G5:1 D5:.5 B4:.5 A4:1 G4:1 | E4:1.5 A4:.5 C#5:2 | D5:3",
    )
    m.phrase(
        "zither",
        56,
        0.21,
        "-:1 A4:.5 C5:.5 F5:1 C5:1 | E5:1 C5:1 G4:.5 E4:.5 D4:1 | B3:1 E4:1 G4:2 | G4:1 D4:.5 B3:.5 D4:2 | F4:1.5 D4:.5 A3:2 | E4:2 A3:2 | D4:2 A3:2 | C4:1 G3:1",
    )
    for i in range(len(m.harmony)):
        a, b, c, d, e, f, g = m.chord(i)
        start = 4 * i
        arc = (0.66, 0.86, 0.92, 0.79, 0.87, 1.0, 1, 0.68, 0.44, 0.65, 0.78, 1, 1, 0.98, 0.88, 0.54)[i // 4]
        m.play("bow", start, a, 3.94, 0.205 * arc)
        if i > 1:
            m.play("alto", start + 0.04, d, 3.94, 0.13 * arc)
        if 15 < i < 32 or 43 < i < 59:
            m.play("strings", start + 0.13, e, 3.76, 0.141 * arc)
            m.play("alto", start + 2, c + 12, 1.81, 0.095 * arc)
        if i in (0, 16, 24, 32, 48, 56):
            m.swell(i, 0.245)
        if i in (3, 17, 28, 34, 44, 58):
            m.play("bell", start + 3.46, f + 12, 2.7, 0.063)
        if 32 <= i < 40 or i >= 60:
            m.play("harp", start, a + 12, 3, 0.243)
            m.play("wood", start + 1.5, e, 1.6, 0.105)
            m.play("harp", start + 2.5, c + 12, 1.8, 0.176)
            if i >= 36 and i < 40:
                m.drum(i, "t-----s-----r---", 0.35)
            continue
        if 16 <= i < 24 or 40 <= i < 48:
            # Lighter off-beat accompaniment and a walking pizzicato bass.
            for j, k in enumerate([a, b, c, b]):
                m.play("pizz", start + j, k, 0.87, 0.26 if j == 0 else 0.205)
            for t in (0.65, 2.65):
                for key in (c + 12, e):
                    m.play("harp", start + t, key, 0.54, 0.145)
            m.drum(i, ("o-s-t--s--s-p-s-", "T--s--r-o-s-t--w")[i % 2], 0.54)
        else:
            for j, k in enumerate((a, b, c, b, d, c)):
                if i < 4 and j % 2:
                    continue
                t = (0, 0.75, 1.5, 2, 2.75, 3.5)[j]
                m.play("stroke" if i >= 8 else "pizz", start + t, k, 0.52, 0.244 * arc if j in (0, 3) else 0.142 * arc)
            if i < 8 or 24 <= i < 32 or 48 <= i < 58:
                for t, k in ((0.5, c + 12), (2, e), (3.5, d + 12)):
                    m.play("zither" if i % 2 else "harp", start + t, k, 1.2, 0.102 * arc)
            beat = (
                "O-----T---t---r-",
                "o--t--k-O---r-t-",
                "T---r-t---O---w-",
                "O-----r--t--T---",
                "O--r--t-O-----p-",
                "T-----r-w-t---r-",
                "O---t---O-t-r-t-",
                "T--t--T---r-t-tt",
            )[i % 8]
            m.drum(i, beat, 0.72 * arc if i >= 4 else 0.41 * arc)
    return m


def end(won):
    m = Score("GsAD" if won else "bCAd", 86 if won else 67, [1, 1, 0.96, 0.89], 91 + won, False)
    m.phrase(
        "flute" if won else "solo",
        0,
        0.32,
        "-:.5 D5:.5 G5:1 D5:.75 B4:.25 G4:1 | A4:1 D5:2 A4:1 | E5:1 D5:.5 B4:.5 A4:.5 E5:.5 A5:1 | F#5,D5:3"
        if won
        else "-:.5 A4:1 F4:.5 D4:1 F4:1 | E4:2 C4:1 G3:1 | A3:2 E4:.5 G4:.5 E4:1 | D4:3",
    )
    for i in range(4):
        a, b, c, d, e, f, g = m.chord(i)
        if i in (0, 3):
            m.swell(i, 0.29 if won else 0.14)
        for t, v, k, gain in ((0, "bow", a, 0.23), (0.02, "alto", d, 0.18), (0.05, "strings", e, 0.16)):
            m.play(v, 4 * i + t, k, 3.8, gain)
        for j, k in enumerate([a, b, c, e, f, g]):
            m.play("harp", 4 * i + j * (0.15 if won else 0.36), k, 2.97, 0.18)
        if won and i < 3:
            m.drum(i, ("O-----r-t---t---", "T---t-----r-O---", "O--T--O-t-t-T-T-")[i], 0.60)
    return m


if __name__ == "__main__":
    st.RAW = Path(sys.argv[1])
    folder = Path(sys.argv[2]) / "music"
    for name in sys.argv[3:] or ("menu", "match", "victory", "defeat"):
        piece = {"menu": menu, "match": match, "victory": lambda: end(True), "defeat": lambda: end(False)}[name]()
        piece.write(folder / (name + ".wav"), level=-19.8 if name != "match" else -21.2, peak=0.86, room=0.29, tail=2.75)
        del piece
