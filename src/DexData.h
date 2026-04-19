#pragma once
#include <stdint.h>

// ── Limits ────────────────────────────────────────────────────────────────────
#define MAX_POKEMON  500
#define MAX_TYPES     20
#define MAX_TYPE_NAME 12
#define MAX_POKE_NAME 20

// Sentinel: Pokémon has no second type, or move type is unknown.
#define TYPE_IDX_NONE  ((int8_t)-1)

// ── Pokémon flags ─────────────────────────────────────────────────────────────
#define POKE_FLAG_FEMALE_SYMBOL 0x01   // render ♀ widget (Nidoran-F)
#define POKE_FLAG_MALE_SYMBOL   0x02   // render ♂ widget (Nidoran-M)

// ── Version availability ──────────────────────────────────────────────────────
#define AVAIL_FR   0x01   // obtainable in FireRed (wild encounter)
#define AVAIL_LG   0x02   // obtainable in LeafGreen (wild encounter)
#define AVAIL_BOTH (AVAIL_FR | AVAIL_LG)

// ── Runtime data structs ──────────────────────────────────────────────────────

struct RuntimeType {
    char    name[MAX_TYPE_NAME];
    uint8_t r, g, b;
};

struct RuntimePokemon {
    uint16_t dexNum;              // National Pokédex number (1-based)
    char     name[MAX_POKE_NAME];
    int8_t   type1;               // index into g_types[] (always >= 0)
    int8_t   type2;               // index into g_types[], or TYPE_IDX_NONE
    uint8_t  flags;               // POKE_FLAG_* bitmask
    uint8_t  avail;               // AVAIL_FR | AVAIL_LG bitmask (0 = neither/evolution-only)
};

// ── Globals (defined in DexLoader.cpp) ───────────────────────────────────────

extern RuntimeType    g_types[MAX_TYPES];
extern RuntimePokemon g_pokemon[MAX_POKEMON];
extern int            g_typeCount;
extern int            g_pokeCount;
extern char           g_gamePath[48];  // e.g. "/apps/PokeLib/games/firered"
