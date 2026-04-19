"""
tools/gen_moves_dat.py

Reads  Z:/Documents/python/poke-scraper/moves.json
Writes Z:/Documents/Arduino/PokeLib/tools/moves.dat  (copy to SD: /apps/PokeLib/data/moves.dat)

Binary format — 4 bytes per move, indexed by move ID (entry 0 unused):
  byte 0: PokeType enum value (0xFF = unknown)
  byte 1: power      (0 = status or variable)
  byte 2: accuracy   (0 = always hits)
  byte 3: pp

The file is loaded entirely into RAM at startup by DataLoader::loadMoveData().
At ~350 moves × 4 bytes = ~1.4 KB it is negligible.
"""

import json
import struct
import os
from pathlib import Path

MOVES_JSON = Path("Z:/Documents/python/poke-scraper/moves.json")
OUT_DAT    = Path(__file__).parent / "moves.dat"

# Must match PokeType enum order in PokemonData.h
TYPE_MAP = {
    "normal":   0,
    "fire":     1,
    "water":    2,
    "electric": 3,
    "grass":    4,
    "ice":      5,
    "fighting": 6,
    "poison":   7,
    "ground":   8,
    "flying":   9,
    "psychic":  10,
    "bug":      11,
    "rock":     12,
    "ghost":    13,
    "dragon":   14,
    "steel":    15,
    "dark":     16,
    "fairy":    17,
}
UNKNOWN_TYPE = 0xFF

with open(MOVES_JSON, encoding="utf-8") as f:
    moves = json.load(f)

max_id = max(int(k) for k in moves)
print(f"Max move ID: {max_id}  ({len(moves)} entries)")

# Allocate entry 0 (unused) through max_id inclusive
entries = max_id + 1
data = bytearray(entries * 4)  # zero-filled

unmatched_types = set()

for id_str, m in moves.items():
    mid = int(id_str)
    offset = mid * 4

    type_str = m.get("type", "").lower()
    type_byte = TYPE_MAP.get(type_str, UNKNOWN_TYPE)
    if type_byte == UNKNOWN_TYPE:
        unmatched_types.add(type_str)

    power    = min(m.get("power")    or 0, 255)
    accuracy = min(m.get("accuracy") or 0, 255)
    pp       = min(m.get("pp")       or 0, 255)

    struct.pack_into("BBBB", data, offset, type_byte, power, accuracy, pp)

OUT_DAT.write_bytes(data)
print(f"Written {len(data)} bytes ({entries} entries) → {OUT_DAT}")
print(f"Copy to SD: /apps/PokeLib/games/firered/moves.dat")

if unmatched_types:
    print(f"\nUnknown types (add to TYPE_MAP or PokemonData.h): {sorted(unmatched_types)}")
else:
    print("\nAll types matched.")
