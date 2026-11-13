#!/usr/bin/env python3
"""[U-656] Procedural icons for the League item set (src/core/items_lol.hpp): 96 x 96 tiles in the look of the painted item icons
(dark bevelled tile, coloured by what the item mostly gives) with the stat icon of its biggest stat in the middle and the next one
in the corner. Used where the ComfyUI art generator is not running; a painted icon with the same file name replaces it (gen_art.py).

    python3 tools/art/item_icons_lol.py [--out resourcepacks/default] [--sheet contact.png] [--force]

Writes icons/items/<slug>.png (slug as Resources::slug: no apostrophes, spaces and dashes become _), only where the file is missing
unless --force.
"""
import argparse, re, sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[2]
S = 96

# header field -> (stat icon, colour, worth of one unit in gold-ish weight: the biggest worth is the main icon)
FIELDS = {
    "attack": ("attack", (226, 120, 60), 0.035), "elemental_power": ("elemental_power", (150, 90, 230), 0.022),
    "health": ("health", (80, 170, 90), 0.0027), "defence": ("defence", (110, 140, 190), 0.02), "elemental_defence": ("elemental_defence", (80, 150, 220), 0.018),
    "attack_speed": ("attack_speed", (230, 190, 70), 0.025), "move_speed": ("move_speed", (230, 220, 120), 0.012),
    "move_speed_pct": ("move_speed_pct", (230, 220, 120), 0.04), "elemental_haste": ("haste", (90, 200, 210), 0.04),
    "elemental_lethality": ("lethality", (200, 70, 70), 0.03), "elemental_penetration": ("elemental_penetration", (170, 80, 200), 0.03),
    "tenacity": ("tenacity", (150, 150, 160), 0.02), "lifesteal": ("lifesteal", (200, 50, 70), 0.037), "omnivamp": ("omnivamp", (200, 60, 110), 0.04),
    "crit_chance": ("crit_chance", (235, 150, 50), 0.04), "crit_damage": ("crit_damage", (235, 120, 40), 0.03),
    "on_hit_dmg": ("on_hit_damage", (220, 160, 80), 0.04), "grievous_on_hit": ("grievous_on_hit", (190, 60, 90), 0.02),
    "slow_resist": ("slow_resist", (140, 190, 210), 0.02), "spellvamp": ("spellvamp", (190, 80, 150), 0.04),
}
MORE = {"HpRegenBasePct": "hp_regen_base_pct", "HealShieldPower": "heal_shield_power", "ShieldBreak": "shield_break", "ElementalPower": "elemental_power",
        "ChainDamage": "chain_damage", "DoubleHit": "double_hit", "OnHitSkills": "on_hit_skills"}
COLOURS = {"hp_regen_base_pct": (80, 170, 90), "heal_shield_power": (110, 200, 150), "shield_break": (200, 120, 70), "chain_damage": (110, 150, 240),
           "double_hit": (230, 190, 70), "on_hit_skills": (170, 80, 200)}
# no stats: what the item is (consumables, wards, income ...)
SPECIAL = {"use_heal": ("healing", (200, 70, 80)), "use_shield": ("shield", (110, 170, 220)), "income": ("gold", (225, 190, 60)),
           "use_haste": ("move_speed_pct", (230, 220, 120)), "use_stats": ("experience", (120, 190, 120)), "ward": ("true_sight", (90, 190, 120)),
           "reveal": ("true_sight", (200, 200, 90)), "stasis": ("shield", (230, 200, 90)), "use_cleanse": ("tenacity", (150, 200, 220)),
           "use_blink": ("move_speed_pct", (120, 200, 240)), "use_slow": ("slow_resist", (140, 190, 210)), "use_dmg_atk": ("attack", (226, 120, 60)),
           "use_damage": ("elemental_power", (150, 90, 230)), "aura_dps": ("damage_over_time", (230, 120, 50)), "reflect_pct": ("damage_taken", (190, 90, 90)),
           "blade_atk": ("attack", (226, 120, 60)), "stack_key": ("experience", (120, 190, 120)), "low_hp_pct": ("shield", (110, 170, 220))}


def slug(name):
    return "".join("_" if c in " -" else c.lower() for c in name if c != "'")


def parse(header):
    items = []
    for line in header.splitlines():
        if not line.lstrip().startswith("ItemDef{"):
            continue
        name = re.search(r'\.name = "([^"]+)"', line).group(1)
        f = dict(re.findall(r"\.(\w+) = ([^,}]+)", line))
        more = re.findall(r"StatKey::(\w+)", line)
        items.append((name, f, more, "masterwork = true" in line))
    return items


