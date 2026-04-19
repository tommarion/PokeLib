#pragma once
#include <SteppyUtils.h>
#include <HWCDC.h>

// Build and return a detail screen for the Pokémon at pokeIdx (0-based).
// Pass the pokedex screen so the back button can slide back to it.
// selfPtr: address of the caller's pointer to this screen — nulled immediately
// when back is pressed so the caller can't double-free it.
lv_obj_t *buildDetailScreen(lv_obj_t *pokedexScreen, int pokeIdx, lv_obj_t **selfPtr);

// Optional: wire up serial for debug logging from this module.
void setDetailScreenSerial(HWCDC *serial);
