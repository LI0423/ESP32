#!/usr/bin/env python3
"""Generate a pixel-art Zzz sleep badge with DeskPal's timer palette."""
from __future__ import annotations

import pathlib

from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
ASSETS = ROOT / "assets" / "deskpal"
SRC = ASSETS / "deskpal-char-focus-128.png"
OUT = ASSETS / "pet-v2"

OUTLINE = 31  # dark brown #311705
CREAM = 1     # #F5D07F
BRIGHT = 3    # #EE873D
ORANGE = 5    # #DE6B26


def z_shape(size: int, x0: int, y0: int, w: int, h: int, t: int) -> set[tuple[int, int]]:
    """Filled pixels of a thick 'Z' inside the given box."""
    cells = set()
    for x in range(x0, x0 + w):
        for y in range(y0, y0 + h):
            top = y < y0 + t
            bottom = y >= y0 + h - t
            mid = y0 + t <= y < y0 + h - t
            center = x0 + (w - 1) * (y - y0) / max(1, h - 1)
            diag = mid and abs(x - center) < t / 2
            if top or bottom or diag:
                cells.add((x, y))
    return cells


def make_detailed() -> Image.Image:
    """32px icon: three Zs repeating diagonally upward."""
    source = Image.open(SRC)
    image = Image.new("P", (32, 32), 0)
    image.putpalette(source.getpalette())
    image.info["transparency"] = 0

    # Largest at top-left, getting smaller toward the bottom-right.
    filled: dict[tuple[int, int], int] = {}
    zs = [
        (0, 1, 11, 11, 3, CREAM),
        (12, 11, 9, 9, 2, CREAM),
        (23, 22, 7, 7, 2, BRIGHT),
    ]
    for x0, y0, w, h, t, color in zs:
        for cell in z_shape(32, x0, y0, w, h, t):
            filled[cell] = color
        for x in range(x0 + 2, min(x0 + 5, x0 + w - 1)):
            filled[(x, y0 + 1)] = BRIGHT

    px = image.load()
    for y in range(32):
        for x in range(32):
            if (x, y) in filled:
                px[x, y] = filled[(x, y)]
            elif any((x + dx, y + dy) in filled
                     for dx in (-1, 0, 1) for dy in (-1, 0, 1)):
                px[x, y] = OUTLINE
    return image


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    big = make_detailed()
    big.save(OUT / "deskpal-sleep-zzz-32.png")
    for size in (16, 24):
        big.resize((size, size), Image.Resampling.NEAREST).save(
            OUT / f"deskpal-sleep-zzz-{size}.png")

    sheet = Image.new("RGB", (3 * 96, 96), (0x0F, 0x16, 0x29))
    for i, size in enumerate((16, 24, 32)):
        icon = Image.open(OUT / f"deskpal-sleep-zzz-{size}.png").convert("RGBA")
        icon = icon.resize((96, 96), Image.Resampling.NEAREST)
        sheet.paste(icon, (i * 96, 0), icon)
    sheet.save(OUT / "deskpal-sleep-zzz-preview.png")

    screen = Image.new("RGBA", (240, 240), (0x08, 0xA5, 0, 0))
    # Standby background color from deskpal_sprites.h: 0x08A5 RGB565.
    r = (0x08 >> 3) * 8
    g = ((0xA5 >> 5) & 0x3F) * 4
    b = (0xA5 & 0x1F) * 8
    screen.paste((r, g, b, 255), (0, 0, 240, 240))
    screen.alpha_composite(Image.open(ASSETS / "deskpal-char-standby-128.png").convert("RGBA"), (56, 43))
    screen.alpha_composite(big.convert("RGBA"), (40, 28))
    screen.convert("RGB").resize((720, 720), Image.Resampling.NEAREST).save(
        OUT / "deskpal-sleep-zzz-on-screen-preview.png")
    print("wrote 16/24/32 Zzz icons and previews")


if __name__ == "__main__":
    main()
