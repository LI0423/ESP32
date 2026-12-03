#!/usr/bin/env python3
"""Regenerate assets/deskpal/deskpal_sprites.c from the indexed PNG artwork.

The four timer faces keep the shared warm palette they were delivered with.
The vitality faces (hungry/sick) share a second 32-color palette of their own,
so the timer-face palette never changes.

Usage:
    python3 tools/gen_deskpal_sprites.py           # rewrite the .c file
    python3 tools/gen_deskpal_sprites.py --check   # fail if the file is stale

Requires Pillow (PIL).
"""
from __future__ import annotations

import argparse
import pathlib
import struct
import sys

from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
ASSETS = ROOT / "assets" / "deskpal"
OUT = ASSETS / "deskpal_sprites.c"
PAK_OUT = ASSETS / "spiffs_image" / "deskpal.pak"

SPRITE = 128
BG_SIZE = 240
PALETTE_LEN = 32
STORY_PALETTE_LEN = 64
TRANSPARENT = 0

# (C symbol, PNG name, palette group)
SPRITES = [
    ("deskpal_sprite_focus", "pet-v2/deskpal-pet-adult-focus-128.png", "yearring"),
    ("deskpal_sprite_break", "deskpal-char-break-128.png", "timer"),
    ("deskpal_sprite_complete", "deskpal-char-complete-128.png", "timer"),
    ("deskpal_sprite_standby", "deskpal-char-standby-128.png", "timer"),
    ("deskpal_sprite_hungry", "pet-v2/deskpal-pet-adult-hungry-128.png", "yearring"),
    ("deskpal_sprite_sick", "pet-v2/deskpal-pet-adult-sick-128.png", "yearring"),
    # Childhood default is the potted orange baby, not the emerald seedling.
    ("deskpal_sprite_baby", "pet-v2/deskpal-pet-baby-pot-idle-128.png", "timer"),
    ("deskpal_sprite_child", "pet-v2/deskpal-pet-child-happy-128.png", "story"),
    ("deskpal_sprite_teen", "pet-v2/deskpal-pet-teen-happy-128.png", "story"),
    ("deskpal_sprite_adult", "pet-v2/deskpal-pet-adult-happy-128.png", "story"),
    ("deskpal_sprite_action_feed", "pet-v2/deskpal-pet-adult-action-feed-128.png", "yearring"),
    ("deskpal_sprite_action_medicine", "pet-v2/deskpal-pet-adult-action-medicine-128.png", "yearring"),
    ("deskpal_sprite_action_play", "pet-v2/deskpal-pet-adult-action-play-128.png", "yearring"),
    ("deskpal_sprite_action_clean", "pet-v2/deskpal-pet-adult-action-clean-128.png", "yearring"),
    ("deskpal_sprite_sleep", "pet-v2/deskpal-pet-adult-sleep-face-128.png", "yearring"),
    ("deskpal_sprite_dirty", "pet-v2/deskpal-pet-adult-dirty-128.png", "yearring"),
    ("deskpal_sprite_overfed", "pet-v2/deskpal-pet-adult-overfed-128.png", "yearring"),
    ("deskpal_sprite_bored", "pet-v2/deskpal-pet-adult-bored-128.png", "yearring"),
    ("deskpal_sprite_energetic", "pet-v2/deskpal-pet-adult-energetic-128.png", "yearring"),
    ("deskpal_sprite_baby_blink", "pet-v2/deskpal-pet-baby-pot-blink-128.png", "timer"),
    ("deskpal_sprite_child_blink", "pet-v2/deskpal-pet-child-blink-128.png", "story"),
    ("deskpal_sprite_teen_blink", "pet-v2/deskpal-pet-teen-blink-128.png", "story"),
    ("deskpal_sprite_adult_blink", "pet-v2/deskpal-pet-adult-blink-128.png", "story"),
    ("deskpal_sprite_sleep_2", "pet-v2/deskpal-pet-adult-sleep-face-2-128.png", "yearring"),
    ("deskpal_sprite_action_feed_2", "pet-v2/deskpal-pet-adult-action-feed-2-128.png", "yearring"),
    ("deskpal_sprite_action_play_2", "pet-v2/deskpal-pet-adult-action-play-2-128.png", "yearring"),
    ("deskpal_sprite_action_clean_2", "pet-v2/deskpal-pet-adult-action-clean-2-128.png", "yearring"),
    ("deskpal_sprite_focus_blink", "pet-v2/deskpal-pet-adult-focus-blink-128.png", "yearring"),
    ("deskpal_sprite_action_medicine_2", "pet-v2/deskpal-pet-adult-action-medicine-2-128.png", "yearring"),
    ("deskpal_sprite_hungry_2", "pet-v2/deskpal-pet-adult-hungry-2-128.png", "yearring"),
    ("deskpal_sprite_sick_2", "pet-v2/deskpal-pet-adult-sick-2-128.png", "yearring"),
    ("deskpal_sprite_bored_2", "pet-v2/deskpal-pet-adult-bored-2-128.png", "yearring"),
    ("deskpal_sprite_energetic_2", "pet-v2/deskpal-pet-adult-energetic-2-128.png", "yearring"),
    ("deskpal_sprite_walk_left", "pet-v2/deskpal-pet-adult-walk-left-128.png", "yearring"),
    ("deskpal_sprite_walk_right", "pet-v2/deskpal-pet-adult-walk-right-128.png", "yearring"),
    ("deskpal_sprite_yawn", "pet-v2/deskpal-pet-adult-yawn-128.png", "yearring"),
    ("deskpal_sprite_peek", "pet-v2/deskpal-pet-adult-peek-128.png", "yearring"),
    ("deskpal_sprite_acc_glasses", "pet-v2/deskpal-acc-glasses-128.png", "timer"),
    ("deskpal_sprite_acc_chef", "pet-v2/deskpal-acc-chef-128.png", "timer"),
    ("deskpal_sprite_acc_nightcap", "pet-v2/deskpal-acc-nightcap-128.png", "timer"),
    ("deskpal_sprite_acc_bow", "pet-v2/deskpal-acc-bow-128.png", "timer"),
    ("deskpal_sprite_acc_crown", "pet-v2/deskpal-acc-crown-128.png", "timer"),
    ("deskpal_sprite_acc_shades", "pet-v2/deskpal-acc-shades-128.png", "timer"),
    ("deskpal_sprite_dirty_2", "pet-v2/deskpal-pet-adult-dirty-2-128.png", "yearring"),
    ("deskpal_sprite_overfed_2", "pet-v2/deskpal-pet-adult-overfed-2-128.png", "yearring"),
    ("deskpal_sprite_baby_curious", "pet-v2/deskpal-pet-baby-pot-curious-128.png", "timer"),
    ("deskpal_sprite_baby_happy2", "pet-v2/deskpal-pet-baby-pot-happy-128.png", "timer"),
    ("deskpal_sprite_gaze", "pet-v2/deskpal-pet-adult-gaze-128.png", "yearring"),
    ("deskpal_sprite_acc_umbrella", "pet-v2/deskpal-acc-leaf-umbrella-128.png", "story"),
    ("deskpal_sprite_eat_0", "pet-v2/eating/feed-eating-frame-0.png", "timer"),
    ("deskpal_sprite_eat_1", "pet-v2/eating/feed-eating-frame-1.png", "timer"),
    ("deskpal_sprite_eat_2", "pet-v2/eating/feed-eating-frame-2.png", "timer"),
    ("deskpal_sprite_eat_3", "pet-v2/eating/feed-eating-frame-3.png", "timer"),
]

