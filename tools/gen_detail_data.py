#!/usr/bin/env python3
"""
gen_detail_data.py — Generate PokemonDetailData.cpp from the PokéAPI.

Fetches FireRed / LeafGreen learnsets, evolution chains, and encounter locations
for Pokémon #1-151, then writes a verified replacement for src/PokemonDetailData.cpp.

Usage:
    pip install requests
    python gen_detail_data.py [--out ../src/PokemonDetailData.cpp]

The script caches API responses in .api_cache/ to avoid re-fetching on reruns.
"""

import argparse
import json
import os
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

VG_LEARNSET  = "firered-leafgreen"   # version-group for learnset filtering
VG_LOCATION1 = "firered"
VG_LOCATION2 = "leafgreen"

# ── Helpers ────────────────────────────────────────────────────────────────────

def fetch(url: str) -> dict:
    """GET url with disk caching."""
    key = url.replace(API_BASE, "").replace("/", "_").strip("_") + ".json"
    cached = CACHE_DIR / key
    if cached.exists():
        return json.loads(cached.read_text())
    time.sleep(0.25)   # be polite to the API
    r = requests.get(url, timeout=10)
    r.raise_for_status()
    data = r.json()
    cached.write_text(json.dumps(data))
    return data


def fetch_pokemon(idx: int) -> dict:
    return fetch(f"{API_BASE}/pokemon/{idx}")


def fetch_species(idx: int) -> dict:
    return fetch(f"{API_BASE}/pokemon-species/{idx}")


def fetch_evolution_chain(url: str) -> dict:
    return fetch(url)


def fetch_encounters(idx: int) -> list:
    return fetch(f"{API_BASE}/pokemon/{idx}/encounters")


# ── Learnset ───────────────────────────────────────────────────────────────────

def get_level_moves(poke_data: dict) -> list[tuple[int, str]]:
    """Return [(level, move_name), …] for FR/LG, sorted by level."""
    moves = []
    for entry in poke_data["moves"]:
        for vgd in entry["version_group_details"]:
            if vgd["version_group"]["name"] == VG_LEARNSET:
                if vgd["move_learn_method"]["name"] == "level-up":
                    lvl  = vgd["level_learned_at"]
                    name = entry["move"]["name"].replace("-", " ").title()
                    moves.append((lvl, name))
    moves.sort(key=lambda x: (x[0], x[1]))
    return moves


# ── TM/HM compatibility ────────────────────────────────────────────────────────

# FR/LG TM/HM move slugs (index 0 = TM01, index 50 = HM01 … index 57 = HM08)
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

def get_tm_mask(poke_data: dict) -> int:
    """Build 64-bit TM/HM mask from FR/LG machine compatibility."""
    learnable = set()
    for entry in poke_data["moves"]:
        for vgd in entry["version_group_details"]:
            if vgd["version_group"]["name"] == VG_LEARNSET:
                if vgd["move_learn_method"]["name"] == "machine":
                    learnable.add(entry["move"]["name"])

    mask = 0
    for i, slug in enumerate(FRLG_TM_MOVES):
        if slug in learnable:
            if i < 50:
                mask |= (1 << i)
            else:
                mask |= (1 << (49 + (i - 49)))
    return mask


# ── Evolution ──────────────────────────────────────────────────────────────────

STONE_ITEMS = {
    "fire-stone":    "EVO_ITEM_FIRE_STONE",
    "water-stone":   "EVO_ITEM_WATER_STONE",
    "thunder-stone": "EVO_ITEM_THUNDER_STONE",
    "leaf-stone":    "EVO_ITEM_LEAF_STONE",
    "moon-stone":    "EVO_ITEM_MOON_STONE",
    "sun-stone":     "EVO_ITEM_SUN_STONE",
    "metal-coat":    "EVO_ITEM_METAL_COAT",
    "kings-rock":    "EVO_ITEM_KINGS_ROCK",
    "dragon-scale":  "EVO_ITEM_DRAGON_SCALE",
    "upgrade":       "EVO_ITEM_UPGRADE",
}


def walk_chain(node: dict, result: dict, from_idx: int | None = None) -> None:
    """Recursively extract (from_idx → to_idx, method, param, note) tuples."""
    species_url = node["species"]["url"]
    to_idx = int(species_url.rstrip("/").split("/")[-1]) - 1   # 0-based

    if from_idx is not None:
        for detail in node["evolution_details"]:
            method = detail["trigger"]["name"]
            param  = 0
            note   = None

            if method == "level-up" and detail.get("min_level"):
                evo_method = "EVO_LEVEL"
                param = detail["min_level"]
            elif method == "use-item" and detail.get("item"):
                item_slug = detail["item"]["name"]
                evo_method = "EVO_STONE"
                note_str   = item_slug.replace("-", " ").title()
                item_const = STONE_ITEMS.get(item_slug, "0")
                param      = item_const
                note       = note_str
            elif method == "trade":
                held = detail.get("held_item")
                if held:
                    item_slug  = held["name"]
                    evo_method = "EVO_TRADE_ITEM"
                    note       = item_slug.replace("-", " ").title()
                    param      = STONE_ITEMS.get(item_slug, "0")
                else:
                    evo_method = "EVO_TRADE"
                    note       = "Link Trade"
            else:
                evo_method = "EVO_LEVEL"
                param = detail.get("min_level") or 0

            entry = (from_idx, to_idx, evo_method, param, note)
            result.setdefault(from_idx, []).append(entry)

    for child in node["evolves_to"]:
        walk_chain(child, result, to_idx)


