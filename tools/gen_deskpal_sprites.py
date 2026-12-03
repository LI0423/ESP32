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
    ("deskpal_sprite_focus", "deskpal-char-focus-128.png", "timer"),
    ("deskpal_sprite_break", "deskpal-char-break-128.png", "timer"),
    ("deskpal_sprite_complete", "deskpal-char-complete-128.png", "timer"),
    ("deskpal_sprite_standby", "deskpal-char-standby-128.png", "timer"),
    ("deskpal_sprite_hungry", "deskpal-vitality-hungry-128.png", "vitality"),
    ("deskpal_sprite_sick", "deskpal-vitality-sick-128.png", "vitality"),
    # Childhood default is the potted orange baby, not the emerald seedling.
    ("deskpal_sprite_baby", "pet-v2/deskpal-pet-baby-pot-idle-128.png", "timer"),
    ("deskpal_sprite_child", "pet-v2/deskpal-pet-child-happy-128.png", "story"),
    ("deskpal_sprite_teen", "pet-v2/deskpal-pet-teen-happy-128.png", "story"),
    ("deskpal_sprite_adult", "pet-v2/deskpal-pet-adult-happy-128.png", "story"),
    ("deskpal_sprite_action_feed", "pet-v2/deskpal-pet-action-feed-grok-128.png", "timer"),
    ("deskpal_sprite_action_medicine", "pet-v2/deskpal-pet-action-medicine-grok-128.png", "timer"),
    ("deskpal_sprite_action_play", "pet-v2/deskpal-pet-action-play-grok-128.png", "timer"),
    ("deskpal_sprite_action_clean", "pet-v2/deskpal-pet-action-clean-grok-128.png", "timer"),
    ("deskpal_sprite_sleep", "pet-v2/deskpal-sleep-face-128.png", "timer"),
    ("deskpal_sprite_dirty", "pet-v2/deskpal-pet-dirty-128.png", "timer"),
    ("deskpal_sprite_overfed", "pet-v2/deskpal-pet-overfed-128.png", "timer"),
    ("deskpal_sprite_bored", "pet-v2/deskpal-pet-bored-128.png", "timer"),
    ("deskpal_sprite_energetic", "pet-v2/deskpal-pet-energetic-128.png", "timer"),
    ("deskpal_sprite_baby_blink", "pet-v2/deskpal-pet-baby-pot-blink-128.png", "timer"),
    ("deskpal_sprite_child_blink", "pet-v2/deskpal-pet-child-blink-128.png", "story"),
    ("deskpal_sprite_teen_blink", "pet-v2/deskpal-pet-teen-blink-128.png", "story"),
    ("deskpal_sprite_adult_blink", "pet-v2/deskpal-pet-adult-blink-128.png", "story"),
    ("deskpal_sprite_sleep_2", "pet-v2/deskpal-sleep-face-2-128.png", "timer"),
    ("deskpal_sprite_action_feed_2", "pet-v2/deskpal-pet-action-feed-2-128.png", "timer"),
    ("deskpal_sprite_action_play_2", "pet-v2/deskpal-pet-action-play-2-128.png", "timer"),
    ("deskpal_sprite_action_clean_2", "pet-v2/deskpal-pet-action-clean-2-128.png", "timer"),
    ("deskpal_sprite_focus_blink", "deskpal-char-focus-blink-128.png", "timer"),
    ("deskpal_sprite_action_medicine_2", "pet-v2/deskpal-pet-action-medicine-2-128.png", "timer"),
    ("deskpal_sprite_hungry_2", "deskpal-vitality-hungry-2-128.png", "vitality"),
    ("deskpal_sprite_sick_2", "deskpal-vitality-sick-2-128.png", "vitality"),
    ("deskpal_sprite_bored_2", "pet-v2/deskpal-pet-bored-2-128.png", "timer"),
    ("deskpal_sprite_energetic_2", "pet-v2/deskpal-pet-energetic-2-128.png", "timer"),
    ("deskpal_sprite_walk_left", "pet-v2/deskpal-pet-walk-left-128.png", "timer"),
    ("deskpal_sprite_walk_right", "pet-v2/deskpal-pet-walk-right-128.png", "timer"),
    ("deskpal_sprite_yawn", "pet-v2/deskpal-pet-yawn-128.png", "timer"),
    ("deskpal_sprite_peek", "pet-v2/deskpal-pet-peek-128.png", "timer"),
    ("deskpal_sprite_acc_glasses", "pet-v2/deskpal-acc-glasses-128.png", "timer"),
    ("deskpal_sprite_acc_chef", "pet-v2/deskpal-acc-chef-128.png", "timer"),
    ("deskpal_sprite_acc_nightcap", "pet-v2/deskpal-acc-nightcap-128.png", "timer"),
    ("deskpal_sprite_acc_bow", "pet-v2/deskpal-acc-bow-128.png", "timer"),
    ("deskpal_sprite_acc_crown", "pet-v2/deskpal-acc-crown-128.png", "timer"),
    ("deskpal_sprite_acc_shades", "pet-v2/deskpal-acc-shades-128.png", "timer"),
    ("deskpal_sprite_dirty_2", "pet-v2/deskpal-pet-dirty-2-128.png", "timer"),
    ("deskpal_sprite_overfed_2", "pet-v2/deskpal-pet-overfed-2-128.png", "timer"),
    ("deskpal_sprite_baby_curious", "pet-v2/deskpal-pet-baby-pot-curious-128.png", "timer"),
    ("deskpal_sprite_baby_happy2", "pet-v2/deskpal-pet-baby-pot-happy-128.png", "timer"),
    ("deskpal_sprite_gaze", "pet-v2/deskpal-pet-gaze-128.png", "timer"),
    ("deskpal_sprite_acc_umbrella", "pet-v2/deskpal-acc-leaf-umbrella-128.png", "story"),
]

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


