#!/usr/bin/env python3
"""Slice, quantize, and preview the 4 new Companion Mode expressions + 2 HUD badges."""
from __future__ import annotations

import pathlib
import shutil

from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
ASSETS = ROOT / "assets" / "deskpal"
OUT = ASSETS / "pet-v2"
PALETTE_SOURCE = ASSETS / "deskpal-char-focus-128.png"
RAW_SRC = pathlib.Path(
    "/Users/litengjiang/.gemini/antigravity/brain/b7fb8104-0bdf-405e-bfca-da5e26c2ef43/"
    "missing_expressions_raw_v2_1795774964875.jpg"
)
RAW_DST = OUT / "companion-expressions-raw.jpg"
SIZE = 128

NAMES = ("dirty", "overfed", "bored", "energetic")


def load_palette() -> list[tuple[int, int, int]]:
    image = Image.open(PALETTE_SOURCE)
    raw = image.getpalette() or []
    return [tuple(raw[i * 3 : i * 3 + 3]) for i in range(32)]  # type: ignore[return-value]


def content_box(image: Image.Image) -> tuple[int, int, int, int]:
    pixels = image.load()
    width, height = image.size
    points = [
        (x, y)
        for y in range(height)
        for x in range(width)
        if max(pixels[x, y]) > 22
    ]
    if not points:
        raise SystemExit("empty quadrant")
    xs = [p[0] for p in points]
    ys = [p[1] for p in points]
    return min(xs), min(ys), max(xs) + 1, max(ys) + 1


def nearest_palette(image: Image.Image, palette: list[tuple[int, int, int]]) -> Image.Image:
    rgba = image.convert("RGBA")
    result = Image.new("P", rgba.size, 0)
    result.putpalette([ch for color in palette for ch in color])
    out = result.load()
    for y in range(rgba.height):
        for x in range(rgba.width):
            r, g, b, a = rgba.getpixel((x, y))
            if a < 96 or max(r, g, b) < 22:
                out[x, y] = 0
                continue
            best_i = 1
            best_d = 1 << 30
            for i in range(1, 32):
                pr, pg, pb = palette[i]
                d = (r - pr) ** 2 + (g - pg) ** 2 + (b - pb) ** 2
                if d < best_d:
                    best_d = d
                    best_i = i
            out[x, y] = best_i
    result.info["transparency"] = 0
    return result


