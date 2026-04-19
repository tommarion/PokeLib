#!/usr/bin/env python3
"""
gen_data_files.py — Generate per-Pokémon binary .dat files for PokeLib.

Fetches FireRed/LeafGreen data from PokéAPI and writes one compact binary
file per Pokémon at <output_dir>/NNN.dat.  Copy the folder to
/apps/PokeLib/data/ on the SD card.

Usage:
    pip install requests
    python gen_data_files.py [--out <dir>] [--start N] [--end N]

The script caches API responses in .api_cache/ to avoid re-fetching on reruns.

Binary .dat format (read by src/DataLoader.cpp):
    8 bytes  uint64_t  tmHmMask   (little-endian)
    1 byte   uint8_t   evoCount
    1 byte   uint8_t   moveCount
    1 byte   uint8_t   locLen     (length INCLUDING null terminator; 1 = empty)
    locLen   char[]    locations  (null-terminated UTF-8)
    per evo (evoCount times):
      1 byte  uint8_t  method    (0=NONE 1=LEVEL 2=TRADE 3=TRADE_ITEM 4=STONE)
      1 byte  uint8_t  param     (level, or item ID — see EVO_ITEM_* in PokemonDetailData.h)
      1 byte  uint8_t  targetIdx (0-based Pokémon index)
      1 byte  uint8_t  noteLen   (byte count, NO null terminator)
      noteLen char[]   note
    per move (moveCount times):
      1 byte  uint8_t  level
      1 byte  uint8_t  nameLen   (byte count, NO null terminator)
      nameLen char[]   name
"""

import argparse
import json
import os
import struct
import time
from pathlib import Path

try:
    import requests
except ImportError:
    print("ERROR: requests not installed. Run:  pip install requests")
    raise SystemExit(1)

API_BASE  = "https://pokeapi.co/api/v2"
CACHE_DIR = Path(__file__).parent / ".api_cache"
CACHE_DIR.mkdir(exist_ok=True)

VG_LEARNSET  = "firered-leafgreen"
VG_LOCATION1 = "firered"
VG_LOCATION2 = "leafgreen"

# EvoMethod enum values (must match PokemonDetailData.h)
EVO_NONE       = 0
EVO_LEVEL      = 1
EVO_TRADE      = 2
EVO_TRADE_ITEM = 3
EVO_STONE      = 4

# Stone/item IDs (must match EVO_ITEM_* defines in PokemonDetailData.h)
STONE_IDS = {
    "fire-stone":    0,
    "water-stone":   1,
    "thunder-stone": 2,
    "leaf-stone":    3,
    "moon-stone":    4,
    "sun-stone":     5,
    "metal-coat":    6,
    "kings-rock":    7,
    "dragon-scale":  8,
    "upgrade":       9,
}

# FR/LG TM/HM move slugs (index 0=TM01 … index 49=TM50, index 50=HM01 … index 57=HM08)
FRLG_TM_MOVES = [
    "focus-punch","dragon-claw","water-pulse","calm-mind","roar",
    "toxic","hail","bulk-up","bullet-seed","hidden-power",
    "sunny-day","taunt","ice-beam","blizzard","hyper-beam",
    "light-screen","protect","rain-dance","giga-drain","safeguard",
    "frustration","solar-beam","iron-tail","thunderbolt","thunder",
    "earthquake","return","dig","psychic","shadow-ball",
    "brick-break","double-team","reflect","shock-wave","flamethrower",
    "sludge-bomb","sandstorm","fire-blast","rock-tomb","aerial-ace",
    "torment","facade","secret-power","rest","attract",
    "thief","steel-wing","skill-swap","snatch","overheat",
    # HM01-HM08
    "cut","fly","surf","strength","flash",
    "rock-smash","waterfall","dive",
]

# ── API helpers ────────────────────────────────────────────────────────────────

def fetch(url: str) -> dict:
    key = url.replace(API_BASE, "").replace("/", "_").strip("_") + ".json"
    cached = CACHE_DIR / key
    if cached.exists():
        return json.loads(cached.read_text())
    time.sleep(0.25)
    r = requests.get(url, timeout=15)
    r.raise_for_status()
    data = r.json()
    cached.write_text(json.dumps(data))
    return data


def fetch_pokemon(idx: int) -> dict:
    return fetch(f"{API_BASE}/pokemon/{idx}")


def fetch_species(idx: int) -> dict:
    return fetch(f"{API_BASE}/pokemon-species/{idx}")


def fetch_encounters(idx: int) -> list:
    return fetch(f"{API_BASE}/pokemon/{idx}/encounters")


# ── Data extraction ────────────────────────────────────────────────────────────

def get_level_moves(poke_data: dict) -> list:
    """Return [(level, name), …] for FR/LG level-up moves, sorted by level."""
    moves = []
    for entry in poke_data["moves"]:
        for vgd in entry["version_group_details"]:
            if (vgd["version_group"]["name"] == VG_LEARNSET and
                    vgd["move_learn_method"]["name"] == "level-up"):
                lvl  = vgd["level_learned_at"]
                name = entry["move"]["name"].replace("-", " ").title()
                moves.append((lvl, name))
    moves.sort(key=lambda x: (x[0], x[1]))
    return moves


