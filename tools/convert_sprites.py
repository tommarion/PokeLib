#!/usr/bin/env python3
"""
convert_sprites.py — Batch resize 151 Gen 1 Pokémon sprite PNGs to 56×56
for the PokeLib SD card app.

Usage:
    python convert_sprites.py --input <sprites_dir> --output <output_dir>

    <sprites_dir>  folder containing PNG files named 001.png … 151.png
                   (or 1.png … 151.png — the script tries both)
    <output_dir>   where to write 001.png … 151.png  (created if absent)
                   Copy the entire folder to /apps/PokeLib/sprites/ on the SD card.

Requirements:
    pip install Pillow

Output format:
    Standard PNG files, 56×56 pixels, RGBA (transparency preserved).
    LVGL loads these at runtime via lv_fs_stdio + LV_USE_LODEPNG.
    No manual RGB565 conversion needed.
"""

import argparse
import sys
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    print("ERROR: Pillow not installed. Run:  pip install Pillow")
    sys.exit(1)

TARGET_W = 56
TARGET_H = 56


def convert_sprite(src: Path, dst: Path) -> None:
    # Preserve transparency (RGBA) for cleaner sprites on the red background.
    img = Image.open(src).convert("RGBA").resize(
        (TARGET_W, TARGET_H), Image.NEAREST
    )
    img.save(dst, format="PNG", optimize=False)


def main() -> None:
    ap = argparse.ArgumentParser(description="PNG sprite resizer for PokeLib")
    ap.add_argument("--input",  "-i", required=True, help="Folder of source PNGs")
    ap.add_argument("--output", "-o", required=True, help="Folder for output PNGs")
    args = ap.parse_args()

    in_dir  = Path(args.input)
    out_dir = Path(args.output)
    out_dir.mkdir(parents=True, exist_ok=True)

    if not in_dir.is_dir():
        print(f"ERROR: input folder not found: {in_dir}")
        sys.exit(1)

    ok = 0
    missing = []
    for i in range(1, 152):
        # Try zero-padded first, then bare number
        src = in_dir / f"{i:03d}.png"
        if not src.exists():
            src = in_dir / f"{i}.png"
        if not src.exists():
            missing.append(i)
            continue

        dst = out_dir / f"{i:03d}.png"
        try:
            convert_sprite(src, dst)
            ok += 1
            print(f"  #{i:03d}  {src.name} -> {dst.name}  ({TARGET_W}x{TARGET_H} px, {dst.stat().st_size} B)")
        except Exception as exc:
            print(f"  #{i:03d}  ERROR: {exc}")

    print(f"\nDone: {ok} converted, {len(missing)} missing.")
    if missing:
        print(f"Missing: {missing}")
    print(f"\nCopy {out_dir}/ to /apps/PokeLib/games/firered/sprites/ on the SD card.")


if __name__ == "__main__":
    main()