# Child and teen loop frames. Adult uses the slots above, which point at
# deskpal-pet-adult-* (the unprefixed files in this drop are the adult
# year-ring and are not the child or teen source).
LOOP_STEMS = [
    "focus",
    "focus-blink",
    "hungry",
    "hungry-2",
    "sick",
    "sick-2",
    "gaze",
    "walk-left",
    "walk-right",
    "yawn",
    "peek",
    "energetic",
    "energetic-2",
    "sleep-face",
    "sleep-face-2",
    "bored",
    "bored-2",
    "dirty",
    "dirty-2",
    "overfed",
    "overfed-2",
    "action-feed",
    "action-feed-2",
    "action-medicine",
    "action-medicine-2",
    "action-play",
    "action-play-2",
    "action-clean",
    "action-clean-2",
]
for _stage in ("child", "teen"):
    for _stem in LOOP_STEMS:
        _symbol = "deskpal_sprite_" + _stage + "_" + _stem.replace("-", "_")
        _png = f"pet-v2/deskpal-pet-{_stage}-{_stem}-128.png"
        SPRITES.append((_symbol, _png, "yearring"))

GROUP_CODE = {"timer": 0, "vitality": 1, "story": 2, "yearring": 3}
_YEARRING_CACHE: tuple[list[int], dict[str, list[int]]] | None = None

