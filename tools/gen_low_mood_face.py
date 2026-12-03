#!/usr/bin/env python3
"""Derive a clean low-mood expression from the hungry sprite's droopy eyes."""
from __future__ import annotations

import pathlib

from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
ASSETS = ROOT / "assets" / "deskpal"
SRC = ASSETS / "deskpal-vitality-hungry-128.png"
OUT = ASSETS / "pet-v2" / "deskpal-low-mood-face-128.png"

OUTLINE = 31  # dark brown


def main() -> None:
    image = Image.open(SRC).convert("P")
    px = image.load()
    body = px[60, 86]

    # Keep the droopy open eyes; only replace the mouth with a small frown.
    for y in range(86, 95):
        for x in range(55, 72):
            px[x, y] = body
    for x, y in ((59, 91), (60, 90), (61, 90), (62, 90),
                 (63, 90), (64, 90), (65, 91)):
        px[x, y] = OUTLINE

    OUT.parent.mkdir(parents=True, exist_ok=True)
    image.save(OUT)

    sheet = Image.new("RGB", (3 * 128, 128), (0x0F, 0x16, 0x29))
    for i, src in enumerate((ASSETS / "deskpal-char-standby-128.png", SRC, OUT)):
        icon = Image.open(src).convert("RGBA")
        sheet.paste(icon, (i * 128, 0), icon)
    sheet.resize((768, 256), Image.Resampling.NEAREST).save(
        OUT.parent / "deskpal-low-mood-face-preview.png")

    screen = Image.new("RGBA", (240, 240), (0x49, 0x2A, 0x15, 255))
    screen.alpha_composite(image.convert("RGBA"), (56, 43))
    screen.convert("RGB").resize((720, 720), Image.Resampling.NEAREST).save(
        OUT.parent / "deskpal-low-mood-face-on-screen-preview.png")
    print("wrote low-mood face and previews")


if __name__ == "__main__":
    main()
