#include "DataLoader.h"
#include <SteppyUtils.h>
#include <ArduinoJson.h>
#include <string.h>

// ── Move data ─────────────────────────────────────────────────────────────────
// moves.dat record layout (164 bytes, indexed by move ID):
//   [0]    type_idx   uint8
//   [1]    category   uint8  (0=physical, 1=special, 2=status, 0xFF=unknown)
//   [2]    power      uint8
//   [3]    accuracy   uint8
//   [4]    pp         uint8
//   [5-7]  padding
//   [8]    name       char[20]
//   [28]   description char[136]
// Entry 0 is a zeroed sentinel; move IDs are 1-based.

#define MOVE_RECORD_SIZE  164
#define MOVE_DESC_OFFSET   28
#define MOVE_DAT_MAX      500

struct MoveEntry { uint8_t type, category, power, accuracy, pp; };

static MoveEntry _moves[MOVE_DAT_MAX];
static int       _moveCount = 0;
static char      _movesPath[72];

bool loadMoveData() {
    if (!getSdInitialized()) return false;

    snprintf(_movesPath, sizeof(_movesPath), "%s/moves.dat", g_gamePath);
    File f = openFile(_movesPath, FILE_READ);
    if (!f) return false;

    int count = (int)(f.size() / MOVE_RECORD_SIZE);
    if (count > MOVE_DAT_MAX) count = MOVE_DAT_MAX;

    for (int i = 0; i < count; i++) {
        f.seek((size_t)i * MOVE_RECORD_SIZE);
        uint8_t hdr[5];
        f.read(hdr, sizeof(hdr));
        _moves[i].type     = hdr[0];
        _moves[i].category = hdr[1];
        _moves[i].power    = hdr[2];
        _moves[i].accuracy = hdr[3];
        _moves[i].pp       = hdr[4];
    }
    f.close();

    _moveCount = count;
    return count > 0;
}

int getMoveType(int moveId) {
    if (moveId <= 0 || moveId >= _moveCount) return TYPE_IDX_NONE;
    uint8_t t = _moves[moveId].type;
    if (t == 0xFF || (int)t >= g_typeCount) return TYPE_IDX_NONE;
    return (int)t;
}

bool getMoveStats(int moveId, MoveStats &out) {
    if (moveId <= 0 || moveId >= _moveCount) return false;
    out.type     = _moves[moveId].type;
    out.category = _moves[moveId].category;
    out.power    = _moves[moveId].power;
    out.accuracy = _moves[moveId].accuracy;
    out.pp       = _moves[moveId].pp;
    return true;
}

bool getMoveDesc(int moveId, char *buf, size_t bufLen) {
    if (moveId <= 0 || moveId >= _moveCount || bufLen == 0) return false;
    File f = openFile(_movesPath, FILE_READ);
    if (!f) return false;
    f.seek((size_t)moveId * MOVE_RECORD_SIZE + MOVE_DESC_OFFSET);
    size_t n = f.read((uint8_t *)buf, bufLen - 1);
    buf[n] = '\0';
    f.close();
    return n > 0 && buf[0] != '\0';
}

// JSON files live at /apps/PokeLib/data/NNN.json (1-indexed, zero-padded).

// ── Helpers ────────────────────────────────────────────────────────────────────

// UTF-8 sequences for ♀ (U+2640) and ♂ (U+2642)
static const char FEMALE_UTF8[] = "\xe2\x99\x80";
static const char MALE_UTF8[]   = "\xe2\x99\x82";

