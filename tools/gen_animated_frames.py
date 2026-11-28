#!/usr/bin/env python3
"""Generate friendly daily growth faces, natural blink frames, and action frame-2s.

Preserves 100% of each sprite's exact body silhouette, 32-color deskpal_palette,
and dithered orange shading so multi-frame playback has zero body jitter.
"""
from __future__ import annotations

import pathlib
from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
ASSETS = ROOT / "assets" / "deskpal"
OUT = ASSETS / "pet-v2"

# Exact deskpal_palette indices
CREAM = 1      # #F5D07F bright sparkle / highlight
GOLD = 2       # #C4A044 warm gold sparkle
BLUSH = 3      # #EE873D bright warm blush
SKIN_M = 5     # #DE6B26 mid orange
DARK2 = 30     # #411804 dark brown
OUTLINE = 31   # #311705 deepest dark brown


def clean_face_region(img: Image.Image, box: tuple[int, int, int, int]) -> Image.Image:
    """Inpaint dark/bright face features inside box using nearby clean orange skin pixels."""
    out = img.copy()
    px = out.load()
    x0, y0, x1, y1 = box
    # Collect pixels that look like face features (dark eyes/brows/mouth or bright eye shines)
    feature = set()
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            v = px[x, y]
            if v in (1, 2, 4, 8, 25, 26, 27, 28, 29, 30, 31):
                feature.add((x, y))
    # Dilate by 1px to catch any dark-orange anti-ring around eyes
    dilated = set(feature)
    for x, y in feature:
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                nx, ny = x + dx, y + dy
                if x0 <= nx <= x1 and y0 <= ny <= y1 and px[nx, ny] >= 20:
                    dilated.add((nx, ny))
    # Replace each feature pixel with nearest clean orange pixel (sampling vertically first to keep gradient)
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            if (x, y) not in dilated:
                continue
            found = None
            for dist in range(1, 20):
                for dx, dy in ((0, -dist), (0, dist), (-dist, 0), (dist, 0),
                               (-dist, -dist), (dist, -dist), (-dist, dist), (dist, dist)):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < 128 and 0 <= ny < 128 and (nx, ny) not in dilated:
                        v = px[nx, ny]
                        if 5 <= v <= 19:  # clean warm orange skin range
                            found = v
                            break
                if found is not None:
                    break
            px[x, y] = found if found is not None else SKIN_M
    return out


def draw_rect(px, x0: int, y0: int, w: int, h: int, col: int) -> None:
    for y in range(y0, y0 + h):
        for x in range(x0, x0 + w):
            if 0 <= x < 128 and 0 <= y < 128:
                px[x, y] = col


def draw_friendly_face(
    base: Image.Image,
    cx: int,
    eye_y: int,
    eye_dx: int,
    mouth_y: int,
    scale: int,
    blink: bool,
    happy_arc: bool = False,
) -> Image.Image:
    """Draw cute round glossy eyes (or soft blink/happy arcs) + gentle smile + blush."""
    img = base.copy()
    px = img.load()
    s = scale  # 2 for baby/child/teen/adult

    for side in (-1, 1):
        ex = cx + side * eye_dx
        if blink:
            # Gentle closed curved eye: ︶
            draw_rect(px, ex - 3 * s, eye_y, 2 * s, s, OUTLINE)
            draw_rect(px, ex - 1 * s, eye_y + s, 3 * s, s, OUTLINE)
            draw_rect(px, ex + 2 * s, eye_y, 2 * s, s, OUTLINE)
        elif happy_arc:
            # Joyful ^ ^ arch eye
            draw_rect(px, ex - 3 * s, eye_y + s, 2 * s, s, OUTLINE)
            draw_rect(px, ex - 1 * s, eye_y, 3 * s, s, OUTLINE)
            draw_rect(px, ex + 2 * s, eye_y + s, 2 * s, s, OUTLINE)
        else:
            # Cute round glossy dark-brown eye (4s x 4s with rounded corners)
            draw_rect(px, ex - s, eye_y - 2 * s, 3 * s, 4 * s, OUTLINE)
            draw_rect(px, ex - 2 * s, eye_y - s, 5 * s, 2 * s, OUTLINE)
            # Soft warm-brown lower iris tint
            draw_rect(px, ex - s, eye_y + s, 2 * s, s, DARK2)
            # Crisp cream-gold specular highlight in top-left of eye
            draw_rect(px, ex - s, eye_y - s, s, s, CREAM)

        # Rosy warm cheek blush under outer edge of each eye
        bx = ex + side * (2 * s)
        by = eye_y + 3 * s
        draw_rect(px, bx - s, by, 2 * s, s, BLUSH)
        draw_rect(px, bx, by, s, s, CREAM)

    # Gentle cute curved smile
    draw_rect(px, cx - 2 * s, mouth_y, s, s, OUTLINE)
    draw_rect(px, cx - s, mouth_y + s, 3 * s, s, OUTLINE)
    draw_rect(px, cx + 2 * s, mouth_y, s, s, OUTLINE)
    return img