def pick(f, more, name):
    """(main icon, colour, second icon) of an item"""
    worth = []
    for k, (icon, col, w) in FIELDS.items():
        if k in f:
            v = int(f[k].replace("'", "")) / 100
            worth.append((v * w, icon, col))
    for m in more:
        if m in MORE:
            worth.append((0.5, MORE[m], COLOURS.get(MORE[m], (150, 90, 230))))
    worth.sort(reverse=True)
    if "elemental_haste" in f and len(worth) > 1 and worth[0][1] == "haste":  # haste is rarely the point of an item
        worth.append(worth.pop(0))
    if not worth:
        act = f.get("active", "")
        for key in ("active",):
            if act == "ItemActive::Stasis":
                worth.append((1, *SPECIAL["stasis"]))
            elif act in ("ItemActive::Ward", "ItemActive::SentryWard"):
                worth.append((1, *SPECIAL["ward"]))
            elif act == "ItemActive::Reveal":
                worth.append((1, *SPECIAL["reveal"]))
        for k, (icon, col) in SPECIAL.items():
            if k in f:
                worth.append((1, icon, col))
    elif f.get("active") == "ItemActive::Stasis":
        worth.insert(0, (1, *SPECIAL["stasis"]))
    elif any(k in f for k in ("use_heal", "use_shield", "income", "use_cleanse", "use_blink", "aura_dps", "reflect_pct")) and len(worth) < 2:
        for k in ("use_heal", "use_shield", "income", "use_cleanse", "use_blink", "aura_dps", "reflect_pct"):
            if k in f:
                worth.append((0.1, *SPECIAL[k]))
                break
    if not worth:
        return "gold", (170, 170, 180), None
    return worth[0][1], worth[0][2], (worth[1][1] if len(worth) > 1 and worth[1][1] != worth[0][1] else None)


def tint(icon, size, col):
    im = Image.open(ROOT / "resourcepacks/default/icons/stats" / f"{icon}.png").convert("RGBA").resize((size, size), Image.LANCZOS)
    a = im.getchannel("A")
    flat = Image.new("RGBA", im.size, (*col, 255))
    flat.putalpha(a)
    return flat, a


def tile(name, f, more, master):
    icon, col, second = pick(f, more, name)
    dark = tuple(int(c * 0.22) for c in col)
    base = Image.new("RGB", (S, S), dark)
    # a soft light from the top left
    glow = Image.new("L", (S, S), 0)
    ImageDraw.Draw(glow).ellipse((-20, -26, 74, 62), fill=120)
    glow = glow.filter(ImageFilter.GaussianBlur(18))
    base = Image.composite(Image.new("RGB", (S, S), tuple(int(c * 0.55) for c in col)), base, glow)
    d = ImageDraw.Draw(base)
    # bevelled frame
    light = tuple(min(255, int(c * 0.9 + 40)) for c in col)
    for i, shade in enumerate((0.35, 0.55, 0.9)):
        c = tuple(int(x * shade + (255 - x * shade) * 0.1) for x in light)
        d.rounded_rectangle((i, i, S - 1 - i, S - 1 - i), radius=14 - i, outline=c)
    d.rounded_rectangle((5, 5, S - 6, S - 6), radius=10, outline=tuple(int(c * 0.35) for c in col))
    # the glyph with a shadow
    g, a = tint(icon, 60, (245, 235, 215))
    shadow = Image.new("RGBA", g.size, (0, 0, 0, 255))
    shadow.putalpha(a.point(lambda v: v * 150 // 255))
    base.paste(shadow.filter(ImageFilter.GaussianBlur(2)), (S // 2 - 28, S // 2 - 26), shadow.filter(ImageFilter.GaussianBlur(2)))
    base.paste(g, (S // 2 - 30, S // 2 - 32), g)
    if second:
        g2, a2 = tint(second, 26, tuple(min(255, int(c * 0.6 + 120)) for c in col))
        d.ellipse((S - 36, S - 36, S - 8, S - 8), fill=tuple(int(c * 0.25) for c in col), outline=light)
        base.paste(g2, (S - 35, S - 35), g2)
    ini = "".join(w[0] for w in re.sub(r"\(.*\)", "", name).split() if w[0].isalpha())[:3].upper()  # the initials tell look-alikes apart
    font = ImageFont.load_default(11)
    d.text((8, 7), ini, font=font, fill=(0, 0, 0), stroke_width=2, stroke_fill=(0, 0, 0))
    d.text((8, 7), ini, font=font, fill=tuple(min(255, int(c * 0.5 + 135)) for c in col))
    if master:  # a masterwork: a gold rim
        d.rounded_rectangle((1, 1, S - 2, S - 2), radius=13, outline=(240, 200, 90), width=3)
    return base


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(ROOT / "resourcepacks/default"))
    ap.add_argument("--sheet")
    ap.add_argument("--force", action="store_true")
    a = ap.parse_args()
    out = Path(a.out) / "icons/items"
    out.mkdir(parents=True, exist_ok=True)
    items = parse((ROOT / "src/core/items_lol.hpp").read_text())
    made, sheet = 0, []
    for name, f, more, master in items:
        p = out / f"{slug(name)}.png"
        im = None
        if a.force or not p.exists():
            im = tile(name, f, more, master)
            im.save(p)
            made += 1
        if a.sheet:
            sheet.append(im or Image.open(p).convert("RGB"))
    print(f"{len(items)} items, {made} icons written to {out}")
    if a.sheet:
        cols = 16
        rows = (len(sheet) + cols - 1) // cols
        im = Image.new("RGB", (cols * S, rows * S), (12, 12, 20))
        for i, t in enumerate(sheet):
            im.paste(t, ((i % cols) * S, (i // cols) * S))
        im.save(a.sheet)


if __name__ == "__main__":
    sys.exit(main())
