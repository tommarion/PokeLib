#pragma once
#include <SteppyUtils.h>

// Builds the settings LVGL screen and returns it.
// pokedexScreen is stored internally so the back button can slide back to it.
// Call at most once; AppScreen.cpp owns the pointer.
lv_obj_t *buildSettingsScreen(lv_obj_t *pokedexScreen);