def make_sleep_2() -> Image.Image:
    """Frame 2 for sleep: cute tiny open snoring 'o' mouth."""
    img = Image.open(OUT / "deskpal-sleep-face-128.png").convert("P")
    px = img.load()
    # Clean the tiny flat mouth line around x=57..68, y=88..93
    img = clean_face_region(img, (55, 87, 70, 95))
    px = img.load()
    # Draw cute tiny round 'o' mouth (6x6) with warm highlight
    draw_rect(px, 60, 88, 4, 6, OUTLINE)
    draw_rect(px, 59, 89, 6, 4, OUTLINE)
    draw_rect(px, 61, 89, 2, 2, DARK2)
    return img


def make_feed_2() -> Image.Image:
    """Frame 2 for feed: happy chewing ^ ^ eyes + closed smiling mouth."""
    img = Image.open(OUT / "deskpal-pet-action-feed-grok-128.png").convert("P")
    px = img.load()
    # Clean stray stray dark pixels near bottom-right (y > 110) if any
    for y in range(112, 128):
        for x in range(70, 120):
            if px[x, y] != 0:
                px[x, y] = 0
    # Soften eyes to happy ^ ^ chewing expression
    cleaned = clean_face_region(img, (40, 62, 84, 80))
    cpx = cleaned.load()
    for ex in (50, 74):
        draw_rect(cpx, ex - 6, 70, 4, 2, OUTLINE)
        draw_rect(cpx, ex - 2, 68, 6, 2, OUTLINE)
        draw_rect(cpx, ex + 4, 70, 4, 2, OUTLINE)
    return cleaned


def make_clean_2() -> Image.Image:
    """Frame 2 for clean: joyful ^ ^ smiling eyes + twinkling sparkles."""
    img = Image.open(OUT / "deskpal-pet-action-clean-grok-128.png").convert("P")
    cleaned = clean_face_region(img, (38, 62, 90, 90))
    cpx = cleaned.load()
    # Joyful ^ ^ eyes
    for ex in (52, 76):
        draw_rect(cpx, ex - 5, 76, 3, 2, OUTLINE)
        draw_rect(cpx, ex - 2, 74, 5, 2, OUTLINE)
        draw_rect(cpx, ex + 3, 76, 3, 2, OUTLINE)
    # Cute smile
    draw_rect(cpx, 59, 83, 2, 2, OUTLINE)
    draw_rect(cpx, 61, 85, 6, 2, OUTLINE)
    draw_rect(cpx, 67, 83, 2, 2, OUTLINE)
    # Extra cream sparkles around the bubbles
    for sx, sy in ((22, 52), (104, 48), (20, 94), (106, 92)):
        draw_rect(cpx, sx - 3, sy, 7, 1, CREAM)
        draw_rect(cpx, sx, sy - 3, 1, 7, CREAM)
    return cleaned


