#!/usr/bin/env python3
"""
check_interlace.py — Check PNG interlace method for all sprites.

Reads the IHDR chunk directly from each PNG binary.
Interlace byte: 0=None, 1=Adam7 (LodePNG may reject Adam7).

Usage:
    python tools/check_interlace.py --dir <path_to_sprites_folder>
"""

import argparse
import struct
from pathlib import Path

PROBLEM_SPRITES = [3, 6, 9, 105, 141, 142, 143, 147, 148]

def read_ihdr(path):
    with open(path, "rb") as f:
        sig = f.read(8)
        if sig != b'\x89PNG\r\n\x1a\n':
            return None
        # First chunk should be IHDR
        length = struct.unpack(">I", f.read(4))[0]
        ctype  = f.read(4)
        data   = f.read(length)
        if ctype != b'IHDR' or length < 13:
            return None
        w, h         = struct.unpack(">II", data[0:8])
        bit_depth    = data[8]
        color_type   = data[9]
        compression  = data[10]
        filter_meth  = data[11]
        interlace    = data[12]
        return w, h, bit_depth, color_type, interlace

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dir", "-d", required=True, help="Folder of sprite PNGs")
    args = ap.parse_args()

    folder = Path(args.dir)
    if not folder.is_dir():
        print(f"ERROR: not a directory: {folder}")
        return

    interlaced = []
    non_interlaced = []

    print(f"{'#':<6} {'size':<10} {'mode':<6} {'interlace':<12} {'note'}")
    print("-" * 50)

    for i in range(1, 152):
        p = folder / f"{i:03d}.png"
        if not p.exists():
            continue
        result = read_ihdr(p)
        if result is None:
            print(f"{i:<6} {'?':<10} {'?':<6} {'?':<12} READ ERROR")
            continue
        w, h, bits, ct, interlace = result
        fsize = p.stat().st_size
        interlace_name = {0: "None", 1: "Adam7"}.get(interlace, f"Unknown({interlace})")
        flag = " *** PROBLEM" if i in PROBLEM_SPRITES else ""

        if interlace != 0 or i in PROBLEM_SPRITES:
            print(f"{i:<6} {fsize:<10} {bits:<6} {interlace_name:<12}{flag}")

        if interlace == 1:
            interlaced.append(i)
        else:
            non_interlaced.append(i)

    print()
    print(f"Interlaced (Adam7): {interlaced if interlaced else 'none'}")
    print(f"Non-interlaced:     {len(non_interlaced)} sprites")
    if interlaced:
        print()
        print("FINDING: Some sprites use Adam7 interlacing.")
        print("LodePNG in LVGL may reject or mishandle these.")
        print("Fix: re-encode with Pillow (saves as non-interlaced by default).")

if __name__ == "__main__":
    main()
