#!/usr/bin/env python3
"""[U-774] Make a single printable atlas and an offline review sheet from export.cpp."""
import base64
from collections import Counter
import gettext
import io
import json
from math import ceil, pi
from pathlib import Path
import re
import sys

import cairo

tr = gettext.gettext
HERE = Path(__file__).parent
INK, MUTE, DIM = "f1f6fc", "b3c5db", "7893b2"
BG, PANEL, CARD, CHART = "080f1c", "101e31", "192a40", "0e1a2b"
AQUA, VIOLET, GOLD, GREEN = "55e5e0", "b9acff", "ffca68", "7ee5a8"
ACCENT = {"Air": "9ceacd", "Earth": "e1b979", "Fire": "ff917e", "Water": "7ebeff", "Non-bender": "c1b2fa"}

# A common grid and coordinate system for the chart in the PNG and the high-resolution HTML detail.
W, H = 284, 193
DW, DH = W - 12, 101
COLS, PANEL_W = 5, 4 * (W + 7) + 17
GAP = 22
WIDTH = COLS * (PANEL_W + GAP) + GAP


def rgb(code):
    return [int(code[i:i+2], 16) / 255 for i in (0, 2, 4)]


def colour(ctx, code, alpha=1):
    ctx.set_source_rgba(*rgb(code), alpha)


def box(ctx, x, y, w, h, bg):
    ctx.rectangle(x, y, w, h)
    colour(ctx, bg)
    ctx.fill()


def label(ctx, x, y, txt, size, fg=INK, width=None, bold=False, mono=False):
    ctx.save()
    ctx.select_font_face("DejaVu Sans Mono" if mono else "DejaVu Sans",
                         cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD if bold else cairo.FONT_WEIGHT_NORMAL)
    ctx.set_font_size(size)
    ctx.translate(x, y)
    if width:
        ctx.scale(min(1, width / max(1, ctx.text_extents(txt).x_advance)), 1)
    colour(ctx, fg)
    ctx.move_to(0, 0)
    ctx.show_text(txt)
    ctx.restore()


def disk(ctx, x, y, r):
    ctx.new_sub_path()
    ctx.arc(x, y, r, 0, 2 * pi)
    ctx.close_path()


def path(ctx, points):
    ctx.move_to(*points[0])
    for p in points[1:]:
        ctx.line_to(*p)


def mark(ctx, x, y, target=False):
    disk(ctx, x, y, 5)
    colour(ctx, BG)
    ctx.fill_preserve()
    colour(ctx, INK)
    ctx.set_line_width(1.7)
    ctx.stroke()
    if target:
        path(ctx, [(x, y-8), (x, y+8)])
        path(ctx, [(x-8, y), (x+8, y)])
    else:
        path(ctx, [(x+8, y-3), (x+11, y), (x+8, y+3)])
    ctx.stroke()


def trail(ctx, x, y, x1, y1, dash=True):
    ctx.save()
    colour(ctx, MUTE)
    if dash:
        ctx.set_dash([5, 4])
    ctx.set_line_width(1.5)
    path(ctx, [(x, y), (x1, y1)])
    ctx.stroke()
    ctx.restore()


