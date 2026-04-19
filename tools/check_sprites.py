#!/usr/bin/env python3
"""
check_sprites.py — Report PNG properties for all sprites in a folder.
Flags any files that differ from the majority (size, mode, bit depth).

Usage:
    python tools/check_sprites.py --dir <path_to_sprites_folder>
"""

import argparse
import sys
from pathlib import Path
from collections import Counter

try:
    from PIL import Image
except ImportError:
    print("ERROR: Pillow not installed. Run:  pip install Pillow")
    sys.exit(1)

HIGHLIGHT = [3, 6, 9]   # dex numbers known to fail on device

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dir", "-d", required=True, help="Folder of sprite PNGs")
    args = ap.parse_args()

    folder = Path(args.dir)
    if not folder.is_dir():
        print(f"ERROR: not a directory: {folder}")
        sys.exit(1)

    results = []
    for i in range(1, 152):
        p = folder / f"{i:03d}.png"
        if not p.exists():
            results.append((i, None, None, None, None))
            continue
        try:
            img = Image.open(p)
            results.append((i, img.size, img.mode, img.info.get("bits", "?"), p.stat().st_size))
        except Exception as ex:
            results.append((i, f"ERROR: {ex}", None, None, None))

    # Find majority size/mode
    sizes = Counter(r[1] for r in results if r[1] and isinstance(r[1], tuple))
    modes = Counter(r[2] for r in results if r[2])
    majority_size = sizes.most_common(1)[0][0] if sizes else None
    majority_mode = modes.most_common(1)[0][0] if modes else None

    print(f"{'#':<5} {'size':<12} {'mode':<8} {'bytes':<8}  {'note'}")
    print("-" * 55)
    for (i, size, mode, bits, nbytes) in results:
        flag = ""
        if i in HIGHLIGHT:
            flag += " *** KNOWN BAD"
        if size is None:
            flag += " MISSING"
        elif isinstance(size, str):
            flag += f" {size}"
        else:
            if size != majority_size:
                flag += f" SIZE DIFFERS (majority={majority_size})"
            if mode != majority_mode:
                flag += f" MODE DIFFERS (majority={majority_mode})"
        if flag or i in HIGHLIGHT:
            print(f"{i:<5} {str(size):<12} {str(mode):<8} {str(nbytes):<8} {flag}")

    print()
    print(f"Majority size: {majority_size}, mode: {majority_mode}")
    print("Only differing/flagged entries shown above.")

if __name__ == "__main__":
    main()