def make_play_2() -> Image.Image:
    """Frame 2 for play: joyful ^ ^ eyes + gold sparkle around the ball."""
    img = Image.open(OUT / "deskpal-pet-action-play-grok-128.png").convert("P")
    cleaned = clean_face_region(img, (38, 55, 90, 80))
    cpx = cleaned.load()
    for ex in (53, 74):
        draw_rect(cpx, ex - 5, 68, 3, 2, OUTLINE)
        draw_rect(cpx, ex - 2, 66, 5, 2, OUTLINE)
        draw_rect(cpx, ex + 3, 68, 3, 2, OUTLINE)
    # Sparkles near ball & upper-left
    for sx, sy in ((26, 84), (44, 96), (98, 44)):
        draw_rect(cpx, sx - 3, sy, 7, 1, CREAM)
        draw_rect(cpx, sx, sy - 3, 1, 7, CREAM)
    return cleaned


def clean_vitality_region(img: Image.Image, box: tuple[int, int, int, int]) -> Image.Image:
    """Inpaint dark/drool/sweat pixels in vitality palette using clean orange skin (5..20)."""
    out = img.copy()
    px = out.load()
    x0, y0, x1, y1 = box
    skin = {5, 6, 9, 10, 11, 12, 17, 18, 19, 20}
    target = {(x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1) if px[x, y] not in skin and px[x, y] != 0}
    for x, y in target:
        found = None
        for dist in range(1, 18):
            for dx, dy in ((0, -dist), (0, dist), (-dist, 0), (dist, 0)):
                nx, ny = x + dx, y + dy
                if 0 <= nx < 128 and 0 <= ny < 128 and (nx, ny) not in target and px[nx, ny] in skin:
                    found = px[nx, ny]
                    break
            if found is not None:
                break
        px[x, y] = found if found is not None else 9
    return out


def make_focus_blink() -> Image.Image:
    """Natural blink frame for focus mode: keeps determined brows, closes eyes cleanly."""
    img = Image.open(ASSETS / "deskpal-char-focus-128.png").convert("P")
    cleaned = clean_face_region(img, (38, 72, 86, 86))
    px = cleaned.load()
    for ex in (46, 76):
        draw_rect(px, ex - 6, 77, 12, 2, OUTLINE)
        draw_rect(px, ex - 4, 79, 8, 2, OUTLINE)
    return cleaned


def make_medicine_2() -> Image.Image:
    """Frame 2 for medicine: relieved blinking smile + healing sparkles above bottle."""
    img = Image.open(OUT / "deskpal-pet-action-medicine-grok-128.png").convert("P")
    cleaned = clean_face_region(img, (40, 65, 92, 92))
    px = cleaned.load()
    for ex in (56, 80):
        draw_rect(px, ex - 5, 76, 3, 2, OUTLINE)
        draw_rect(px, ex - 2, 74, 5, 2, OUTLINE)
        draw_rect(px, ex + 3, 76, 3, 2, OUTLINE)
    draw_rect(px, 64, 85, 2, 2, OUTLINE)
    draw_rect(px, 66, 87, 5, 2, OUTLINE)
    draw_rect(px, 71, 85, 2, 2, OUTLINE)
    for sx, sy in ((22, 54), (34, 42), (96, 48)):
        draw_rect(px, sx - 3, sy, 7, 1, CREAM)
        draw_rect(px, sx, sy - 3, 1, 7, CREAM)
    return cleaned


def make_hungry_2() -> Image.Image:
    """Frame 2 for hungry (vitality palette): drool drips down 3px + gentle sad squint."""
    img = Image.open(ASSETS / "deskpal-vitality-hungry-128.png").convert("P")
    # Save drool drop patch around x=63..71, y=91..101 before cleaning
    src_px = img.load()
    drool = [(x, y, src_px[x, y]) for y in range(92, 102) for x in range(63, 71) if src_px[x, y] in (1, 2, 3, 4, 30, 31)]
    out = clean_vitality_region(img, (63, 93, 71, 102))
    px = out.load()
    for x, y, v in drool:
        if y + 3 < 120:
            px[x, y + 3] = v
    # Slightly squint the sad eyes by lowering top eyelid 2px
    for ex in (44, 76):
        draw_rect(px, ex - 5, 74, 10, 2, 9)
        draw_rect(px, ex - 5, 76, 10, 2, 31)
    return out