def make_sprite(panel: Image.Image, palette: list[tuple[int, int, int]]) -> Image.Image:
    crop = panel.crop(content_box(panel))
    # Target 112px height to match existing DeskPal 128x128 character proportion
    scale = min(114 / crop.height, 114 / crop.width)
    size = (max(1, round(crop.width * scale)), max(1, round(crop.height * scale)))
    indexed = nearest_palette(crop.resize(size, Image.Resampling.NEAREST), palette)
    sheet = Image.new("P", (SIZE, SIZE), 0)
    sheet.putpalette([ch for color in palette for ch in color])
    sheet.paste(indexed, ((SIZE - size[0]) // 2, SIZE - 3 - size[1]))
    sheet.info["transparency"] = 0
    return sheet


def make_badge_from_grid(grid: list[str], color_map: dict[str, int]) -> Image.Image:
    """Render a 16x16 ASCII pixel art icon scaled cleanly 2x to 32x32 in deskpal_palette."""
    source = Image.open(PALETTE_SOURCE)
    img = Image.new("P", (32, 32), 0)
    img.putpalette(source.getpalette())
    img.info["transparency"] = 0
    px = img.load()
    for gy, row in enumerate(grid):
        for gx, ch in enumerate(row):
            idx = color_map.get(ch, 0)
            if idx == 0:
                continue
            for dy in range(2):
                for dx in range(2):
                    px[gx * 2 + dx, gy * 2 + dy] = idx
    return img


def make_dirty_badge() -> Image.Image:
    # Cute cluster of warm-cream soap bubbles (signaling "needs a bath/clean!")
    grid = [
        "................",
        ".......ooo......",
        "......oCCCo.....",
        ".....oCWWCCo....",
        ".....oCWWCCo....",
        "......oCCCo.....",
        "..ooo..ooo......",
        ".oCCCo.....ooo..",
        ".oCWWo....oCCCo.",
        ".oCCCo...oCWWCCo",
        "..ooo....oCWWCCo",
        "....oooo..oCCCo.",
        "...oCCCCo..ooo..",
        "...oCWCCo.......",
        "....oooo........",
        "................",
    ]
    return make_badge_from_grid(grid, {"o": 31, "C": 2, "W": 1})


def make_lonely_heart_badge() -> Image.Image:
    # Cute warm pixel heart (signaling "wants attention / play with me!")
    grid = [
        "................",
        "................",
        "...ooo....ooo...",
        "..oOOOo..oOOOo..",
        ".oOWWOOooOOOOOo.",
        ".oOWOOOOOOOOOOo.",
        ".oOOOOOOOOOOOOo.",
        ".oOOOOOOOOOOOo..",
        "..oOOOOOOOOOOo..",
        "...oOOOOOOOOo...",
        "....oOOOOOOo....",
        ".....oOOOOo.....",
        "......oOOo......",
        ".......oo.......",
        "................",
        "................",
    ]
    return make_badge_from_grid(grid, {"o": 31, "O": 5, "W": 1})


def rgb565_to_rgb(c: int) -> tuple[int, int, int]:
    r = ((c >> 11) & 0x1F) * 255 // 31
    g = ((c >> 5) & 0x3F) * 255 // 63
    b = (c & 0x1F) * 255 // 31
    return (r, g, b)


def render_screen_card(
    sprite: Image.Image,
    badge: Image.Image | None,
    stage: str,
    clock_str: str,
    notice: str | None = None,
) -> Image.Image:
    bg = rgb565_to_rgb(0x438B)  # DESKPAL_BG_BREAK (Companion Mode warm backdrop)
    screen = Image.new("RGBA", (240, 240), (*bg, 255))
    draw = ImageDraw.Draw(screen)
    hud = (255, 236, 214, 255)
    font_sm = ImageFont.load_default(size=12)
    font_lg = ImageFont.load_default(size=24)

    # Top bar: streak, stage, online dot
    draw.text((10, 14), "3D", fill=hud, font=font_sm)
    draw.text((100, 14), stage, fill=hud, font=font_sm)
    draw.ellipse((217, 13, 227, 23), fill=(46, 214, 108, 255))

    # Character + optional top-left 32x32 badge
    screen.alpha_composite(sprite.convert("RGBA"), (56, 43))
    if badge is not None:
        screen.alpha_composite(badge.convert("RGBA"), (40, 28))

    # Optional 3s transient notice
    if notice:
        bbox = draw.textbbox((0, 0), notice, font=font_sm)
        nw = bbox[2] - bbox[0]
        draw.text(((240 - nw) // 2, 172), notice, fill=hud, font=font_sm)

    # Companion mode live wall clock (no bottom stat row, no TODAY row)
    cbbox = draw.textbbox((0, 0), clock_str, font=font_lg)
    cw = cbbox[2] - cbbox[0]
    draw.text(((240 - cw) // 2, 188), clock_str, fill=hud, font=font_lg)
    return screen.convert("RGB")


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    if RAW_SRC.exists():
        shutil.copy2(RAW_SRC, RAW_DST)

    source = Image.open(RAW_DST).convert("RGB")
    w, h = source.size
    panels = [
        source.crop((0, 0, w // 2, h // 2)),
        source.crop((w // 2, 0, w, h // 2)),
        source.crop((0, h // 2, w // 2, h)),
        source.crop((w // 2, h // 2, w, h)),
    ]
    palette = load_palette()
    sprites: dict[str, Image.Image] = {}
    for name, panel in zip(NAMES, panels):
        sprite = make_sprite(panel, palette)
        path = OUT / f"deskpal-pet-{name}-128.png"
        sprite.save(path, transparency=0)
        sprites[name] = sprite
        print(f"saved {path.name} bbox={sprite.convert('RGBA').getchannel('A').getbbox()}")

    dirty_badge = make_dirty_badge()
    dirty_badge.save(OUT / "deskpal-dirty-soap-32.png", transparency=0)
    lonely_badge = make_lonely_heart_badge()
    lonely_badge.save(OUT / "deskpal-lonely-heart-32.png", transparency=0)
    overfeed_badge = Image.open(OUT / "deskpal-overfeed-warn-32.png")

    cards = [
        ("DIRTY + SOAP BADGE", render_screen_card(sprites["dirty"], dirty_badge, "CHILD", "14:20")),
        ("OVERFED + WARN BADGE", render_screen_card(sprites["overfed"], overfeed_badge, "CHILD", "14:25", "TOO MUCH")),
        ("BORED + HEART BADGE", render_screen_card(sprites["bored"], lonely_badge, "TEEN", "16:10")),
        ("ENERGETIC / LOVED", render_screen_card(sprites["energetic"], None, "ADULT", "18:30", "+25XP BONUS!")),
    ]

    pad = 18
    cell = 240
    label_h = 26
    sheet = Image.new("RGB", (2 * cell + 3 * pad, 2 * (cell + label_h) + 3 * pad), (18, 20, 26))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default(size=13)
    for i, (title, card) in enumerate(cards):
        c, r = i % 2, i // 2
        x = pad + c * (cell + pad)
        y = pad + r * (cell + label_h + pad)
        draw.rectangle([x - 2, y - 2, x + cell + 1, y + cell + 1], outline=(70, 82, 102), width=2)
        sheet.paste(card, (x, y))
        draw.text((x + 2, y + cell + 6), title, fill=(245, 224, 190), font=font)

    preview_path = OUT / "deskpal-missing-assets-preview.png"
    sheet.save(preview_path)
    print(f"saved {preview_path}")


if __name__ == "__main__":
    main()