def get_evolutions(species_data: dict, poke_idx: int) -> list[tuple]:
    """Return list of (to_idx, method, param, note) for this Pokémon."""
    chain_data = fetch_evolution_chain(species_data["evolution_chain"]["url"])
    all_evos: dict = {}
    walk_chain(chain_data["chain"], all_evos)
    return all_evos.get(poke_idx, [])


# ── Locations ─────────────────────────────────────────────────────────────────

def get_locations(poke_idx: int) -> str:
    encounters = fetch_encounters(poke_idx + 1)
    locs = []
    for enc in encounters:
        for vd in enc["version_details"]:
            if vd["version"]["name"] in (VG_LOCATION1, VG_LOCATION2):
                area = enc["location_area"]["name"]
                area = area.replace("-", " ").title()
                if area not in locs:
                    locs.append(area)
    if not locs:
        return None
    return ", ".join(locs[:4])   # cap at 4 to keep string short


# ── C++ code emitters ──────────────────────────────────────────────────────────

def escape(s: str) -> str:
    return s.replace("\\", "\\\\").replace('"', '\\"')


def emit_header(out) -> None:
    out.write('// AUTO-GENERATED by tools/gen_detail_data.py — do not edit by hand.\n')
    out.write('#include "PokemonDetailData.h"\n\n')

    out.write('const char * const TM_NAMES[58] = {\n')
    tm_names = [
        "Focus Punch","Dragon Claw","Water Pulse","Calm Mind","Roar",
        "Toxic","Hail","Bulk Up","Bullet Seed","Hidden Power",
        "Sunny Day","Taunt","Ice Beam","Blizzard","Hyper Beam",
        "Light Screen","Protect","Rain Dance","Giga Drain","Safeguard",
        "Frustration","SolarBeam","Iron Tail","Thunderbolt","Thunder",
        "Earthquake","Return","Dig","Psychic","Shadow Ball",
        "Brick Break","Double Team","Reflect","Shock Wave","Flamethrower",
        "Sludge Bomb","Sandstorm","Fire Blast","Rock Tomb","Aerial Ace",
        "Torment","Facade","Secret Power","Rest","Attract",
        "Thief","Steel Wing","Skill Swap","Snatch","Overheat",
        "Cut","Fly","Surf","Strength","Flash",
        "Rock Smash","Waterfall","Dive",
    ]
    chunks = [tm_names[i:i+5] for i in range(0, len(tm_names), 5)]
    for chunk in chunks:
        out.write('    ' + ','.join(f'"{n}"' for n in chunk) + ',\n')
    out.write('};\n\n')

    out.write('#define TM(n)  (1ULL << ((n) - 1))\n')
    out.write('#define HM(n)  (1ULL << (49 + (n)))\n\n')


def emit_pokemon(out, poke_idx: int, poke_data: dict, species_data: dict) -> None:
    name = poke_data["name"].replace("-", " ").title()
    nat  = poke_idx + 1

    moves  = get_level_moves(poke_data)
    tm     = get_tm_mask(poke_data)
    evos   = get_evolutions(species_data, poke_idx)
    loc    = get_locations(poke_idx)

    # Evolution array
    if evos:
        out.write(f'static const EvoEntry EVO_{nat:03d}[] = {{\n')
        for (_, to_idx, method, param, note) in evos:
            if to_idx > 150:
                continue  # skip cross-gen evolutions
            note_str = f'"{escape(note)}"' if note else "nullptr"
            if isinstance(param, str):
                out.write(f'    {{{method}, {param}, {to_idx}, {note_str}}},\n')
            else:
                out.write(f'    {{{method}, {param}, {to_idx}, {note_str}}},\n')
        out.write('};\n')

    # Move array
    if moves:
        out.write(f'static const LevelMove MOV_{nat:03d}[] = {{\n')
        for lvl, mname in moves:
            out.write(f'    {{{lvl}, "{escape(mname)}"}},\n')
        out.write('};\n')

    # PokemonDetail entry (written later in the array — stored as string)
    evo_ptr   = f'EVO_{nat:03d}' if evos else 'nullptr'
    evo_cnt   = len([e for e in evos if e[1] <= 150]) if evos else 0
    move_ptr  = f'MOV_{nat:03d}' if moves else 'nullptr'
    move_cnt  = len(moves)
    loc_str   = f'"{escape(loc)}"' if loc else 'nullptr'

    # Build TM mask expression
    tm_parts = []
    for i in range(50):
        if tm & (1 << i): tm_parts.append(f'TM({i+1})')
    for i in range(8):
        bit = 49 + (i + 1)
        if tm & (1 << bit): tm_parts.append(f'HM({i+1})')
    tm_expr = '|'.join(tm_parts) if tm_parts else '0'

    return (f'// #{nat:03d} {name}\n'
            f'{{{evo_ptr},{evo_cnt},{move_ptr},{move_cnt},\n'
            f' {tm_expr},\n'
            f' {loc_str}}},\n')