# Small HUD icons & 32x32 windowsill/garden props use the same timer palette.
SMALL_ICONS = [
    ("deskpal_sick_pill", "pet-v2/deskpal-sick-pill-32.png", 32),
    ("deskpal_hungry_rice", "pet-v2/deskpal-hungry-rice-32.png", 32),
    ("deskpal_sleep_zzz", "pet-v2/deskpal-sleep-zzz-32.png", 32),
    ("deskpal_overfeed_warn", "pet-v2/deskpal-overfeed-warn-32.png", 32),
    ("deskpal_dirty_soap", "pet-v2/deskpal-dirty-soap-32.png", 32),
    ("deskpal_lonely_heart", "pet-v2/deskpal-lonely-heart-32.png", 32),
    ("deskpal_sill_bowl", "pet-v2/deskpal-sill-bowl-32.png", 32),
    ("deskpal_sill_ball", "pet-v2/deskpal-sill-ball-32.png", 32),
    ("deskpal_sill_candy", "pet-v2/deskpal-sill-candy-32.png", 32),
    ("deskpal_prop_books", "pet-v2/deskpal-prop-books-32.png", 32),
    ("deskpal_prop_teacup", "pet-v2/deskpal-prop-teacup-32.png", 32),
    ("deskpal_prop_daisy", "pet-v2/deskpal-prop-daisy-32.png", 32),
    ("deskpal_prop_lantern", "pet-v2/deskpal-prop-lantern-32.png", 32),
]

# 4 full-screen 240x240 64-color storybook backgrounds (packed in deskpal.pak v2).
BACKGROUNDS = [
    ("bg_baby",  "pet-v2/deskpal-bg-baby-240.png"),
    ("bg_child", "pet-v2/deskpal-bg-child-240.png"),
    ("bg_teen",  "pet-v2/deskpal-bg-teen-240.png"),
    ("bg_adult", "pet-v2/deskpal-bg-adult-240.png"),
]

# Palette source per group.
PALETTE_SOURCE = {
    "timer": "deskpal-char-focus-128.png",
    "vitality": "deskpal-vitality-sick-128.png",
    "story": "pet-v2/deskpal-pet-child-happy-128.png",
}


def rgb565(rgb: tuple[int, int, int]) -> int:
    r, g, b = rgb
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def load_palette(png: str, length: int = PALETTE_LEN, require_transparent: bool = True) -> list[int]:
    image = Image.open(ASSETS / png)
    if image.mode != "P":
        raise SystemExit(f"{png}: expected indexed PNG, got mode {image.mode}")
    raw = image.getpalette() or []
    palette = [rgb565(tuple(raw[i * 3 : i * 3 + 3])) for i in range(length)]
    if require_transparent and palette[TRANSPARENT] != 0:
        raise SystemExit(f"{png}: index {TRANSPARENT} must be transparent black")
    return palette


def sprite_enum(symbol: str) -> str:
    if not symbol.startswith("deskpal_"):
        raise SystemExit(f"unexpected sprite symbol {symbol}")
    return "DESKPAL_" + symbol[len("deskpal_") :].upper()


def yearring_pack() -> tuple[list[int], dict[str, list[int]]]:
    """Lossless RGB565 union palette for the stage year-ring loop frames."""
    global _YEARRING_CACHE
    if _YEARRING_CACHE is not None:
        return _YEARRING_CACHE
    pngs = [png for _, png, group in SPRITES if group == "yearring"]
    colors: set[int] = set()
    loaded: dict[str, tuple[list[int], list[int]]] = {}
    for png in pngs:
        image = Image.open(ASSETS / png)
        if image.mode != "P" or image.size != (SPRITE, SPRITE):
            raise SystemExit(f"{png}: expected a {SPRITE}x{SPRITE} indexed PNG")
        if image.info.get("transparency") != TRANSPARENT:
            raise SystemExit(f"{png}: transparency index must be {TRANSPARENT}")
        raw = image.getpalette() or []
        if hasattr(image, "get_flattened_data"):
            indices = list(image.get_flattened_data())
        else:
            indices = list(image.getdata())
        rgb565_of = [rgb565(tuple(raw[i * 3 : i * 3 + 3])) for i in range(256)]
        for value in set(indices):
            if value != TRANSPARENT:
                colors.add(rgb565_of[value])
        loaded[png] = (indices, rgb565_of)
    ordered = [0] + sorted(color for color in colors if color != 0)
    if len(ordered) > STORY_PALETTE_LEN:
        raise SystemExit(f"year-ring palette needs {len(ordered)} entries")
    index_of = {color: i for i, color in enumerate(ordered)}
    palette = ordered + [0] * (STORY_PALETTE_LEN - len(ordered))
    remapped: dict[str, list[int]] = {}
    for png, (indices, rgb565_of) in loaded.items():
        out: list[int] = []
        for value in indices:
            if value == TRANSPARENT:
                out.append(TRANSPARENT)
            else:
                out.append(index_of[rgb565_of[value]])
        remapped[png] = out
    _YEARRING_CACHE = (palette, remapped)
    return _YEARRING_CACHE