def plot(ctx, row):
    t = row["type"]
    base = GREEN if t in ("aura", "allies", "guard", "utility", "team", "drop", "boarding", "portal") else VIOLET if t in ("barrier", "wall", "lift") else AQUA
    box(ctx, 0, 0, DW, DH, CHART)
    for x in range(6, DW, 10):
        for y in range(0, DH, 10):
            ctx.rectangle(x, y, 1, 1)
    colour(ctx, DIM, .32)
    ctx.fill()
    cy = DH / 2
    if not any(row.get(k) for k in ("discs", "poly", "path", "ring", "copies")):
        if t in ("target", "select", "move", "rock", "chain", "dashTo", "summon"):
            trail(ctx, 60, cy, 209, cy)
            mark(ctx, 54, cy)
            mark(ctx, 217, cy, True)
            if t == "chain":
                trail(ctx, 217, cy, 246, 22)
                mark(ctx, 248, 20, True)
            label(ctx, 89, cy-11, row["caption"], 14, MUTE, 109, True)
        else:
            mark(ctx, 51, cy)
            label(ctx, 82, cy+5, row["caption"], 15, MUTE, 176, True)
        return
    discs = row.get("discs", [])
    poly = row.get("poly", [])
    line, ring, thick = row.get("path", []), row.get("ring", 0), row.get("thick", 0)
    copies, rebounds = row.get("copies", []), row.get("rebounds", [])
    bounds = [(x, y, 0) for x, y in poly] + [(x, y, thick / 2) for x, y in line] + discs
    for extra in [c[2] for c in copies] + rebounds:
        bounds.extend(extra)
    if ring:
        bounds.append((0, 0, ring + thick / 2))
    bounds.append((0, 0, 0))
    left = min(x-r for x, y, r in bounds)
    right = max(x+r for x, y, r in bounds)
    half = max(abs(y)+r for x, y, r in bounds)
    k = min((DW-35) / max(1, right-left), (DH-13) / max(1, 2*half))
    x0 = (DW - (left+right)*k) / 2
    if t in ("flight", "split", "portal"):
        for x, y, _ in copies:
            trail(ctx, x0, cy, x0+x*k, cy+y*k)
        if t != "split":
            x, y = row.get("centre", [row["range"], 0])
            trail(ctx, x0, cy, x0+x*k, cy+y*k)
    ctx.save()
    ctx.translate(x0, cy)
    ctx.scale(k, k)
    if line or ring:
        if line:
            path(ctx, line)
        else:
            disk(ctx, 0, 0, ring)
        ctx.set_line_width(thick)
        colour(ctx, base, .88)
        ctx.stroke()
    for x, y, r in discs:
        disk(ctx, x, y, r)
    if poly:
        path(ctx, poly)
        ctx.close_path()
    ctx.save()
    ctx.set_line_width(2.4/k)
    colour(ctx, base)
    ctx.stroke_preserve()
    ctx.clip()
    colour(ctx, "265d6a" if base == AQUA else "235847" if base == GREEN else "4c4880")
    ctx.paint()
    for x, y, r in row.get("gold", []):
        disk(ctx, x, y, r)
    colour(ctx, GOLD)
    ctx.fill()
    ctx.restore()
    if row.get("hole"):
        disk(ctx, *row["hole"])
        colour(ctx, CHART)
        ctx.fill()
    for extra in [c[2] for c in copies] + rebounds:
        for x, y, r in extra:
            disk(ctx, x, y, r)
        ctx.set_line_width(1.5/k)
        colour(ctx, base)
        ctx.stroke_preserve()
        colour(ctx, base, .45)
        ctx.fill()
    ctx.restore()
    if t in ("flight", "forward", "split", "portal", "aura", "team", "guard", "boarding", "entry", "utility", "slam", "behind") or (t in ("area", "allies") and not row["range"]):
        mark(ctx, x0, cy, t == "behind")
    elif t != "wall" or not line:
        x, y = row.get("centre", [0, 0])
        mark(ctx, x0+x*k, cy+y*k, True)


