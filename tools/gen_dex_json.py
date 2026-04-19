"""
tools/gen_dex_json.py

Generates dex.json for the FireRed / LeafGreen game directory.

Run:
    python tools/gen_dex_json.py

Output:
    tools/dex.json  → copy to SD at /apps/PokeLib/games/firered/dex.json

The `types` array order determines the integer indices written into `t1`/`t2`
for every Pokémon and stored in moves.dat.  It MUST match the TYPE_MAP order
in gen_moves_dat.py (normal=0, fire=1, … dark=16).
"""

import json
from pathlib import Path

OUT_JSON     = Path(__file__).parent / "dex.json"
# Per-Pokémon JSON files scraped by poke-scraper (NNN.json, dex-number-indexed).
SCRAPED_DATA = Path(__file__).parent.parent.parent.parent / "python" / "poke-scraper" / "data" / "json"

AVAIL_FR = 0x01
AVAIL_LG = 0x02

# ── Type definitions ──────────────────────────────────────────────────────────
# Index order MUST match gen_moves_dat.py's TYPE_MAP.

TYPES = [
    # idx  name          r    g    b
    ( 0, "Normal",   168, 168, 120),
    ( 1, "Fire",     240, 128,  48),
    ( 2, "Water",    104, 144, 240),
    ( 3, "Electric", 248, 208,  48),
    ( 4, "Grass",    120, 200,  80),
    ( 5, "Ice",      152, 216, 216),
    ( 6, "Fight",    192,  48,  40),
    ( 7, "Poison",   160,  64, 160),
    ( 8, "Ground",   224, 192, 104),
    ( 9, "Flying",   168, 144, 240),
    (10, "Psychic",  248,  88, 136),
    (11, "Bug",      168, 184,  32),
    (12, "Rock",     184, 160,  56),
    (13, "Ghost",    112,  88, 152),
    (14, "Dragon",   112,  56, 248),
    (15, "Steel",    184, 184, 208),
    (16, "Dark",      56,  32,  56),
    (17, "Fairy",    248, 152, 200),
]

# ── Pokémon roster ────────────────────────────────────────────────────────────
# (dex_number, name, type1_idx, type2_idx_or_-1, female, male)
# Nidoran uses the same base name "Nidoran"; gender flags tell the firmware
# to draw ♀ / ♂ widgets next to the name.

NM  = -1   # no second type

