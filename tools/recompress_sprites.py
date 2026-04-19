#!/usr/bin/env python3
"""
recompress_sprites.py — Recompress only the IDAT chunk of problem sprites.

Keeps pixels, palette, and tRNS identical; only the zlib compression stream
changes. This targets LODEPNG bugs triggered by specific deflate patterns
without altering any image data.

Usage:
    python tools/recompress_sprites.py \
        --input  Z:/path/to/poke-scraper/data/sprites \
        --output Z:/path/to/output_folder
"""

import argparse, struct, zlib
from pathlib import Path

PROBLEM_SPRITES = [3, 6, 9, 105, 141, 142, 143, 147, 148]


def read_png_chunks(path):
    chunks = []
    with open(path, "rb") as f:
        sig = f.read(8)
        assert sig == b'\x89PNG\r\n\x1a\n', "Not a PNG"
        while True:
            hdr = f.read(8)
            if len(hdr) < 8:
                break
            length = struct.unpack(">I", hdr[:4])[0]
            ctype  = hdr[4:8]
            data   = f.read(length)
            crc    = f.read(4)
            chunks.append((ctype, data))
            if ctype == b'IEND':
                break
    return sig, chunks


def write_png_chunks(path, sig, chunks):
    with open(path, "wb") as f:
        f.write(sig)
        for ctype, data in chunks:
            f.write(struct.pack(">I", len(data)))
            f.write(ctype)
            f.write(data)
            crc = zlib.crc32(ctype + data) & 0xFFFFFFFF
            f.write(struct.pack(">I", crc))


def recompress_idat(chunks):
    """Decompress all IDAT data, recompress with default zlib settings."""
    raw_idat = b"".join(data for ctype, data in chunks if ctype == b'IDAT')
    decompressed = zlib.decompress(raw_idat)
    # Use level=6 (default), wbits=15 (standard zlib), strategy=Z_DEFAULT_STRATEGY
    recompressed = zlib.compress(decompressed, level=6)

    new_chunks = []
    idat_written = False
    for ctype, data in chunks:
        if ctype == b'IDAT':
            if not idat_written:
                new_chunks.append((b'IDAT', recompressed))
                idat_written = True
            # Skip any additional IDAT chunks (merge into one)
        else:
            new_chunks.append((ctype, data))
    return new_chunks


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--input",  "-i", required=True)
    ap.add_argument("--output", "-o", required=True)
    args = ap.parse_args()

    in_dir  = Path(args.input)
    out_dir = Path(args.output)
    out_dir.mkdir(parents=True, exist_ok=True)

    ok = 0
    for i in PROBLEM_SPRITES:
        src = in_dir  / f"{i:03d}.png"
        dst = out_dir / f"{i:03d}.png"
        if not src.exists():
            print(f"  #{i:03d}: MISSING")
            continue
        try:
            sig, chunks = read_png_chunks(src)
            new_chunks  = recompress_idat(chunks)
            write_png_chunks(dst, sig, new_chunks)
            old_sz = src.stat().st_size
            new_sz = dst.stat().st_size
            print(f"  #{i:03d}: {old_sz}B -> {new_sz}B  (pixel-identical, IDAT recompressed)")
            ok += 1
        except Exception as e:
            print(f"  #{i:03d}: ERROR: {e}")

    print(f"\nDone: {ok}/{len(PROBLEM_SPRITES)}")
    print(f"Copy output files to /apps/PokeLib/games/firered/sprites/ on the SD card.")


if __name__ == "__main__":
    main()
