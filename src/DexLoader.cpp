#include "DexLoader.h"
#include <SteppyUtils.h>
#include <ArduinoJson.h>
#include <string.h>
#include <stdio.h>

// ── Global definitions ────────────────────────────────────────────────────────
RuntimeType    g_types[MAX_TYPES];
RuntimePokemon g_pokemon[MAX_POKEMON];
int            g_typeCount = 0;
int            g_pokeCount = 0;
char           g_gamePath[48] = "";

// ── Game path discovery ───────────────────────────────────────────────────────

// Reads /apps/PokeLib/config.txt (single line: game name such as "firered"),
// constructs g_gamePath, and returns true.
// Falls back to a hardcoded default if config.txt is absent or empty.
static bool findGamePath() {
    File cfg = openFile("/apps/PokeLib/config.txt", FILE_READ);
    if (cfg) {
        char name[32] = "";
        int  i = 0;
        while (cfg.available() && i < (int)(sizeof(name) - 1)) {
            char c = (char)cfg.read();
            if (c == '\n' || c == '\r' || c == ' ') break;
            name[i++] = c;
        }
        name[i] = '\0';
        cfg.close();
        if (i > 0) {
            snprintf(g_gamePath, sizeof(g_gamePath),
                     "/apps/PokeLib/games/%s", name);
            return true;
        }
    }
    // Hardcoded fallback — works when only one game is installed and
    // config.txt hasn't been written yet.
    strncpy(g_gamePath, "/apps/PokeLib/games/firered", sizeof(g_gamePath) - 1);
    g_gamePath[sizeof(g_gamePath) - 1] = '\0';
    return true;
}

// ── Loader ────────────────────────────────────────────────────────────────────

bool loadDex(HWCDC *serial) {
#define LOG(...) do { if (serial) serial->printf(__VA_ARGS__); } while(0)

    if (!getSdInitialized()) { LOG("DexLoader: SD not ready\n"); return false; }
    if (!findGamePath())     return false;

    LOG("DexLoader: gamePath=%s\n", g_gamePath);

    char path[64];
    snprintf(path, sizeof(path), "%s/dex.json", g_gamePath);

    File f = openFile(path, FILE_READ);
    if (!f) { LOG("DexLoader: cannot open %s\n", path); return false; }

    LOG("DexLoader: parsing %s (%u bytes)\n", path, (unsigned)f.size());

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) { LOG("DexLoader: JSON error: %s\n", err.c_str()); return false; }

    // ── Types ─────────────────────────────────────────────────────────────────
    g_typeCount = 0;
    for (JsonObject t : doc["types"].as<JsonArray>()) {
        if (g_typeCount >= MAX_TYPES) break;
        RuntimeType &rt = g_types[g_typeCount++];
        const char *n = t["name"].as<const char *>();
        strncpy(rt.name, n ? n : "", MAX_TYPE_NAME - 1);
        rt.name[MAX_TYPE_NAME - 1] = '\0';
        rt.r = t["r"].as<uint8_t>();
        rt.g = t["g"].as<uint8_t>();
        rt.b = t["b"].as<uint8_t>();
    }

    // ── Pokémon ───────────────────────────────────────────────────────────────
    g_pokeCount = 0;
    for (JsonObject p : doc["pokemon"].as<JsonArray>()) {
        if (g_pokeCount >= MAX_POKEMON) break;
        RuntimePokemon &rp = g_pokemon[g_pokeCount++];
        rp.dexNum = p["dex"].as<uint16_t>();
        const char *nm = p["name"].as<const char *>();
        strncpy(rp.name, nm ? nm : "", MAX_POKE_NAME - 1);
        rp.name[MAX_POKE_NAME - 1] = '\0';
        rp.type1 = (int8_t)p["t1"].as<int>();
        // t2 is always present in the JSON; -1 means no second type.
        rp.type2 = (int8_t)p["t2"].as<int>();
        rp.flags = 0;
        if (p["female"].as<bool>()) rp.flags |= POKE_FLAG_FEMALE_SYMBOL;
        if (p["male"].as<bool>())   rp.flags |= POKE_FLAG_MALE_SYMBOL;
        // avail is omitted in dex.json when available in both games; default to both.
        rp.avail = p.containsKey("avail") ? p["avail"].as<uint8_t>() : AVAIL_BOTH;
    }

    LOG("DexLoader: loaded %d types, %d pokemon\n", g_typeCount, g_pokeCount);
    return g_pokeCount > 0;

#undef LOG
}
