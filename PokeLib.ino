// ╔══════════════════════════════════════════════════════════════╗
// ║  PokeLib — PokéDex SD app for TOMagotchi                    ║
// ║                                                              ║
// ║  Shows all 151 Gen 1 Pokémon in a scrollable list.           ║
// ║  Settings screen: generation, game, and audio toggle.        ║
// ║                                                              ║
// ║  Board: Waveshare ESP32-S3 Touch LCD 2.1" (or 1.8")         ║
// ║  Deploy: /apps/PokeLib/PokeLib.bin on the SD card           ║
// ╚══════════════════════════════════════════════════════════════╝

#include <SteppyUtils.h>
#include "src/AppScreen.h"

// ── Feature flags ─────────────────────────────────────────────────────────────
// This is a display-only app for now — no SD assets, no network, no IMU.
// Audio codec is initialised so the settings toggle is wired to real hardware.

#define APP_MOTION  false   // IMU / step counter not used
#define APP_AUDIO   true    // codec must be up for the audio toggle to be real
#define APP_DATA    true    // SD card needed for sprite files (/apps/PokeLib/sprites/)
#define APP_WIFI    false   // no network features

// ─────────────────────────────────────────────────────────────────────────────

// Default loopTask stack is 8 KB; LVGL + detail screen build pushes past that.
SET_LOOP_TASK_STACK_SIZE(32 * 1024);

HWCDC USBSerial;

void setup() {
    USBSerial.begin(115200);
    initData(&USBSerial, false, APP_MOTION, APP_AUDIO, APP_DATA, APP_WIFI);
    setupDisplay(&USBSerial, false, nullptr);
    loadAppScreen(&USBSerial);
}

void loop() {
    loopData(millis());
    lv_timer_handler();
    mpLoop();
    delay(5);
}
