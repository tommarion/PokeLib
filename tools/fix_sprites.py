#!/usr/bin/env python3
"""
fix_sprites.py — Re-encode specific sprites that fail to load on LVGL.

Opens each problem PNG and re-saves it using Pillow's PNG writer at the
original 64x64 size in palette mode. Pillow produces cleaner, more
standard-compliant output than the original encoder which LVGL's LODEPNG
should handle reliably.

Usage:
    python tools/fix_sprites.py \
        --input  Z:/path/to/poke-scraper/data/sprites \
        --output Z:/path/to/output_folder
"""

import argparse
import sys
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    print("ERROR: Pillow not installed. Run:  pip install Pillow")
    sys.exit(1)

# Known-failing sprite dex numbers — update this list as more are discovered.
PROBLEM_SPRITES = [3, 6, 9, 105, 141, 142, 143, 147, 148]

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--input",  "-i", required=True, help="Source sprites folder")
    ap.add_argument("--output", "-o", required=True, help="Output folder for fixed sprites")
    args = ap.parse_args()

    in_dir  = Path(args.input)
    out_dir = Path(args.output)
    out_dir.mkdir(parents=True, exist_ok=True)

    if not in_dir.is_dir():
        print(f"ERROR: input folder not found: {in_dir}")
        sys.exit(1)

    ok = 0
    for i in PROBLEM_SPRITES:
        src = in_dir / f"{i:03d}.png"
        dst = out_dir / f"{i:03d}.png"
        if not src.exists():
            print(f"  #{i:03d}: MISSING in source folder")
            continue
        try:
            img = Image.open(src)
            # Composite onto white, save as 24-bit RGB PNG (no palette, no alpha).
            # RGB is the simplest format for LVGL's LODEPNG to decode reliably.
            bg = Image.new("RGB", img.size, (255, 255, 255))
            bg.paste(img.convert("RGBA"), mask=img.convert("RGBA").split()[3])
            bg.save(dst, format="PNG", optimize=False)
            print(f"  #{i:03d}: {src.stat().st_size}B -> {dst.stat().st_size}B  ({img.size} palette->RGB)")
            ok += 1
        except Exception as ex:
            print(f"  #{i:03d}: ERROR: {ex}")

    print(f"\nDone: {ok}/{len(PROBLEM_SPRITES)} re-encoded.")
    print(f"Copy these files to /apps/PokeLib/games/firered/sprites/ on the SD card.")

if __name__ == "__main__":
    main()
