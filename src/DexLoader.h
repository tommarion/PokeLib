#pragma once
#include "DexData.h"
#include <lvgl.h>
#include <HWCDC.h>

// Discovers the active game path (reads /apps/PokeLib/config.txt, falls back
// to scanning /apps/PokeLib/games/), then loads dex.json into g_types[],
// g_typeCount, g_pokemon[], g_pokeCount, and g_gamePath.
// Must be called before loadMoveData() or any loadPokemonDetail() call.
// Returns true on success.
// Pass USBSerial to enable diagnostic output, or nullptr to suppress it.
bool loadDex(HWCDC *serial = nullptr);

// Type helpers — replace the old typeColor(PokeType) and TYPE_NAMES[t].
inline lv_color_t typeColor(int typeIdx) {
    if (typeIdx < 0 || typeIdx >= g_typeCount) return lv_color_black();
    return lv_color_make(g_types[typeIdx].r, g_types[typeIdx].g, g_types[typeIdx].b);
}

inline const char *typeName(int typeIdx) {
    if (typeIdx < 0 || typeIdx >= g_typeCount) return "???";
    return g_types[typeIdx].name;
}