def get_tm_mask(poke_data: dict) -> int:
    """Build 64-bit TM/HM bitmask from FR/LG machine compatibility."""
    learnable = set()
    for entry in poke_data["moves"]:
        for vgd in entry["version_group_details"]:
            if (vgd["version_group"]["name"] == VG_LEARNSET and
                    vgd["move_learn_method"]["name"] == "machine"):
                learnable.add(entry["move"]["name"])
    mask = 0
    for i, slug in enumerate(FRLG_TM_MOVES):
        if slug in learnable:
            if i < 50:
                mask |= 1 << i           # TM bit: 0-based from bit 0
            else:
                mask |= 1 << (50 + (i - 50))   # HM bit: bit 50 = HM01
    return mask


def walk_chain(node: dict, result: dict, from_idx: int | None = None) -> None:
    species_url = node["species"]["url"]
    to_idx = int(species_url.rstrip("/").split("/")[-1]) - 1  # 0-based

    if from_idx is not None:
        for detail in node["evolution_details"]:
            trigger = detail["trigger"]["name"]
            method  = EVO_NONE
            param   = 0
            note    = ""

            if trigger == "level-up" and detail.get("min_level"):
                method = EVO_LEVEL
                param  = detail["min_level"]
            elif trigger == "use-item" and detail.get("item"):
                item_slug = detail["item"]["name"]
                method    = EVO_STONE
                param     = STONE_IDS.get(item_slug, 0)
                note      = item_slug.replace("-", " ").title()
            elif trigger == "trade":
                held = detail.get("held_item")
                if held:
                    item_slug = held["name"]
                    method    = EVO_TRADE_ITEM
                    param     = STONE_IDS.get(item_slug, 0)
                    note      = item_slug.replace("-", " ").title()
                else:
                    method = EVO_TRADE
                    note   = "Link Trade"
            else:
                method = EVO_LEVEL
                param  = detail.get("min_level") or 0

            result.setdefault(from_idx, []).append(
                (to_idx, method, param, note)
            )

    for child in node["evolves_to"]:
        walk_chain(child, result, to_idx)


def get_evolutions(species_data: dict, poke_idx: int) -> list:
    """Return [(to_idx, method, param, note), …] for this Pokémon."""
    chain_data = fetch(species_data["evolution_chain"]["url"])
    all_evos: dict = {}
    walk_chain(chain_data["chain"], all_evos)
    # Filter out cross-gen targets (> 150)
    return [(t, m, p, n) for (t, m, p, n) in all_evos.get(poke_idx, []) if t <= 150]


def get_locations(poke_idx: int) -> str:
    encounters = fetch_encounters(poke_idx + 1)
    locs = []
    for enc in encounters:
        for vd in enc["version_details"]:
            if vd["version"]["name"] in (VG_LOCATION1, VG_LOCATION2):
                area = enc["location_area"]["name"].replace("-", " ").title()
                if area not in locs:
                    locs.append(area)
    return ", ".join(locs[:4]) if locs else ""


# ── Binary serialiser ──────────────────────────────────────────────────────────

def write_dat(path: Path, tm_mask: int, evos: list, moves: list, locations: str) -> None:
    buf = bytearray()

    # tmHmMask — 8 bytes LE
    buf += struct.pack("<Q", tm_mask & 0xFFFFFFFFFFFFFFFF)

    evo_count  = min(len(evos),  0xFF)
    move_count = min(len(moves), 0xFF)

    buf += struct.pack("B", evo_count)
    buf += struct.pack("B", move_count)

    loc_bytes = locations.encode("utf-8")[:62] + b"\x00"  # null-terminated, max 63+1
    buf += struct.pack("B", len(loc_bytes))
    buf += loc_bytes

    for (to_idx, method, param, note) in evos[:evo_count]:
        note_bytes = note.encode("utf-8")[:22]  # MAX_NOTE_LEN-1 = 23
        buf += struct.pack("BBBB", method, param, to_idx, len(note_bytes))
        buf += note_bytes

    for (level, name) in moves[:move_count]:
        name_bytes = name.encode("utf-8")[:22]  # MAX_MOVE_NAME-1 = 23
        buf += struct.pack("BB", level, len(name_bytes))
        buf += name_bytes

    path.write_bytes(buf)


# ── Main ───────────────────────────────────────────────────────────────────────

def main() -> None:
    ap = argparse.ArgumentParser(description="PokéAPI → binary .dat file generator")
    ap.add_argument("--out",   "-o", default="../data",
                    help="Output folder for .dat files (default: ../data)")
    ap.add_argument("--start", type=int, default=1,   help="First Pokémon (1-151)")
    ap.add_argument("--end",   type=int, default=151, help="Last  Pokémon (1-151)")
    args = ap.parse_args()

    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)

    ok = 0
    errors = []
    print(f"Fetching FR/LG data for Pokémon #{args.start}–#{args.end} …")

    for i in range(args.start - 1, args.end):
        nat = i + 1
        print(f"  #{nat:03d} …", end=" ", flush=True)
        try:
            poke    = fetch_pokemon(nat)
            species = fetch_species(nat)

            moves = get_level_moves(poke)
            tm    = get_tm_mask(poke)
            evos  = get_evolutions(species, i)
            loc   = get_locations(i)

            dst = out_dir / f"{nat:03d}.dat"
            write_dat(dst, tm, evos, moves, loc)
            ok += 1
            print(f"OK  ({len(evos)} evos, {len(moves)} moves, {dst.stat().st_size} B)")
        except Exception as exc:
            print(f"ERROR: {exc}")
            errors.append(nat)

    print(f"\nDone: {ok} written, {len(errors)} errors.")
    if errors:
        print(f"Failed: {errors}")
    print(f"\nCopy {out_dir}/ to /apps/PokeLib/data/ on the SD card.")


if __name__ == "__main__":
    main()
