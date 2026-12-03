#!/usr/bin/env python3
"""Derive a clearer sleeping face from the existing standby sprite.

Keeps the exact character body, palette and dither; only the mouth and cheeks
change, so the new expression stays in the same art style.
"""
from __future__ import annotations

import pathlib

from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
ASSETS = ROOT / "assets" / "deskpal"
SRC = ASSETS / "deskpal-char-standby-128.png"
OUT = ASSETS / "pet-v2" / "deskpal-sleep-face-128.png"

OUTLINE = 31  # dark brown
CREAM = 1     # warm highlight


def main() -> None:
    image = Image.open(SRC).convert("P")
    px = image.load()

    # Keep the original flat mouth: only add sleepy cheeks under the eyes.
    for x, y in ((50, 89), (51, 89), (74, 89), (75, 89)):
        px[x, y] = CREAM

    OUT.parent.mkdir(parents=True, exist_ok=True)
    image.save(OUT)

    # Side-by-side preview: current standby vs new sleeping face.
    sheet = Image.new("RGB", (256, 128), (0x0F, 0x16, 0x29))
    for i, src in enumerate((SRC, OUT)):
        icon = Image.open(src).convert("RGBA")
        sheet.paste(icon, (i * 128, 0), icon)
    sheet.resize((512, 256), Image.Resampling.NEAREST).save(
        OUT.parent / "deskpal-sleep-face-preview.png")

    # On-screen preview with the Zzz badge.
    screen = Image.new("RGBA", (240, 240), (8, 20, 40, 255))
    screen.alpha_composite(image.convert("RGBA"), (56, 43))
    screen.alpha_composite(Image.open(OUT.parent / "deskpal-sleep-zzz-32.png").convert("RGBA"), (40, 28))
    screen.convert("RGB").resize((720, 720), Image.Resampling.NEAREST).save(
        OUT.parent / "deskpal-sleep-face-on-screen-preview.png")
    print("wrote sleeping face and previews")


if __name__ == "__main__":
    main()