POKEMON = [
    # dex  name              t1  t2  female  male
    (  1, "Bulbasaur",        4,  7, False, False),
    (  2, "Ivysaur",          4,  7, False, False),
    (  3, "Venusaur",         4,  7, False, False),
    (  4, "Charmander",       1, NM, False, False),
    (  5, "Charmeleon",       1, NM, False, False),
    (  6, "Charizard",        1,  9, False, False),
    (  7, "Squirtle",         2, NM, False, False),
    (  8, "Wartortle",        2, NM, False, False),
    (  9, "Blastoise",        2, NM, False, False),
    ( 10, "Caterpie",        11, NM, False, False),
    ( 11, "Metapod",         11, NM, False, False),
    ( 12, "Butterfree",      11,  9, False, False),
    ( 13, "Weedle",          11,  7, False, False),
    ( 14, "Kakuna",          11,  7, False, False),
    ( 15, "Beedrill",        11,  7, False, False),
    ( 16, "Pidgey",           0,  9, False, False),
    ( 17, "Pidgeotto",        0,  9, False, False),
    ( 18, "Pidgeot",          0,  9, False, False),
    ( 19, "Rattata",          0, NM, False, False),
    ( 20, "Raticate",         0, NM, False, False),
    ( 21, "Spearow",          0,  9, False, False),
    ( 22, "Fearow",           0,  9, False, False),
    ( 23, "Ekans",            7, NM, False, False),
    ( 24, "Arbok",            7, NM, False, False),
    ( 25, "Pikachu",          3, NM, False, False),
    ( 26, "Raichu",           3, NM, False, False),
    ( 27, "Sandshrew",        8, NM, False, False),
    ( 28, "Sandslash",        8, NM, False, False),
    ( 29, "Nidoran",          7, NM,  True, False),  # ♀
    ( 30, "Nidorina",         7, NM, False, False),
    ( 31, "Nidoqueen",        7,  8, False, False),
    ( 32, "Nidoran",          7, NM, False,  True),  # ♂
    ( 33, "Nidorino",         7, NM, False, False),
    ( 34, "Nidoking",         7,  8, False, False),
    ( 35, "Clefairy",         0, NM, False, False),
    ( 36, "Clefable",         0, NM, False, False),
    ( 37, "Vulpix",           1, NM, False, False),
    ( 38, "Ninetales",        1, NM, False, False),
    ( 39, "Jigglypuff",       0, NM, False, False),
    ( 40, "Wigglytuff",       0, NM, False, False),
    ( 41, "Zubat",            7,  9, False, False),
    ( 42, "Golbat",           7,  9, False, False),
    ( 43, "Oddish",           4,  7, False, False),
    ( 44, "Gloom",            4,  7, False, False),
    ( 45, "Vileplume",        4,  7, False, False),
    ( 46, "Paras",           11,  4, False, False),
    ( 47, "Parasect",        11,  4, False, False),
    ( 48, "Venonat",         11,  7, False, False),
    ( 49, "Venomoth",        11,  7, False, False),
    ( 50, "Diglett",          8, NM, False, False),
    ( 51, "Dugtrio",          8, NM, False, False),
    ( 52, "Meowth",           0, NM, False, False),
    ( 53, "Persian",          0, NM, False, False),
    ( 54, "Psyduck",          2, NM, False, False),
    ( 55, "Golduck",          2, NM, False, False),
    ( 56, "Mankey",           6, NM, False, False),
    ( 57, "Primeape",         6, NM, False, False),
    ( 58, "Growlithe",        1, NM, False, False),
    ( 59, "Arcanine",         1, NM, False, False),
    ( 60, "Poliwag",          2, NM, False, False),
    ( 61, "Poliwhirl",        2, NM, False, False),
    ( 62, "Poliwrath",        2,  6, False, False),
    ( 63, "Abra",            10, NM, False, False),
    ( 64, "Kadabra",         10, NM, False, False),
    ( 65, "Alakazam",        10, NM, False, False),
    ( 66, "Machop",           6, NM, False, False),
    ( 67, "Machoke",          6, NM, False, False),
    ( 68, "Machamp",          6, NM, False, False),
    ( 69, "Bellsprout",       4,  7, False, False),
    ( 70, "Weepinbell",       4,  7, False, False),
    ( 71, "Victreebel",       4,  7, False, False),
    ( 72, "Tentacool",        2,  7, False, False),
    ( 73, "Tentacruel",       2,  7, False, False),
    ( 74, "Geodude",         12,  8, False, False),
    ( 75, "Graveler",        12,  8, False, False),
    ( 76, "Golem",           12,  8, False, False),
    ( 77, "Ponyta",           1, NM, False, False),
    ( 78, "Rapidash",         1, NM, False, False),
    ( 79, "Slowpoke",         2, 10, False, False),
    ( 80, "Slowbro",          2, 10, False, False),
    ( 81, "Magnemite",        3, 15, False, False),  # Electric/Steel (FR/LG)
    ( 82, "Magneton",         3, 15, False, False),  # Electric/Steel (FR/LG)
    ( 83, "Farfetch'd",       0,  9, False, False),
    ( 84, "Doduo",            0,  9, False, False),
    ( 85, "Dodrio",           0,  9, False, False),
    ( 86, "Seel",             2, NM, False, False),
    ( 87, "Dewgong",          2,  5, False, False),
    ( 88, "Grimer",           7, NM, False, False),
    ( 89, "Muk",              7, NM, False, False),
    ( 90, "Shellder",         2, NM, False, False),
    ( 91, "Cloyster",         2,  5, False, False),
    ( 92, "Gastly",          13,  7, False, False),
    ( 93, "Haunter",         13,  7, False, False),
    ( 94, "Gengar",          13,  7, False, False),
    ( 95, "Onix",            12,  8, False, False),
    ( 96, "Drowzee",         10, NM, False, False),
    ( 97, "Hypno",           10, NM, False, False),
    ( 98, "Krabby",           2, NM, False, False),
    ( 99, "Kingler",          2, NM, False, False),
    (100, "Voltorb",          3, NM, False, False),
    (101, "Electrode",        3, NM, False, False),
    (102, "Exeggcute",        4, 10, False, False),
    (103, "Exeggutor",        4, 10, False, False),
    (104, "Cubone",           8, NM, False, False),
    (105, "Marowak",          8, NM, False, False),
    (106, "Hitmonlee",        6, NM, False, False),
    (107, "Hitmonchan",       6, NM, False, False),
    (108, "Lickitung",        0, NM, False, False),
    (109, "Koffing",          7, NM, False, False),
    (110, "Weezing",          7, NM, False, False),
    (111, "Rhyhorn",          8, 12, False, False),
    (112, "Rhydon",           8, 12, False, False),
    (113, "Chansey",          0, NM, False, False),
    (114, "Tangela",          4, NM, False, False),
    (115, "Kangaskhan",       0, NM, False, False),
    (116, "Horsea",           2, NM, False, False),
    (117, "Seadra",           2, NM, False, False),
    (118, "Goldeen",          2, NM, False, False),
    (119, "Seaking",          2, NM, False, False),
    (120, "Staryu",           2, NM, False, False),
    (121, "Starmie",          2, 10, False, False),
    (122, "Mr. Mime",        10, NM, False, False),
    (123, "Scyther",         11,  9, False, False),
    (124, "Jynx",             5, 10, False, False),
    (125, "Electabuzz",       3, NM, False, False),
    (126, "Magmar",           1, NM, False, False),
    (127, "Pinsir",          11, NM, False, False),
    (128, "Tauros",           0, NM, False, False),
    (129, "Magikarp",         2, NM, False, False),
    (130, "Gyarados",         2,  9, False, False),
    (131, "Lapras",           2,  5, False, False),
    (132, "Ditto",            0, NM, False, False),
    (133, "Eevee",            0, NM, False, False),
    (134, "Vaporeon",         2, NM, False, False),
    (135, "Jolteon",          3, NM, False, False),
    (136, "Flareon",          1, NM, False, False),
    (137, "Porygon",          0, NM, False, False),
    (138, "Omanyte",         12,  2, False, False),
    (139, "Omastar",         12,  2, False, False),
    (140, "Kabuto",          12,  2, False, False),
    (141, "Kabutops",        12,  2, False, False),
    (142, "Aerodactyl",      12,  9, False, False),
    (143, "Snorlax",          0, NM, False, False),
    (144, "Articuno",         5,  9, False, False),
    (145, "Zapdos",           3,  9, False, False),
    (146, "Moltres",          1,  9, False, False),
    (147, "Dratini",         14, NM, False, False),
    (148, "Dragonair",       14, NM, False, False),
    (149, "Dragonite",       14,  9, False, False),
    (150, "Mewtwo",          10, NM, False, False),
    (151, "Mew",             10, NM, False, False),
]

