#!/usr/bin/env python3
"""[U-508] Looks for skills whose numbers contradict their text or cannot work: python3 debug/automated/skill_audit.py"""
import argparse, re, subprocess
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("executable", type=Path, nargs="?", default=ROOT / "build/dump_content")
exe = parser.parse_args().executable.resolve()
rows = [line.split("\t") for line in subprocess.run([str(exe), "--audit"],
                                                  cwd=ROOT, capture_output=True, encoding="utf-8", check=True).stdout.splitlines()]
if not rows or any(len(row) != 26 for row in rows):
    raise SystemExit("Build dump_content before running the skill audit.")
out = {}
def flag(w, r): out.setdefault(w, []).append(f"{r[0]} / {r[1]} / {r[2]}: {r[19]}")
for r in rows:
    owner, slot, name = r[:3]
    kind, cc, zero_base = r[20:23]
    wall_cc_ms, summoner, alternate_buff = map(int, r[23:])
    cc_ms, cc_val, knock, pierce, ally, dur, casts, recast, rng, width, radius, speed, dmg, sweet = map(int, r[5:19])
    d = r[19].lower()
    if zero_base:
        flag(f"percent of a normally zero stat ({zero_base.strip()}): check flat value", r)
    if summoner:  # summoner spells resolve in their own cast path
        continue
    if kind in("Bolt","Wave","Tornado","Dash") and speed <= 0: flag("moves but speed 0", r)
    if kind in("Bolt","Wave","Cone","Dash") and rng <= 0: flag("no range", r)
    if kind in("Wave","Cone") and width <= 0: flag("no width", r)
    if kind in("Burst","Field") and radius <= 0 and width <= 0: flag("no radius", r)
    if kind == "Field" and dur <= 0: flag("field with no duration", r)
    if casts > 1 and recast <= 0: flag("multicast with no window", r)
    if cc != "None" and max(cc_ms, wall_cc_ms) <= 0 and cc not in("Shield","Haste"): flag("crowd control with no time", r)
    if cc == "Slow" and cc_val <= 0: flag("slow of 0 %", r)
    if cc == "Burn" and cc_val <= 0: flag("burn of 0", r)
    for words, want in ((r"\bstun", "Stun"),(r"\broots?\b","Root"),(r"\bslows?\b","Slow"),(r"\bsilenc","Silence"),(r"\bblind","Blind"),(r"\bburns?\b","Burn"),(r"\bfreez|\bfrozen","Frozen"),(r"knocks? up|throws? .*up|\bairborne","Airborne")):
        if re.search(words, d) and cc != want and not (kind in("Passive",) or "burning ground" in d): flag(f"text says {want}, skill applies {cc}", r)
    if re.search(r"\bpush|knock.?back|throws? (enem|them)", d) and knock <= 0 and cc != "Airborne" and kind not in("StonePush","Passive"): flag("text says push, knock 0", r)
    if re.search(r"pierc|through enem|goes through", d) and not pierce and kind in("Bolt",): flag("text says pierce, pierce off", r)
    if re.search(r"\bally\b|allies", d) and not ally and not alternate_buff and kind in("Shield","Heal","Haste"): flag("text says ally, ally off", r)
    m = re.search(r"(\d+) casts|up to (\d+) times|(\d+) (?:dashes|rounds|rolls|stones)", d)
    if m and kind != "Passive" and casts != int(next(g for g in m.groups() if g)): flag("text says a number of casts, casts differ", r)
    m = re.search(r"\+(\d+) ?%.*(?:sweet|tip|centre|last 20)", d)
    if m and sweet != int(m.group(1)): flag("text says a sweet %, value differs", r)
print(len(rows), "skills")
for k in sorted(out, key=lambda k: -len(out[k])):
    print(f"\n== {k}: {len(out[k])}")
    for x in out[k][:9]: print("  ", x[:125])
