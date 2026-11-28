#!/usr/bin/env python3
"""Generate a pixel-art overfeed warning badge with DeskPal's timer palette."""
from __future__ import annotations

import pathlib

from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
ASSETS = ROOT / "assets" / "deskpal"
SRC = ASSETS / "deskpal-char-focus-128.png"
OUT = ASSETS / "pet-v2"

OUTLINE = 31  # dark brown
CREAM = 1     # warm highlight
ORANGE = 5    # warm orange


def make(size: int) -> Image.Image:
    source = Image.open(SRC)
    image = Image.new("P", (size, size), 0)
    image.putpalette(source.getpalette())
    image.info["transparency"] = 0

    filled: set[tuple[int, int]] = set()
    scale = size / 32.0
    def box(x0, y0, x1, y1):
        for y in range(int(y0 * scale), int(y1 * scale)):
            for x in range(int(x0 * scale), int(x1 * scale)):
                if 0 <= x < size and 0 <= y < size:
                    filled.add((x, y))

    # Exclamation bar, slightly tapered at the top, plus the dot.
    box(14, 3, 18, 6)
    box(13, 6, 19, 22)
    box(13, 25, 19, 30)

    px = image.load()
    for y in range(size):
        for x in range(size):
            if (x, y) in filled:
                px[x, y] = CREAM if y < int(22 * scale) else ORANGE
            elif any((x + dx, y + dy) in filled for dx in (-1, 0, 1) for dy in (-1, 0, 1)):
                px[x, y] = OUTLINE
    return image


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    big = make(32)
    big.save(OUT / "deskpal-overfeed-warn-32.png")
    for size in (16, 24):
        make(size).save(OUT / f"deskpal-overfeed-warn-{size}.png")

    sheet = Image.new("RGB", (3 * 96, 96), (0x49, 0x2A, 0x15))
    for i, size in enumerate((16, 24, 32)):
        icon = Image.open(OUT / f"deskpal-overfeed-warn-{size}.png").convert("RGBA")
        icon = icon.resize((96, 96), Image.Resampling.NEAREST)
        sheet.paste(icon, (i * 96, 0), icon)
    sheet.save(OUT / "deskpal-overfeed-warn-preview.png")

    screen = Image.new("RGBA", (240, 240), (0x49, 0x2A, 0x15, 255))
    screen.alpha_composite(Image.open(ASSETS / "deskpal-char-focus-128.png").convert("RGBA"), (56, 43))
    screen.alpha_composite(big.convert("RGBA"), (40, 28))
    screen.convert("RGB").resize((720, 720), Image.Resampling.NEAREST).save(
        OUT / "deskpal-overfeed-warn-on-screen-preview.png")
    print("wrote overfeed warning icons and previews")


if __name__ == "__main__":
    main()