def make_sick_2() -> Image.Image:
    """Frame 2 for sick (vitality palette): sweat drop slides down 3px + tears shimmer."""
    img = Image.open(ASSETS / "deskpal-vitality-sick-128.png").convert("P")
    src_px = img.load()
    sweat = [(x, y, src_px[x, y]) for y in range(58, 72) for x in range(81, 90) if src_px[x, y] in (1, 2, 4, 7, 8, 28, 30, 31)]
    out = clean_vitality_region(img, (81, 58, 90, 72))
    px = out.load()
    for x, y, v in sweat:
        if y + 3 < 115:
            px[x, y + 3] = v
    # Shimmer tears under eyes
    for tx, ty in ((38, 86), (78, 86)):
        draw_rect(px, tx, ty, 3, 2, 1)
    return out


def make_bored_2() -> Image.Image:
    """Frame 2 for bored: sigh puff floats up 3px + pupils glance slightly right."""
    img = Image.open(OUT / "deskpal-pet-bored-128.png").convert("P")
    src_px = img.load()
    # Lift sigh puff in top-right (x=101..124, y=28..58) up by 4px without touching ear
    puff = [(x, y, src_px[x, y]) for y in range(28, 58) for x in range(101, 124) if src_px[x, y] != 0]
    out = img.copy()
    px = out.load()
    for x, y, _ in puff:
        px[x, y] = 0
    for x, y, v in puff:
        if y - 4 >= 4:
            px[x, y - 4] = v
    # Subtle glance shift inside the eye whites (x=42..86, y=74..85)
    for y in range(74, 84):
        for x in range(84, 42, -1):
            if src_px[x, y] in (1, 2) and src_px[x - 2, y] in (30, 31):
                px[x, y] = src_px[x - 2, y]
                px[x - 2, y] = src_px[x, y]
    return out


def make_energetic_2() -> Image.Image:
    """Frame 2 for energetic: alternating bright sparkles around the smiling tangerine."""
    img = Image.open(OUT / "deskpal-pet-energetic-128.png").convert("P")
    out = img.copy()
    px = out.load()
    for sx, sy in ((22, 42), (104, 34), (16, 98), (110, 92)):
        draw_rect(px, sx - 4, sy, 9, 1, CREAM)
        draw_rect(px, sx, sy - 4, 1, 9, CREAM)
        draw_rect(px, sx - 1, sy - 1, 3, 3, GOLD)
    return out


def clean_feed_1_stray_line() -> None:
    """Remove stray dark pixel artifact near bottom-right of feed frame 1."""
    path = OUT / "deskpal-pet-action-feed-grok-128.png"
    img = Image.open(path).convert("P")
    px = img.load()
    changed = False
    for y in range(112, 128):
        for x in range(70, 120):
            if px[x, y] != 0:
                px[x, y] = 0
                changed = True
    if changed:
        img.save(path, transparency=0)


