#!/usr/bin/env python3
"""Read EM_PERF_FILE timings, compare two captures and build a standalone interactive report."""
import argparse
import csv
import json
import math
from pathlib import Path
import statistics
import tempfile

SCREENS = ("Menu", "Options", "Multiplayer", "Server edit", "Host match", "Host server", "Server",
           "Champion select", "Loading", "Match", "Results", "Items", "Setups", "Champion", "Own champions",
           "Own maps", "Interactions", "History", "Server replays")
COLUMNS = ("seconds", "screen", "frame_ms", "input_ms", "network_ms", "draw_ms", "finish_ms", "snapshots")
PARTS = COLUMNS[3:7]
MAX_FRAMES = 120_000


def read_frames(path):
    """Fixed numeric fields only. Never copy free text or local file paths into reports."""
    rows = []
    with Path(path).open(encoding="utf-8-sig", newline="") as stream:
        table = csv.DictReader(stream)
        if not table.fieldnames or not set(COLUMNS).issubset(table.fieldnames):
            raise ValueError("expected an EM_PERF_FILE header")
        for record in table:
            if len(rows) == MAX_FRAMES:
                raise ValueError("more than 120,000 frames in a single capture")
            try:
                row = [float(record[key]) for key in COLUMNS]
            except (TypeError, ValueError):
                raise ValueError(f"invalid numeric field at CSV line {table.line_num}") from None
            if (not all(math.isfinite(x) and 0 <= x <= 1e9 for x in row) or row[2] <= 0
                    or not row[1].is_integer() or not row[7].is_integer() or (rows and row[0] < rows[-1][0])):
                raise ValueError(f"invalid timing or order at CSV line {table.line_num}")
            rows.append(row)
    if not rows:
        raise ValueError("empty frame capture")
    return rows


def percentile(values, p):
    """Linearly interpolate within a sorted sample."""
    index = (len(values) - 1) * p / 100
    lower = int(index)
    return values[lower] + (values[math.ceil(index)] - values[lower]) * (index - lower)


def summary(rows, target):
    """Input rows contain elapsed seconds, screen, frame, four parts and snapshot count."""
    if not rows or not 1 <= target <= 1000:
        raise ValueError("expected frames and a target of 1–1000 Hz")
    budget = 1000 / target
    times = sorted(r[2] for r in rows)
    per_part = {}
    for index, key in enumerate(PARTS, 3):
        part = sorted(r[index] for r in rows)
        per_part[key] = {f"p{p}": round(percentile(part, p), 4) for p in (50, 95, 99)}
    # Group contiguous slow frames so a single long stall counts as one incident.
    draw_base = per_part["draw_ms"]["p50"]
    threshold = draw_base + max(.8, draw_base * .8)
    spikes = [r[0] for i, r in enumerate(rows) if r[5] > threshold and (i == 0 or rows[i-1][5] <= threshold)]
    gaps = [(b-a)*1000 for a, b in zip(spikes, spikes[1:])]
    cadence = statistics.median(gaps) if len(gaps) >= 5 else None
    regular = cadence and sum(abs(dt-cadence) <= .15 * cadence for dt in gaps) / len(gaps) >= .65
    worst = max(rows, key=lambda row: row[2])
    return dict(frames=len(rows), fps=round(1000 * len(rows) / math.fsum(times), 2),
                target_hz=target, budget_ms=round(budget, 4), stddev_ms=round(statistics.pstdev(times), 4),
                **{f"p{p}_ms": round(percentile(times, p), 4) for p in (50, 95, 99)},
                over_1_5x=sum(t > budget * 1.5 for t in times), over_2x=sum(t > budget * 2 for t in times),
                draw_spikes=len(spikes), draw_spike_threshold_ms=round(threshold, 4),
                recurring_draw_ms=round(cadence, 2) if regular else None,
                parts=per_part, worst=dict(zip(COLUMNS, worst)))


def analyze(path, screen=9, warmup=1., target=60):
    if not math.isfinite(warmup) or warmup < 0:
        raise ValueError("warmup must be a nonnegative number of seconds")
    frames = read_frames(path)
    chosen = [r for r in frames if r[1] == screen]
    if not chosen:
        available = ", ".join(str(int(s)) for s in sorted({r[1] for r in frames}))
        raise ValueError(f"no frames for screen {screen}. Recorded screens include {available}")
    start = chosen[0][0]
    kept = [row for row in chosen if row[0] - start >= warmup]
    if len(kept) < 2:
        raise ValueError("fewer than two frames remain. Shorten --warmup or capture for longer")
    metrics = summary(kept, target)
    excluded = len(chosen) - len(kept)
    metrics.update(screen=screen, warmup_s=warmup, excluded=excluded, capture_full=len(frames) == MAX_FRAMES,
                   startup_peak_ms=max((r[2] for r in chosen[:excluded]), default=None))
    return metrics, kept


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path, help="first capture, shown as A")
    parser.add_argument("--compare", type=Path, help="second capture, shown as B")
    parser.add_argument("--hz", type=float, default=60, help="frame budget in Hz, default 60")
    parser.add_argument("--screen", type=int, default=9, help="9 match, 8 loading, 7 draft, 0 home")
    parser.add_argument("--warmup", type=float, default=1., help="exclude this many initial seconds on the selected screen")
    parser.add_argument("--out", type=Path, help="new report directory, default a fresh folder next to the CSV")
    parser.add_argument("--json", action="store_true", help="print metrics only, without writing any files")
    args = parser.parse_args()
    recordings = []
    try:
        for path in [args.csv] + ([args.compare] if args.compare else []):
            metrics, rows = analyze(path, args.screen, args.warmup, args.hz)
            recordings.append(dict(stats=metrics, rows=rows))
        data = {"schema": 1, "screen": SCREENS[args.screen] if 0 <= args.screen < len(SCREENS) else str(args.screen),
                "captures": [rec["stats"] for rec in recordings]}
        encoded = json.dumps(data, allow_nan=False, indent=2)
        if args.json:
            print(encoded)
            return
        if args.out:
            args.out.mkdir(parents=True)
            out = args.out
        else:
            out = Path(tempfile.mkdtemp(prefix="frames-", dir=args.csv.resolve().parent))
        (out / "metrics.json").write_text(encoded + "\n", encoding="utf-8")
        template = Path(__file__).with_name("frame-report.html").read_text(encoding="utf-8")
        payload = json.dumps(recordings, separators=(",", ":"), allow_nan=False)
        (out / "index.html").write_text(template.replace("/*CAPTURES*/[]", payload), encoding="utf-8")
    except (OSError, ValueError, csv.Error) as error:
        parser.error(str(error))
    for label, rec in zip("AB", recordings):
        m = rec["stats"]
        print(label, f"{m['frames']} frames, {m['fps']} FPS, p50 {m['p50_ms']} ms, p99 {m['p99_ms']} ms, "
                     f"{m['over_1_5x']} frames over 1.5× budget")
    print((out / "index.html").resolve())


if __name__ == "__main__":
    main()
