#pragma once
#include "DexData.h"

// ── Evolution ──────────────────────────────────────────────────────────────────
enum EvoMethod : uint8_t {
    EVO_NONE,
    EVO_LEVEL,
    EVO_TRADE,
    EVO_TRADE_ITEM,   // param = item index (see EVO_ITEM_* below)
    EVO_STONE,        // param = item index
};

// Stone / held-item IDs used in RuntimeEvo.param
#define EVO_ITEM_FIRE_STONE    0
#define EVO_ITEM_WATER_STONE   1
#define EVO_ITEM_THUNDER_STONE 2
#define EVO_ITEM_LEAF_STONE    3
#define EVO_ITEM_MOON_STONE    4
#define EVO_ITEM_SUN_STONE     5
#define EVO_ITEM_METAL_COAT    6
#define EVO_ITEM_KINGS_ROCK    7
#define EVO_ITEM_DRAGON_SCALE  8
#define EVO_ITEM_UPGRADE       9

// ── Runtime structs (populated by DataLoader from SD binary files) ────────────

#define MAX_EVOS      4
#define MAX_MOVES     64
#define MAX_LOC_LEN   192
#define MAX_NOTE_LEN  24
#define MAX_MOVE_NAME 24

struct RuntimeEvo {
    EvoMethod method;
    uint8_t   param;       // level (EVO_LEVEL) or item ID (stone/trade-item)
    uint8_t   targetIdx;   // 0-based Pokémon index
    char      note[MAX_NOTE_LEN];
};

struct RuntimeMove {
    uint16_t id;
    uint8_t  level;
    char     name[MAX_MOVE_NAME];
};

struct RuntimeDetail {
    uint64_t    tmHmMask;                // bit 0=TM01…bit 49=TM50, bit 50=HM01…bit 57=HM08
    uint16_t    tmHmMoveIds[58];         // move ID for each slot (0 = not learnable)
    uint8_t     evoCount;
    uint8_t     moveCount;
    uint8_t     preEvoIdx;               // 0-based index of pre-evolution, or 0xFF if not in this dex
    char        preEvoName[MAX_POKE_NAME]; // display name of pre-evolution (may be out-of-dex)
    char        locations[MAX_LOC_LEN];
    RuntimeEvo  evos[MAX_EVOS];
    RuntimeMove moves[MAX_MOVES];
};

// TM01–TM50 then HM01–HM08 (58 entries total, defined in PokemonDetailData.cpp)
extern const char * const TM_NAMES[58];