def load_indices(png: str, size: int = SPRITE, require_transparent: bool = True) -> list[int]:
    image = Image.open(ASSETS / png)
    if image.mode != "P" or image.size != (size, size):
        raise SystemExit(f"{png}: expected a {size}x{size} indexed PNG")
    if require_transparent and image.info.get("transparency") != TRANSPARENT:
        raise SystemExit(f"{png}: transparency index must be {TRANSPARENT}")
    if hasattr(image, "get_flattened_data"):
        return list(image.get_flattened_data())
    return list(image.getdata())


def format_palette(name: str, palette: list[int]) -> str:
    values = ", ".join(f"0x{value:04X}" for value in palette)
    return f"const uint16_t {name}[{len(palette)}] = {{ {values} }};\n"


def format_sprite(name: str, indices: list[int], size: int = SPRITE) -> str:
    lines = [f"const uint8_t {name}[{size} * {size}] = {{"]
    for start in range(0, len(indices), 16):
        chunk = ", ".join(str(value) for value in indices[start : start + 16])
        lines.append(f"    {chunk},")
    lines.append("};")
    return "\n".join(lines) + "\n"


def palette_entries(png: str, n: int) -> list[tuple[int, int, int]]:
    source = Image.open(ASSETS / png)
    raw = source.getpalette() or []
    out = []
    for i in range(n):
        chunk = raw[i * 3 : i * 3 + 3]
        out.append(tuple(chunk) if len(chunk) == 3 else (0, 0, 0))
    return out


def remap_to_palette(png: str, indices: list[int], target: list[int]) -> list[int]:
    n = len(target)
    src = palette_entries(png, n)
    tgt = [(((v >> 11) & 0x1F) << 3, ((v >> 5) & 0x3F) << 2, (v & 0x1F) << 3)
           for v in target]
    mapping = []
    for i in range(n):
        if i == TRANSPARENT:
            mapping.append(TRANSPARENT)
            continue
        best = min(range(n),
                   key=lambda j: sum((src[i][k] - tgt[j][k]) ** 2 for k in range(3)))
        mapping.append(best)
    return [mapping[i] for i in indices]


