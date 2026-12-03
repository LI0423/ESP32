#!/usr/bin/env python3
"""Pak slots must match sprite enum ids, and the olive-leaf eat frames stay out."""
from __future__ import annotations

import hashlib
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import gen_deskpal_sprites as gen  # noqa: E402

EAT_PNGS = [
    "pet-v2/eating/feed-eating-frame-0.png",
    "pet-v2/eating/feed-eating-frame-1.png",
    "pet-v2/eating/feed-eating-frame-2.png",
    "pet-v2/eating/feed-eating-frame-3.png",
]


def sprite_enum_ids() -> list[str]:
    text = (ROOT / "assets" / "deskpal" / "deskpal_sprites.h").read_text()
    start = text.index("typedef enum {\n    DESKPAL_SPRITE_FOCUS")
    end = text.index("} deskpal_sprite_id_t;")
    ids = []
    for line in text[start:end].splitlines():
        line = line.strip().rstrip(",")
        if not line.startswith("DESKPAL_SPRITE_") or line == "DESKPAL_SPRITE_COUNT":
            continue
        name = line.split()[0]
        if "=" in name:
            name = name.split("=")[0]
        ids.append(name)
    return ids


def load_pak_sprites(blob: bytes) -> tuple[int, list[bytes]]:
    magic, ver, sprite_count, _badge_count, bg_count = struct.unpack_from("<4sIIII", blob, 0)
    if magic != b"DPK3" or ver != 3:
        raise SystemExit(f"unexpected pak header {magic!r} v{ver}")
    off = 20
    off += (32 + 32 + 64 + 64) * 2
    off += bg_count * 64 * 2
    off += sprite_count
    sprites = []
    stride = 128 * 128
    for _ in range(sprite_count):
        sprites.append(blob[off : off + stride])
        off += stride
    return sprite_count, sprites


def generated_bytes(png: str, group: str, yearring: dict[str, list[int]]) -> bytes:
    if group == "yearring":
        return bytes(yearring[png])
    return bytes(gen.load_indices(png, 128))


def main() -> int:
    ids = sprite_enum_ids()
    packed = [(gen.sprite_enum(name), png, group) for name, png, group in gen.SPRITES]
    if [item[0] for item in packed] != ids:
        print("pak/enum order mismatch", file=sys.stderr)
        for index, (enum_id, png, _group) in enumerate(packed):
            if index >= len(ids) or ids[index] != enum_id:
                print(f"  generator[{index}] {enum_id} <- {png}", file=sys.stderr)
                if index < len(ids):
                    print(f"  enum[{index}] {ids[index]}", file=sys.stderr)
                break
        return 1
    for enum_id, png, _group in packed:
        if "EAT_" in enum_id or "/eating/" in png:
            print(f"olive-leaf frame still packed: {enum_id} {png}", file=sys.stderr)
            return 1

    yearring_palette, yearring_indices = gen.yearring_pack()
    if yearring_palette[0] != 0:
        print("year-ring palette index 0 is not transparent black", file=sys.stderr)
        return 1

    pak = gen.PAK_OUT.read_bytes()
    sprite_count, sprites = load_pak_sprites(pak)
    if sprite_count != len(packed):
        print(f"pak sprite count {sprite_count} != {len(packed)}", file=sys.stderr)
        return 1
    for index, (enum_id, png, group) in enumerate(packed):
        want = generated_bytes(png, group, yearring_indices)
        if sprites[index] != want:
            print(f"pak slot {index} {enum_id} does not match {png}", file=sys.stderr)
            return 1
        image = __import__("PIL").Image.open(gen.ASSETS / png)
        if image.info.get("transparency") != 0:
            print(f"{png}: index 0 is not the transparency index", file=sys.stderr)
            return 1

    eat_blobs = {bytes(gen.load_indices(png, 128)) for png in EAT_PNGS}
    for index, blob in enumerate(sprites):
        if blob in eat_blobs:
            print(f"pak slot {index} is an olive-leaf eat frame", file=sys.stderr)
            return 1

    feed = {enum_id: png for enum_id, png, _group in packed}
    expected = {
        "DESKPAL_SPRITE_ACTION_FEED": "pet-v2/deskpal-pet-adult-action-feed-128.png",
        "DESKPAL_SPRITE_ACTION_FEED_2": "pet-v2/deskpal-pet-adult-action-feed-2-128.png",
        "DESKPAL_SPRITE_CHILD_ACTION_FEED": "pet-v2/deskpal-pet-child-action-feed-128.png",
        "DESKPAL_SPRITE_CHILD_ACTION_FEED_2": "pet-v2/deskpal-pet-child-action-feed-2-128.png",
        "DESKPAL_SPRITE_TEEN_ACTION_FEED": "pet-v2/deskpal-pet-teen-action-feed-128.png",
        "DESKPAL_SPRITE_TEEN_ACTION_FEED_2": "pet-v2/deskpal-pet-teen-action-feed-2-128.png",
    }
    for enum_id, png in expected.items():
        if feed.get(enum_id) != png:
            print(f"{enum_id} maps to {feed.get(enum_id)}, want {png}", file=sys.stderr)
            return 1

    digest = hashlib.sha256(pak).hexdigest()
    print(f"deskpal.pak sha256 {digest}")
    print("deskpal pak index tests passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