def main() -> None:
    clean_feed_1_stray_line()
    # (stage, src_png, clean_box, cx, eye_y, eye_dx, mouth_y, scale)
    stages = [
        ("baby",  "deskpal-pet-baby-grok-128.png",  (40, 72, 86, 104), 63, 84, 11, 93, 2),
        ("child", "deskpal-pet-child-grok-128.png", (38, 70, 88, 100), 63, 82, 12, 91, 2),
        ("teen",  "deskpal-pet-teen-grok-128.png",  (36, 65, 90, 96),  63, 79, 13, 88, 2),
        ("adult", "deskpal-pet-adult-grok-128.png", (34, 62, 92, 95),  63, 77, 15, 86, 2),
    ]

    preview_items: list[tuple[str, Image.Image]] = []

    for stage, src_name, box, cx, ey, edx, my, sc in stages:
        src = Image.open(OUT / src_name).convert("P")
        clean_body = clean_face_region(src, box)
        happy = draw_friendly_face(clean_body, cx, ey, edx, my, sc, blink=False)
        blink = draw_friendly_face(clean_body, cx, ey, edx, my, sc, blink=True)

        happy_path = OUT / f"deskpal-pet-{stage}-happy-128.png"
        blink_path = OUT / f"deskpal-pet-{stage}-blink-128.png"
        happy.save(happy_path, transparency=0)
        blink.save(blink_path, transparency=0)
        preview_items.append((f"{stage.upper()} HAPPY", happy))
        preview_items.append((f"{stage.upper()} BLINK", blink))

    sleep2 = make_sleep_2()
    feed2 = make_feed_2()
    clean2 = make_clean_2()
    play2 = make_play_2()

    sleep2.save(OUT / "deskpal-sleep-face-2-128.png", transparency=0)
    feed2.save(OUT / "deskpal-pet-action-feed-2-128.png", transparency=0)
    clean2.save(OUT / "deskpal-pet-action-clean-2-128.png", transparency=0)
    play2.save(OUT / "deskpal-pet-action-play-2-128.png", transparency=0)

    preview_items.extend([
        ("SLEEP F2", sleep2),
        ("FEED F2", feed2),
        ("CLEAN F2", clean2),
        ("PLAY F2", play2),
    ])

    # Render 4x3 contact sheet on warm sage Companion backdrop
    cols, rows = 4, 3
    cell = 160
    label_h = 24
    pad = 12
    sheet = Image.new("RGB", (cols * cell + (cols + 1) * pad, rows * (cell + label_h) + (rows + 1) * pad), (18, 22, 30))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default(size=12)
    bg = (66, 113, 90)

    for idx, (label, sp) in enumerate(preview_items):
        c, r = idx % cols, idx // cols
        x = pad + c * (cell + pad)
        y = pad + r * (cell + label_h + pad)
        card = Image.new("RGBA", (cell, cell), (*bg, 255))
        card.alpha_composite(sp.convert("RGBA"), ((cell - 128) // 2, (cell - 128) // 2))
        sheet.paste(card.convert("RGB"), (x, y))
        draw.text((x + 4, y + cell + 5), label, fill=(245, 224, 190), font=font)

    sheet_path = OUT / "deskpal-animations-preview.png"
    sheet.save(sheet_path)

    # Generate the 6 extra polish animation frames
    extra_frames = [
        ("FOCUS BLINK",   ASSETS / "deskpal-char-focus-blink-128.png",        make_focus_blink()),
        ("MEDICINE F2",   OUT / "deskpal-pet-action-medicine-2-128.png",      make_medicine_2()),
        ("HUNGRY F2",     ASSETS / "deskpal-vitality-hungry-2-128.png",       make_hungry_2()),
        ("SICK F2",       ASSETS / "deskpal-vitality-sick-2-128.png",         make_sick_2()),
        ("BORED F2",      OUT / "deskpal-pet-bored-2-128.png",                make_bored_2()),
        ("ENERGETIC F2",  OUT / "deskpal-pet-energetic-2-128.png",            make_energetic_2()),
    ]
    ecols, erows = 3, 2
    esheet = Image.new("RGB", (ecols * cell + (ecols + 1) * pad, erows * (cell + label_h) + (erows + 1) * pad), (18, 22, 30))
    edraw = ImageDraw.Draw(esheet)
    for idx, (label, path, sp) in enumerate(extra_frames):
        sp.save(path, transparency=0)
        c, r = idx % ecols, idx // ecols
        x = pad + c * (cell + pad)
        y = pad + r * (cell + label_h + pad)
        card = Image.new("RGBA", (cell, cell), (*bg, 255))
        card.alpha_composite(sp.convert("RGBA"), ((cell - 128) // 2, (cell - 128) // 2))
        esheet.paste(card.convert("RGB"), (x, y))
        edraw.text((x + 4, y + cell + 5), label, fill=(245, 224, 190), font=font)
    epreview = OUT / "deskpal-animations-extra-preview.png"
    esheet.save(epreview)
    print(f"wrote {len(preview_items)} base + {len(extra_frames)} extra frames and {epreview}")


if __name__ == "__main__":
    main()