def render() -> str:
    timer_palette = load_palette(PALETTE_SOURCE["timer"])
    vitality_palette = load_palette(PALETTE_SOURCE["vitality"])
    story_palette = load_palette(PALETTE_SOURCE["story"], STORY_PALETTE_LEN, True)
    yearring_palette, yearring_indices = yearring_pack()

    total = SPRITE * SPRITE

    parts = ['#include "deskpal_sprites.h"\n\n']
    parts.append(format_palette("deskpal_palette", timer_palette))
    parts.append("\n")
    parts.append(format_palette("deskpal_vitality_palette", vitality_palette))
    parts.append("\n")
    parts.append(format_palette("deskpal_story_palette", story_palette))
    parts.append("\n")
    parts.append(format_palette("deskpal_yearring_palette", yearring_palette))
    parts.append("\n")

    for name, png, group in SPRITES:
        if group == "yearring":
            indices = yearring_indices[png]
        else:
            indices = load_indices(png)
        if len(indices) != total:
            raise SystemExit(f"{png}: wrong pixel count {len(indices)}")
        if group == "yearring":
            pass
        elif group == "vitality":
            source = Image.open(ASSETS / png)
            raw = source.getpalette() or []
            colors = [tuple(raw[i * 3 : i * 3 + 3]) for i in range(PALETTE_LEN)]
            if [rgb565(color) for color in colors] != vitality_palette:
                raise SystemExit(f"{png}: palette differs from {PALETTE_SOURCE['vitality']}")
        elif group == "story":
            source = Image.open(ASSETS / png)
            raw = source.getpalette() or []
            colors = [tuple(raw[i * 3 : i * 3 + 3]) for i in range(STORY_PALETTE_LEN)]
            if [rgb565(color) for color in colors] != story_palette:
                raise SystemExit(f"{png}: palette differs from {PALETTE_SOURCE['story']}")
        else:
            colors = palette_entries(png, PALETTE_LEN)
            if [rgb565(color) for color in colors] != timer_palette:
                indices = remap_to_palette(png, indices, timer_palette)
        parts.append(format_sprite(name, indices))
        parts.append("\n")

    for name, png, size in SMALL_ICONS:
        indices = load_indices(png, size)
        source = Image.open(ASSETS / png)
        raw = source.getpalette() or []
        colors = [tuple(raw[i * 3 : i * 3 + 3]) for i in range(PALETTE_LEN)]
        if [rgb565(color) for color in colors] != timer_palette:
            raise SystemExit(f"{png}: palette differs from {PALETTE_SOURCE['timer']}")
        parts.append(format_sprite(name, indices, size))
        parts.append("\n")

    data_cases = []
    palette_cases = {"vitality": [], "story": [], "yearring": []}
    for name, _, group in SPRITES:
        enum_id = sprite_enum(name)
        data_cases.append(f"    case {enum_id}:\n        return {name};\n")
        if group in palette_cases:
            palette_cases[group].append(f"    case {enum_id}:\n")
    palette_body = []
    for group, var in (
        ("vitality", "deskpal_vitality_palette"),
        ("story", "deskpal_story_palette"),
        ("yearring", "deskpal_yearring_palette"),
    ):
        if palette_cases[group]:
            palette_body.extend(palette_cases[group])
            palette_body.append(f"        return {var};\n")
    parts.append(
        "const uint8_t *deskpal_sprite_data(deskpal_sprite_id_t id)\n"
        "{\n"
        "    switch (id) {\n"
        + "".join(data_cases)
        + "    default:\n"
        "        return deskpal_sprite_focus;\n"
        "    }\n"
        "}\n"
        "\n"
        "const uint16_t *deskpal_sprite_palette(deskpal_sprite_id_t id)\n"
        "{\n"
        "    switch (id) {\n"
        + "".join(palette_body)
        + "    default:\n"
        "        return deskpal_palette;\n"
        "    }\n"
        "}\n"
        "\n"
        "int deskpal_sprite_palette_len(deskpal_sprite_id_t id)\n"
        "{\n"
        "    const uint16_t *palette = deskpal_sprite_palette(id);\n"
        "    if (palette == deskpal_story_palette || palette == deskpal_yearring_palette)\n"
        "        return DESKPAL_STORY_PALETTE_LEN;\n"
        "    return DESKPAL_PALETTE_LEN;\n"
        "}\n"
        "\n"
        "const uint8_t *deskpal_badge_data(deskpal_badge_id_t id)\n"
        "{\n"
        "    switch (id) {\n"
        "    case DESKPAL_BADGE_SICK_PILL:\n"
        "        return deskpal_sick_pill;\n"
        "    case DESKPAL_BADGE_HUNGRY_RICE:\n"
        "        return deskpal_hungry_rice;\n"
        "    case DESKPAL_BADGE_SLEEP_ZZZ:\n"
        "        return deskpal_sleep_zzz;\n"
        "    case DESKPAL_BADGE_OVERFEED_WARN:\n"
        "        return deskpal_overfeed_warn;\n"
        "    case DESKPAL_BADGE_DIRTY_SOAP:\n"
        "        return deskpal_dirty_soap;\n"
        "    case DESKPAL_BADGE_LONELY_HEART:\n"
        "        return deskpal_lonely_heart;\n"
        "    case DESKPAL_BADGE_SILL_BOWL:\n"
        "        return deskpal_sill_bowl;\n"
        "    case DESKPAL_BADGE_SILL_BALL:\n"
        "        return deskpal_sill_ball;\n"
        "    case DESKPAL_BADGE_SILL_CANDY:\n"
        "        return deskpal_sill_candy;\n"
        "    case DESKPAL_BADGE_PROP_BOOKS:\n"
        "        return deskpal_prop_books;\n"
        "    case DESKPAL_BADGE_PROP_TEACUP:\n"
        "        return deskpal_prop_teacup;\n"
        "    case DESKPAL_BADGE_PROP_DAISY:\n"
        "        return deskpal_prop_daisy;\n"
        "    case DESKPAL_BADGE_PROP_LANTERN:\n"
        "        return deskpal_prop_lantern;\n"
        "    default:\n"
        "        return deskpal_sick_pill;\n"
        "    }\n"
        "}\n"
        "\n"
        "const uint16_t *deskpal_badge_palette(void)\n"
        "{\n"
        "    return deskpal_palette;\n"
        "}\n"
        "\n"
        "const uint8_t *deskpal_bg_data(deskpal_bg_id_t id) { (void)id; return 0; }\n"
        "const uint16_t *deskpal_bg_palette(deskpal_bg_id_t id) { (void)id; return 0; }\n"
    )
    # The historical hand-written switch used to follow. It is generated above.
    parts.append(
        "\n"
    )
    return "".join(parts)



