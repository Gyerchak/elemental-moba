#!/usr/bin/env python3
# [U-593] The game's icon for the installers, made from the main menu picture (ice mountain, temple, volcano, water:
# the four elements). Writes install/icons/: elemental-moba.ico (Windows), elemental-moba.icns (macOS) and
# hicolor PNGs <size>.png (Linux). Needs Pillow. Run again when the menu picture changes:  python3 tools/make_icons.py
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageEnhance, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "resourcepacks/default/screens/menu.png"
OUT = ROOT / "install/icons"
WIDE = (300, 0, 920, 620)    # ice mountain, temple, volcano, water
TIGHT = (450, 90, 870, 510)  # the temple under the volcano only: reads better at 16-32 px
GOLD, DARK = (232, 184, 92, 255), (40, 24, 12, 255)
S = 4  # drawn 4x bigger, then scaled down: smooth edges


def rounded(size: int, radius: int) -> Image.Image:
    m = Image.new("L", (size * S, size * S), 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, size * S - 1, size * S - 1), radius * S, fill=255)
    return m.resize((size, size), Image.LANCZOS)


def icon(size: int, pad: float = 0.0) -> Image.Image:
    """The art in a rounded square with a gold rim; pad leaves an empty margin (the macOS icon grid)."""
    inner = round(size * (1 - 2 * pad))
    art = Image.open(SRC).convert("RGBA").crop(TIGHT if inner <= 32 else WIDE).resize((inner, inner), Image.LANCZOS)
    if inner <= 32:  # small: stronger colours and edges, or it is a blur
        art = ImageEnhance.Contrast(ImageEnhance.Color(art).enhance(1.35)).enhance(1.25).filter(ImageFilter.UnsharpMask(1, 120, 2))
    radius = round(inner * 0.22)
    rim = max(1, round(inner * (0.028 if inner > 32 else 0.06)))
    tile = Image.new("RGBA", (inner, inner), DARK)
    tile.alpha_composite(art)
    d = ImageDraw.Draw(tile)
    d.rounded_rectangle((0, 0, inner - 1, inner - 1), radius, outline=GOLD, width=rim)
    if inner >= 64:  # a thin dark line inside the rim: the rim stands out from the picture
        d.rounded_rectangle((rim, rim, inner - 1 - rim, inner - 1 - rim), max(1, radius - rim), outline=DARK, width=max(1, rim // 3))
    tile.putalpha(ImageChops.multiply(tile.getchannel("A"), rounded(inner, radius)))
    out = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    if pad:  # a soft shadow under the tile, like other macOS icons
        sh = Image.new("RGBA", (size, size), (0, 0, 0, 0))
        sh.paste((0, 0, 0, 110), (0, 0, inner, inner), rounded(inner, radius))
        sh = ImageChops.offset(sh, (size - inner) // 2, (size - inner) // 2 + max(1, size // 64)).filter(ImageFilter.GaussianBlur(size / 80))
        out.alpha_composite(sh)
    out.alpha_composite(tile, ((size - inner) // 2, (size - inner) // 2))
    return out


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    pngs = {n: icon(n) for n in (16, 22, 24, 32, 48, 64, 128, 256, 512)}
    for n, im in pngs.items():
        im.save(OUT / f"{n}.png", optimize=True)
    pngs[256].save(OUT / "elemental-moba.ico", sizes=[(n, n) for n in (16, 24, 32, 48, 64, 128, 256)],
                   append_images=[pngs[n] for n in (16, 24, 32, 48, 64, 128)], bitmap_format="bmp")  # BMP: every Windows tool reads it
    # macOS: 1024 with the standard margin; Pillow writes every size of the .icns from it
    icon(1024, pad=0.1).save(OUT / "elemental-moba.icns")
    print("icons written to", OUT.relative_to(ROOT))


if __name__ == "__main__":
    main()