static uint8_t findPokeIdx(const char *name) {
    // Exact match first.
    for (int i = 0; i < g_pokeCount; i++) {
        if (strcmp(g_pokemon[i].name, name) == 0) return (uint8_t)i;
    }
    // Nidoran♀/♂: scraped JSON uses gender symbols; dex stores base name + flag.
    bool hasFemale = strstr(name, FEMALE_UTF8) != nullptr;
    bool hasMale   = strstr(name, MALE_UTF8)   != nullptr;
    if (hasFemale || hasMale) {
        for (int i = 0; i < g_pokeCount; i++) {
            size_t n = strlen(g_pokemon[i].name);
            if (strncmp(g_pokemon[i].name, name, n) != 0) continue;
            if (hasFemale && (g_pokemon[i].flags & POKE_FLAG_FEMALE_SYMBOL)) return (uint8_t)i;
            if (hasMale   && (g_pokemon[i].flags & POKE_FLAG_MALE_SYMBOL))   return (uint8_t)i;
        }
    }
    return 0xFF;  // not in this dex
}

static void parseEvoMethod(const char *method, RuntimeEvo &evo) {
    evo.note[0] = '\0';

    if (!method) {
        evo.method = EVO_NONE;
        evo.param  = 0;
        return;
    }

    if (strncmp(method, "Level ", 6) == 0) {
        evo.method = EVO_LEVEL;
        evo.param  = (uint8_t)atoi(method + 6);

    } else if (strcmp(method, "Trade") == 0) {
        evo.method = EVO_TRADE;
        evo.param  = 0;
        strncpy(evo.note, "Link Trade", MAX_NOTE_LEN - 1);
        evo.note[MAX_NOTE_LEN - 1] = '\0';

    } else if (strstr(method, "Stone") != nullptr) {
        evo.method = EVO_STONE;
        strncpy(evo.note, method, MAX_NOTE_LEN - 1);
        evo.note[MAX_NOTE_LEN - 1] = '\0';

        if      (strcmp(method, "Fire Stone")    == 0) evo.param = EVO_ITEM_FIRE_STONE;
        else if (strcmp(method, "Water Stone")   == 0) evo.param = EVO_ITEM_WATER_STONE;
        else if (strcmp(method, "Thunder Stone") == 0) evo.param = EVO_ITEM_THUNDER_STONE;
        else if (strcmp(method, "Leaf Stone")    == 0) evo.param = EVO_ITEM_LEAF_STONE;
        else if (strcmp(method, "Moon Stone")    == 0) evo.param = EVO_ITEM_MOON_STONE;
        else if (strcmp(method, "Sun Stone")     == 0) evo.param = EVO_ITEM_SUN_STONE;
        else evo.param = 0;

    } else {
        evo.method = EVO_NONE;
        evo.param  = 0;
    }
}

// ── Loader ─────────────────────────────────────────────────────────────────────