# ── Build and write dex.json ──────────────────────────────────────────────────

dex = {
    "game":  "FireRed",
    "gen":   1,
    "count": len(POKEMON),
    "types": [
        {"name": name, "r": r, "g": g, "b": b}
        for (_, name, r, g, b) in TYPES
    ],
    "pokemon": [],
}

for (dex_num, name, t1, t2, female, male) in POKEMON:
    entry = {"dex": dex_num, "name": name, "t1": t1, "t2": t2}
    if female:
        entry["female"] = True
    if male:
        entry["male"] = True

    # Read version availability from scraped data.
    scraped_path = SCRAPED_DATA / f"{dex_num:03d}.json"
    avail = AVAIL_FR | AVAIL_LG  # default: available in both
    if scraped_path.exists():
        with open(scraped_path, encoding="utf-8") as f:
            scraped = json.load(f)
        va = scraped.get("version_availability", {})
        avail = (AVAIL_FR if va.get("firered") else 0) | \
                (AVAIL_LG if va.get("leafgreen") else 0)
    # Only write the field when it's exclusive — saves space and firmware defaults to both.
    if avail != (AVAIL_FR | AVAIL_LG):
        entry["avail"] = avail

    dex["pokemon"].append(entry)

OUT_JSON.write_text(json.dumps(dex, separators=(',', ':'), ensure_ascii=False), encoding="utf-8")
print(f"Written {len(POKEMON)} Pokemon, {len(TYPES)} types -> {OUT_JSON}")
print("Copy to SD: /apps/PokeLib/games/firered/dex.json")
print("Also write:  /apps/PokeLib/config.txt  (contents: firered)")