def render() -> str:
    timer_palette = load_palette(PALETTE_SOURCE["timer"])
    vitality_palette = load_palette(PALETTE_SOURCE["vitality"])
    story_palette = load_palette(PALETTE_SOURCE["story"], STORY_PALETTE_LEN, True)

    total = SPRITE * SPRITE

    parts = ['#include "deskpal_sprites.h"\n\n']
    parts.append(format_palette("deskpal_palette", timer_palette))
    parts.append("\n")
    parts.append(format_palette("deskpal_vitality_palette", vitality_palette))
    parts.append("\n")
    parts.append(format_palette("deskpal_story_palette", story_palette))
    parts.append("\n")

    for name, png, group in SPRITES:
        indices = load_indices(png)
        if len(indices) != total:
            raise SystemExit(f"{png}: wrong pixel count {len(indices)}")
        if group == "vitality":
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
            source = Image.open(ASSETS / png)
            raw = source.getpalette() or []
            colors = [tuple(raw[i * 3 : i * 3 + 3]) for i in range(PALETTE_LEN)]
            if [rgb565(color) for color in colors] != timer_palette:
                raise SystemExit(f"{png}: palette differs from {PALETTE_SOURCE['timer']}")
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

    parts.append(
        "const uint8_t *deskpal_sprite_data(deskpal_sprite_id_t id)\n"
        "{\n"
        "    switch (id) {\n"
        "    case DESKPAL_SPRITE_FOCUS:\n"
        "        return deskpal_sprite_focus;\n"
        "    case DESKPAL_SPRITE_BREAK:\n"
        "        return deskpal_sprite_break;\n"
        "    case DESKPAL_SPRITE_COMPLETE:\n"
        "        return deskpal_sprite_complete;\n"
        "    case DESKPAL_SPRITE_STANDBY:\n"
        "        return deskpal_sprite_standby;\n"
        "    case DESKPAL_SPRITE_HUNGRY:\n"
        "        return deskpal_sprite_hungry;\n"
        "    case DESKPAL_SPRITE_SICK:\n"
        "        return deskpal_sprite_sick;\n"
        "    case DESKPAL_SPRITE_BABY:\n"
        "        return deskpal_sprite_baby;\n"
        "    case DESKPAL_SPRITE_CHILD:\n"
        "        return deskpal_sprite_child;\n"
        "    case DESKPAL_SPRITE_TEEN:\n"
        "        return deskpal_sprite_teen;\n"
        "    case DESKPAL_SPRITE_ADULT:\n"
        "        return deskpal_sprite_adult;\n"
        "    case DESKPAL_SPRITE_ACTION_FEED:\n"
        "        return deskpal_sprite_action_feed;\n"
        "    case DESKPAL_SPRITE_ACTION_MEDICINE:\n"
        "        return deskpal_sprite_action_medicine;\n"
        "    case DESKPAL_SPRITE_ACTION_PLAY:\n"
        "        return deskpal_sprite_action_play;\n"
        "    case DESKPAL_SPRITE_ACTION_CLEAN:\n"
        "        return deskpal_sprite_action_clean;\n"
        "    case DESKPAL_SPRITE_SLEEP:\n"
        "        return deskpal_sprite_sleep;\n"
        "    case DESKPAL_SPRITE_DIRTY:\n"
        "        return deskpal_sprite_dirty;\n"
        "    case DESKPAL_SPRITE_OVERFED:\n"
        "        return deskpal_sprite_overfed;\n"
        "    case DESKPAL_SPRITE_BORED:\n"
        "        return deskpal_sprite_bored;\n"
        "    case DESKPAL_SPRITE_ENERGETIC:\n"
        "        return deskpal_sprite_energetic;\n"
        "    case DESKPAL_SPRITE_BABY_BLINK:\n"
        "        return deskpal_sprite_baby_blink;\n"
        "    case DESKPAL_SPRITE_CHILD_BLINK:\n"
        "        return deskpal_sprite_child_blink;\n"
        "    case DESKPAL_SPRITE_TEEN_BLINK:\n"
        "        return deskpal_sprite_teen_blink;\n"
        "    case DESKPAL_SPRITE_ADULT_BLINK:\n"
        "        return deskpal_sprite_adult_blink;\n"
        "    case DESKPAL_SPRITE_SLEEP_2:\n"
        "        return deskpal_sprite_sleep_2;\n"
        "    case DESKPAL_SPRITE_ACTION_FEED_2:\n"
        "        return deskpal_sprite_action_feed_2;\n"
        "    case DESKPAL_SPRITE_ACTION_PLAY_2:\n"
        "        return deskpal_sprite_action_play_2;\n"
        "    case DESKPAL_SPRITE_ACTION_CLEAN_2:\n"
        "        return deskpal_sprite_action_clean_2;\n"
        "    case DESKPAL_SPRITE_FOCUS_BLINK:\n"
        "        return deskpal_sprite_focus_blink;\n"
        "    case DESKPAL_SPRITE_ACTION_MEDICINE_2:\n"
        "        return deskpal_sprite_action_medicine_2;\n"
        "    case DESKPAL_SPRITE_HUNGRY_2:\n"
        "        return deskpal_sprite_hungry_2;\n"
        "    case DESKPAL_SPRITE_SICK_2:\n"
        "        return deskpal_sprite_sick_2;\n"
        "    case DESKPAL_SPRITE_BORED_2:\n"
        "        return deskpal_sprite_bored_2;\n"
        "    case DESKPAL_SPRITE_ENERGETIC_2:\n"
        "        return deskpal_sprite_energetic_2;\n"
        "    case DESKPAL_SPRITE_WALK_LEFT:\n"
        "        return deskpal_sprite_walk_left;\n"
        "    case DESKPAL_SPRITE_WALK_RIGHT:\n"
        "        return deskpal_sprite_walk_right;\n"
        "    case DESKPAL_SPRITE_YAWN:\n"
        "        return deskpal_sprite_yawn;\n"
        "    case DESKPAL_SPRITE_PEEK:\n"
        "        return deskpal_sprite_peek;\n"
        "    case DESKPAL_SPRITE_ACC_GLASSES:\n"
        "        return deskpal_sprite_acc_glasses;\n"
        "    case DESKPAL_SPRITE_ACC_CHEF:\n"
        "        return deskpal_sprite_acc_chef;\n"
        "    case DESKPAL_SPRITE_ACC_NIGHTCAP:\n"
        "        return deskpal_sprite_acc_nightcap;\n"
        "    case DESKPAL_SPRITE_ACC_BOW:\n"
        "        return deskpal_sprite_acc_bow;\n"
        "    case DESKPAL_SPRITE_ACC_CROWN:\n"
        "        return deskpal_sprite_acc_crown;\n"
        "    case DESKPAL_SPRITE_ACC_SHADES:\n"
        "        return deskpal_sprite_acc_shades;\n"
        "    case DESKPAL_SPRITE_DIRTY_2:\n"
        "        return deskpal_sprite_dirty_2;\n"
        "    case DESKPAL_SPRITE_OVERFED_2:\n"
        "        return deskpal_sprite_overfed_2;\n"
        "    case DESKPAL_SPRITE_BABY_CURIOUS:\n"
        "        return deskpal_sprite_baby_curious;\n"
        "    case DESKPAL_SPRITE_BABY_HAPPY2:\n"
        "        return deskpal_sprite_baby_happy2;\n"
        "    case DESKPAL_SPRITE_GAZE:\n"
        "        return deskpal_sprite_gaze;\n"
        "    case DESKPAL_SPRITE_ACC_UMBRELLA:\n"
        "        return deskpal_sprite_acc_umbrella;\n"
        "    default:\n"
        "        return deskpal_sprite_focus;\n"
        "    }\n"
        "}\n"
        "\n"
        "const uint16_t *deskpal_sprite_palette(deskpal_sprite_id_t id)\n"
        "{\n"
        "    switch (id) {\n"
        "    case DESKPAL_SPRITE_HUNGRY:\n"
        "    case DESKPAL_SPRITE_SICK:\n"
        "    case DESKPAL_SPRITE_HUNGRY_2:\n"
        "    case DESKPAL_SPRITE_SICK_2:\n"
        "        return deskpal_vitality_palette;\n"
        "    case DESKPAL_SPRITE_CHILD:\n"
        "    case DESKPAL_SPRITE_TEEN:\n"
        "    case DESKPAL_SPRITE_ADULT:\n"
        "    case DESKPAL_SPRITE_CHILD_BLINK:\n"
        "    case DESKPAL_SPRITE_TEEN_BLINK:\n"
        "    case DESKPAL_SPRITE_ADULT_BLINK:\n"
        "    case DESKPAL_SPRITE_ACC_UMBRELLA:\n"
        "        return deskpal_story_palette;\n"
        "    default:\n"
        "        return deskpal_palette;\n"
        "    }\n"
        "}\n"
        "\n"
        "int deskpal_sprite_palette_len(deskpal_sprite_id_t id)\n"
        "{\n"
        "    return deskpal_sprite_palette(id) == deskpal_story_palette\n"
        "               ? DESKPAL_STORY_PALETTE_LEN\n"
        "               : DESKPAL_PALETTE_LEN;\n"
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
    return "".join(parts)


def render_pak() -> bytes:
    """Pack all palettes, 128x128 sprites, 32x32 badges/props, and 240x240 BGs into deskpal.pak v2."""
    timer_palette = load_palette(PALETTE_SOURCE["timer"])
    vitality_palette = load_palette(PALETTE_SOURCE["vitality"])
    story_palette = load_palette(PALETTE_SOURCE["story"], STORY_PALETTE_LEN, True)
    buf = bytearray()
    # Header: magic "DPK2", version=2, sprite_count, badge_count, bg_count (little-endian)
    buf += struct.pack("<4sIIII", b"DPK2", 2, len(SPRITES), len(SMALL_ICONS), len(BACKGROUNDS))
    buf += struct.pack(f"<{PALETTE_LEN}H", *timer_palette)
    buf += struct.pack(f"<{PALETTE_LEN}H", *vitality_palette)
    buf += struct.pack(f"<{STORY_PALETTE_LEN}H", *story_palette)
    for _, png in BACKGROUNDS:
        bg_pal = load_palette(png, STORY_PALETTE_LEN, False)
        buf += struct.pack(f"<{STORY_PALETTE_LEN}H", *bg_pal)
    for _, png, _ in SPRITES:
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
