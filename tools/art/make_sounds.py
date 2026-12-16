#!/usr/bin/env python3
"""[U-259][U-263] Placeholder sounds and announcer voices for the default resource pack.

    python3 tools/art/make_sounds.py

Voices: English with Piper TTS (piper-tts + the "ryan" voice), Polish with Chatterbox Multilingual
([U-512] tools/art/pl_voices.py: gen + a faster-whisper check; espeak-ng here is only the fallback).
Every voice gets a little echo so it sounds like an arena announcer.
Effects: synthesised with numpy (noise + tones + envelopes) — one sound per skill shape and element:
    sounds/fx/<shape>_<element>.wav    shape: bolt wave burst field cone tornado lantern auto towershot boulder heal steam dash
    sounds/ui/<name>.wav               click, buy, sell, level_up, gold, error
    sounds/world/<name>.wav            structure_down, recall, footstep, splash
    sounds/<lang>/announce/<id>.wav    the announcer (see ANNOUNCE)
Real sounds replace these files later (same names).
[U-719] python3 tools/art/make_sounds.py --avatar [id,id]: the Avatar Legends pack's champions (voice-less), into that pack.
"""
import os
import sys
import subprocess
import tempfile
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
SND = ROOT / "resourcepacks" / "default" / "sounds"
RATE = 44100  # [U-525] (was 22050: the top of every sound was missing)
PIPER_MODEL = Path.home() / ".local/share/piper-voices/en/en_US/ryan/high/en_US-ryan-high.onnx"

ANNOUNCE = {  # id: (English, Polish)
    "awakened": ("A non-bender awakens!", "Wojownik bez żywiołu przebudza się!"),
    "first_blood": ("First blood!", "Pierwsza krew!"),
    "enemy_slain": ("An enemy has been slain.", "Wróg został zabity."),
    "ally_slain": ("An ally has been slain.", "Sojusznik został zabity."),
    "you_slain": ("You have slain an enemy.", "Zabiłeś wroga."),
    "you_died": ("You have been slain.", "Zginąłeś."),
    "double_kill": ("Double kill!", "Podwójne zabójstwo!"),
    "triple_kill": ("Triple kill!", "Potrójne zabójstwo!"),
    "quadra_kill": ("Quadra kill!", "Poczwórne zabójstwo!"),
    "penta_kill": ("Penta kill!", "Pięciokrotne zabójstwo!"),
    "shutdown": ("Shutdown!", "Seria przerwana!"),
    "killing_spree": ("Killing spree!", "Seria zabójstw!"),
    "rampage": ("Rampage!", "Szał!"),
    "unstoppable": ("Unstoppable!", "Nie do zatrzymania!"),
    "dominating": ("Dominating!", "Dominacja!"),
    "godlike": ("Godlike!", "Boski!"),
    "legendary": ("Legendary!", "Legendarny!"),
    "ace": ("Ace!", "As!"),
    "executed": ("Executed.", "Stracony."),
    "turret_destroyed_theirs": ("Your team has destroyed a turret.", "Twoja drużyna zniszczyła wieżę."),
    "turret_destroyed_ours": ("Your turret has been destroyed.", "Twoja wieża została zniszczona."),
    "inhibitor_destroyed_theirs": ("Your team has destroyed an inhibitor.", "Twoja drużyna zniszczyła inhibitor."),
    "inhibitor_destroyed_ours": ("Your inhibitor has been destroyed.", "Twój inhibitor został zniszczony."),
    "shrine_destroyed": ("A Nation Shrine has fallen!", "Świątynia narodu upadła!"),
    "objective_taken_ours": ("Your team has slain the Face Stealer.", "Twoja drużyna pokonała Złodzieja Twarzy."),
    "objective_taken_theirs": ("The enemy team has slain the Face Stealer.", "Wrogowie pokonali Złodzieja Twarzy."),
    "eclipse_begins": ("The sun goes dark. Firebenders lose their power!", "Słońce gaśnie. Magowie ognia tracą moc!"),
    "comet_arrives": ("The comet has arrived. Fire burns brighter!", "Kometa nadleciała. Ogień płonie jaśniej!"),
    "full_moon_rises": ("The full moon rises. Waterbenders grow stronger.", "Wschodzi pełnia. Magowie wody rosną w siłę."),
    "alignment_begins": ("The planets align. Every bender surges with power!", "Planety w jednej linii. Wszyscy magowie zyskują moc!"),
    "welcome": ("Welcome to the battle of the four nations.", "Witaj w bitwie czterech narodów."),
    "minions_spawned": ("Minions have spawned.", "Stwory wyruszyły."),
    "victory": ("Victory!", "Zwycięstwo!"),
    "defeat": ("Defeat.", "Porażka."),
}