# ── Main ───────────────────────────────────────────────────────────────────────

def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", "-o", default="../src/PokemonDetailData.cpp",
                    help="Output C++ file path")
    ap.add_argument("--start", type=int, default=1,   help="First Pokémon to fetch (1-151)")
    ap.add_argument("--end",   type=int, default=151, help="Last  Pokémon to fetch (1-151)")
    args = ap.parse_args()

    out_path = Path(args.out)
    entries  = []

    print(f"Fetching data for Pokémon #{args.start}–#{args.end} …")

    declarations = []
    for i in range(args.start - 1, args.end):
        nat = i + 1
        print(f"  #{nat:03d} …", end=" ", flush=True)
        try:
            poke    = fetch_pokemon(nat)
            species = fetch_species(nat)
            decl    = []  # will be emitted before the array

            moves = get_level_moves(poke)
            evos  = get_evolutions(species, i)
            tm    = get_tm_mask(poke)
            loc   = get_locations(i)

            if evos:
                decl.append(f'static const EvoEntry EVO_{nat:03d}[] = {{')
                for (_, to_idx, method, param, note) in evos:
                    if to_idx > 150: continue
                    note_str = f'"{escape(note)}"' if note else "nullptr"
                    param_str = param if isinstance(param, str) else str(param)
                    decl.append(f'    {{{method}, {param_str}, {to_idx}, {note_str}}},')
                decl.append('};')

            if moves:
                decl.append(f'static const LevelMove MOV_{nat:03d}[] = {{')
                for lvl, mname in moves:
                    decl.append(f'    {{{lvl}, "{escape(mname)}"}},')
                decl.append('};')

            evo_ptr  = f'EVO_{nat:03d}' if evos else 'nullptr'
            evo_cnt  = len([e for e in evos if e[1] <= 150]) if evos else 0
            move_ptr = f'MOV_{nat:03d}' if moves else 'nullptr'
            move_cnt = len(moves)
            loc_str  = f'"{escape(loc)}"' if loc else 'nullptr'

            tm_parts = []
            for b in range(50):
                if tm & (1 << b): tm_parts.append(f'TM({b+1})')
            for b in range(8):
                if tm & (1 << (49 + b + 1)): tm_parts.append(f'HM({b+1})')
            tm_expr = '|'.join(tm_parts) if tm_parts else '0'

            pname = poke["name"].replace("-", " ").title()
            entry = (f'// #{nat:03d} {pname}\n'
                     f'{{{evo_ptr},{evo_cnt},{move_ptr},{move_cnt},\n'
                     f' {tm_expr},\n'
                     f' {loc_str}}},')

            declarations.append('\n'.join(decl))
            entries.append(entry)
            print("OK")
        except Exception as exc:
            print(f"ERROR: {exc}")
            declarations.append(f'// #{nat:03d} FETCH FAILED')
            entries.append(f'// #{nat:03d} MISSING — fill in manually\n{{nullptr,0,nullptr,0,0,nullptr}},')

    with open(out_path, "w", encoding="utf-8") as f:
        f.write('// AUTO-GENERATED by tools/gen_detail_data.py — do not edit by hand.\n')
        f.write('#include "PokemonDetailData.h"\n\n')
        f.write('const char * const TM_NAMES[58] = {\n')
        for nm in [
            "Focus Punch","Dragon Claw","Water Pulse","Calm Mind","Roar",
            "Toxic","Hail","Bulk Up","Bullet Seed","Hidden Power",
            "Sunny Day","Taunt","Ice Beam","Blizzard","Hyper Beam",
            "Light Screen","Protect","Rain Dance","Giga Drain","Safeguard",
            "Frustration","SolarBeam","Iron Tail","Thunderbolt","Thunder",
            "Earthquake","Return","Dig","Psychic","Shadow Ball",
            "Brick Break","Double Team","Reflect","Shock Wave","Flamethrower",
            "Sludge Bomb","Sandstorm","Fire Blast","Rock Tomb","Aerial Ace",
            "Torment","Facade","Secret Power","Rest","Attract",
            "Thief","Steel Wing","Skill Swap","Snatch","Overheat",
            "Cut","Fly","Surf","Strength","Flash",
            "Rock Smash","Waterfall","Dive",
        ]:
            f.write(f'    "{nm}",\n')
        f.write('};\n\n')
        f.write('#define TM(n)  (1ULL << ((n) - 1))\n')
        f.write('#define HM(n)  (1ULL << (49 + (n)))\n\n')

        for decl in declarations:
            if decl:
                f.write(decl + '\n')
        f.write('\n')

        f.write('const PokemonDetail POKEMON_DETAILS[POKEMON_COUNT] = {\n')
        for entry in entries:
            f.write(entry + '\n')
        f.write('};\n')

    print(f"\nWritten to {out_path}")


if __name__ == "__main__":
    main()