bool loadPokemonDetail(int pokeIdx, RuntimeDetail &out) {
    if (!getSdInitialized()) return false;

    char path[64];
    snprintf(path, sizeof(path), "%s/data/%03d.json", g_gamePath, pokeIdx + 1);

    File f = openFile(path, FILE_READ);
    if (!f) return false;

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();

    if (err) return false;

    memset(&out, 0, sizeof(out));

    // ── Locations ─────────────────────────────────────────────────────────────
    // Array of strings → join with ", " into single buffer
    JsonArray locs = doc["locations"].as<JsonArray>();
    size_t locPos = 0;
    for (JsonVariant loc : locs) {
        const char *s = loc.as<const char *>();
        if (!s) continue;
        if (locPos > 0 && locPos < MAX_LOC_LEN - 2) {
            out.locations[locPos++] = ',';
            out.locations[locPos++] = ' ';
        }
        size_t rem = MAX_LOC_LEN - 1 - locPos;
        strncpy(out.locations + locPos, s, rem);
        locPos += strnlen(s, rem);
    }
    out.locations[locPos] = '\0';

    // ── Evolution chain ───────────────────────────────────────────────────────
    // Full chain stored in JSON; find the entry where "name" == this Pokémon.
    // For Nidoran, the scraped JSON uses "Nidoran♀"/"Nidoran♂" but the dex
    // stores just "Nidoran" + a gender flag, so we reconstruct the full name.
    char myNameBuf[MAX_POKE_NAME + 4];  // +4 for UTF-8 gender symbol
    {
        const char *base = g_pokemon[pokeIdx].name;
        if (g_pokemon[pokeIdx].flags & POKE_FLAG_FEMALE_SYMBOL)
            snprintf(myNameBuf, sizeof(myNameBuf), "%s%s", base, FEMALE_UTF8);
        else if (g_pokemon[pokeIdx].flags & POKE_FLAG_MALE_SYMBOL)
            snprintf(myNameBuf, sizeof(myNameBuf), "%s%s", base, MALE_UTF8);
        else {
            strncpy(myNameBuf, base, sizeof(myNameBuf) - 1);
            myNameBuf[sizeof(myNameBuf) - 1] = '\0';
        }
    }
    const char *myName = myNameBuf;
    JsonArray chain = doc["evolution_chain"].as<JsonArray>();
    out.evoCount  = 0;
    out.preEvoIdx = 0xFF;  // default: no pre-evolution

    for (JsonObject entry : chain) {
        const char *entryName = entry["name"].as<const char *>();
        if (!entryName) continue;

        // Check if this entry evolves INTO the current Pokémon → that's our pre-evo.
        const char *evolvesTo = entry["evolves_to"].as<const char *>();
        if (evolvesTo && strcmp(evolvesTo, myName) == 0) {
            strncpy(out.preEvoName, entryName, MAX_POKE_NAME - 1);
            out.preEvoName[MAX_POKE_NAME - 1] = '\0';
            out.preEvoIdx = findPokeIdx(entryName);  // 0xFF if not in this dex
        }

        // Find this Pokémon's own outgoing evolution.
        if (strcmp(entryName, myName) != 0) continue;
        if (!evolvesTo) break;  // final form — no evolution target
        const char *method = entry["method"].as<const char *>();
        // method may be null if the scraper couldn't parse it; still record the evo.

        if (out.evoCount < MAX_EVOS) {
            RuntimeEvo &evo  = out.evos[out.evoCount++];
            evo.targetIdx    = findPokeIdx(evolvesTo);
            parseEvoMethod(method, evo);
        }
        // No break — allows multiple entries for branching evolutions (e.g. Eevee).
    }

    // ── Level-up moves ────────────────────────────────────────────────────────
    JsonArray moves = doc["moves"].as<JsonArray>();
    out.moveCount = 0;

    for (JsonObject m : moves) {
        if (out.moveCount >= MAX_MOVES) break;
        RuntimeMove &rm = out.moves[out.moveCount++];
        rm.id    = m["id"].as<uint16_t>();
        rm.level = m["level"].as<uint8_t>();
        strncpy(rm.name, m["move"].as<const char *>(), MAX_MOVE_NAME - 1);
        rm.name[MAX_MOVE_NAME - 1] = '\0';
    }

    // ── TM/HM bitmask + move IDs ──────────────────────────────────────────────
    // type:"TM" machine:"06" → slot (6-1)=5,   bit 5
    // type:"HM" machine:"01" → slot 49+1=50,   bit 50
    out.tmHmMask = 0;
    memset(out.tmHmMoveIds, 0, sizeof(out.tmHmMoveIds));
    for (JsonObject tm : doc["tm_hm"].as<JsonArray>()) {
        const char *type    = tm["type"].as<const char *>();
        int          machine = atoi(tm["machine"].as<const char *>());
        if (!type || machine <= 0) continue;

        int slot = -1;
        if (strcmp(type, "TM") == 0 && machine <= 50) {
            slot = machine - 1;
            out.tmHmMask |= (1ULL << slot);
        } else if (strcmp(type, "HM") == 0 && machine <= 8) {
            slot = 49 + machine;
            out.tmHmMask |= (1ULL << slot);
        }
        if (slot >= 0) {
            out.tmHmMoveIds[slot] = tm["id"].as<uint16_t>();
        }
    }

    return true;
}