def annotate(row, fields):
    t, geo = row["type"], row["geo"]
    reach, radius, width = row["range"], row.get("radius", 0), row.get("width", 0)
    no_area = {"select": tr("Select ally"), "dashTo": tr("Dash to mark"), "target": tr("One target"),
               "move": tr("Blink"), "passive": tr("No cast area"), "self": tr("Caster only"),
               "rock": tr("Uses stone"), "trigger": tr("Trigger previous cast"),
               "puppet": tr("Puppet recast"), "chain": tr("Chain"), "summon": tr("Summon")}
    row["caption"] = no_area.get(t, "")
    tags = []
    if t == "select" and radius:
        reach, radius = radius, 0
    if reach:
        tags.append(tr("Range {}").format(reach))
    if row.get("ready"):
        tags.append(tr("+{} ready").format(row["ready"]))
    if row.get("length"):
        tags.append(tr("L{}").format(row["length"]))
    if t == "chain":
        tags.append(tr("{} jumps × {}").format(row["jumps"], row["jump"]))
    if t == "wall" and row.get("path") and len(row["path"]) == 2:
        width = 2 * row["path"][1][1]
    if width and (not radius or geo in ("Rect", "Ellipse", "Line", "Custom", "Cone", "Arc")) and t not in no_area:
        tags.append(tr("W{}").format(width))
    if radius and t not in no_area:
        tags.append(tr("r{}").format(radius))
    if row.get("hole"):
        tags.append(tr("in{}").format(row["hole"][2]))
    if row.get("thick"):
        tags.append(tr("D{}").format(row["thick"]))
    if not tags:
        tags.append(row.get("sub", "") or row["kind"])
    if "pierce" in fields and row["kind"] == "Bolt":
        tags.append(tr("pierces"))
    if fields.get("summon_reach") and t == "summon":
        tags.append(tr("reach {}").format(fields["summon_reach"]))
    if row.get("extra") == "max":
        tags.append(tr("full charge"))
    elif "charge_up_ms" in fields and "charge_range_pct" in fields:
        tags.append(tr("max {}").format(reach * int(fields["charge_range_pct"]) // 100))
    if "copies" in row and t != "split":
        tags.append(tr("×{}").format(1 + len(row["copies"])))
    if "bounce" in fields:
        tags.append(tr("{} hops").format(fields["bounce"]))
    if "split" in fields and row["kind"] == "Bolt":
        tags.append(tr("split ±{}°").format(fields.get("split_deg", 90)))
    if "charges" in fields:
        tags.append(tr("{} charges").format(fields["charges"]))
    if fields.get("trail_ms") and row["kind"] == "Field":
        tags.append(tr("trail"))
    if ": throw " in fields.get("if1", "") and row["kind"] == "Haste":
        tags.append(fields["if1"].split(": ")[-1])
    if "control" in fields:
        tags.append(tr("steered") if fields["control"] == "1" else tr("drawn"))
    if "sweet" in row:
        zone, size, pct, start = row["sweet"]
        tags.append(tr("{} {}%").format(zone, size))
    if "phase" in row:
        tags.append(tr("time {}%").format(row["phase"]))
    row["stats"] = " · ".join(tags)
    labels = {"behind": tr("Line"), "flight": tr("Flight"), "forward": tr("Fan"), "area": tr("Area"),
              "wall": tr("Wall"), "aura": tr("Aura"), "drop": tr("Pickup"), "barrier": tr("Barrier"),
              "guard": tr("Guard"), "utility": tr("Utility"), "allies": tr("Allies"), "team": tr("Team"),
              "portal": tr("Portal"), "split": tr("Split"), "boarding": tr("Boarding"), "entry": tr("Entry"), "slam": tr("Summon slam"),
              "tether": tr("Tether"), "trail": tr("Trail"), "lift": tr("Lift")}
    detail = labels.get(t, row["caption"])
    if geo != "Auto" and geo != detail:
        detail = geo if t != "flight" else tr("{} in flight").format(geo)
    if "ring" in row:
        detail = tr("Ring")
    row["family"] = " · ".join(dict.fromkeys((row["kind"], detail)))


def picture(surface):
    out = io.BytesIO()
    surface.write_to_png(out)
    return "data:image/png;base64," + base64.b64encode(out.getvalue()).decode()


def slug(name):
    return name.lower().replace("'", "").replace(" ", "_").replace("-", "_")


def prepare(data, root):
    panels, icons, records = [], {}, []
    shared = data["shared"]
    roster = sorted(data["roster"], key=lambda c: c["name"].casefold())

    def panel(title, subtitle, entries, tint, shared=False):
        cards, originals = [], {}
        for entry in entries:
            slot = entry["slot"].upper()
            opt = entry.get("option")
            fields = entry.get("fields", {})
            if opt:
                base = originals[slot]
                # A non-geometric option belongs to the detail of its original skill.
                if (entry["stages"] == base["stages"] and
                        not re.search(r"\.(split|charge_|trail_|control|pierce|pin_range|passengers|summon|steer_turn|sub |bounce)", opt[2])):
                    base.setdefault("also", []).append(opt)
                    continue
            else:
                originals[slot] = entry
            for stage in entry["stages"]:
                key = slot
                if "cast" in stage:
                    key += "." + str(stage["cast"])
                if "phase" in stage:
                    key += "@" + str(stage["phase"])
                if "extra" in stage:
                    key += "." + stage["extra"]
                if opt:
                    key += "/" + opt[0]
                prefix = "shared" if shared else slug(title)
                identifier = prefix + "/" + key
                if shared and " " in key:
                    identifier += "/" + slug(entry["name"])
                row = stage.copy()
                row.update(key=key, id=identifier, title=title, name=entry["name"], sub=entry["sub"],
                           owners=entry.get("owners", [title]), blocked=entry.get("blocked", []), tint=tint, fields=fields,
                           desc=entry.get("desc", ""), also=entry.setdefault("also", []))
                if opt:
                    row["option"] = opt
                if entry.get("meet"):
                    row["meet"] = entry["meet"]
                if "combo" in entry:
                    row["name"] += " · " + "+".join(entry["combo"]).upper()
                if "parent" in entry:
                    row["name"] += " · " + entry["parent"].upper()
                annotate(row, fields)
                cards.append(row)
                records.append(row)
        if cards:
            panels.append((title, subtitle, cards, tint))

    def compact(ids):
        ranges = []
        for value in ids:
            n = int(value[1:])
            if not ranges or ranges[-1][1] + 1 != n:
                ranges.append([n, n])
            else:
                ranges[-1][1] = n
        return " ".join(f"F{a:02}" if a == b else f"F{a:02}–{b:02}" for a, b in ranges)

    for c in roster:
        name = c["name"]
        paths = sorted(root.glob("resourcepacks/*/champions/" + slug(name) + "/base/icon.png"))
        if paths:
            src = cairo.ImageSurface.create_from_png(str(paths[0]))
            icon = cairo.ImageSurface(cairo.FORMAT_ARGB32, 96, 96)
            ctx = cairo.Context(icon)
            ctx.scale(96 / src.get_width(), 96 / src.get_height())
            ctx.set_source_surface(src)
            ctx.paint()
            icons[name] = icon
        picks = [d["slot"] for d in shared if name in d["owners"]]
        qs = " ".join(q + ("*" if q == f'Q{c["defaultQ"]:02}' else "") for q in picks if re.fullmatch("Q[0-9]+", q))
        blocked = [d["slot"] for d in shared if name in d.get("blocked", [])]
        if blocked:
            qs += "   " + tr("Blocked ") + " ".join(blocked)
        specials = [f for f in picks if re.fullmatch("F[0-9]+", f)]
        note = tr("Local") if c["local"] else tr("Avatar") if c["avatar"] else c["element"]
        subtitle = f'{note}  /  {c["role"]}     {qs}     ' + compact(specials)
        if any(" " in p for p in picks):
            subtitle += "     " + tr("Awakening")
        panel(name, subtitle, c["skills"], ACCENT[c["element"]])
    for key, title, caption in [
        ("Q", tr("Q choices"), tr("Q numbers match the kit headers. A star marks the default.")),
        ("F", tr("F / G specials"), tr("Both slots use this pool. Pairing rules still apply. Stances unlock on awakening.")),
        ("S", tr("Summoner spells"), tr("Shared across champions where the mode and era allow them.")),
        ("A", tr("Awakening"), tr("Non-benders · the four alignment sets for Q, W, E and R."))]:
        options = [e for e in shared if ("A" if " " in e["slot"] else e["slot"][0]) == key]
        if key == "A":
            options.sort(key=lambda e: (e["slot"][:-1], "QWER".index(e["slot"][-1])))
        for i in range(0, len(options), 18):
            panel(title, caption, options[i:i+18], GOLD, True)
    ids = Counter(r["id"] for r in records)
    if max(ids.values()) != 1:
        raise ValueError([i for i in ids if ids[i] > 1])
    return panels, icons, records


def layout(panels):
    positions, heights = [], [332] * COLS
    for i, panel in enumerate(panels):
        if i and panel[0] == tr("Q choices") and panels[i-1][0] != panel[0]:
            heights = [max(heights)+94] * COLS
        col = heights.index(min(heights))
        h = 90 + ceil(len(panel[2])/4) * (H + 7)
        positions.append((GAP + col*(PANEL_W + GAP), heights[col], h))
        heights[col] += h + GAP
    return positions, max(heights)


def render(out, panels, icons, records, owners):
    positions, height = layout(panels)
    board = cairo.ImageSurface(cairo.FORMAT_RGB24, WIDTH, height)
    ctx = cairo.Context(board)
    box(ctx, 0, 0, WIDTH, height, BG)
    label(ctx, 35, 57, tr("ELEMENTAL MOBA     /     DESIGN REVIEW     01"), 29, AQUA, bold=True, mono=True)
    label(ctx, 29, 151, tr("Skill hitbox atlas"), 88, INK, bold=True)
    label(ctx, 35, 211, tr("{} champions   /   {} diagrams   /   rank 1").format(len(owners), len(records)), 33, MUTE)
    label(ctx, 35, 268, tr("Use panel numbers to scan A–Z. Match Q and F IDs below."), 26, MUTE)
    blocks = [
        (tr("01     Read the diagram"), AQUA, [
            tr("White chevron   Caster facing right     /     Cross   Aim or target"),
            tr("Dashed line   Travel or selection only     /     Cyan   Effect footprint"),
            tr("Green   Utility or ally area     /     Violet   Wall, barrier or lift"),
            tr("Gold   Sweet spot preview. Tip is a timing rule during flight.")]),
        (tr("02     Compare the numbers"), GREEN, [
            tr("Each view fits its own bounds. All dimensions use game units."),
            tr("Range   Reach or placement limit     /     W   Width     /     L   Length"),
            tr("r   Radius or half-length     /     in   Inner radius     /     D   Thickness"),
            tr("AA uses edge range. Orange sections share skills across kits.")]),
        (tr("03     Identify the cast"), VIOLET, [
            tr("AA1, AA2   Attack modes     /     P   Passive     /     W.2   Second cast"),
            tr("A3   Aspect 3     /     T4R   Talent tier 4, right     /     @   Time %"),
            tr("Q*   Default choice     /     Blocked   Listed but unavailable"),
            tr("F   F or G     /     S   Mode-dependent     /     One option at a time")]),
        (tr("04     Review offline"), GOLD, [
            tr("Open the companion HTML to search, keep, remove or leave notes."),
            tr("Export your decisions to a text file. Nothing changes in the game."),
            tr("Static sample. Flight, steering, collision and terrain can change"),
            tr("the final contact. Buffs and in-match scaling are excluded.")])]
    for i, (heading, tint, lines) in enumerate(blocks):
        x = (i+1)*(PANEL_W+GAP)+GAP+14
        label(ctx, x, 72, heading, 39, tint, bold=True)
        for j, line in enumerate(lines):
            label(ctx, x, 129 + j*44, line, 29, INK, PANEL_W-24)

    images = {}
    for i, ((title, sub, cards, tint), (x, y, h)) in enumerate(zip(panels, positions)):
        if i == len(owners):
            label(ctx, GAP, y-38, tr("SHARED SKILLS     /     Q CHOICES     +     SPECIALS     +     SUMMONER SPELLS     +     AWAKENING"), 37, GOLD, bold=True, mono=True)
        box(ctx, x, y, PANEL_W, h, PANEL)
        box(ctx, x, y, 4, 76, tint)
        if title in icons:
            ctx.save()
            ctx.translate(x+13, y+7)
            ctx.scale(2/3, 2/3)
            ctx.set_source_surface(icons[title])
            ctx.paint()
            ctx.restore()
        left = x + (91 if title in icons else 17)
        label(ctx, left, y+34, title, 28, tint, bold=True)
        label(ctx, x+PANEL_W-110, y+33, f'{i+1:02} / {len(panels):02}', 18, DIM, bold=True, mono=True)
        label(ctx, left, y+62, sub, 16, MUTE, PANEL_W-(left-x)-16, mono=True)
        for j, row in enumerate(cards):
            xx, yy = x+12+(j%4)*(W+7), y+78+(j//4)*(H+7)
            box(ctx, xx, yy, W, H, CARD)
            opt = row.get("option")
            key = row["key"]
            key_w = min(117, len(key)*10+4)
            label(ctx, xx+9, yy+23, key, 16, VIOLET if opt else tint, key_w, True, True)
            label(ctx, xx+key_w+16, yy+23, row["name"], 17, INK, W-key_w-24, True)
            sprite = cairo.ImageSurface(cairo.FORMAT_RGB24, DW*2, DH*2)
            chart = cairo.Context(sprite)
            chart.scale(2, 2)
            plot(chart, row)
            ctx.save()
            ctx.translate(xx+6, yy+32)
            ctx.scale(.5, .5)
            ctx.set_source_surface(sprite)
            ctx.paint()
            ctx.restore()
            chart_id = images.setdefault(picture(sprite), len(images))
            row["chart"] = chart_id
            family = row["family"]
            if opt:
                family += "   /   " + (opt[1] or opt[2].split(";")[0])
            label(ctx, xx+9, yy+155, family, 15, VIOLET if opt else MUTE, W-18, True)
            label(ctx, xx+9, yy+180, row["stats"], 15, INK, W-18, mono=True)
    board.write_to_png(str(out/"Hitbox-atlas.png"))
    board.finish()
    print(WIDTH, height, len(owners), len(records), len(images))
    return list(images)


def main():
    source, root = map(Path, sys.argv[1:])
    out = source.parent
    data = json.loads(source.read_text())
    panels, icons, records = prepare(data, root)
    owners = sorted(c["name"] for c in data["roster"])
    images = render(out, panels, icons, records, owners)
    for row in records:
        row["area"] = bool(row.get("discs") or row.get("poly") or row.get("copies") or row.get("path") or row.get("ring"))
        for key in ("discs", "poly", "copies", "gold", "path", "ring", "hole", "centre", "rebounds"):
            row.pop(key, None)
    bundle = dict(images=images, icons={k: picture(v) for k, v in icons.items()}, rows=records, owners=owners)
    template = (HERE / "review.html").read_text()
    encoded = json.dumps(bundle, separators=(",", ":")).replace("<", r"\u003c")
    (out / "Hitbox-review.html").write_text(template.replace("/*DATA*/", encoded))


if __name__ == "__main__":
    main()