def render_pak() -> bytes:
    """Pack palettes, group bytes, sprites, badges, and backgrounds into deskpal.pak v3."""
    timer_palette = load_palette(PALETTE_SOURCE["timer"])
    vitality_palette = load_palette(PALETTE_SOURCE["vitality"])
    story_palette = load_palette(PALETTE_SOURCE["story"], STORY_PALETTE_LEN, True)
    yearring_palette, yearring_indices = yearring_pack()
    buf = bytearray()
    # Header: magic "DPK3", version=3, sprite_count, badge_count, bg_count.
    buf += struct.pack("<4sIIII", b"DPK3", 3, len(SPRITES), len(SMALL_ICONS), len(BACKGROUNDS))
    buf += struct.pack(f"<{PALETTE_LEN}H", *timer_palette)
    buf += struct.pack(f"<{PALETTE_LEN}H", *vitality_palette)
    buf += struct.pack(f"<{STORY_PALETTE_LEN}H", *story_palette)
    buf += struct.pack(f"<{STORY_PALETTE_LEN}H", *yearring_palette)
    for _, png in BACKGROUNDS:
        bg_pal = load_palette(png, STORY_PALETTE_LEN, False)
        buf += struct.pack(f"<{STORY_PALETTE_LEN}H", *bg_pal)
    buf += bytes(GROUP_CODE[group] for _, _, group in SPRITES)
    for _, png, group in SPRITES:
        if group == "yearring":
            buf += bytes(yearring_indices[png])
        else:
            buf += bytes(load_indices(png, SPRITE))
    for _, png, size in SMALL_ICONS:
        buf += bytes(load_indices(png, size))
    for _, png in BACKGROUNDS:
        buf += bytes(load_indices(png, BG_SIZE, require_transparent=False))
    return bytes(buf)


def stamp_index0_transparency(png: str) -> bool:
    """Declare index 0 transparent without changing palette entries or pixels."""
    path = ASSETS / png
    image = Image.open(path)
    if image.mode != "P":
        raise SystemExit(f"{png}: expected indexed PNG")
    raw = image.getpalette() or []
    if tuple(raw[0:3]) != (0, 0, 0):
        raise SystemExit(f"{png}: index 0 must be black before it can be transparent")
    if image.info.get("transparency") == TRANSPARENT:
        return False
    before = list(image.get_flattened_data()) if hasattr(image, "get_flattened_data") else list(image.getdata())
    image.save(path, transparency=TRANSPARENT)
    after_img = Image.open(path)
    after = list(after_img.get_flattened_data()) if hasattr(after_img, "get_flattened_data") else list(after_img.getdata())
    if after != before or (after_img.getpalette() or [])[: len(raw)] != raw:
        raise SystemExit(f"{png}: transparency stamp changed pixels or palette")
    if after_img.info.get("transparency") != TRANSPARENT:
        raise SystemExit(f"{png}: failed to set transparency index {TRANSPARENT}")
    return True


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()

    stamped = []
    for _, png, _ in SPRITES:
        if stamp_index0_transparency(png):
            stamped.append(png)
    for _, png, _ in SMALL_ICONS:
        if stamp_index0_transparency(png):
            stamped.append(png)
    if stamped:
        print("stamped index-0 transparency:")
        for png in stamped:
            print(f"  {png}")

    generated = render()
    pak = render_pak()
    if args.check:
        if OUT.read_text() != generated:
            print(f"stale: {OUT.relative_to(ROOT)}", file=sys.stderr)
            return 1
        if not PAK_OUT.exists() or PAK_OUT.read_bytes() != pak:
            print(f"stale: {PAK_OUT.relative_to(ROOT)}", file=sys.stderr)
            return 1
        print("deskpal_sprites.c is up to date")
        return 0
    OUT.write_text(generated)
    PAK_OUT.parent.mkdir(parents=True, exist_ok=True)
    PAK_OUT.write_bytes(pak)
    print(f"wrote {OUT.relative_to(ROOT)} and {PAK_OUT.relative_to(ROOT)} ({len(pak)} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