def save(path, s):
    path.parent.mkdir(parents=True, exist_ok=True)
    s = np.asarray(s, dtype=np.float64)
    s = s - s.mean()  # [U-525] no offset, and a few ms of fade at both ends: no clicks
    k = min(len(s) // 2, int(0.004 * RATE))
    if k:
        s[:k] *= np.linspace(0, 1, k)
        s[-k:] *= np.linspace(1, 0, k)
    s = np.clip(s, -1, 1)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((s * 30000).astype("<i2").tobytes())


def load(path):
    with wave.open(str(path)) as w:
        rate, n = w.getframerate(), w.getnframes()
        data = np.frombuffer(w.readframes(n), dtype="<i2").astype(np.float32) / 32768
        if w.getnchannels() == 2:
            data = data[::2]
    if rate != RATE:  # simple resample
        t = np.linspace(0, len(data) - 1, int(len(data) * RATE / rate))
        data = np.interp(t, np.arange(len(data)), data)
    return data


def announcer(s):
    """normalise + a short arena echo"""
    s = s / max(1e-3, np.abs(s).max()) * 0.85
    out = np.concatenate([s, np.zeros(int(0.35 * RATE))])
    for delay, g in ((0.07, 0.35), (0.16, 0.2), (0.27, 0.1)):
        d = int(delay * RATE)
        out[d:d + len(s)] += s * g
    return out / max(1e-3, np.abs(out).max()) * 0.9


def polish_model():
    """[U-512] a real Polish voice when one is installed (Piper: pl_PL-*.onnx in ~/.local/share/piper-voices/pl/), else espeak-ng."""
    found = sorted((Path.home() / ".local/share/piper-voices/pl").glob("**/*.onnx"))
    return found[0] if found else None


def voices(only=None):
    """only: None = both languages, "pl" / "en" = just that one (make_sounds.py --voices pl)"""
    tmp = Path(tempfile.mkdtemp())
    pl_model = polish_model()
    print("Polish voice:", pl_model or "espeak-ng (robotic): use tools/art/pl_voices.py (Chatterbox) for the real Polish voice", flush=True)
    for vid, (en, pl) in ANNOUNCE.items():
        if only != "pl":
            f = tmp / "en.wav"
            subprocess.run(["piper-tts", "--model", str(PIPER_MODEL), "--output_file", str(f)], input=en.encode(), check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            save(SND / "en" / "announce" / f"{vid}.wav", announcer(load(f)))
        if only != "en":
            g = tmp / "pl.wav"
            if pl_model:
                subprocess.run(["piper-tts", "--model", str(pl_model), "--output_file", str(g)], input=pl.encode(), check=True,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            else:  # a deeper male variant, a bit slower: less thin than the default voice
                subprocess.run(["espeak-ng", "-v", "pl+m3", "-s", "138", "-p", "38", "-g", "2", "-w", str(g), pl], check=True)
            save(SND / "pl" / "announce" / f"{vid}.wav", announcer(load(g)))
        print("voice", vid, flush=True)


# ---------------------------------------------------------------- effects
rng = np.random.default_rng(7)


def env(n, attack=0.01, decay=6.0):
    t = np.arange(n) / RATE
    return np.minimum(1, t / max(attack, 1e-4)) * np.exp(-t * decay)


def noise(n, smooth=1):
    x = rng.standard_normal(n)
    if smooth > 1:  # low-pass by moving average
        x = np.convolve(x, np.ones(smooth) / smooth, mode="same") * np.sqrt(smooth)
    return x


def tone(n, f0, f1, kind="sine"):
    f = np.linspace(f0, f1, n)
    ph = 2 * np.pi * np.cumsum(f) / RATE
    return np.sin(ph) if kind == "sine" else np.sign(np.sin(ph)) * 0.5


SHAPE = {  # (seconds, attack, decay, pitch from→to factor)
    "bolt": (0.35, 0.005, 7, (1.6, 0.8)), "wave": (0.6, 0.05, 4, (0.8, 1.2)), "burst": (0.7, 0.002, 5, (1.0, 0.4)),
    "field": (0.9, 0.1, 2.5, (1.0, 1.0)), "cone": (0.5, 0.01, 5, (1.2, 0.7)), "tornado": (1.0, 0.2, 2, (0.7, 1.4)),
    "lantern": (0.6, 0.05, 3, (2.0, 2.4)), "auto": (0.12, 0.002, 25, (1.4, 0.9)), "towershot": (0.3, 0.003, 9, (0.9, 0.5)),
    "boulder": (0.6, 0.003, 4, (0.5, 0.3)), "heal": (0.8, 0.05, 3, (2.0, 3.0)), "steam": (0.8, 0.1, 3, (1.0, 1.0)),
    "dash": (0.4, 0.01, 6, (0.8, 1.6)),
}


# ---- mid-quality synthesis (v2): filtered noise layers, pitch sweeps, transients, a small room echo
from scipy import signal as sg


def bp(x, lo, hi):  # band-pass (Butterworth, 2nd order)
    b, a = sg.butter(2, [max(20, lo) / (RATE / 2), min(hi, RATE / 2 - 100) / (RATE / 2)], btype="band")
    return sg.lfilter(b, a, x)


def lp(x, hi):
    b, a = sg.butter(2, min(hi, RATE / 2 - 100) / (RATE / 2))
    return sg.lfilter(b, a, x)


def hp(x, lo):
    b, a = sg.butter(2, lo / (RATE / 2), btype="high")
    return sg.lfilter(b, a, x)


def sweep_bp(x, f0, f1, q=3.0, steps=24):
    """band-pass whose centre glides f0 → f1 (blocks, crossfaded) — the 'whoosh'"""
    out = np.zeros_like(x)
    edges = np.linspace(0, len(x), steps + 1).astype(int)
    for k in range(steps):
        f = f0 * (f1 / f0) ** (k / max(1, steps - 1))
        seg = bp(x, f / (1 + 1 / q), f * (1 + 1 / q))
        out[edges[k]:edges[k + 1]] = seg[edges[k]:edges[k + 1]]
    return out


_IR = None


def room(x, mix=0.18):
    """a short room echo: convolution with 0.25 s of decaying noise"""
    global _IR
    if _IR is None:
        n = int(0.25 * RATE)
        _IR = rng.standard_normal(n) * np.exp(-np.arange(n) / (0.06 * RATE))
        _IR /= np.abs(_IR).sum() / 6
    wet = sg.fftconvolve(x, _IR)[: len(x) + len(_IR) // 2]
    dry = np.concatenate([x, np.zeros(len(wet) - len(x))])
    return dry * (1 - mix) + wet * mix


def finish(x, gain=0.8):
    x = np.tanh(x / max(1e-4, np.abs(x).max()) * 1.6)  # soft clip = a little warmth, no harsh peaks
    return x / max(1e-4, np.abs(x).max()) * gain


def crackle(n, rate_hz, seed):
    r = np.random.default_rng(seed)
    x = np.zeros(n)
    for t in r.integers(0, n, int(rate_hz * n / RATE)):
        k = min(n - t, 60)
        x[t:t + k] += r.standard_normal(k) * np.exp(-np.arange(k) / 8) * r.uniform(0.4, 1.0)
    return hp(x, 1500)


def element_layer(el, n, f0, f1, seed):
    t = np.arange(n) / RATE
    z = np.random.default_rng(seed).standard_normal(n)
    if el == "Water":  # splash (band noise) + bubbles (short sine chirps)
        x = bp(z, 400, 3000) * 0.6
        r = np.random.default_rng(seed + 1)
        for st in r.integers(0, max(1, n - 800), 6 + n // 3000):
            k = min(800, n - st)
            fb = r.uniform(500, 1400)
            ph = 2 * np.pi * np.cumsum(np.linspace(fb, fb * 1.8, k)) / RATE
            x[st:st + k] += np.sin(ph) * np.exp(-np.arange(k) / 180) * 0.5
        return x
    if el == "Fire":  # roar (low band noise, wobbling) + crackles
        roar = lp(z, 900) * (0.75 + 0.25 * np.sin(2 * np.pi * 7 * t))
        return roar + crackle(n, 120, seed) * 0.8
    if el == "Earth":  # thump (falling sine) + gravel (band noise bursts)
        ph = 2 * np.pi * np.cumsum(np.linspace(f0 * 0.6, f1 * 0.35 + 30, n)) / RATE
        thump = np.sin(ph) * np.exp(-t * 7) * 1.4
        gravel = bp(z, 200, 1800) * (np.random.default_rng(seed).random(n) < 0.35) * 0.7
        return thump + lp(gravel, 2500)
    if el == "Air":  # whoosh: band-pass sweeping up then down
        return sweep_bp(z, max(300, f0), max(400, f1 * 1.5), q=2.5) * 1.3
    if el == "Lightning":  # crack (bright burst) + buzz (square-ish 90 Hz)
        crack = hp(z, 2500) * np.exp(-t * 40) * 1.5
        buzz = np.sign(np.sin(2 * np.pi * 90 * t)) * 0.25 * np.exp(-t * 5)
        return crack + bp(buzz, 80, 2000)
    # non-bender: steel swish (narrow band sweep) + a small ring
    swish = sweep_bp(z, 1200, 4000, q=4) * 0.8
    ring = np.sin(2 * np.pi * 2600 * t) * np.exp(-t * 18) * 0.25
    return swish + ring


ELEMENT = {"Water": (6, 420, 0.55), "Earth": (14, 110, 0.7), "Fire": (3, 260, 0.8), "Air": (2, 700, 0.75),
           "Non-bender": (4, 220, 0.4), "Lightning": (2, 300, 0.8)}


def fx(shape, element):
    secs, att, dec, (p0, p1) = SHAPE[shape]
    base = ELEMENT[element][1]
    n = int(secs * RATE)
    seed = abs(hash((shape, element))) % 2**31
    x = element_layer(element, n, base * p0, base * p1, seed)
    if shape == "heal":  # soft chime on top
        t = np.arange(n) / RATE
        x = x * 0.3 + sum(np.sin(2 * np.pi * f * t) * np.exp(-t * 3) for f in (880, 1320, 1760)) * 0.4
    if shape in ("burst", "boulder", "towershot"):  # an impact at the start
        k = min(n, 900)
        x[:k] += lp(rng.standard_normal(k), 1200) * np.exp(-np.arange(k) / 150) * 1.5
    return finish(room(x * env(n, att, dec)), 0.75)


# [U-709] the own champions of docs/own-champions.md: their sounds (sounds/champions/<id>/cast_<p w e r t y>.wav, death.wav; the game
# plays them instead of the shape + element sound). id: (element of fx(), pitch, own layer, the shape of each skill p w e r t y)
OWN = {
    "cinder_ronin": ("Fire", 0.9, "blade", "heal cone dash cone auto burst"),
    "bedrock_abbot": ("Earth", 0.8, "stone", "boulder boulder dash wave field burst"),
    "stormtusk_brawler": ("Lightning", 0.85, "roar", "auto dash cone heal cone burst"),
    "squall_corsair": ("Water", 1.15, "hail", "auto cone dash steam bolt bolt"),
    "frost_chanter": ("Water", 1.2, "chant", "bolt heal bolt field heal heal"),
    "fen_ferrier": ("Water", 0.95, "lantern", "heal bolt lantern cone steam burst"),
    "copper_coilwright": ("Lightning", 1.1, "coil", "bolt lantern bolt field bolt wave"),
    "sulphur_runner": ("Non-bender", 1.0, "hiss", "heal field burst field dash burst"),
    "elder_bamboo": ("Earth", 0.7, "creak", "heal bolt burst field cone wave"),
    "dawnmirror_elder": ("Fire", 0.95, "gong", "auto cone cone dash heal burst"),
    "moonblade_raider": ("Water", 1.1, "moon", "auto bolt burst heal wave dash"),
    "tempest_exile": ("Air", 1.0, "howl", "auto cone dash tornado tornado tornado"),
}


def own_layer(kind, n, seed):
    """[U-709] each champion's own colour on top of its element: a steel ring, a rumble, a growl, hail ticks, a sung vowel, a soft bell,
    an electric hum, a gas hiss, a creak of wood with rustling leaves, a bronze gong, a glassy shimmer, a howling wind"""
    t = np.arange(n) / RATE
    r = np.random.default_rng(seed)
    z = r.standard_normal(n)
    if kind == "blade":
        return sum(np.sin(2 * np.pi * f * t) * np.exp(-t * d) for f, d in ((2900, 9), (4350, 12), (5800, 16))) * 0.35 + sweep_bp(z, 1500, 5000, q=4) * 0.4
    if kind == "stone":
        return lp(z, 160) * 1.6 * np.exp(-t * 3) + np.sin(2 * np.pi * np.cumsum(np.linspace(70, 40, n)) / RATE) * np.exp(-t * 5) * 0.8
    if kind == "roar":
        saw = 2 * ((np.cumsum(np.linspace(95, 70, n)) / RATE) % 1) - 1
        return bp(saw + z * 0.4, 150, 1100) * (0.7 + 0.3 * np.sin(2 * np.pi * 24 * t)) * 0.9
    if kind == "hail":
        x = crackle(n, 260, seed) * 0.7
        for st in r.integers(0, max(1, n - 1500), 8):
            k = min(1500, n - st)
            x[st:st + k] += np.sin(2 * np.pi * r.uniform(3000, 5200) * np.arange(k) / RATE) * np.exp(-np.arange(k) / 250) * 0.3
        return x
    if kind == "chant":  # a soft sung "ah" with vibrato (a few harmonics through two vowel bands)
        f0 = 247 * (1 + 0.012 * np.sin(2 * np.pi * 5.5 * t))
        ph = 2 * np.pi * np.cumsum(f0) / RATE
        voice = sum(np.sin(ph * h) / h for h in range(1, 9))
        return (bp(voice, 600, 1300) + bp(voice, 1000, 1400) * 0.6) * np.minimum(1, t * 8) * 0.9
    if kind == "lantern":
        return sum(np.sin(2 * np.pi * f * t) * np.exp(-t * 3.5) for f in (660, 990, 1320)) * 0.25 + lp(z, 300) * 0.25
    if kind == "coil":
        hum = np.sign(np.sin(2 * np.pi * 120 * t)) * 0.3 + np.sin(2 * np.pi * 240 * t) * 0.2
        return bp(hum, 100, 3000) + crackle(n, 180, seed) * 0.6
    if kind == "hiss":
        x = hp(z, 2500) * 0.6 * np.minimum(1, t * 10)
        for st in r.integers(0, max(1, n - 900), 5):  # a few bubbles of the pot
            k = min(900, n - st)
            fb = r.uniform(180, 420)
            x[st:st + k] += np.sin(2 * np.pi * np.cumsum(np.linspace(fb, fb * 1.6, k)) / RATE) * np.exp(-np.arange(k) / 200) * 0.4
        return x
    if kind == "creak":
        clicks = np.zeros(n)
        clicks[:: int(RATE / 45)] = 1.0
        creak = bp(clicks * np.exp(-t * 2), 250, 1100) * 3
        rustle = bp(z, 2500, 7000) * (r.random(n) < 0.25) * 0.35
        return creak + rustle
    if kind == "gong":
        return sum(np.sin(2 * np.pi * f * t) * np.exp(-t * d) / (k + 1) for k, (f, d) in enumerate(((180, 1.6), (287, 2.2), (411, 2.8), (553, 3.4), (790, 4.5)))) * 0.8
    if kind == "moon":
        return sum(np.sin(2 * np.pi * f * t) for f in (1760, 2637, 3520)) * (0.6 + 0.4 * np.sin(2 * np.pi * 9 * t)) * np.exp(-t * 4) * 0.15
    if kind == "howl":
        return sweep_bp(z, 350, 900, q=6) * (0.8 + 0.2 * np.sin(2 * np.pi * 0.7 * t)) * 1.2
    return np.zeros(n)


def champion_sounds(only=None):
    """[U-709] python3 tools/art/make_sounds.py --champions [id,id]: the own champions' cast and death sounds"""
    for cid, (el, pitch, kind, shapes) in OWN.items():
        if only and cid not in only:
            continue
        d = SND / "champions" / cid
        for slot, shape in zip("pwerty", shapes.split()):
            secs, att, dec, (p0, p1) = SHAPE[shape]
            n = int(secs * RATE)
            seed = sum(map(ord, cid + slot)) * 7919 % 2**31
            base = ELEMENT[el][1] * pitch
            x = element_layer(el, n, base * p0, base * p1, seed) + own_layer(kind, n, seed) * 0.8
            if shape in ("burst", "boulder"):  # an impact at the start
                k = min(n, 900)
                x[:k] += lp(np.random.default_rng(seed).standard_normal(k), 1200) * np.exp(-np.arange(k) / 150) * 1.5
            save(d / f"cast_{slot}.wav", finish(room(x * env(n, att, dec)), 0.75))
        n = int(1.3 * RATE)  # death: the element falling away, its own layer, a low falling voice
        t = np.arange(n) / RATE
        seed = sum(map(ord, cid)) * 104729 % 2**31
        ph = 2 * np.pi * np.cumsum(np.linspace(170 * pitch, 70 * pitch, n)) / RATE
        voice = bp(sum(np.sin(ph * h) / h for h in range(1, 7)), 120, 900) * np.exp(-t * 2.2)
        x = element_layer(el, n, ELEMENT[el][1] * pitch * 0.7, ELEMENT[el][1] * pitch * 0.3, seed) * np.exp(-t * 3) + own_layer(kind, n, seed) * 0.5 + voice
        save(d / "death.wav", finish(room(x * env(n, 0.01, 2.0), 0.25), 0.7))
        print("sounds", cid, flush=True)


# [U-719] THE AVATAR LEGENDS PACK: voice-less sounds of each champion (resourcepacks/avatar_legends/sounds/champions/<id>/cast_<p w e r t y>.wav,
# death.wav) from the design's sound notes (research/avatar-legends-design.md "Sound"; the library tags S-WIND, S-ROCK … are made here
# by synthesis: no recording is copied). Each skill: its shape (SHAPE: length, attack, decay, pitch glide) and its layers with gains.
AVATAR_PACK_SND = ROOT / "resourcepacks" / "avatar_legends" / "sounds"


def avatar_layer(kind, n, f0, f1, seed):
    """[U-719] one voice-less layer: wind (a soft whoosh, high-passed), staff (a bamboo stick's whoosh with a knock), water, pour
    (a soft stream with bubbles), rock (a thump with gravel), rumble (a low quake), fire, hiss (a high hissing flame), zap (a
    lightning crack), thunder (a rolling tail), steam, gong, bowl (a singing bowl's beating overtones), metal (a chain's rattle and a
    screech), blade (steel rings), cloth (fabric flaps), knife (a short thrown whoosh and a tick), taps (small finger taps), ice (a
    crack and a ring), creak (a low muffled creak), sand (a gusting desert hiss), drone (a low hum), boom (a big low blast),
    [avl-b4] kalimba (plucked tines: a lullaby of four notes)"""
    t = np.arange(n) / RATE
    r = np.random.default_rng(seed)
    z = r.standard_normal(n)
    if kind == "wind":
        return hp(sweep_bp(z, max(500, f0 * 1.5), max(700, f1 * 2.5), q=2.2), 350) * 1.2
    if kind == "staff":
        knock = np.sin(2 * np.pi * 520 * t) * np.exp(-t * 60) * 0.6 + np.sin(2 * np.pi * 860 * t) * np.exp(-t * 80) * 0.3
        return sweep_bp(z, 250, 1400, q=3) * 1.1 + knock
    if kind in ("water", "fire", "earth", "air", "lightning"):
        return element_layer(kind.capitalize(), n, f0, f1, seed)
    if kind == "pour":
        x = lp(bp(z, 300, 2200), 1800) * 0.5 * (0.8 + 0.2 * np.sin(2 * np.pi * 3 * t))
        for st in r.integers(0, max(1, n - 700), 10 + n // 4000):
            k = min(700, n - st)
            fb = r.uniform(600, 1500)
            x[st:st + k] += np.sin(2 * np.pi * np.cumsum(np.linspace(fb, fb * 1.5, k)) / RATE) * np.exp(-np.arange(k) / 160) * 0.35
        return x
    if kind == "rock":
        return element_layer("Earth", n, f0, f1, seed)
    if kind == "rumble":
        return lp(z, 140) * 2.2 * (0.7 + 0.3 * np.sin(2 * np.pi * 5 * t)) + lp(z, 60) * 1.5
    if kind == "hiss":
        return hp(element_layer("Fire", n, f0, f1, seed), 1400) * 1.3 + hp(z, 4000) * 0.25
    if kind == "zap":
        return element_layer("Lightning", n, f0, f1, seed)
    if kind == "thunder":
        crack = hp(z, 2000) * np.exp(-t * 30) * 1.2
        roll = lp(z, 220) * np.exp(-t * 2.2) * 2.0 * (0.6 + 0.4 * np.sin(2 * np.pi * 3.3 * t))
        return crack + roll
    if kind == "steam":
        return hp(z, 2500) * 0.7 * np.minimum(1, t * 6)
    if kind == "gong":
        return own_layer("gong", n, seed)
    if kind == "bowl":
        return sum(np.sin(2 * np.pi * f * t + np.sin(2 * np.pi * b * t)) * np.exp(-t * d) / (k + 1)
                   for k, (f, b, d) in enumerate(((523, 3.1, 1.2), (1305, 4.7, 1.6), (2370, 6.3, 2.2)))) * 0.7
    if kind == "metal":
        x = np.zeros(n)
        for st in r.integers(0, max(1, n - 400), 14):
            k = min(400, n - st)
            x[st:st + k] += np.sin(2 * np.pi * r.uniform(2500, 6000) * np.arange(k) / RATE) * np.exp(-np.arange(k) / 70) * r.uniform(0.3, 0.8)
        screech = bp(np.sign(np.sin(2 * np.pi * np.cumsum(np.linspace(1900, 1500, n)) / RATE)), 1200, 4000) * np.exp(-t * 4) * 0.3
        return x + screech
    if kind == "blade":
        return own_layer("blade", n, seed)
    if kind == "cloth":
        x = np.zeros(n)
        for st in r.integers(0, max(1, n - 2500), 3):
            k = min(2500, n - st)
            x[st:st + k] += bp(r.standard_normal(k), 300, 3000) * np.sin(np.pi * np.arange(k) / k) ** 2 * 0.8
        return x
    if kind == "knife":
        whoosh = sweep_bp(z, 2500, 6000, q=5) * np.exp(-t * 12) * 1.1
        k = min(n, 1200)
        tick = np.zeros(n)
        tick[n // 2:n // 2 + k // 2] = np.sin(2 * np.pi * 4200 * np.arange(k // 2) / RATE) * np.exp(-np.arange(k // 2) / 90) * 0.5
        return whoosh + tick
    if kind == "taps":
        x = np.zeros(n)
        for st in r.integers(0, max(1, n - 300), 5):
            k = min(300, n - st)
            x[st:st + k] += hp(r.standard_normal(k), 1800) * np.exp(-np.arange(k) / 25)
        return x
    if kind == "ice":
        crack = hp(z, 3000) * np.exp(-t * 25) * 1.3
        ring = sum(np.sin(2 * np.pi * f * t) * np.exp(-t * 9) for f in (3100, 4700)) * 0.25
        return crack + ring
    if kind == "creak":
        clicks = np.zeros(n)
        clicks[:: int(RATE / 28)] = 1.0
        return lp(bp(clicks * np.exp(-t * 1.5), 90, 500), 600) * 4
    if kind == "sand":
        return bp(z, 300, 2400) * (0.6 + 0.4 * np.sin(2 * np.pi * 1.7 * t)) * 0.9
    if kind == "drone":
        saw = 2 * ((np.cumsum(np.full(n, 55.0)) / RATE) % 1) - 1
        return lp(saw, 300) * 0.6 * np.minimum(1, t * 3)
    if kind == "boom":
        return lp(z, 300) * np.exp(-t * 3) * 2.5 + np.sin(2 * np.pi * np.cumsum(np.linspace(80, 30, n)) / RATE) * np.exp(-t * 4) * 1.5
    if kind == "kalimba":  # [avl-b4] Pavi's lullaby: plucked metal tines, four soft notes of a pentatonic tune (bright partials die fast)
        x = np.zeros(n)
        step = max(1, n // 4)
        for i, f in enumerate((659, 587, 523, 784)[:max(1, min(4, n // 2000))]):
            st, k = i * step, n - i * step
            tt = np.arange(k) / RATE
            note = np.sin(2 * np.pi * f * tt) * np.exp(-tt * 4) + sum(np.sin(2 * np.pi * f * m * tt) * np.exp(-tt * d) * g
                                                                    for m, d, g in ((2.76, 18, 0.35), (5.4, 40, 0.15)))
            note[:min(k, 60)] += hp(r.standard_normal(min(k, 60)), 3000) * 0.3  # the thumb on the tine
            x[st:] += note * 0.6
        return x
    return np.zeros(n)


# id: (element of the death, pitch, {slot: (shape, [(layer, gain), …])}) — the slots p w e r t y (p: the passive's own sound)
AVATAR_SND = {
    "aang": ("Air", 1.25, {"p": ("auto", [("wind", 1), ("staff", 0.6)]), "w": ("dash", [("wind", 1), ("staff", 0.8)]),
                           "e": ("burst", [("water", 1), ("wind", 0.4)]), "r": ("burst", [("rock", 1), ("rumble", 0.8)]),
                           "t": ("heal", [("bowl", 1), ("wind", 0.25)]), "y": ("tornado", [("gong", 0.9), ("bowl", 0.7), ("wind", 1)])}),
    "korra": ("Water", 1.0, {"p": ("auto", [("water", 1), ("rock", 0.5)]), "w": ("wave", [("water", 1), ("pour", 0.5)]),
                             "e": ("boulder", [("rock", 1), ("rumble", 0.5)]), "r": ("cone", [("fire", 1), ("wind", 0.4)]),
                             "t": ("field", [("water", 0.6), ("rock", 0.6), ("fire", 0.6), ("wind", 0.6)]),
                             "y": ("tornado", [("rumble", 1), ("gong", 0.8), ("wind", 0.9)])}),
    "toph_beifong": ("Earth", 0.85, {"p": ("auto", [("rock", 1), ("taps", 0.3)]), "w": ("boulder", [("rock", 1), ("rumble", 0.4)]),
                                     "e": ("burst", [("rock", 1), ("rumble", 1)]), "r": ("bolt", [("metal", 1), ("rock", 0.3)]),
                                     "t": ("cone", [("sand", 1), ("wind", 0.4)]), "y": ("burst", [("rumble", 1.2), ("rock", 1)])}),
    "zuko": ("Fire", 1.0, {"p": ("auto", [("blade", 1), ("fire", 0.5)]), "w": ("cone", [("blade", 1), ("fire", 0.7)]),
                           "e": ("bolt", [("fire", 1), ("wind", 0.3)]), "r": ("bolt", [("zap", 1), ("boom", 0.4)]),
                           "t": ("cone", [("fire", 1), ("boom", 0.5)]), "y": ("field", [("gong", 1), ("fire", 0.9)])}),
    "katara": ("Water", 1.15, {"p": ("heal", [("bowl", 0.8), ("pour", 0.4)]), "w": ("heal", [("pour", 0.7), ("bowl", 0.8)]),
                               "e": ("wave", [("water", 1), ("pour", 0.6)]), "r": ("bolt", [("ice", 1), ("water", 0.4)]),
                               "t": ("field", [("creak", 1), ("ice", 0.3)]), "y": ("heal", [("pour", 0.9), ("bowl", 1)])}),
    "azula": ("Fire", 1.35, {"p": ("auto", [("hiss", 1), ("zap", 0.3)]), "w": ("cone", [("hiss", 1), ("zap", 0.3)]),
                             "e": ("dash", [("hiss", 1), ("wind", 0.4)]), "r": ("bolt", [("hiss", 0.6), ("drone", 0.5)]),
                             "t": ("bolt", [("zap", 1), ("thunder", 1)]), "y": ("burst", [("boom", 1), ("drone", 0.8), ("hiss", 0.5)])}),
    "iroh": ("Fire", 0.75, {"p": ("auto", [("fire", 1)]), "w": ("steam", [("steam", 0.7), ("bowl", 0.6)]),
                            "e": ("cone", [("fire", 1.2), ("rumble", 0.3)]), "r": ("heal", [("fire", 0.5), ("steam", 0.5)]),
                            "t": ("bolt", [("zap", 1), ("thunder", 0.7)]), "y": ("wave", [("fire", 1.2), ("boom", 0.6)])}),
    "sokka": ("Non-bender", 1.0, {"p": ("auto", [("staff", 1)]), "w": ("tornado", [("staff", 1), ("wind", 0.3)]),
                                  "e": ("cone", [("blade", 1), ("staff", 0.3)]), "r": ("boulder", [("staff", 0.7), ("rock", 0.6)]),
                                  "t": ("auto", [("blade", 1)]), "y": ("field", [("gong", 1), ("drone", 0.4)])}),
    "suki": ("Non-bender", 1.1, {"p": ("auto", [("cloth", 0.8), ("blade", 0.6)]), "w": ("cone", [("blade", 1), ("cloth", 0.6)]),
                                 "e": ("boulder", [("cloth", 1), ("rock", 0.4)]), "r": ("auto", [("blade", 0.8), ("cloth", 0.8)]),
                                 "t": ("dash", [("wind", 1), ("cloth", 0.6)]), "y": ("heal", [("cloth", 1), ("blade", 0.6), ("gong", 0.4)])}),
    "bumi": ("Earth", 0.8, {"p": ("auto", [("rock", 1)]), "w": ("boulder", [("rock", 1.2), ("rumble", 0.3)]),
                            "e": ("field", [("rumble", 1.2), ("rock", 0.4)]), "r": ("wave", [("rock", 1), ("sand", 0.4)]),
                            "t": ("burst", [("gong", 0.7), ("rock", 1)]), "y": ("burst", [("boom", 1), ("rock", 1), ("rumble", 0.8)])}),
    "ty_lee": ("Non-bender", 1.35, {"p": ("auto", [("taps", 1), ("bowl", 0.4)]), "w": ("cone", [("taps", 1), ("cloth", 0.5)]),
                                    "e": ("dash", [("cloth", 1), ("wind", 0.4)]), "r": ("dash", [("cloth", 1), ("wind", 0.6)]),
                                    "t": ("auto", [("cloth", 1)]), "y": ("bolt", [("taps", 1), ("bowl", 0.8)])}),
    "mai": ("Non-bender", 1.2, {"p": ("auto", [("knife", 1)]), "w": ("cone", [("knife", 1)]), "e": ("bolt", [("knife", 1), ("blade", 0.4)]),
                                "r": ("bolt", [("knife", 1)]), "t": ("heal", [("cloth", 0.6), ("blade", 0.3)]),
                                "y": ("field", [("knife", 1), ("cloth", 0.4)])}),
    # [avl-b4] [U-719] batch 4 (research/avatar-legends-design.md entries 37 - 48, their part 6: the library tags made by synthesis)
    "pavi": ("Earth", 1.25, {"p": ("auto", [("rock", 0.5), ("rumble", 0.4)]), "w": ("boulder", [("rock", 1.1), ("rumble", 0.5)]),
                             "e": ("heal", [("kalimba", 1)]), "r": ("dash", [("rumble", 0.9), ("rock", 0.5)]),
                             "t": ("bolt", [("rock", 0.7), ("bowl", 0.4)]), "y": ("burst", [("drone", 0.8), ("bowl", 0.8), ("boom", 0.6)])}),
    "nisha": ("Fire", 1.2, {"p": ("auto", [("fire", 0.8)]), "w": ("bolt", [("fire", 1), ("wind", 0.3)]),
                            "e": ("boulder", [("rock", 1.1), ("rumble", 0.4)]), "r": ("wave", [("water", 1), ("ice", 0.6)]),
                            "t": ("tornado", [("wind", 1)]), "y": ("burst", [("boom", 1.1), ("drone", 0.6), ("fire", 0.6)])}),
    "karthik": ("Air", 0.9, {"p": ("heal", [("bowl", 0.6)]), "w": ("heal", [("bowl", 0.9), ("wind", 0.4)]), "e": ("cone", [("wind", 1.1)]),
                             "r": ("bolt", [("wind", 0.8), ("drone", 0.3)]), "t": ("wave", [("wind", 0.9), ("cloth", 0.4)]),
                             "y": ("tornado", [("wind", 1.3), ("gong", 0.6)])}),
    "jae": ("Air", 1.1, {"p": ("auto", [("wind", 0.6), ("cloth", 0.4)]), "w": ("dash", [("wind", 1), ("cloth", 0.5)]),
                         "e": ("heal", [("wind", 0.6), ("bowl", 0.5)]), "r": ("cone", [("wind", 1.1)]), "t": ("heal", [("bowl", 0.7)]),
                         "y": ("heal", [("bowl", 1), ("gong", 0.5), ("wind", 0.4)])}),
    "agam": ("Earth", 1.05, {"p": ("heal", [("cloth", 0.6), ("taps", 0.4)]), "w": ("bolt", [("sand", 0.8), ("rock", 0.6)]),
                             "e": ("dash", [("sand", 1.1)]), "r": ("field", [("sand", 0.9), ("rumble", 0.4)]), "t": ("steam", [("sand", 1.2)]),
                             "y": ("boulder", [("rumble", 1.2), ("rock", 1), ("sand", 0.6)])}),
    "daemin": ("Water", 1.15, {"p": ("heal", [("pour", 0.6), ("bowl", 0.3)]), "w": ("bolt", [("water", 1), ("pour", 0.4)]),
                               "e": ("bolt", [("ice", 1), ("taps", 0.5)]), "r": ("field", [("ice", 0.8), ("creak", 0.5)]),
                               "t": ("wave", [("pour", 1)]), "y": ("burst", [("ice", 1.1), ("water", 0.7), ("taps", 0.5)])}),
    "zi": ("Fire", 1.2, {"p": ("auto", [("blade", 0.6), ("fire", 0.5)]), "w": ("bolt", [("knife", 0.9), ("fire", 0.6)]),
                         "e": ("dash", [("knife", 0.8), ("fire", 0.5)]), "r": ("cone", [("fire", 1.1), ("cloth", 0.4)]),
                         "t": ("bolt", [("blade", 1), ("zap", 0.3)]), "y": ("steam", [("cloth", 0.8), ("zap", 0.4)])}),
    "geet": ("Non-bender", 1.2, {"p": ("auto", [("taps", 0.6), ("cloth", 0.5)]), "w": ("dash", [("cloth", 0.9), ("rock", 0.5)]),
                                 "e": ("cone", [("taps", 0.9), ("cloth", 0.6)]), "r": ("dash", [("cloth", 0.8), ("taps", 0.5)]),
                                 "t": ("cone", [("cloth", 1), ("rock", 0.4)]), "y": ("dash", [("cloth", 1), ("wind", 0.6), ("taps", 0.5)])}),
    "ruhi": ("Non-bender", 0.9, {"p": ("heal", [("cloth", 0.6)]), "w": ("heal", [("cloth", 0.6), ("taps", 0.4)]), "e": ("dash", [("cloth", 0.9)]),
                                 "r": ("boulder", [("rock", 1), ("cloth", 0.6)]), "t": ("cone", [("cloth", 1.1)]),
                                 "y": ("burst", [("rock", 1.1), ("rumble", 0.6)])}),
    "tagah": ("Air", 1.15, {"p": ("auto", [("wind", 0.8), ("staff", 0.5)]), "w": ("bolt", [("wind", 1), ("zap", 0.4)]),
                            "e": ("dash", [("wind", 1.2), ("staff", 0.4)]), "r": ("burst", [("wind", 0.8), ("boom", 0.6)]),
                            "t": ("heal", [("wind", 0.8), ("staff", 0.5)]), "y": ("tornado", [("wind", 1.2), ("bowl", 0.5)])}),
    "iroh_ii": ("Fire", 0.95, {"p": ("auto", [("fire", 0.8)]), "w": ("dash", [("fire", 1.1), ("hiss", 0.5)]),
                               "e": ("bolt", [("zap", 1.1), ("thunder", 0.4)]), "r": ("cone", [("fire", 1), ("taps", 0.3)]),
                               "t": ("dash", [("fire", 1), ("wind", 0.4)]), "y": ("burst", [("boom", 1.2), ("rumble", 0.8), ("fire", 0.5)])}),
    "sozin": ("Fire", 0.75, {"p": ("auto", [("fire", 0.8), ("drone", 0.3)]), "w": ("dash", [("fire", 1.1), ("hiss", 0.4)]),
                             "e": ("burst", [("fire", 0.9), ("rumble", 0.6)]), "r": ("wave", [("fire", 1.2), ("rumble", 0.4)]),
                             "t": ("steam", [("cloth", 0.9)]), "y": ("burst", [("boom", 1.1), ("rumble", 1), ("gong", 0.8)])}),
    # [avl-b5] [U-719] batch 5 (research/avatar-legends-design.md entries 49 - 60, their part 6: the library tags made by synthesis;
    # S-ROBOT servo = a low drone, S-ZAP = zap)
    "hakoda": ("Non-bender", 0.85, {"p": ("auto", [("water", 0.6), ("cloth", 0.4)]), "w": ("cone", [("staff", 1.1), ("rock", 0.6)]),
                                    "e": ("bolt", [("knife", 0.8), ("metal", 0.5)]), "r": ("boulder", [("rock", 0.7), ("cloth", 0.7)]),
                                    "t": ("heal", [("drone", 0.7), ("cloth", 0.4)]), "y": ("burst", [("boom", 1), ("water", 0.8), ("gong", 0.5)])}),
    "piandao": ("Non-bender", 0.95, {"p": ("auto", [("blade", 1)]), "w": ("cone", [("blade", 1.1), ("cloth", 0.3)]),
                                     "e": ("cone", [("blade", 1), ("wind", 0.5)]), "r": ("heal", [("blade", 0.7), ("bowl", 0.5)]),
                                     "t": ("bolt", [("knife", 1), ("blade", 0.4)]), "y": ("dash", [("blade", 1.2), ("bowl", 0.7)])}),
    "june": ("Non-bender", 1.1, {"p": ("auto", [("metal", 0.6), ("wind", 0.3)]), "w": ("cone", [("metal", 1), ("cloth", 0.4)]),
                                 "e": ("bolt", [("knife", 1), ("taps", 0.3)]), "r": ("bolt", [("metal", 0.7), ("cloth", 0.6)]),
                                 "t": ("dash", [("cloth", 0.8), ("rumble", 0.5)]), "y": ("field", [("wind", 0.8), ("drone", 0.5), ("metal", 0.4)])}),
    "yakone": ("Water", 0.7, {"p": ("auto", [("creak", 0.6), ("drone", 0.3)]), "w": ("steam", [("creak", 1), ("drone", 0.4)]),
                              "e": ("wave", [("water", 1), ("rumble", 0.4)]), "r": ("field", [("creak", 0.8), ("drone", 0.5)]),
                              "t": ("bolt", [("taps", 0.3), ("drone", 0.3)]), "y": ("burst", [("rumble", 0.8), ("creak", 1), ("bowl", 0.6)])}),
    "tonraq": ("Water", 0.8, {"p": ("heal", [("ice", 0.5), ("rock", 0.3)]), "w": ("cone", [("water", 1), ("rock", 0.6)]),
                              "e": ("heal", [("ice", 1), ("creak", 0.4)]), "r": ("boulder", [("ice", 1), ("rock", 0.6)]),
                              "t": ("burst", [("rock", 1), ("ice", 0.7)]), "y": ("field", [("ice", 1), ("rumble", 0.6), ("creak", 0.5)])}),
    "eska": ("Water", 1.2, {"p": ("heal", [("bowl", 0.5)]), "w": ("bolt", [("bowl", 0.8), ("water", 0.3)]), "e": ("bolt", [("ice", 1.1)]),
                            "r": ("bolt", [("ice", 1), ("taps", 0.4)]), "t": ("boulder", [("ice", 1), ("creak", 0.5)]),
                            "y": ("burst", [("water", 1.1), ("ice", 0.7), ("bowl", 0.5)])}),
    "desna": ("Water", 1.05, {"p": ("heal", [("bowl", 0.6)]), "w": ("heal", [("pour", 0.8), ("bowl", 0.4)]),
                              "e": ("bolt", [("water", 1), ("pour", 0.5)]), "r": ("field", [("water", 0.9), ("pour", 0.6)]),
                              "t": ("heal", [("pour", 0.7), ("bowl", 0.8)]), "y": ("wave", [("water", 1.1), ("pour", 0.7), ("bowl", 0.4)])}),
    "gyatso": ("Air", 0.9, {"p": ("heal", [("bowl", 0.6), ("wind", 0.3)]), "w": ("wave", [("wind", 1)]),
                            "e": ("bolt", [("wind", 0.6), ("taps", 0.5)]), "r": ("heal", [("wind", 0.6), ("bowl", 0.5)]),
                            "t": ("dash", [("wind", 0.7), ("cloth", 0.4)]), "y": ("heal", [("gong", 1), ("bowl", 0.7), ("wind", 0.4)])}),
    "ikki": ("Air", 1.4, {"p": ("auto", [("wind", 0.6), ("cloth", 0.3)]), "w": ("bolt", [("wind", 0.9)]), "e": ("dash", [("wind", 1), ("cloth", 0.5)]),
                          "r": ("tornado", [("wind", 1)]), "t": ("heal", [("bowl", 0.5), ("wind", 0.3)]),
                          "y": ("field", [("wind", 1.2), ("cloth", 0.5)])}),
    "bumi_ii": ("Non-bender", 0.9, {"p": ("auto", [("blade", 0.8), ("cloth", 0.3)]), "w": ("cone", [("blade", 1), ("cloth", 0.4)]),
                                    "e": ("dash", [("cloth", 1), ("rock", 0.4)]), "r": ("burst", [("boom", 0.6), ("cloth", 0.5), ("drone", 0.4)]),
                                    "t": ("dash", [("wind", 1), ("cloth", 0.6)]), "y": ("heal", [("wind", 1), ("bowl", 0.6), ("gong", 0.4)])}),
    "equalist_chi_blocker": ("Non-bender", 1.1, {"p": ("auto", [("taps", 0.6), ("zap", 0.3)]), "w": ("cone", [("taps", 1), ("cloth", 0.4)]),
                                                 "e": ("bolt", [("zap", 1), ("taps", 0.4)]), "r": ("bolt", [("metal", 0.8), ("zap", 0.4)]),
                                                 "t": ("steam", [("steam", 1), ("cloth", 0.4)]),
                                                 "y": ("field", [("zap", 0.8), ("metal", 0.7), ("drone", 0.5)])}),
    "huan": ("Earth", 1.0, {"p": ("auto", [("metal", 0.7)]), "w": ("boulder", [("metal", 1), ("rock", 0.5)]),
                            "e": ("bolt", [("metal", 1), ("wind", 0.3)]), "r": ("boulder", [("metal", 1.1), ("rumble", 0.5)]),
                            "t": ("heal", [("metal", 0.6), ("bowl", 0.6)]), "y": ("burst", [("metal", 1.1), ("rumble", 0.7), ("bowl", 0.5)])}),
    # [avl-b6] [U-719] batch 6 (research/avatar-legends-design.md entries 61 - 71, their part 6; no voice: the animals' paws, fur and
    # wings, the spirits' bowls and water, the mecha's servos (drone) and arcs (zap); "death": its own death sound instead of the
    # fall and thud: La and Tui are never shown killed, they return to the Spirit World)
    "appa": ("Earth", 0.8, {"p": ("heal", [("cloth", 0.6), ("bowl", 0.3)]), "w": ("cone", [("cloth", 1), ("wind", 0.6)]),
                            "e": ("burst", [("rock", 1.2), ("rumble", 0.8)]), "r": ("tornado", [("wind", 1.1), ("cloth", 0.6)]),
                            "t": ("burst", [("rumble", 1.2), ("wind", 0.6)]), "y": ("tornado", [("wind", 1.2), ("cloth", 0.6), ("rumble", 0.4)])}),
    "naga": ("Non-bender", 0.85, {"p": ("dash", [("wind", 0.7), ("rock", 0.3)]), "w": ("cone", [("cloth", 1), ("taps", 0.4)]),
                                  "e": ("dash", [("wind", 1), ("rock", 0.6)]), "r": ("dash", [("wind", 0.9), ("sand", 0.6)]),
                                  "t": ("boulder", [("rock", 0.8), ("cloth", 0.7)]), "y": ("dash", [("wind", 1.2), ("rock", 0.7), ("cloth", 0.5)])}),
    "nyla": ("Non-bender", 1.0, {"p": ("auto", [("taps", 0.5)]), "w": ("bolt", [("cloth", 1), ("pour", 0.4)]),
                                 "e": ("heal", [("wind", 0.5), ("taps", 0.5)]), "r": ("dash", [("rock", 0.6), ("cloth", 0.8)]),
                                 "t": ("cone", [("cloth", 1), ("taps", 0.5)]), "y": ("dash", [("rock", 0.8), ("cloth", 0.7), ("wind", 0.6)])}),
    "dragon": ("Fire", 0.8, {"p": ("auto", [("fire", 0.7)]), "w": ("field", [("fire", 1.2), ("hiss", 0.4)]),
                             "e": ("cone", [("cloth", 1), ("wind", 0.6)]), "r": ("dash", [("cloth", 0.8), ("fire", 0.7), ("boom", 0.6)]),
                             "t": ("tornado", [("fire", 1.1), ("wind", 0.4)]), "y": ("cone", [("fire", 1.2), ("boom", 0.8), ("gong", 0.5)])}),
    "badgermole": ("Earth", 0.8, {"p": ("auto", [("rumble", 0.6), ("taps", 0.3)]), "w": ("dash", [("rumble", 1), ("sand", 0.6)]),
                                  "e": ("field", [("rock", 0.8), ("sand", 0.8)]), "r": ("burst", [("rock", 1.1), ("rumble", 0.9)]),
                                  "t": ("heal", [("rock", 0.9), ("sand", 0.4)]), "y": ("burst", [("rumble", 1.3), ("rock", 1), ("sand", 0.6)])}),
    "la": ("Water", 0.7, {"p": ("heal", [("pour", 0.6), ("bowl", 0.3)]), "w": ("tornado", [("water", 1), ("pour", 0.6)]),
                          "e": ("wave", [("water", 1.1), ("pour", 0.5)]), "r": ("wave", [("water", 1.2), ("rumble", 0.7)]),
                          "t": ("tornado", [("water", 1), ("rumble", 0.5)]), "y": ("burst", [("gong", 1), ("rumble", 1), ("water", 0.9)]),
                          "death": ("field", [("bowl", 0.8), ("pour", 0.7), ("rumble", 0.3)])}),
    "tui": ("Water", 1.25, {"p": ("heal", [("bowl", 0.8)]), "w": ("wave", [("bowl", 0.6), ("water", 0.7)]),
                            "e": ("tornado", [("water", 0.9), ("pour", 0.5)]), "r": ("heal", [("pour", 0.6), ("bowl", 0.6)]),
                            "t": ("heal", [("bowl", 0.9), ("taps", 0.3)]), "y": ("field", [("gong", 0.9), ("bowl", 1), ("pour", 0.5)]),
                            "death": ("field", [("bowl", 1), ("pour", 0.5)])}),
    "hei_bai": ("Non-bender", 0.75, {"p": ("heal", [("wind", 0.4), ("bowl", 0.3)]), "w": ("field", [("creak", 0.9), ("rock", 0.4)]),
                                     "e": ("cone", [("wind", 1.2), ("rumble", 0.8)]), "r": ("steam", [("drone", 0.6), ("bowl", 0.6)]),
                                     "t": ("burst", [("rumble", 1), ("rock", 0.8)]), "y": ("dash", [("rock", 1.1), ("rumble", 0.9), ("wind", 0.6)])}),
    "mecha_tank": ("Non-bender", 0.8, {"p": ("auto", [("metal", 0.6), ("drone", 0.3)]), "w": ("bolt", [("boom", 0.6), ("metal", 0.8), ("drone", 0.4)]),
                                       "e": ("bolt", [("metal", 1), ("drone", 0.4)]), "r": ("field", [("zap", 1), ("drone", 0.5)]),
                                       "t": ("bolt", [("boom", 0.8), ("wind", 0.5), ("metal", 0.3)]),
                                       "y": ("burst", [("drone", 1), ("metal", 0.8), ("boom", 0.7)])}),
    "wei": ("Earth", 1.15, {"p": ("auto", [("metal", 0.6)]), "w": ("bolt", [("metal", 1), ("drone", 0.3)]),
                            "e": ("heal", [("metal", 0.8), ("taps", 0.4)]), "r": ("bolt", [("metal", 0.8), ("rock", 0.8)]),
                            "t": ("dash", [("metal", 1), ("wind", 0.4)]), "y": ("tornado", [("metal", 1.1), ("drone", 0.4), ("wind", 0.5)])}),
    "wing": ("Earth", 0.95, {"p": ("auto", [("rock", 0.6)]), "w": ("boulder", [("rock", 1.2), ("rumble", 0.5)]),
                             "e": ("burst", [("rock", 1), ("rumble", 0.9)]), "r": ("heal", [("metal", 1), ("rock", 0.3)]),
                             "t": ("dash", [("wind", 0.9), ("rock", 0.4)]), "y": ("boulder", [("rock", 1.3), ("rumble", 1), ("metal", 0.3)])}),
    # [U-770] batch 7: Ozai (research/avatar-legends-design.md entry 72, part 6; heavy and low, no voice: the death is a collapsing roar of flame)
    "ozai": ("Fire", 0.65, {"p": ("auto", [("fire", 0.9), ("drone", 0.3)]), "w": ("wave", [("fire", 1.2), ("rumble", 0.5), ("hiss", 0.3)]),
                            "e": ("cone", [("fire", 1), ("boom", 0.5)]), "r": ("burst", [("boom", 1.1), ("fire", 1), ("rumble", 0.7)]),
                            "t": ("bolt", [("zap", 1.1), ("thunder", 0.9)]),
                            "y": ("burst", [("boom", 1.2), ("drone", 1), ("rumble", 0.9), ("fire", 0.8)]),
                            "death": ("field", [("fire", 0.9), ("rumble", 0.8), ("boom", 0.4)])}),
}


def avatar_sounds(only=None):
    """[U-719] python3 tools/art/make_sounds.py --avatar [id,id]: the Avatar Legends champions' voice-less cast and death sounds"""
    for cid, (el, pitch, skills) in AVATAR_SND.items():
        if only and cid not in only:
            continue
        d = AVATAR_PACK_SND / "champions" / cid
        for slot, (shape, layers) in skills.items():
            secs, att, dec, (p0, p1) = SHAPE[shape]
            n = int(secs * RATE * (1.6 if shape == "field" else 1.0))
            seed = sum(map(ord, cid + slot)) * 6271 % 2**31
            base = ELEMENT[el][1] * pitch
            x = sum(avatar_layer(k, n, base * p0, base * p1, seed + i) * g for i, (k, g) in enumerate(layers))
            if shape in ("burst", "boulder"):  # an impact at the start
                k = min(n, 900)
                x[:k] += lp(np.random.default_rng(seed).standard_normal(k), 1200) * np.exp(-np.arange(k) / 150) * 1.5
            save(d / ("death.wav" if slot == "death" else f"cast_{slot}.wav"), finish(room(x * env(n, att, dec)), 0.75))
        if "death" in skills:  # [avl-b6] [U-719] its own death sound (made above): a spirit's return, no fall
            print("sounds", cid, flush=True)
            continue
        n = int(1.2 * RATE)  # death: the element falling away, a cloth flap and a thud — no voice
        t = np.arange(n) / RATE
        seed = sum(map(ord, cid)) * 7727 % 2**31
        x = element_layer(el, n, ELEMENT[el][1] * pitch * 0.7, ELEMENT[el][1] * pitch * 0.3, seed) * np.exp(-t * 3)
        x = x + avatar_layer("cloth", n, 0, 0, seed) * 0.6
        thud = np.zeros(n)
        k0 = int(0.45 * RATE)
        thud[k0:] = lp(np.random.default_rng(seed + 1).standard_normal(n - k0), 180) * np.exp(-np.arange(n - k0) / (0.08 * RATE)) * 2.2
        save(d / "death.wav", finish(room((x + thud) * env(n, 0.01, 1.6), 0.2), 0.7))
        print("sounds", cid, flush=True)


def status_sounds(n):
    """[U-525] every crowd control and new mechanic has its own sound (sounds/status/<name>.wav, sounds/world/…): a pack can replace each one."""
    d = SND / "status"
    bell = lambda f, s: sum(tone(n(s), f * k, f * k) * env(n(s), 0.004, 5 + k * 2) / k for k in (1, 2, 3.01))
    save(d / "sleep.wav", finish(room(sum(tone(n(0.9), f, f * 0.94) * env(n(0.9), 0.15, 3) for f in (392, 494)) * 0.5, 0.35), 0.45))
    save(d / "drowsy.wav", finish(room(tone(n(0.7), 520, 300) * env(n(0.7), 0.1, 4) * 0.5, 0.3), 0.35))
    save(d / "charm.wav", finish(room(np.concatenate([bell(880, 0.22), bell(1108, 0.22), bell(1318, 0.4)]), 0.3), 0.5))
    save(d / "taunt.wav", finish(room(tone(n(0.45), 150, 110, "square") * env(n(0.45), 0.01, 6) * 0.5 + bp(noise(n(0.45), 2), 300, 1400) * env(n(0.45), 0.01, 7), 0.15), 0.65))
    save(d / "terrify.wav", finish(room(tone(n(0.8), 620, 180) * env(n(0.8), 0.02, 3) * (1 + 0.5 * np.sin(np.arange(n(0.8)) / RATE * 2 * np.pi * 17)), 0.4), 0.5))
    save(d / "fear.wav", finish(room(sum(tone(n(0.9), f, f * 0.7) * env(n(0.9), 0.05, 3) for f in (233, 247)) * 0.6, 0.4), 0.55))
    save(d / "hex.wav", finish(room(np.concatenate([tone(n(0.12), 700, 1100), tone(n(0.12), 1100, 500), tone(n(0.22), 500, 1300)]) * 0.4, 0.3), 0.5))
    save(d / "polymorph.wav", finish(room(tone(n(0.5), 300, 1500) * env(n(0.5), 0.01, 4) * (1 + np.sin(np.arange(n(0.5)) / RATE * 2 * np.pi * 30)) * 0.3, 0.25), 0.5))
    save(d / "silence.wav", finish(lp(noise(n(0.35), 2), 900) * env(n(0.35), 0.005, 9), 0.4))
    save(d / "chi_block.wav", finish(np.concatenate([lp(noise(n(0.05), 1), 1600) * env(n(0.05), 0.001, 60), lp(noise(n(0.05), 1), 1600) * env(n(0.05), 0.001, 60)]), 0.55))
    save(d / "disarm.wav", finish(bell(1500, 0.3) * 0.5 + bp(noise(n(0.3), 1), 2000, 6000) * env(n(0.3), 0.001, 25) * 0.4, 0.5))
    save(d / "break.wav", finish(bp(noise(n(0.25), 1), 800, 3500) * env(n(0.25), 0.001, 16), 0.5))
    w = SND / "world"
    save(w / "grapple.wav", finish(tone(n(0.3), 500, 1800) * env(n(0.3), 0.005, 8) * 0.4 + sweep_bp(noise(n(0.3), 1), 1200, 4000, q=4) * env(n(0.3), 0.005, 9), 0.55))
    save(w / "pin.wav", finish(room(tone(n(0.35), 90, 45) * env(n(0.35), 0.001, 10) + lp(noise(n(0.35), 3), 900) * env(n(0.35), 0.001, 12), 0.2), 0.8))
    save(w / "mud.wav", finish(room(bp(noise(n(0.4), 4), 150, 700) * env(n(0.4), 0.01, 6) + tone(n(0.4), 180, 90) * env(n(0.4), 0.01, 10) * 0.4, 0.12), 0.5))
    save(w / "embers.wav", finish(crackle(n(0.6), 18, 5) * env(n(0.6), 0.02, 4), 0.25))


# [U-541] every monster, minion and structure has its own attack and death: sounds/mobs/<id>_attack.wav, <id>_death.wav (a pack can replace them)
MOB_VOICES = {  # id: (voice, pitch, how long the death is)
    "wandering_spirit": ("spirit", 620, 0.9), "spirit_wolf": ("howl", 340, 1.0), "cursed_spirit": ("wail", 280, 1.1), "dark_spirit": ("wail", 170, 1.3),
    "face_stealer": ("wail", 120, 1.5), "angry_beast": ("growl", 85, 1.0), "platypus_bear": ("growl", 120, 1.0), "knowledge_seeker": ("spirit", 420, 0.9),
    "swamp_monster": ("bog", 70, 1.4), "lion_turtle": ("roar", 48, 2.0), "sun_dragons": ("roar", 95, 1.8), "bandit": ("man", 130, 0.6), "bandit_archer": ("man", 150, 0.6),
    "minion_melee": ("man", 190, 0.45), "minion_ranged": ("man", 230, 0.45), "minion_siege": ("man", 110, 0.6), "minion_super": ("growl", 95, 0.8),
}


def mob_voice(kind, f0, s, seed):
    r = np.random.default_rng(seed)
    n = int(s * RATE)
    t = np.arange(n) / RATE
    fall = np.linspace(1.0, 0.72, n)
    ph = 2 * np.pi * np.cumsum(f0 * fall * (1 + 0.012 * np.sin(2 * np.pi * 5.5 * t))) / RATE
    pulse = sum(np.sin(ph * k) / k for k in range(1, 12))  # a throat
    air = r.standard_normal(n)
    if kind == "man":  # a short shout: two vowels of a throat
        return bp(pulse, 350, 1000) + 0.6 * bp(pulse, 1100, 2600) + 0.08 * bp(air, 1500, 4000)
    if kind == "growl":  # a rough throat that shakes
        rough = 1 + 0.7 * np.sin(2 * np.pi * (26 + 8 * r.random()) * t)
        return (lp(pulse, 900) * rough + 0.35 * lp(air, 700) * rough)
    if kind == "roar":  # a big chest: low, wide, with air
        rough = 1 + 0.5 * np.sin(2 * np.pi * 17 * t)
        return lp(pulse, 1200) * rough + 0.5 * bp(air, 200, 1400) * rough + 0.4 * lp(np.sin(ph / 2), 200)
    if kind == "bog":  # wet and low
        bubbles = crackle(n, 30, seed) * 0.5
        return lp(pulse, 500) * (1 + 0.6 * np.sin(2 * np.pi * 9 * t)) + 0.5 * lp(air, 300) + bubbles
    if kind == "howl":  # rises, then falls
        up = np.interp(t, [0, s * 0.3, s], [0.8, 1.25, 0.8])
        return bp(np.sin(2 * np.pi * np.cumsum(f0 * up) / RATE) + 0.4 * np.sin(4 * np.pi * np.cumsum(f0 * up) / RATE), 200, 2400) + 0.08 * hp(air, 2000)
    if kind == "wail":  # two voices rubbing against each other
        a2 = np.sin(ph) + 0.8 * np.sin(ph * 1.06) + 0.4 * np.sin(ph * 2.01)
        return a2 * (1 + 0.3 * np.sin(2 * np.pi * 7 * t)) + 0.15 * bp(air, 800, 3500)
    # spirit: a soft bell with breath
    a2 = sum(np.sin(ph * k * (1 + (fall - 1) * -1)) / k for k in (1, 2.01, 3.02))
    return a2 + 0.12 * hp(air, 3000)


def clip(x, attack, decay):
    return x * env(len(x), attack, decay)


def mob_sounds():
    d = SND / "mobs"
    for i, (mid, (kind, f0, s)) in enumerate(MOB_VOICES.items()):
        atk = clip(mob_voice(kind, f0 * 1.15, min(0.4, s * 0.5), 100 + i), 0.008, 7)
        whoosh = bp(rng.standard_normal(len(atk)), 700, 3000) * env(len(atk), 0.02, 14) * 0.25  # the swing
        save(d / f"{mid}_attack.wav", finish(room(atk + whoosh, 0.15), 0.42 if mid.startswith("minion") else 0.6))
        death = clip(mob_voice(kind, f0, s, 200 + i), 0.015, 2.6 / s)
        thud = lp(rng.standard_normal(len(death)), 240) * np.exp(-((np.arange(len(death)) / RATE - s * 0.7).clip(0)) * 14) * (np.arange(len(death)) / RATE > s * 0.7) * 0.6
        save(d / f"{mid}_death.wav", finish(room(death + thud, 0.25), 0.5 if mid.startswith("minion") else 0.75))
    # the structures: a stone bolt, a shrine's breaking
    n = lambda s: int(s * RATE)
    save(d / "turret_attack.wav", finish(room(tone(n(0.3), 900, 180) * env(n(0.3), 0.002, 11) * 0.7 + bp(noise(n(0.3), 1), 1500, 6000) * env(n(0.3), 0.001, 22) * 0.5, 0.2), 0.55))
    for sid, f in (("turret", 70), ("inhibitor", 130), ("nexus", 42)):
        ln = 1.8 if sid != "nexus" else 3.2
        rumble = lp(noise(n(ln), 2), 320) * env(n(ln), 0.01, 3.0 / ln)
        crash = crackle(n(ln), 45, f) * env(n(ln), 0.01, 4.0 / ln)
        save(d / f"{sid}_death.wav", finish(room(rumble + crash * 0.8 + tone(n(ln), f, f * 0.6) * env(n(ln), 0.01, 2.5 / ln), 0.35), 0.9))


def effects():
    for shape in SHAPE:
        for el in ELEMENT:
            save(SND / "fx" / f"{shape}_{el}.wav", fx(shape, el))
    # hits (short impacts per element), autoattack hit, deaths — same recipes, short and punchy
    for el in ELEMENT:
        n = int(0.22 * RATE)
        x = element_layer(el, n, 300, 150, 99) * env(n, 0.002, 18)
        x[: min(n, 600)] += lp(rng.standard_normal(min(n, 600)), 1500) * np.exp(-np.arange(min(n, 600)) / 90)
        save(SND / f"hit_{el}.wav", finish(room(x, 0.1), 0.7))
    n = int(0.12 * RATE)
    save(SND / "hit_auto.wav", finish(lp(rng.standard_normal(n), 1800) * env(n, 0.001, 35), 0.6))
    n = int(0.15 * RATE)
    save(SND / "auto_ranged.wav", finish(sweep_bp(rng.standard_normal(n), 2500, 900, q=3) * env(n, 0.003, 20), 0.55))
    n = int(0.5 * RATE)
    save(SND / "death.wav", finish(room(lp(rng.standard_normal(n), 700) * env(n, 0.01, 8)), 0.6))
    n = int(1.2 * RATE)
    t = np.arange(n) / RATE
    save(SND / "death_champion.wav", finish(room(np.sin(2 * np.pi * np.cumsum(np.linspace(220, 70, n)) / RATE) * np.exp(-t * 2.5)
                                                 + lp(rng.standard_normal(n), 500) * np.exp(-t * 4) * 0.5, 0.3), 0.7))
    n = lambda s: int(s * RATE)
    save(SND / "ui" / "click.wav", tone(n(0.05), 1500, 1100) * env(n(0.05), 0.001, 60) * 0.5)
    coin = sum(tone(n(0.35), f, f) * env(n(0.35), 0.002, 9) for f in (1800, 2400, 3200)) / 3
    save(SND / "ui" / "buy.wav", coin)
    save(SND / "ui" / "sell.wav", coin[::-1].copy() * 0.8)
    save(SND / "ui" / "gold.wav", tone(n(0.18), 2200, 2600) * env(n(0.18), 0.002, 18) * 0.5)
    lvl = np.concatenate([tone(n(0.12), f, f) * env(n(0.12), 0.005, 8) for f in (523, 659, 784, 1046)])
    save(SND / "ui" / "level_up.wav", lvl * 0.6)
    save(SND / "ui" / "error.wav", tone(n(0.18), 220, 180, "square") * env(n(0.18), 0.005, 12) * 0.4)
    crash = noise(n(1.6), 10) * env(n(1.6), 0.002, 2.2) + tone(n(1.6), 70, 35) * env(n(1.6), 0.01, 2) * 0.8
    save(SND / "world" / "structure_down.wav", crash * 0.8)
    save(SND / "world" / "recall.wav", (tone(n(2.0), 300, 600) * 0.5 + noise(n(2.0), 3) * 0.2) * env(n(2.0), 0.3, 0.8) * 0.5)
    save(SND / "world" / "footstep.wav", noise(n(0.08), 12) * env(n(0.08), 0.002, 40) * 0.5)
    save(SND / "world" / "splash.wav", noise(n(0.4), 5) * env(n(0.4), 0.005, 8) * 0.6)
    # [U-414] emote sounds (sounds/emote_<name>.wav — a resource pack can replace each one)
    ha = np.concatenate([tone(n(0.09), f, f * 0.9) * env(n(0.09), 0.003, 14) for f in (880, 820, 760, 700, 640)])
    save(SND / "emote_laugh.wav", ha * 0.6)
    save(SND / "emote_taunt.wav", np.concatenate([tone(n(0.18), 392, 392, "square") * env(n(0.18), 0.005, 9),
                                                  tone(n(0.3), 330, 300, "square") * env(n(0.3), 0.005, 6)]) * 0.35)
    save(SND / "emote_dance.wav", np.concatenate([tone(n(0.1), f, f) * env(n(0.1), 0.004, 10) for f in (523, 659, 784, 659, 523, 784)]) * 0.5)
    save(SND / "emote_joke.wav", tone(n(0.6), 300, 1400) * env(n(0.6), 0.02, 3) * 0.4)  # slide whistle
    save(SND / "emote_wave.wav", sum(tone(n(0.8), f, f) * env(n(0.8), 0.003, 4) for f in (1046, 1318)) * 0.3)
    save(SND / "emote_cheer.wav", room(bp(noise(n(1.0), 2), 600, 3000) * env(n(1.0), 0.1, 2.5)) * 0.7)
    # [U-407] companions arriving: one call per animal (sounds/companion_<kind>.wav)
    low = lambda f0, f1, d: room(tone(n(d), f0, f1) * env(n(d), 0.08, 2.0) + lp(noise(n(d), 3), 400) * env(n(d), 0.05, 3) * 0.4)
    save(SND / "companion_0.wav", finish(low(90, 70, 1.4), 0.7))                       # sky bison: deep groan
    save(SND / "companion_1.wav", finish(np.concatenate([low(260, 180, 0.35), low(240, 170, 0.45)]), 0.6))  # bear-dog: two barks
    save(SND / "companion_2.wav", finish(tone(n(0.4), 900, 1500) * env(n(0.4), 0.01, 7) * 0.6, 0.5))  # monkey-cat squeak
    save(SND / "companion_3.wav", finish(room(bp(noise(n(0.9), 1), 300, 1800) * env(n(0.9), 0.02, 4)), 0.6))  # shirshu sniff
    save(SND / "companion_4.wav", finish(room(lp(noise(n(1.2), 8), 300) * env(n(1.2), 0.05, 2)), 0.8))  # badgermole digging
    save(SND / "companion_5.wav", finish(room(tone(n(1.5), 180, 90, "square") * env(n(1.5), 0.05, 2) * 0.4
                                              + bp(noise(n(1.5), 2), 800, 4000) * env(n(1.5), 0.2, 2) * 0.5), 0.7))  # dragon roar
    companions_new(n, low)
    status_sounds(n)
    print("effects done", flush=True)


def companions_new(n, low):
    """[U-560] the three new companions: a deep hiss and grunt, a quick chirping trill, a soft bleat with a purr"""
    save(SND / "companion_6.wav", finish(room(bp(noise(n(0.7), 4), 1500, 5000) * env(n(0.7), 0.03, 4) * 0.6) + low(110, 85, 0.7) * 0.6, 0.7))  # rhino-lizard
    save(SND / "companion_7.wav", finish(np.concatenate([tone(n(0.07), 1800, 2400) * env(n(0.07), 0.004, 14) for _ in range(5)]) * 0.5, 0.5))  # running lizard
    purr = tone(n(0.6), 70, 70, "square") * env(n(0.6), 0.05, 3) * 0.25
    save(SND / "companion_8.wav", finish(room(tone(n(0.6), 520, 380) * env(n(0.6), 0.03, 4) * 0.5 + purr), 0.5))  # deer-cat


if __name__ == "__main__":
    if "--voices" in sys.argv:  # [U-512] only the voices: --voices pl / --voices en / --voices all
        which = sys.argv[sys.argv.index("--voices") + 1] if len(sys.argv) > sys.argv.index("--voices") + 1 else "all"
        voices(None if which == "all" else which)
        sys.exit(0)
    if "--avatar" in sys.argv:  # [U-719] only the Avatar Legends pack's champions: --avatar [id,id]
        rest = sys.argv[sys.argv.index("--avatar") + 1:]
        avatar_sounds(set(rest[0].split(",")) if rest else None)
        sys.exit(0)
    if "--champions" in sys.argv:  # [U-709] only the own champions' sounds: --champions [id,id]
        rest = sys.argv[sys.argv.index("--champions") + 1:]
        champion_sounds(set(rest[0].split(",")) if rest else None)
        sys.exit(0)
    if "--mobs-only" in sys.argv:
        mob_sounds()
        sys.exit(0)
    mob_sounds()
    effects()
    if "--effects-only" not in sys.argv:  # the voices take a while (piper-tts)
        voices()
