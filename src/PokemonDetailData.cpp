#include "PokemonDetailData.h"

// ── TM/HM names (FireRed / LeafGreen) ─────────────────────────────────────────
// Detail data (evolutions, moves, locations, TM compatibility) is loaded at
// runtime from binary .dat files on the SD card via DataLoader.cpp.
const char * const TM_NAMES[58] = {
    // TM01-TM50
    "Focus Punch","Dragon Claw","Water Pulse","Calm Mind","Roar",
    "Toxic","Hail","Bulk Up","Bullet Seed","Hidden Power",
    "Sunny Day","Taunt","Ice Beam","Blizzard","Hyper Beam",
    "Light Screen","Protect","Rain Dance","Giga Drain","Safeguard",
    "Frustration","SolarBeam","Iron Tail","Thunderbolt","Thunder",
    "Earthquake","Return","Dig","Psychic","Shadow Ball",
    "Brick Break","Double Team","Reflect","Shock Wave","Flamethrower",
    "Sludge Bomb","Sandstorm","Fire Blast","Rock Tomb","Aerial Ace",
    "Torment","Facade","Secret Power","Rest","Attract",
    "Thief","Steel Wing","Skill Swap","Snatch","Overheat",
    // HM01-HM08
    "Cut","Fly","Surf","Strength","Flash",
    "Rock Smash","Waterfall","Dive",
};
