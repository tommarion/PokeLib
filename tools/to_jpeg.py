#!/usr/bin/env python3
"""
to_jpeg.py — Convert specific sprites from PNG to JPEG for LVGL compatibility testing.

Composites each sprite on a white background (removes alpha) and saves as JPEG.
LVGL's built-in JPEG decoder (TJpgDec) handles simpler decode paths than LodePNG.

Usage:
    python tools/to_jpeg.py \
        --input  Z:/path/to/sprites \
        --output Z:/path/to/output_folder \
        [--quality 90]

Copy output .jpg files to the sprites folder on the SD card.
"""

import argparse
import sys
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    print("ERROR: Pillow not installed. Run:  pip install Pillow")
    sys.exit(1)

# Default to the known-failing sprites; override with --all to convert all 151.
PROBLEM_SPRITES = [3, 6, 9, 105, 141, 142, 143, 147, 148]


def convert_to_jpeg(src: Path, dst: Path, quality: int, size: int) -> None:
    img = Image.open(src).convert("RGBA")
    if size and (img.width != size or img.height != size):
        img = img.resize((size, size), Image.NEAREST)
    bg = Image.new("RGB", img.size, (255, 255, 255))
    bg.paste(img, mask=img.split()[3])
    bg.save(dst, format="JPEG", quality=quality, optimize=False)


def main():
    ap = argparse.ArgumentParser(description="PNG -> JPEG sprite converter for LVGL testing")
    ap.add_argument("--input",   "-i", required=True, help="Source sprites folder")
    ap.add_argument("--output",  "-o", required=True, help="Output folder for JPEG files")
    ap.add_argument("--quality", "-q", type=int, default=90, help="JPEG quality 1-95 (default 90)")
    ap.add_argument("--size",    "-s", type=int, default=128, help="Output pixel size WxH (default 128 = 2x the 64x64 source, matching LVGL 2x scale)")
    ap.add_argument("--all",     action="store_true", help="Convert all 151 sprites, not just problem ones")
    args = ap.parse_args()

    in_dir  = Path(args.input)
    out_dir = Path(args.output)
    out_dir.mkdir(parents=True, exist_ok=True)

    if not in_dir.is_dir():
        print(f"ERROR: input folder not found: {in_dir}")
        sys.exit(1)

    targets = range(1, 152) if args.all else PROBLEM_SPRITES
    ok = 0
    for i in targets:
        src = in_dir / f"{i:03d}.png"
        dst = out_dir / f"{i:03d}.jpg"
        if not src.exists():
            print(f"  #{i:03d}: MISSING")
            continue
        try:
            convert_to_jpeg(src, dst, args.quality, args.size)
            sz = args.size if args.size else "native"
            print(f"  #{i:03d}: {src.stat().st_size}B PNG -> {dst.stat().st_size}B JPEG  (out={sz}x{sz} quality={args.quality})")
            ok += 1
        except Exception as ex:
            print(f"  #{i:03d}: ERROR: {ex}")

    print(f"\nDone: {ok} converted.")
    print(f"Copy .jpg files to the sprites folder on the SD card.")
    print(f"Then update the firmware to use .jpg extension instead of .png for testing.")


if __name__ == "__main__":
    main()
