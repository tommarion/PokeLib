#pragma once
#include <SteppyUtils.h>

// Called once from setup() after display and LVGL are initialized.
// Creates the PokéDex list screen and the (lazily-built) settings screen.
void loadAppScreen(HWCDC *USBSerial);
