#pragma once
#include <stddef.h>
#include "PokemonDetailData.h"

// Reads /apps/PokeLib/data/NNN.json from the SD card and populates `out`.
// Returns true on success, false if the file is missing or SD is not ready.
bool loadPokemonDetail(int pokeIdx, RuntimeDetail &out);

// Loads /apps/PokeLib/data/moves.dat into RAM once at startup.
// Record format: 164 bytes each — {type,category,power,accuracy,pp, 3×pad, name[20], desc[136]}.
// Only the 5 stat bytes per record are kept in RAM; descriptions are read on demand.
// Returns true on success. Safe to call before SD is ready (returns false).
bool loadMoveData();

// Returns the type index (into g_types[]) for a move ID, or TYPE_IDX_NONE if
// the ID is out of range or moves.dat has not been loaded yet.
int getMoveType(int moveId);

struct MoveStats {
    uint8_t type;      // type index (0xFF = unknown)
    uint8_t category;  // 0=physical, 1=special, 2=status, 0xFF=unknown
    uint8_t power;     // 0 = status or variable
    uint8_t accuracy;  // 0 = always hits
    uint8_t pp;
};

// Populates `out` with the full stats for a move ID.
// Returns false if the ID is out of range or moves.dat has not been loaded.
bool getMoveStats(int moveId, MoveStats &out);

// Reads the description for a move ID from moves.dat (SD seek on demand).
// Writes into buf (null-terminated, truncated to bufLen-1). Returns false on failure.
bool getMoveDesc(int moveId, char *buf, size_t bufLen);
